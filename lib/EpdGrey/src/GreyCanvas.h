// 2-bit framebuffer for the 122x250 panel, drawable with Adafruit_GFX.
// Colors are grey levels: 0 = white, 1 = light grey, 2 = dark grey, 3 = black.
// Stored as two native bit planes so they can be sent straight to RAM 0x24/0x26.

#pragma once
#include <Adafruit_GFX.h>
#include "EpdSSD1680.h"

namespace epdgrey {

constexpr uint8_t GREY_WHITE = 0;
constexpr uint8_t GREY_LIGHT = 1;
constexpr uint8_t GREY_DARK = 2;
constexpr uint8_t GREY_BLACK = 3;

// 1 bit per native pixel (used for black masks and the 7-level nudge pass).
struct NativeMask {
  uint8_t bits[EpdSSD1680::PLANE_BYTES];
  void clear() { memset(bits, 0, sizeof(bits)); }
  void set(int16_t nx, int16_t ny, bool on) {
    uint16_t i = uint16_t(ny) * EpdSSD1680::ROW_BYTES + (nx >> 3);
    uint8_t m = 0x80 >> (nx & 7);
    if (on) bits[i] |= m; else bits[i] &= ~m;
  }
  bool get(int16_t nx, int16_t ny) const {
    return bits[uint16_t(ny) * EpdSSD1680::ROW_BYTES + (nx >> 3)] & (0x80 >> (nx & 7));
  }
};

class GreyCanvas : public Adafruit_GFX {
 public:
  GreyCanvas();

  void drawPixel(int16_t x, int16_t y, uint16_t level) override;
  void fillScreen(uint16_t level) override;

  // rotated (GFX) coordinates <-> native panel coordinates
  bool toNative(int16_t x, int16_t y, int16_t& nx, int16_t& ny) const;
  uint8_t getPixel(int16_t x, int16_t y) const;

  void setNative(int16_t nx, int16_t ny, uint8_t level);
  uint8_t getNative(int16_t nx, int16_t ny) const;

  const uint8_t* planeLow() const { return _low; }    // -> RAM 0x24
  const uint8_t* planeHigh() const { return _high; }  // -> RAM 0x26

  // 1 where level >= threshold (threshold 2 = dark grey and black count as black)
  void makeMask(uint8_t* out, uint8_t threshold = 2) const;

  // Sets a pixel in a mask using rotated coordinates.
  void maskPixel(NativeMask& m, int16_t x, int16_t y, bool on) const;

 private:
  uint8_t _low[EpdSSD1680::PLANE_BYTES];
  uint8_t _high[EpdSSD1680::PLANE_BYTES];
};

}  // namespace epdgrey
