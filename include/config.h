// T5 MP3 player - board pins, feature switches and tunables.
// Board: LilyGO T5 V2.3.1, 2.13" DEPG0213BN (SSD1680), ESP32-D0WDQ6, 4MB flash, no PSRAM.
#pragma once

// ---------------------------------------------------------------------------
// Which program runs (set by the PlatformIO environment, see platformio.ini)
// ---------------------------------------------------------------------------
#define APP_GREY_CALIB   1  // env:greycal
#define APP_FPS_TEST     2  // env:fpstest
#define APP_BT_SCAN      3  // env:btscan
#define APP_STEP1_SINE   4  // env:step1_sine  - debug Step 1: BT + 440 Hz sine only
#define APP_DISPLAYTEST  5  // env:displaytest  - shows "RESETAT" to verify display
#define APP_MODULES      9  // env:modules      - full player

#ifndef APP_MODE
#define APP_MODE APP_GREY_CALIB
#endif

// ---------------------------------------------------------------------------
// Player modules: written, but OFF until the display is calibrated.
// env:modules turns them on with -D flags.
// ---------------------------------------------------------------------------
#ifndef FEATURE_BATTERY
#define FEATURE_BATTERY 0    // battery % in a corner
#endif
#ifndef FEATURE_BUTTONS
#define FEATURE_BUTTONS 0    // play/pause, next, prev, vol+, vol-, menu
#endif
#ifndef FEATURE_SD
#define FEATURE_SD 0         // SD card scan + ID3 tags + MP3 info
#endif
#ifndef FEATURE_AUDIO_BT
#define FEATURE_AUDIO_BT 0   // MP3 decode -> Bluetooth A2DP headphones
#endif
#ifndef FEATURE_ALBUM_ART
#define FEATURE_ALBUM_ART 0  // embedded JPEG cover -> dithered grey
#endif
#ifndef FEATURE_UI
#define FEATURE_UI 0         // now-playing screen
#endif

// ---------------------------------------------------------------------------
// Pins (from the T5 V2.3 schematic and LilyGO's factory example)
// ---------------------------------------------------------------------------
// e-paper, VSPI
#define PIN_EPD_SCK 18
#define PIN_EPD_MOSI 23
#define PIN_EPD_CS 5
#define PIN_EPD_DC 17
#define PIN_EPD_RST 16
#define PIN_EPD_BUSY 4

// microSD slot, HSPI
#define PIN_SD_SCK 14
#define PIN_SD_MISO 2
#define PIN_SD_MOSI 15
#define PIN_SD_CS 13

// on-board
#define PIN_BTN_ONBOARD 39  // input only, pulled up on the board, active LOW
#define PIN_LED 19          // green LED, active HIGH
#define PIN_BATT_ADC 35     // VBAT through a 100k/100k divider

// external buttons to GND (internal pull-ups). All are RTC GPIOs = can wake from sleep.
// Avoid GPIO0 and GPIO12 (boot strapping) and 34/36 (no pull-ups).
#define PIN_BTN_PLAY PIN_BTN_ONBOARD
#define PIN_BTN_NEXT 32
#define PIN_BTN_PREV 33
#define PIN_BTN_VOLUP 25
#define PIN_BTN_VOLDOWN 26
#define PIN_BTN_MENU 27
// Free for later: 21/22 (I2C), 0, 12, 34, 36

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------
#define DISPLAY_ROTATION 1  // landscape 250x122, same as your old sketches
#define DISPLAY_SPI_MHZ 10

// ---------------------------------------------------------------------------
// Battery (calibrate once the battery is chosen, see src/modules/battery.cpp)
// ---------------------------------------------------------------------------
#define BATT_DIVIDER 2.0f    // 100k/100k on the board
#define BATT_CAL 1.000f      // multiply after the divider; set from a multimeter reading
#define BATT_SAMPLES 16
#define BATT_PROFILE_LIPO 0  // generic 1S LiPo pouch (3.0-4.2 V)
#define BATT_PROFILE_18650 1 // 18650 Li-ion cell
#define BATT_PROFILE_CUSTOM 2
#define BATT_PROFILE BATT_PROFILE_LIPO

// ---------------------------------------------------------------------------
// Player
// ---------------------------------------------------------------------------
#define MUSIC_ROOT "/"          // scanned recursively for .mp3
#define MUSIC_MAX_TRACKS 300
#define MUSIC_MAX_DEPTH 4
// Set all bytes to 0 to connect by name (or first device found).
// After btscan, fill in the MAC of your headphones to connect directly on boot.
#define BT_SINK_MAC {0xac, 0x80, 0x0a, 0xea, 0x78, 0x9b}  // WH-1000XM4
#define BT_SINK_NAME "[Unknown]"  // used only when BT_SINK_MAC is all zeros
#define VOLUME_DEFAULT 60         // 0..100
#define VOLUME_STEP 5
