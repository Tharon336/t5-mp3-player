// Step 1: BT A2DP source + 440 Hz sine. No SD, no display, no Wi-Fi.
// Goal: headphones stay connected and tone plays continuously for 2+ minutes.
// Flash with: pio run -e step1_sine -t upload -t monitor
#include "step1_sine.h"
#include "config.h"

#if APP_MODE == 4

#include <Arduino.h>
#include <math.h>
#include <esp32-hal-bt.h>   // btStart() / btStop() — uses correct compiled CONFIG mode
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>

namespace step1 {

static volatile bool s_conn = false;
static unsigned long s_lastLog = 0;

// 440 Hz sine, 44100 Hz sample rate, 16-bit stereo (4 bytes per frame)
static float s_phase = 0.0f;

static int32_t onPcm(uint8_t* data, int32_t len) {
    int16_t* out   = (int16_t*)data;
    int      frames = len / 4;
    for (int i = 0; i < frames; i++) {
        int16_t s = (int16_t)(8000.0f * sinf(2.0f * M_PI * s_phase));
        out[2*i]   = s;
        out[2*i+1] = s;
        s_phase += 440.0f / 44100.0f;
        if (s_phase >= 1.0f) s_phase -= 1.0f;
    }
    return len;
}

static void gapCb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* p) {
    switch (event) {
        case ESP_BT_GAP_AUTH_CMPL_EVT:
            Serial.printf("[gap] auth %s\n",
                p->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS ? "OK" : "FAIL");
            break;
        case ESP_BT_GAP_CFM_REQ_EVT:
            Serial.printf("[gap] SSP confirm %lu — accepting\n",
                (unsigned long)p->cfm_req.num_val);
            esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
            break;
        case ESP_BT_GAP_PIN_REQ_EVT:
            esp_bt_gap_pin_reply(p->pin_req.bda, true, 4, (uint8_t*)"0000");
            break;
        case ESP_BT_GAP_KEY_NOTIF_EVT:
            Serial.printf("[gap] passkey: %lu\n", (unsigned long)p->key_notif.passkey);
            break;
        default: break;
    }
}

static void a2dpCb(esp_a2d_cb_event_t event, esp_a2d_cb_param_t* p) {
    switch (event) {
        case ESP_A2D_PROF_STATE_EVT:
            Serial.printf("[a2dp] profile init state=%d  heap=%u\n",
                (int)p->a2d_prof_stat.init_state, ESP.getFreeHeap());
            break;
        case ESP_A2D_CONNECTION_STATE_EVT: {
            int s = (int)p->conn_stat.state;
            Serial.printf("[a2dp] conn state=%d  heap=%u\n", s, ESP.getFreeHeap());
            if (s == ESP_A2D_CONNECTION_STATE_CONNECTED) {
                Serial.println("[a2dp] CONNECTED");
                s_conn = true;
                esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY);
            } else if (s == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
                Serial.println("[a2dp] DISCONNECTED");
                s_conn = false;
            }
            break;
        }
        case ESP_A2D_AUDIO_STATE_EVT:
            Serial.printf("[a2dp] audio state=%d\n", (int)p->audio_stat.state);
            break;
        case ESP_A2D_MEDIA_CTRL_ACK_EVT:
            Serial.printf("[a2dp] media ctrl ack cmd=%d status=%d\n",
                (int)p->media_ctrl_stat.cmd, (int)p->media_ctrl_stat.status);
            if (p->media_ctrl_stat.cmd == ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY &&
                p->media_ctrl_stat.status == ESP_A2D_MEDIA_CTRL_ACK_SUCCESS) {
                Serial.println("[a2dp] media ready — starting stream");
                esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START);
            }
            break;
        default:
            Serial.printf("[a2dp] event=%d\n", (int)event);
            break;
    }
}

