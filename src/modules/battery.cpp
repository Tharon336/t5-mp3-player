#include "battery.h"

#if FEATURE_BATTERY

namespace battery {
namespace {

struct Point {
  uint16_t mv;
  uint8_t pct;
};

// Approximate resting-voltage curves. Replace with your own after a discharge test.
const Point LIPO[] = {{4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80}, {3980, 70},
                      {3950, 60},  {3910, 50}, {3870, 40}, {3850, 30}, {3820, 20}, {3780, 15},
                      {3740, 10},  {3680, 5},  {3550, 2},  {3300, 0}};
const Point CELL_18650[] = {{4200, 100}, {4100, 92}, {4000, 82}, {3900, 70}, {3800, 55}, {3700, 40},
                            {3600, 25},  {3500, 13}, {3400, 6},  {3300, 3},  {3000, 0}};
// Fill in after calibrating with the battery you pick (BATT_PROFILE_CUSTOM).
const Point CUSTOM[] = {{4200, 100}, {3700, 50}, {3300, 0}};

#if BATT_PROFILE == BATT_PROFILE_18650
const Point* curve = CELL_18650;
const size_t curveLen = sizeof(CELL_18650) / sizeof(Point);
#elif BATT_PROFILE == BATT_PROFILE_CUSTOM
const Point* curve = CUSTOM;
const size_t curveLen = sizeof(CUSTOM) / sizeof(Point);
#else
const Point* curve = LIPO;
const size_t curveLen = sizeof(LIPO) / sizeof(Point);
#endif

float smoothed = -1.f;
uint8_t shown = 255;

}  // namespace

void begin() {
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BATT_ADC, ADC_11db);
  pinMode(PIN_BATT_ADC, INPUT);
}

uint16_t readMilliVolts() {
  uint32_t sum = 0;
  for (int i = 0; i < BATT_SAMPLES; i++) sum += analogReadMilliVolts(PIN_BATT_ADC);  // eFuse calibrated
  float mv = float(sum) / BATT_SAMPLES * BATT_DIVIDER * BATT_CAL;
  return uint16_t(mv + 0.5f);
}

uint8_t percentFromMv(uint16_t mv) {
  if (mv >= curve[0].mv) return 100;
  if (mv <= curve[curveLen - 1].mv) return 0;
  for (size_t i = 0; i + 1 < curveLen; i++) {
    const Point& hi = curve[i];
    const Point& lo = curve[i + 1];
    if (mv <= hi.mv && mv >= lo.mv) {
      float t = float(mv - lo.mv) / float(hi.mv - lo.mv);
      return uint8_t(lo.pct + t * (hi.pct - lo.pct) + 0.5f);
    }
  }
  return 0;
}

uint8_t percent() {
  float p = percentFromMv(readMilliVolts());
  // the voltage sags while Bluetooth transmits, so smooth it hard
  smoothed = smoothed < 0 ? p : smoothed * 0.9f + p * 0.1f;
  uint8_t rounded = uint8_t(smoothed + 0.5f);
  // only move the shown number when it changed by 2+ points (avoid 57/58/57 flicker)
  if (shown == 255 || abs(int(rounded) - int(shown)) >= 2 || rounded == 0 || rounded == 100) shown = rounded;
  return shown;
}

void formatPercent(char* out, size_t len) { snprintf(out, len, "%u%%", percent()); }

void printCalibration(Stream& s) {
  uint32_t raw = 0;
  for (int i = 0; i < BATT_SAMPLES; i++) raw += analogRead(PIN_BATT_ADC);
  uint16_t mv = readMilliVolts();
  s.printf("battery: raw=%u  vbat=%u mV (div %.2f cal %.3f)  -> %u%%\n", unsigned(raw / BATT_SAMPLES), mv,
           BATT_DIVIDER, BATT_CAL, percentFromMv(mv));
}

}  // namespace battery

#endif
