#include "GreyCanvas.h"

namespace epdgrey {

GreyCanvas::GreyCanvas() : Adafruit_GFX(EpdSSD1680::VISIBLE_WIDTH, EpdSSD1680::HEIGHT) {
  fillScreen(GREY_WHITE);
}

bool GreyCanvas::toNative(int16_t x, int16_t y, int16_t& nx, int16_t& ny) const {
  if (x < 0 || y < 0 || x >= width() || y >= height()) return false;
  switch (rotation) {
    case 1:
      nx = WIDTH - 1 - y;
      ny = x;
      break;
    case 2:
      nx = WIDTH - 1 - x;
      ny = HEIGHT - 1 - y;
      break;
    case 3:
      nx = y;
      ny = HEIGHT - 1 - x;
      break;
    default:
      nx = x;
      ny = y;
      break;
  }
  return true;
}

void GreyCanvas::setNative(int16_t nx, int16_t ny, uint8_t level) {
  uint16_t i = uint16_t(ny) * EpdSSD1680::ROW_BYTES + (nx >> 3);
  uint8_t m = 0x80 >> (nx & 7);
  if (level & 1) _low[i] |= m; else _low[i] &= ~m;
  if (level & 2) _high[i] |= m; else _high[i] &= ~m;
}

uint8_t GreyCanvas::getNative(int16_t nx, int16_t ny) const {
  uint16_t i = uint16_t(ny) * EpdSSD1680::ROW_BYTES + (nx >> 3);
  uint8_t m = 0x80 >> (nx & 7);
  return ((_low[i] & m) ? 1 : 0) | ((_high[i] & m) ? 2 : 0);
}

void GreyCanvas::drawPixel(int16_t x, int16_t y, uint16_t level) {
  int16_t nx, ny;
  if (toNative(x, y, nx, ny)) setNative(nx, ny, uint8_t(level & 3));
}

uint8_t GreyCanvas::getPixel(int16_t x, int16_t y) const {
  int16_t nx, ny;
  return toNative(x, y, nx, ny) ? getNative(nx, ny) : 0;
}

void GreyCanvas::fillScreen(uint16_t level) {
  memset(_low, (level & 1) ? 0xFF : 0x00, sizeof(_low));
  memset(_high, (level & 2) ? 0xFF : 0x00, sizeof(_high));
  // keep the 6 invisible RAM columns (122..127) white
  for (uint16_t y = 0; y < EpdSSD1680::HEIGHT; y++) {
    uint16_t i = y * EpdSSD1680::ROW_BYTES + EpdSSD1680::ROW_BYTES - 1;
    _low[i] &= 0xC0;
    _high[i] &= 0xC0;
  }
}

void GreyCanvas::makeMask(uint8_t* out, uint8_t threshold) const {
  for (uint16_t i = 0; i < EpdSSD1680::PLANE_BYTES; i++) {
    switch (threshold) {
      case 0: out[i] = 0xFF; break;
      case 1: out[i] = _low[i] | _high[i]; break;
      case 2: out[i] = _high[i]; break;
      default: out[i] = _low[i] & _high[i]; break;
    }
  }
}

void GreyCanvas::maskPixel(NativeMask& m, int16_t x, int16_t y, bool on) const {
  int16_t nx, ny;
  if (toNative(x, y, nx, ny)) m.set(nx, ny, on);
}

}  // namespace epdgrey