static void connectTask(void*) {
    static uint8_t mac[6] = BT_SINK_MAC;
    Serial.printf("[btconn] target MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
        mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    vTaskDelay(pdMS_TO_TICKS(3000));  // let BT stack settle
    for (;;) {
        if (!s_conn) {
            Serial.printf("[btconn] trying...  heap=%u\n", ESP.getFreeHeap());
            esp_err_t e = esp_a2d_source_connect(mac);
            Serial.printf("[btconn] esp_a2d_source_connect -> %d\n", (int)e);
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void setup() {
    Serial.begin(115200);
    delay(400);
    Serial.println("\n\n=== STEP 1: BT sine ===");
    Serial.printf("[boot]      free=%u  maxBlock=%u  minFree=%u\n",
        ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap());

    // Use Arduino-ESP32's btStart() — it sets cfg.mode from the compiled CONFIG,
    // which is CONFIG_BTDM_CTRL_MODE_BR_EDR_ONLY in this framework build.
    // Calling esp_bt_controller_init() directly with BT_CONTROLLER_INIT_CONFIG_DEFAULT()
    // fails because that macro expands to mode=BTDM(3) but the library expects mode=CLASSIC_BT(2).
    Serial.printf("[bt] ctrl status at boot: %d (0=IDLE,1=INITED,2=ENABLED)\n",
        (int)esp_bt_controller_get_status());
    bool started = btStart();
    Serial.printf("[bt] btStart() -> %d  free=%u  maxBlock=%u\n",
        (int)started, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    if (!started) {
        Serial.println("[bt] FATAL: btStart() failed — stopping");
        return;
    }

    // btStart() only inits the controller — Bluedroid must be initialized separately
    Serial.printf("[bt] bluedroid status after btStart: %d\n", (int)esp_bluedroid_get_status());
    esp_err_t e;
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
        e = esp_bluedroid_init();
        Serial.printf("[bt] bluedroid_init -> %d  free=%u\n", (int)e, ESP.getFreeHeap());
    }
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) {
        e = esp_bluedroid_enable();
        Serial.printf("[bt] bluedroid_enable -> %d  free=%u\n", (int)e, ESP.getFreeHeap());
    }
    Serial.printf("[bt] bluedroid status now: %d (2=ENABLED ok)\n",
        (int)esp_bluedroid_get_status());

    e = esp_bt_dev_set_device_name("T5-Sine");
    Serial.printf("[bt] set_device_name -> %d\n", (int)e);

    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    e = esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap));
    Serial.printf("[bt] set_security_param -> %d\n", (int)e);

    e = (esp_err_t)esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
    Serial.printf("[bt] set_scan_mode -> %d\n", (int)e);

    e = esp_bt_gap_register_callback(gapCb);
    Serial.printf("[gap] register_callback -> %d\n", (int)e);

    e = esp_a2d_register_callback(a2dpCb);
    Serial.printf("[a2dp] register_callback -> %d\n", (int)e);

    e = esp_a2d_source_register_data_callback(onPcm);
    Serial.printf("[a2dp] register_data_callback -> %d\n", (int)e);

    e = esp_a2d_source_init();
    Serial.printf("[a2dp] source_init -> %d\n", (int)e);
    if (e != ESP_OK) {
        Serial.println("[a2dp] FATAL: source_init failed — A2DP won't work");
    }

    static TaskHandle_t ch;
    xTaskCreatePinnedToCore(connectTask, "btconn", 3072, nullptr, 3, &ch, 0);

    Serial.printf("[setup done] free=%u  maxBlock=%u  minFree=%u\n",
        ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap());
    s_lastLog = millis();
}

void loop() {
    unsigned long now = millis();
    if (now - s_lastLog >= 2000) {
        s_lastLog = now;
        Serial.printf("[alive] t=%lus  free=%u  maxBlock=%u  minFree=%u  conn=%d\n",
            now / 1000, ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap(),
            (int)s_conn);
    }
}

}  // namespace step1
#endif
