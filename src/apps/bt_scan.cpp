#include "bt_scan.h"
#include "config.h"

#if APP_MODE == 3
#include <Arduino.h>
#include <BluetoothSerial.h>
#include <CalibStore.h>
#include "hw.h"

using namespace epdgrey;

namespace btscan {

static bool firstMsg = true;

static void showMsg(const char* line1, const char* line2 = nullptr, const char* line3 = nullptr) {
  canvas.setRotation(DISPLAY_ROTATION);
  canvas.fillScreen(GREY_WHITE);
  canvas.setFont(nullptr);
  canvas.setTextSize(2);
  canvas.setTextColor(GREY_BLACK);
  canvas.setCursor(4, 4);
  canvas.print(line1);
  if (line2) { canvas.setCursor(4, 28); canvas.setTextSize(1); canvas.print(line2); }
  if (line3) { canvas.setCursor(4, 42); canvas.print(line3); }
  if (firstMsg) {
    display.showGrey(canvas);  // full refresh to clear previous artwork
    firstMsg = false;
  } else {
    display.showFast(canvas);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  GreyConfig cfg;
  cfg.rotation    = DISPLAY_ROTATION;
  cfg.spiMHz      = DISPLAY_SPI_MHZ;
  CalibStore::load(cfg);
  display.begin(cfg);

  showMsg("BT Scan...", "Put XM4 in pairing mode");

  BluetoothSerial bt;
  bt.begin("T5-scan", true);
  delay(500);
  Serial.println("Scanning BT (10 s)...");

  BTScanResults* found = bt.discover(10000);

  if (!found || found->getCount() == 0) {
    Serial.println("No devices found.");
    showMsg("NOTHING FOUND", "Put XM4 in pairing mode", "then reset board");
    bt.end();
    return;
  }

  // Print all to serial
  Serial.printf("Found %d device(s):\n", found->getCount());
  Serial.println("Name                              MAC                RSSI");
  for (int i = 0; i < found->getCount(); i++) {
    BTAdvertisedDevice* d = found->getDevice(i);
    Serial.printf("%-33s %s   %d dBm\n",
      d->getName().c_str(),
      d->getAddress().toString().c_str(),
      d->getRSSI());
  }

  // Check for XM4 specifically
  static const uint8_t target[6] = BT_SINK_MAC;
  bool xm4found = false;
  String xm4mac;
  for (int i = 0; i < found->getCount(); i++) {
    BTAdvertisedDevice* d = found->getDevice(i);
    String addr = d->getAddress().toString();
    uint8_t b[6];
    sscanf(addr.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
           &b[0],&b[1],&b[2],&b[3],&b[4],&b[5]);
    if (memcmp(b, target, 6) == 0) {
      xm4found = true;
      xm4mac = addr;
    }
  }

  if (xm4found) {
    Serial.println("XM4 FOUND by MAC!");
    showMsg("XM4 FOUND!", xm4mac.c_str(), "MAC matches config.h");
  } else {
    // Show all found devices on display (first 3)
    char buf1[40], buf2[40], buf3[40];
    int n = found->getCount();
    snprintf(buf1, sizeof(buf1), "%d found, NO XM4", n);
    snprintf(buf2, sizeof(buf2), n > 0 ? found->getDevice(0)->getAddress().toString().c_str() : "");
    snprintf(buf3, sizeof(buf3), n > 1 ? found->getDevice(1)->getAddress().toString().c_str() : "");
    Serial.println("XM4 NOT FOUND by MAC. Devices above.");
    showMsg(buf1, buf2, buf3);
  }

  bt.end();
}

void loop() { delay(1000); }

}  // namespace btscan
#endif
