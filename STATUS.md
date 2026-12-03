# T5 MP3 Player — Status & Versiuni

**Cod:** `/Users/andrei/Downloads/t5-mp3-player-extracted/t5-mp3-player/`  
**Board:** LilyGO T5 V2.3.1, ESP32, e-paper 250×122, fara PSRAM  
**Casti:** Sony WH-1000XM4 — MAC `{0xac,0x80,0x0a,0xea,0x78,0x9b}`  
**Flash port:** `/dev/cu.usbserial-54240287201`  
**Flash command:** `pio run -e modules -t upload --upload-port /dev/cu.usbserial-54240287201`

---

## Versiunea curenta flash (penultima — semi-functionala)

**Ce merge:**
- BT se conecteaza la XM4
- Audio se aude (sacadat — snippeturi ~600ms la fiecare ~3s)
- Artwork functional
- Skip/forward/backward functional
- Play/pause functional (buton fizic + XM4 touch)
- Iconita ▶/⏸ se updateaza pe ecran
- Volume up/down functional

**Ce nu merge:**
- Audio continuu (sacadat din cauza ring buffer overflow — vezi mai jos)

**De ce e sacadat:**
Helix poate decoda 2 frame-uri MP3 per `pump()` call (9216 bytes PCM) cand `frame_buffer` intern acumuleaza bytes intre apeluri. Ring buffer de 16KB cu watermark `16384 - 9216 = 7168` ar trebui sa rezolve, dar BT callback-ul consuma mai repede decat produce `pump()` la 10ms/loop.

---

## Cheia de ce merge (si ce nu face mai rau)

### Ordinea initiala in `begin()`:
```
mp3.begin()     ← PRIMA — heap fresh, calloc(27KB) garantat
a2dp.start()    ← DUPA — BT fragmenteaza heap-ul ramas, dar Helix deja alocat
```

**Aceasta e modificarea critica.** Versiunile anterioare aveau `a2dp.start()` prima, iar `mp3.begin()` dupa. XM4 cu auto-reconnect se conecta in cateva sute de ms, iar `calloc(27KB)` concura cu alocarile BT de pe Core 0. Rezultat: `mp3.begin()` returna `true` aparent dar decoderrul era in stare invalida.

### Ce am scos (cauze de regresie):
- `connectedSinceLastKick` / `esp_a2d_media_ctrl(START)` — kick manual IDF care interfera cu starea interna a librariei BT
- `set_on_connection_state_changed` callback — nu strica, dar nu ajuta
- `set_on_audio_state_changed` callback — la fel
- `esp_log_level_set(...)` — debug verbos

### Ce am pastrat:
- 16KB PCM ring, watermark = `PCM_RING_SIZE - 9216` (evita overflow la burst 2-frame)
- `mp3.driver()->flush()` in `open()` — curata `frame_buffer` Helix fara sa dealocheze 27KB
- AVRCP state-aware: 0x44 doar daca `!playing`, 0x45/0x46 doar daca `playing`
- `decoderInited` guard in `play()`

---

## Cod complet audio_bt.cpp (aceasta versiune)

