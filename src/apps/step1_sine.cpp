// Step 1: BT A2DP source + 440 Hz sine. No SD, no display, no Wi-Fi.
// Goal: headphones stay connected and tone plays continuously for 2+ minutes.
// Flash with: pio run -e step1_sine -t upload -t monitor
#include "step1_sine.h"
#include "config.h"

#if APP_MODE == 4

#include <Arduino.h>
#include <math.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>
#include <nvs_flash.h>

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

    // Free BLE memory — Classic BT only needed
    esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
    Serial.printf("[afterBLE]  free=%u\n", ESP.getFreeHeap());

    nvs_flash_init();

    esp_bt_controller_config_t btcfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    esp_err_t e;

    e = esp_bt_controller_init(&btcfg);
    Serial.printf("[bt] ctrl_init   -> %d  free=%u\n", (int)e, ESP.getFreeHeap());

    e = esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT);
    Serial.printf("[bt] ctrl_enable -> %d  free=%u\n", (int)e, ESP.getFreeHeap());

    e = esp_bluedroid_init();
    Serial.printf("[bt] bd_init     -> %d  free=%u\n", (int)e, ESP.getFreeHeap());

    e = esp_bluedroid_enable();
    Serial.printf("[bt] bd_enable   -> %d  free=%u\n", (int)e, ESP.getFreeHeap());

    esp_bt_dev_set_device_name("T5-Sine");

    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap));
    esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);

    esp_bt_gap_register_callback(gapCb);
    esp_a2d_register_callback(a2dpCb);
    esp_a2d_source_register_data_callback(onPcm);
    esp_a2d_source_init();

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
