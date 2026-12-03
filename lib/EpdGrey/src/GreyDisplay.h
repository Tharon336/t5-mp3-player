// High level display: 4-grey refresh, experimental 7-level (2-pass) refresh,
// fast black/white differential refresh and OTP "clean" refresh.
// All waveform knobs live in GreyConfig so the calibration app can edit them
// and the player can load the saved result from NVS.

#pragma once
#include "Dither.h"
#include "EpdSSD1680.h"
#include "GreyCanvas.h"
#include "Lut.h"

namespace epdgrey {

enum class LutPreset : uint8_t { Parametric = 0, Waveshare = 1 };
enum class VoltSource : uint8_t { GoodDisplay = 0, Waveshare = 1, PanelOtp = 2 };

struct GreyConfig {
  static constexpr uint32_t MAGIC = 0x47524559;  // "GREY"
  static constexpr uint16_t VERSION = 1;
  uint32_t magic = MAGIC;
  uint16_t version = VERSION;
  LutPreset preset = LutPreset::Parametric;
  VoltSource volt = VoltSource::GoodDisplay;
  GreyParams grey;
  FastParams fast;
  uint8_t nudgeFrames = 2;   // 7-level second pass
  uint8_t border = 0x00;     // 0x3C value, 0x00 = follow L0 (white) like GxEPD2_4G
  bool cleanBeforeGrey = true;
  LumaTable luma;
  Luma7Table luma7;
  uint8_t rotation = 1;
  uint8_t spiMHz = 10;
};

const char* presetName(LutPreset p);
const char* voltName(VoltSource v);

class GreyDisplay {
 public:
  struct Timing {
    uint32_t transferUs = 0;  // SPI time for the frame data
    uint32_t busyMs = 0;      // panel refresh time (BUSY high)
    uint32_t totalUs = 0;     // whole call
  };

  explicit GreyDisplay(EpdSSD1680& epd) : _epd(epd) {}

  void begin(const GreyConfig& cfg);
  GreyConfig& config() { return _cfg; }
  void configChanged();  // call after editing config(): forces LUT reload

  uint32_t clean();                       // OTP full refresh to white (deep clean)
  uint32_t showGrey(const GreyCanvas& c);  // 4 levels
  uint32_t showGrey7(const GreyCanvas& c, const NativeMask& nudge);  // 4 levels + nudge pass
  // Black/white differential refresh against what is currently on screen.
  // Grey content that does not change is left alone.
  uint32_t showFast(const GreyCanvas& c, bool keepPowerOn = true, uint8_t threshold = 2);
  void endFast();
  void hibernate();

  void currentGreyLut(uint8_t out[LUT_SIZE]) const;
  Voltages currentVoltages() const;
  const Timing& lastTiming() const { return _timing; }
  uint32_t refreshCount() const { return _refreshes; }

 private:
  enum class Loaded : uint8_t { None, Otp, Grey, Fast, Nudge };
  void prepare(Loaded kind);

  EpdSSD1680& _epd;
  GreyConfig _cfg;
  Loaded _loaded = Loaded::None;
  Timing _timing;
  uint32_t _refreshes = 0;
  uint8_t _onScreen[EpdSSD1680::PLANE_BYTES];  // black mask of what is displayed
  uint8_t _next[EpdSSD1680::PLANE_BYTES];
};

}  // namespace epdgrey
