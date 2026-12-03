#include "Dither.h"
#include <stdlib.h>

namespace epdgrey {

namespace {

const uint8_t BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

const uint8_t BAYER8[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};

// Ordered threshold in [0,1) for pixel (x,y)
inline float orderedThreshold(DitherMode mode, int x, int y) {
  if (mode == DitherMode::Bayer4) return (BAYER4[y & 3][x & 3] + 0.5f) / 16.0f;
  if (mode == DitherMode::Bayer8) return (BAYER8[y & 7][x & 7] + 0.5f) / 64.0f;
  return 0.5f;
}

// lumas: K values from white (index 0) to black (index K-1), descending.
inline int nearestLevel(int value, const uint8_t* lumas, int k) {
  int best = 0, bestErr = 1 << 30;
  for (int i = 0; i < k; i++) {
    int e = abs(value - lumas[i]);
    if (e < bestErr) {
      bestErr = e;
      best = i;
    }
  }
  return best;
}

inline int orderedLevel(int value, const uint8_t* lumas, int k, float threshold) {
  if (value >= lumas[0]) return 0;
  if (value <= lumas[k - 1]) return k - 1;
  for (int i = 0; i < k - 1; i++) {
    int hi = lumas[i], lo = lumas[i + 1];
    if (value <= hi && value >= lo) {
      float t = (hi == lo) ? 0.f : float(hi - value) / float(hi - lo);  // 0 = at hi (lighter)
      return (t > threshold) ? i + 1 : i;
    }
  }
  return nearestLevel(value, lumas, k);
}

// Generic dither core; emit(x, y, levelIndex) is called for every pixel.
template <typename Emit>
void ditherCore(const uint8_t* src, int w, int h, DitherMode mode, const uint8_t* lumas, int k,
                Emit emit) {
  if (mode == DitherMode::Threshold || mode == DitherMode::Bayer4 || mode == DitherMode::Bayer8) {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        int v = src[y * w + x];
        int lvl = (mode == DitherMode::Threshold) ? nearestLevel(v, lumas, k)
                                                   : orderedLevel(v, lumas, k, orderedThreshold(mode, x, y));
        emit(x, y, lvl);
      }
    return;
  }
  // error diffusion: 3 rows of int16 error (Atkinson reaches 2 rows down)
  const int pad = 2;
  const int rowLen = w + 2 * pad;
  int16_t* err = (int16_t*)calloc(size_t(rowLen) * 3, sizeof(int16_t));
  if (!err) return;
  int16_t* rows[3] = {err, err + rowLen, err + 2 * rowLen};
  for (int y = 0; y < h; y++) {
    bool serpentine = (mode == DitherMode::FloydSteinberg) && (y & 1);
    for (int i = 0; i < w; i++) {
      int x = serpentine ? (w - 1 - i) : i;
      int dir = serpentine ? -1 : 1;
      int v = src[y * w + x] + rows[0][x + pad];
      if (v < -128) v = -128;
      if (v > 383) v = 383;
      int lvl = nearestLevel(v, lumas, k);
      int e = v - lumas[lvl];
      emit(x, y, lvl);
      if (mode == DitherMode::FloydSteinberg) {
        rows[0][x + pad + dir] += (e * 7) / 16;
        rows[1][x + pad - dir] += (e * 3) / 16;
        rows[1][x + pad] += (e * 5) / 16;
        rows[1][x + pad + dir] += (e * 1) / 16;
      } else {  // Atkinson: 6/8 of the error, crisper look
        int e8 = e / 8;
        rows[0][x + pad + 1] += e8;
        rows[0][x + pad + 2] += e8;
        rows[1][x + pad - 1] += e8;
        rows[1][x + pad] += e8;
        rows[1][x + pad + 1] += e8;
        rows[2][x + pad] += e8;
      }
    }
    // rotate rows
    int16_t* first = rows[0];
    rows[0] = rows[1];
    rows[1] = rows[2];
    rows[2] = first;
    memset(rows[2], 0, sizeof(int16_t) * rowLen);
  }
  free(err);
}

}  // namespace

void drawLumaImage(GreyCanvas& canvas, const uint8_t* src, int w, int h, int x0, int y0,
                   DitherMode mode, const LumaTable& luma) {
  ditherCore(src, w, h, mode, luma.v, 4,
             [&](int x, int y, int lvl) { canvas.drawPixel(x0 + x, y0 + y, lvl); });
}

void drawLumaImage7(GreyCanvas& canvas, NativeMask& nudge, const uint8_t* src, int w, int h,
                    int x0, int y0, DitherMode mode, const Luma7Table& luma) {
  ditherCore(src, w, h, mode, luma.v, 7, [&](int x, int y, int v) {
    canvas.drawPixel(x0 + x, y0 + y, v / 2);
    canvas.maskPixel(nudge, x0 + x, y0 + y, (v & 1) != 0);
  });
}

void drawLumaImage2(GreyCanvas& canvas, const uint8_t* src, int w, int h, int x0, int y0,
                    DitherMode mode) {
  static const uint8_t bw[2] = {255, 0};
  ditherCore(src, w, h, mode, bw, 2, [&](int x, int y, int lvl) {
    canvas.drawPixel(x0 + x, y0 + y, lvl ? GREY_BLACK : GREY_WHITE);
  });
}

void fillRectLuma(GreyCanvas& canvas, int x, int y, int w, int h, uint8_t value,
                  const LumaTable& luma) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int lvl = orderedLevel(value, luma.v, 4, orderedThreshold(DitherMode::Bayer8, x + i, y + j));
      canvas.drawPixel(x + i, y + j, lvl);
    }
}

const char* ditherName(DitherMode m) {
  switch (m) {
    case DitherMode::Threshold: return "none";
    case DitherMode::Bayer4: return "bayer4";
    case DitherMode::Bayer8: return "bayer8";
    case DitherMode::FloydSteinberg: return "floyd";
    case DitherMode::Atkinson: return "atkinson";
  }
  return "?";
}

}  // namespace epdgrey
