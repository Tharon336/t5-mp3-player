// T5 MP3 player - entry point.
// Right now only the display tools run (grey calibration, FPS test).
// The player modules in src/modules are written but switched off in config.h;
// they get wired in here once the panel is calibrated.

#include <Arduino.h>
#include "config.h"

#if APP_MODE == APP_GREY_CALIB
#include "apps/grey_calib.h"
void setup() { greycal::setup(); }
void loop() { greycal::loop(); }

#elif APP_MODE == APP_FPS_TEST
#include "apps/fps_test.h"
void setup() { fpstest::setup(); }
void loop() { fpstest::loop(); }

#elif APP_MODE == APP_DISPLAYTEST
#include "apps/displaytest.h"
void setup() { displaytest::setup(); }
void loop() { displaytest::loop(); }

#elif APP_MODE == APP_MODULES
#include "apps/modules_smoke.h"
void setup() { modsmoke::setup(); }
void loop() { modsmoke::loop(); }

#elif APP_MODE == 3
#include "apps/bt_scan.h"
void setup() { btscan::setup(); }
void loop() { btscan::loop(); }

#elif APP_MODE == 4
#include "apps/step1_sine.h"
void setup() { step1::setup(); }
void loop() { step1::loop(); }

#else
#error "Unknown APP_MODE"
#endif
