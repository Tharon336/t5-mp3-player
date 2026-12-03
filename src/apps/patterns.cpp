#include "patterns.h"
#include <math.h>

namespace patterns {

static inline uint8_t clamp8(float v) {
  if (v < 0) return 0;
  if (v > 255) return 255;
  return uint8_t(v + 0.5f);
}

void sphere(uint8_t* buf, int w, int h) {
  const float cx = w * 0.52f, cy = h * 0.46f, r = (w < h ? w : h) * 0.36f;
  // light from the upper left
  const float lx = -0.55f, ly = -0.6f, lz = 0.58f;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      float bg = 235.f - 120.f * float(y) / float(h);  // light top, darker bottom
      // soft elliptical shadow under the sphere
      float sx = (x - cx - r * 0.25f) / (r * 1.1f), sy = (y - (cy + r * 0.95f)) / (r * 0.28f);
      float sd = sx * sx + sy * sy;
      if (sd < 1.f) bg *= 0.55f + 0.45f * sd;
      float dx = (x - cx) / r, dy = (y - cy) / r;
      float d2 = dx * dx + dy * dy;
      float v = bg;
      if (d2 <= 1.f) {
        float dz = sqrtf(1.f - d2);
        float diff = dx * lx + dy * ly + dz * lz;
        if (diff < 0) diff = 0;
        // reflect for a specular spot
        float rz = 2.f * diff * dz - lz;
        float spec = rz > 0 ? powf(rz, 18.f) : 0.f;
        v = 25.f + 200.f * diff + 140.f * spec;
      }
      buf[y * w + x] = clamp8(v);
    }
  }
}

void ramp(uint8_t* buf, int w, int h) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) buf[y * w + x] = clamp8(255.f * (1.f - float(x) / float(w - 1)));
}

void rings(uint8_t* buf, int w, int h) {
  const float cx = w * 0.5f, cy = h * 0.5f;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
      buf[y * w + x] = clamp8(127.5f + 127.5f * cosf(d * 0.35f));
    }
}

}  // namespace patterns
