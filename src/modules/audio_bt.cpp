#include "audio_bt.h"

#if FEATURE_AUDIO_BT
#include <atomic>
#include <SD.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>
#include <esp_avrc_api.h>
#include <nvs_flash.h>
#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"

namespace audio {
namespace {

// ---- Ring buffer ----
static const size_t RING = 32 * 1024;
static uint8_t  ringBuf[RING];
static size_t   wPos = 0, rPos = 0;
static std::atomic<size_t> ringAvail{0};

static size_t ringWrite(const uint8_t* src, size_t n) {
  size_t free = RING - ringAvail.load(std::memory_order_relaxed);
  if (n > free) n = free;
  if (!n) return 0;
  size_t first = RING - wPos;
  if (n <= first) { memcpy(ringBuf + wPos, src, n); }
  else { memcpy(ringBuf + wPos, src, first); memcpy(ringBuf, src + first, n - first); }
  wPos = (wPos + n) % RING;
  ringAvail.fetch_add(n, std::memory_order_release);
  return n;
}
static size_t ringRead(uint8_t* dst, size_t n) {
  size_t have = ringAvail.load(std::memory_order_acquire);
  if (n > have) n = have;
  if (!n) return 0;
  size_t first = RING - rPos;
  if (n <= first) { memcpy(dst, ringBuf + rPos, n); }
  else { memcpy(dst, ringBuf + rPos, first); memcpy(dst + first, ringBuf, n - first); }
  rPos = (rPos + n) % RING;
  ringAvail.fetch_sub(n, std::memory_order_release);
  return n;
}

class RingPrint : public Print {
public:
  bool mono = false;
  size_t write(const uint8_t* data, size_t len) override {
    if (!mono) return ringWrite(data, len);
    size_t w = 0;
    for (size_t i = 0; i + 1 < len; i += 2) {
      uint8_t pair[4] = {data[i], data[i+1], data[i], data[i+1]};
      if (ringWrite(pair, 4) < 4) break;
      w += 2;
    }
    return w;
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
} pcmOut;

// ---- State ----
static File              audioFile;
static MP3DecoderHelix   mp3;
static SemaphoreHandle_t fileLock   = nullptr;
static TaskHandle_t      pumpHandle = nullptr;
static uint8_t           pumpBuf[1024];

static storage::TrackInfo current;
static volatile bool      playing  = false;
static volatile bool      ended    = false;
static volatile bool      fileOpen = false;
static bool               decOk    = false;
static uint8_t            volPct   = VOLUME_DEFAULT;
static volatile uint8_t   avrcPend = 0;
static volatile bool      btConn   = false;

// ---- PCM data callback (BT task) ----
static int32_t onPcm(uint8_t* data, int32_t len) {
  size_t got = 0;
  if (playing && fileOpen) got = ringRead(data, (size_t)len);
  if ((int32_t)got < len) memset(data + got, 0, len - got);
  // Apply software volume
  if (volPct < 100) {
    int16_t* s = (int16_t*)data;
    for (int i = 0; i < len / 2; i++)
      s[i] = (int16_t)((int32_t)s[i] * volPct / 100);
  }
  return len;
}

// ---- GAP callback ----
static void gapCb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* p) {
  switch (event) {
    case ESP_BT_GAP_AUTH_CMPL_EVT:
      Serial.printf("[bt] auth %s\n",
        p->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS ? "OK" : "FAIL");
      break;
    case ESP_BT_GAP_CFM_REQ_EVT:
      Serial.printf("[bt] SSP confirm %lu — accepting\n", (unsigned long)p->cfm_req.num_val);
      esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
      break;
    case ESP_BT_GAP_PIN_REQ_EVT:
      esp_bt_gap_pin_reply(p->pin_req.bda, true, 4, (uint8_t*)"0000");
      break;
    case ESP_BT_GAP_KEY_NOTIF_EVT:
      Serial.printf("[bt] passkey: %lu\n", (unsigned long)p->key_notif.passkey);
      break;
    default: break;
  }
}

// ---- A2DP callback ----
static void a2dpCb(esp_a2d_cb_event_t event, esp_a2d_cb_param_t* p) {
  switch (event) {
    case ESP_A2D_PROF_STATE_EVT:
      Serial.printf("[bt] A2DP init state %d\n", (int)p->a2d_prof_stat.init_state);
      break;
    case ESP_A2D_CONNECTION_STATE_EVT: {
      auto s = p->conn_stat.state;
      if (s == ESP_A2D_CONNECTION_STATE_CONNECTED) {
        Serial.println("[bt] CONNECTED");
        btConn = true;
        esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY);
      } else if (s == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
        Serial.println("[bt] DISCONNECTED");
        btConn = false;
      } else {
        Serial.printf("[bt] conn state %d\n", (int)s);
      }
      break;
    }
    case ESP_A2D_AUDIO_STATE_EVT:
      Serial.printf("[bt] audio state %d\n", (int)p->audio_stat.state);
      break;
    case ESP_A2D_MEDIA_CTRL_ACK_EVT:
      if (p->media_ctrl_stat.cmd == ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY &&
          p->media_ctrl_stat.status == ESP_A2D_MEDIA_CTRL_ACK_SUCCESS) {
        Serial.println("[bt] media ready — starting");
        esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START);
      }
      break;
    default: break;
  }
}

