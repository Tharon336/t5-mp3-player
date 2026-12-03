// Procedural 8-bit test images (255 = white), so no copyrighted pictures are needed.
#pragma once
#include <stdint.h>

namespace patterns {

// Shaded sphere with highlight and soft shadow on a vertical gradient: a stand-in for album art.
void sphere(uint8_t* buf, int w, int h);
// Horizontal ramp, white on the left to black on the right.
void ramp(uint8_t* buf, int w, int h);
// Concentric rings, good for spotting dither artefacts.
void rings(uint8_t* buf, int w, int h);

}  // namespace patterns
