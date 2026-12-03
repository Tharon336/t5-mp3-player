#include "displaytest.h"
#include <Arduino.h>
#include <CalibStore.h>
#include "config.h"
#include "hw.h"
#include "EpdSSD1680.h"

#if APP_MODE == APP_DISPLAYTEST
using namespace epdgrey;

namespace displaytest {

void setup() {
  Serial.begin(115200);
  delay(300);

  GreyConfig cfg;
  cfg.rotation     = DISPLAY_ROTATION;
  cfg.spiMHz       = DISPLAY_SPI_MHZ;
  CalibStore::load(cfg);
  cfg.cleanBeforeGrey = true;
  display.begin(cfg);

  canvas.setRotation(cfg.rotation);
  canvas.fillScreen(GREY_WHITE);
  canvas.setTextColor(GREY_BLACK);
  canvas.setTextSize(3);
  canvas.setCursor(16, 48);
  canvas.print("RESETAT");

  display.showGrey(canvas);
  Serial.println("display: RESETAT shown");
}

void loop() {}

}  // namespace displaytest
#endif