// ---- AVRC Target callback (receives commands from XM4 touch controls) ----
static void avrctgCb(esp_avrc_tg_cb_event_t event, esp_avrc_tg_cb_param_t* p) {
  if (event != ESP_AVRC_TG_PASSTHROUGH_CMD_EVT) return;
  bool pressed = (p->psth_cmd.key_state == 0);
  if (!pressed) return;
  uint8_t cmd = 0;
  switch (p->psth_cmd.key_code) {
    case 0x44: if (!playing) cmd = uint8_t(AvrcCmd::Toggle); break;  // play
    case 0x45: case 0x46: if (playing) cmd = uint8_t(AvrcCmd::Toggle); break;  // stop/pause
    case 0x4B: cmd = uint8_t(AvrcCmd::Next);    break;
    case 0x4C: cmd = uint8_t(AvrcCmd::Prev);    break;
    case 0x41: cmd = uint8_t(AvrcCmd::VolUp);   break;
    case 0x42: cmd = uint8_t(AvrcCmd::VolDown); break;
    default: return;
  }
  if (cmd) avrcPend = cmd;
}

// ---- Connect task (Core 0) ----
// Tries every 5 s while not connected. No event dependency.
static void connectTask(void*) {
  static uint8_t mac[6] = BT_SINK_MAC;
  vTaskDelay(pdMS_TO_TICKS(3000));  // let BT stack settle after init
  for (;;) {
    if (!btConn) {
      Serial.printf("[bt] connecting %02x:%02x:%02x:%02x:%02x:%02x\n",
                    mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
      esp_err_t err = esp_a2d_source_connect(mac);
      Serial.printf("[bt] -> %d\n", err);
    }
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}

// ---- Pump task (Core 0) ----
static void pumpTask(void*) {
  for (;;) {
    if (!playing || !fileOpen || !decOk) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    if (ringAvail.load(std::memory_order_relaxed) >= RING - 9216) {
      vTaskDelay(pdMS_TO_TICKS(2)); continue;
    }
    if (xSemaphoreTake(fileLock, pdMS_TO_TICKS(100)) != pdTRUE) continue;
    int n = audioFile.read(pumpBuf, sizeof(pumpBuf));
    if (n > 0) mp3.write(pumpBuf, n);
    else if (audioFile.available() == 0) { ended = true; playing = false; Serial.println("[audio] EOF"); }
    xSemaphoreGive(fileLock);
  }
}

} // namespace

// ---- Public API ----

bool begin(const char*) {
  if (!fileLock) fileLock = xSemaphoreCreateMutex();

  // Helix decoder BEFORE BT (heap unfragmented here)
  mp3.setOutput(pcmOut);
  decOk = mp3.begin();
  Serial.printf("[audio] Helix %s  heap=%u maxBlock=%u\n",
                decOk ? "OK" : "FAIL", ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  // BT init — no ESP_ERROR_CHECK (would abort() on fail → boot loop)
  nvs_flash_init();
  // Free BLE memory; we only use Classic BT
  esp_bt_controller_mem_release(ESP_BT_MODE_BLE);

  esp_bt_controller_config_t btcfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  esp_err_t e;
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE) {
    e = esp_bt_controller_init(&btcfg);
    if (e != ESP_OK) { Serial.printf("[bt] ctrl_init FAIL %d\n", e); return decOk; }
  }
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) {
    e = esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT);
    if (e != ESP_OK) { Serial.printf("[bt] ctrl_enable FAIL %d\n", e); return decOk; }
  }
  if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
    e = esp_bluedroid_init();
    if (e != ESP_OK) { Serial.printf("[bt] bd_init FAIL %d\n", e); return decOk; }
  }
  if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) {
    e = esp_bluedroid_enable();
    if (e != ESP_OK) { Serial.printf("[bt] bd_enable FAIL %d\n", e); return decOk; }
  }

  esp_bt_dev_set_device_name("T5 MP3");

  // Just Works pairing — no PIN, no passkey confirmation needed
  esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
  esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap));

  // Not discoverable, connectable (we initiate connections)
  esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);

  esp_bt_gap_register_callback(gapCb);
  esp_a2d_register_callback(a2dpCb);
  esp_a2d_source_register_data_callback(onPcm);
  esp_a2d_source_init();  // fires ESP_A2D_PROF_STATE_EVT when ready

  // AVRC Target — receives play/pause/next/prev from XM4 touch controls
  esp_avrc_tg_init();
  esp_avrc_tg_register_callback(avrctgCb);

  xTaskCreatePinnedToCore(pumpTask,    "audioPump",  4096, nullptr, 5, &pumpHandle, 0);
  static TaskHandle_t ch;
  xTaskCreatePinnedToCore(connectTask, "btConnect",  3072, nullptr, 3, &ch, 0);

  Serial.println("[bt] init done");
  return decOk;
}