```cpp
#include "audio_bt.h"

#if FEATURE_AUDIO_BT
#include <atomic>
#include <SD.h>

#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
#include "BluetoothA2DPSource.h"

namespace audio {
namespace {

static const size_t PCM_RING_SIZE = 16 * 1024;
static uint8_t  pcmRing[PCM_RING_SIZE];
static size_t   pcmWritePos = 0;
static size_t   pcmReadPos  = 0;
static std::atomic<size_t> pcmAvail{0};

static size_t pcmRingWrite(const uint8_t* src, size_t n) {
  size_t free = PCM_RING_SIZE - pcmAvail.load(std::memory_order_relaxed);
  if (n > free) n = free;
  if (n == 0) return 0;
  size_t first = PCM_RING_SIZE - pcmWritePos;
  if (n <= first) {
    memcpy(pcmRing + pcmWritePos, src, n);
  } else {
    memcpy(pcmRing + pcmWritePos, src, first);
    memcpy(pcmRing,               src + first, n - first);
  }
  pcmWritePos = (pcmWritePos + n) % PCM_RING_SIZE;
  pcmAvail.fetch_add(n, std::memory_order_release);
  return n;
}

static size_t pcmRingRead(uint8_t* dst, size_t n) {
  size_t avail = pcmAvail.load(std::memory_order_acquire);
  if (n > avail) n = avail;
  if (n == 0) return 0;
  size_t first = PCM_RING_SIZE - pcmReadPos;
  if (n <= first) {
    memcpy(dst,        pcmRing + pcmReadPos, n);
  } else {
    memcpy(dst,        pcmRing + pcmReadPos, first);
    memcpy(dst + first, pcmRing,              n - first);
  }
  pcmReadPos = (pcmReadPos + n) % PCM_RING_SIZE;
  pcmAvail.fetch_sub(n, std::memory_order_release);
  return n;
}

class PcmRingPrint : public Print {
public:
  bool mono = false;
  size_t write(const uint8_t* data, size_t len) override {
    if (!mono) return pcmRingWrite(data, len);
    size_t written = 0;
    for (size_t i = 0; i + 1 < len; i += 2) {
      uint8_t pair[4] = {data[i], data[i+1], data[i], data[i+1]};
      if (pcmRingWrite(pair, 4) < 4) break;
      written += 2;
    }
    return written;
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
} pcmOut;

File file;
MP3DecoderHelix mp3;
BluetoothA2DPSource a2dp;
SemaphoreHandle_t lock = nullptr;

storage::TrackInfo current;
volatile bool playing      = false;
volatile bool ended        = false;
volatile bool trackOpen    = false;
static   bool decoderInited = false;
uint8_t       volumePct    = VOLUME_DEFAULT;
volatile uint8_t  avrcPending = 0;
volatile uint32_t pcmCbCnt    = 0;

uint32_t audioBytes() {
  return current.fileSize > current.audioOffset
       ? current.fileSize - current.audioOffset : 0;
}

int32_t onPcmRequest(uint8_t* data, int32_t len) {
  ++pcmCbCnt;
  int32_t got = 0;
  if (playing && trackOpen) got = (int32_t)pcmRingRead(data, (size_t)len);
  if (got < len) memset(data + got, 0, len - got);
  return len;
}

void onAvrcPassthru(uint8_t key, bool pressed) {
  if (!pressed) return;
  uint8_t cmd = 0;
  switch (key) {
    case 0x44: if (!playing) cmd = uint8_t(AvrcCmd::Toggle); break;
    case 0x45: case 0x46: if (playing) cmd = uint8_t(AvrcCmd::Toggle); break;
    case 0x4B: cmd = uint8_t(AvrcCmd::Next);    break;
    case 0x4C: cmd = uint8_t(AvrcCmd::Prev);    break;
    case 0x41: cmd = uint8_t(AvrcCmd::VolUp);   break;
    case 0x42: cmd = uint8_t(AvrcCmd::VolDown); break;
    default: return;
  }
  if (cmd) avrcPending = cmd;
}

bool matchSinkMac(const char* ssid, esp_bd_addr_t mac, int rssi) {
  static const uint8_t target[6] = BT_SINK_MAC;
  bool match = memcmp(mac, target, 6) == 0;
  if (match) log_i("A2DP: found %s (%d dBm), MAC matches", ssid, rssi);
  return match;
}

bool acceptFirstDevice(const char* ssid, esp_bd_addr_t, int rssi) {
  log_i("A2DP: found %s (%d dBm), connecting", ssid, rssi);
  return true;
}

}  // namespace

bool begin(const char* sinkName) {
  if (!lock) lock = xSemaphoreCreateMutex();

  // mp3.begin() PRIMA — heap fresh, calloc(27KB) garantat
  mp3.setOutput(pcmOut);
  decoderInited = mp3.begin();
  Serial.printf("[audio] mp3.begin = %s  free=%u maxBlock=%u\n",
                decoderInited ? "OK" : "FAIL", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  if (!decoderInited) log_e("audio: mp3.begin() failed (OOM)");

  a2dp.set_local_name("T5 MP3");
  a2dp.set_data_callback(onPcmRequest);
  a2dp.set_auto_reconnect(true);
  a2dp.set_avrc_passthru_command_callback(onAvrcPassthru);

  static const uint8_t sinkMac[6] = BT_SINK_MAC;
  const bool macSet = sinkMac[0]|sinkMac[1]|sinkMac[2]|sinkMac[3]|sinkMac[4]|sinkMac[5];
  if (macSet) {
    a2dp.set_ssid_callback(matchSinkMac);
    a2dp.start();
  } else if (strcmp(sinkName, "[Unknown]") == 0) {
    a2dp.set_ssid_callback(acceptFirstDevice);
    a2dp.start();
  } else {
    a2dp.start(sinkName);
  }

  setVolume(volumePct);
  return true;
}

bool connected() { return a2dp.is_connected(); }

bool open(const storage::TrackInfo& track) {
  xSemaphoreTake(lock, portMAX_DELAY);
  playing   = false;
  trackOpen = false;
  if (file) file.close();
  current = track;
  ended   = false;

  if (decoderInited && mp3.driver()) mp3.driver()->flush();

  pcmWritePos = 0;
  pcmReadPos  = 0;
  pcmAvail.store(0, std::memory_order_relaxed);
  pcmCbCnt    = 0;

  for (int attempt = 0; attempt < 3 && !file; attempt++) {
    if (attempt) delay(200);
    file = SD.open(track.path, FILE_READ);
  }
  bool ok = bool(file);
  if (!ok) {
    log_e("audio: SD.open FAILED: %s", track.path.c_str());
  } else {
    file.seek(track.audioOffset);
    pcmOut.mono = (track.channels == 1);
    mp3.setOutput(pcmOut);
    trackOpen = true;
    log_i("audio: open OK %s @%u (%ums)", track.path.c_str(), track.audioOffset, track.durationMs);
  }
  xSemaphoreGive(lock);
  if (track.sampleRate && track.sampleRate != 44100)
    log_w("%s is %u Hz, pitch will be off", track.path.c_str(), (unsigned)track.sampleRate);
  return ok;
}

void pump() {
  if (!playing || !trackOpen) return;
  if (pcmAvail.load(std::memory_order_relaxed) > PCM_RING_SIZE - 9216) return;
  if (xSemaphoreTake(lock, 0) != pdTRUE) return;
  uint8_t inBuf[512];
  int n = file.read(inBuf, sizeof(inBuf));
  if (n > 0) {
    mp3.write(inBuf, n);
  } else if (file.available() == 0) {
    ended   = true;
    playing = false;
  }
  xSemaphoreGive(lock);
}

void play() {
  Serial.printf("[audio] play(): di=%d to=%d end=%d cb=%u avail=%u\n",
                decoderInited, trackOpen, ended, pcmCbCnt,
                (unsigned)pcmAvail.load(std::memory_order_relaxed));
  if (!trackOpen || ended || !decoderInited) return;
  playing = true;
}
void pause()  { playing = false; }
void toggle() { playing ? pause() : play(); }
bool isPlaying() { return playing; }
bool finished()  { return ended; }

void setVolume(uint8_t percent) {
  volumePct = percent > 100 ? 100 : percent;
  a2dp.set_volume(uint8_t(volumePct * 127 / 100));
}
uint8_t volume() { return volumePct; }

uint32_t durationMs() { return current.durationMs; }

uint32_t positionMs() {
  if (!trackOpen || !audioBytes() || !current.durationMs) return 0;
  uint32_t pos      = file.position();
  uint32_t consumed = pos > current.audioOffset ? pos - current.audioOffset : 0;
  return uint32_t(uint64_t(consumed) * current.durationMs / audioBytes());
}

void seekRelativeMs(int32_t deltaMs) {
  if (!trackOpen || !current.durationMs) return;
  int64_t target = int64_t(positionMs()) + deltaMs;
  if (target < 0) target = 0;
  if (target > current.durationMs) target = current.durationMs;
  uint32_t offset = current.audioOffset
                  + uint32_t(uint64_t(target) * audioBytes() / current.durationMs);
  xSemaphoreTake(lock, portMAX_DELAY);
  file.seek(offset);
  pcmWritePos = 0;
  pcmReadPos  = 0;
  pcmAvail.store(0, std::memory_order_relaxed);
  ended = false;
  xSemaphoreGive(lock);
}

size_t   pcmFill()      { return pcmAvail.load(std::memory_order_relaxed); }
uint32_t pcmCbCount()   { return pcmCbCnt; }
bool     decoderReady() { return decoderInited; }

AvrcCmd pollAvrc() {
  uint8_t v   = avrcPending;
  avrcPending = 0;
  return AvrcCmd(v);
}

}  // namespace audio
#endif
```

