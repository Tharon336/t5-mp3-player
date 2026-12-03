// Battery level as a percentage (no icon, just "87%" in a corner).
// OFF until FEATURE_BATTERY = 1. Calibrate once the battery is chosen:
//   1. measure VBAT with a multimeter, compare with readMilliVolts(), set BATT_CAL
//   2. pick BATT_PROFILE (or fill the custom table) for the cell type
#pragma once
#include "config.h"

#if FEATURE_BATTERY
#include <Arduino.h>

namespace battery {

void begin();
uint16_t readMilliVolts();          // averaged, divider and BATT_CAL applied
uint8_t percent();                  // smoothed with hysteresis, 0..100
uint8_t percentFromMv(uint16_t mv);  // raw curve lookup
void formatPercent(char* out, size_t len);  // "87%"
void printCalibration(Stream& s);   // raw ADC / mV / % for calibrating

}  // namespace battery
#endif