bool connected() { return btConn; }

bool open(const storage::TrackInfo& track) {
  xSemaphoreTake(fileLock, portMAX_DELAY);
  playing = false; fileOpen = false;
  if (audioFile) audioFile.close();
  current = track; ended = false;

  if (decOk && mp3.driver()) mp3.driver()->flush();
  wPos = 0; rPos = 0;
  ringAvail.store(0, std::memory_order_relaxed);

  for (int i = 0; i < 3 && !audioFile; i++) {
    if (i) vTaskDelay(pdMS_TO_TICKS(200));
    audioFile = SD.open(track.path, FILE_READ);
  }
  bool ok = (bool)audioFile;
  if (ok) {
    audioFile.seek(track.audioOffset);
    pcmOut.mono = (track.channels == 1);
    mp3.setOutput(pcmOut);
    fileOpen = true;
    Serial.printf("[audio] open %s off=%u dur=%ums\n",
                  track.path.c_str(), track.audioOffset, track.durationMs);
  } else {
    Serial.printf("[audio] SD.open FAIL: %s\n", track.path.c_str());
  }
  xSemaphoreGive(fileLock);
  return ok;
}

void  play()      { if (fileOpen && !ended && decOk) playing = true; }
void  pause()     { playing = false; }
void  toggle()    { playing ? pause() : play(); }
bool  isPlaying() { return playing; }
bool  finished()  { return ended; }

void    setVolume(uint8_t pct) { volPct = pct > 100 ? 100 : pct; }
uint8_t volume()               { return volPct; }

uint32_t positionMs() {
  if (!fileOpen || !current.durationMs) return 0;
  uint32_t ab = current.fileSize > current.audioOffset ? current.fileSize - current.audioOffset : 0;
  if (!ab) return 0;
  uint32_t consumed = audioFile.position() > current.audioOffset
                    ? audioFile.position() - current.audioOffset : 0;
  return uint32_t(uint64_t(consumed) * current.durationMs / ab);
}

void seekRelativeMs(int32_t deltaMs) {
  if (!fileOpen || !current.durationMs) return;
  uint32_t ab = current.fileSize > current.audioOffset ? current.fileSize - current.audioOffset : 0;
  if (!ab) return;
  int64_t t = int64_t(positionMs()) + deltaMs;
  if (t < 0) t = 0; if (t > current.durationMs) t = current.durationMs;
  xSemaphoreTake(fileLock, portMAX_DELAY);
  audioFile.seek(current.audioOffset + uint32_t(uint64_t(t) * ab / current.durationMs));
  wPos = 0; rPos = 0;
  ringAvail.store(0, std::memory_order_relaxed);
  ended = false;
  xSemaphoreGive(fileLock);
}

AvrcCmd pollAvrc() { uint8_t v = avrcPend; avrcPend = 0; return AvrcCmd(v); }

// Unused legacy stubs (called from modules_smoke.cpp but no-ops here)
void     pump()         {}
uint32_t durationMs()   { return current.durationMs; }
size_t   pcmFill()      { return ringAvail.load(); }
uint32_t pcmCbCount()   { return 0; }
bool     decoderReady() { return decOk; }

} // namespace audio
#endif