---

## Problema ramas (sacadat)

**Root cause:** `pump()` ruleaza o data la 10ms in `loop()`. La 44100Hz stereo 16-bit, BT consuma 176400 bytes/sec = ~176 bytes/ms. In 10ms BT consuma ~1764 bytes. `pump()` produce 4608 bytes (un frame) sau 9216 bytes (doua frame-uri). Dar daca `loop()` e blocat de alte operatii (SD read, display, etc), pump-ul sarite → ring se goleste → BT primeste zeros.

**Fix de incercat:** `pump()` de apelat mai des — potentiial pe un task FreeRTOS separat pe Core 1 cu prioritate mai mare, sau reducere `delay(10)` la `delay(1)`.

---

## Istoric regresii

| Versiune | Ce s-a intamplat |
|----------|-----------------|
| Initiala | 8KB ring → overflow la burst 2-frame → snippeturi |
| Ring 16KB + watermark | Snippeturi mai lungi, comenzi OK |
| `mp3.begin()` mutat in `play()` | No audio — OOM dupa conectare BT fragmenteaza heap |
| `connectedSinceLastKick` + `esp_a2d_media_ctrl` | BT nu se mai conecta, no audio |
| **Curenta (asta)** | **Revert la simplu: mp3.begin() inainte de BT, fara kick manual** |
