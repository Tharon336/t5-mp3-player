#include "GreyDisplay.h"

namespace epdgrey {

const char* presetName(LutPreset p) {
  return p == LutPreset::Waveshare ? "ws" : "gd";
}

const char* voltName(VoltSource v) {
  switch (v) {
    case VoltSource::Waveshare: return "ws";
    case VoltSource::PanelOtp: return "otp";
    default: return "gd";
  }
}

void GreyDisplay::begin(const GreyConfig& cfg) {
  _cfg = cfg;
  _epd.begin(uint32_t(_cfg.spiMHz) * 1000000UL, 2);
  _epd.hardwareReset();
  _epd.initController(_cfg.border);
  memset(_onScreen, 0, sizeof(_onScreen));
  _loaded = Loaded::None;
}

void GreyDisplay::configChanged() {
  _epd.setSpiHz(uint32_t(_cfg.spiMHz) * 1000000UL);
  _loaded = Loaded::None;
}

void GreyDisplay::currentGreyLut(uint8_t out[LUT_SIZE]) const {
  if (_cfg.preset == LutPreset::Waveshare)
    memcpy(out, LUT_WAVESHARE_GRAY4, LUT_SIZE);
  else
    buildGreyLut(_cfg.grey, out);
}

Voltages GreyDisplay::currentVoltages() const {
  return _cfg.volt == VoltSource::Waveshare ? VOLT_WS : VOLT_GD;
}

void GreyDisplay::prepare(Loaded kind) {
  if (_epd.asleep()) _loaded = Loaded::None;
  if (_loaded == kind) return;
  _epd.initController(_cfg.border);  // soft reset clears the previous waveform
  if (kind == Loaded::Otp) {
    _loaded = kind;
    return;
  }
  if (_cfg.volt == VoltSource::PanelOtp)
    _epd.loadOtpWaveform();  // keeps the panel's own voltages, LUT gets replaced below
  else
    _epd.writeVoltages(currentVoltages());

  uint8_t lut[LUT_SIZE];
  switch (kind) {
    case Loaded::Grey: currentGreyLut(lut); break;
    case Loaded::Fast: buildFastLut(_cfg.fast, lut); break;
    case Loaded::Nudge: buildNudgeLut(_cfg.nudgeFrames, _cfg.grey.frameRate, lut); break;
    default: return;
  }
  _epd.writeLut(lut);
  _loaded = kind;
}

uint32_t GreyDisplay::clean() {
  uint32_t t0 = micros();
  prepare(Loaded::Otp);
  // OTP b/w convention: bit 1 = white in both RAMs
  _epd.fillPlane(EpdSSD1680::RAM_HIGH, 0xFF);
  _epd.fillPlane(EpdSSD1680::RAM_LOW, 0xFF);
  _timing.transferUs = micros() - t0;
  _timing.busyMs = _epd.update(EpdSSD1680::SEQ_OTP_FULL);
  _timing.totalUs = micros() - t0;
  memset(_onScreen, 0, sizeof(_onScreen));
  _refreshes++;
  return _timing.busyMs;
}

uint32_t GreyDisplay::showGrey(const GreyCanvas& c) {
  uint32_t t0 = micros();
  if (_cfg.cleanBeforeGrey) clean();
  prepare(Loaded::Grey);
  uint32_t tx = micros();
  _epd.writePlane(EpdSSD1680::RAM_HIGH, c.planeHigh());
  _epd.writePlane(EpdSSD1680::RAM_LOW, c.planeLow());
  _timing.transferUs = micros() - tx;
  _timing.busyMs = _epd.update(EpdSSD1680::SEQ_CUSTOM);
  _timing.totalUs = micros() - t0;
  c.makeMask(_onScreen, 2);
  _refreshes++;
  return _timing.busyMs;
}

uint32_t GreyDisplay::showGrey7(const GreyCanvas& c, const NativeMask& nudge) {
  uint32_t t0 = micros();
  showGrey(c);
  uint32_t firstBusy = _timing.busyMs;
  prepare(Loaded::Nudge);
  _epd.fillPlane(EpdSSD1680::RAM_HIGH, 0x00);
  _epd.writePlane(EpdSSD1680::RAM_LOW, nudge.bits);
  _timing.busyMs = firstBusy + _epd.update(EpdSSD1680::SEQ_CUSTOM);
  _timing.totalUs = micros() - t0;
  _refreshes++;
  return _timing.busyMs;
}

uint32_t GreyDisplay::showFast(const GreyCanvas& c, bool keepPowerOn, uint8_t threshold) {
  uint32_t t0 = micros();
  prepare(Loaded::Fast);
  c.makeMask(_next, threshold);
  uint32_t tx = micros();
  _epd.writePlane(EpdSSD1680::RAM_HIGH, _onScreen);  // previous
  _epd.writePlane(EpdSSD1680::RAM_LOW, _next);       // new
  _timing.transferUs = micros() - tx;
  _timing.busyMs =
      _epd.update(keepPowerOn ? EpdSSD1680::SEQ_CUSTOM_KEEP : EpdSSD1680::SEQ_CUSTOM);
  _timing.totalUs = micros() - t0;
  memcpy(_onScreen, _next, sizeof(_onScreen));
  _refreshes++;
  return _timing.busyMs;
}

void GreyDisplay::endFast() { _epd.powerOff(); }

void GreyDisplay::hibernate() {
  _epd.deepSleep();
  _loaded = Loaded::None;
}

}  // namespace epdgrey
