// Turns 8-bit luminance images (255 = white) into the panel's grey levels.
// Level brightness is configurable (LumaTable) so the dither can match what
// the calibrated panel really shows.

#pragma once
#include "GreyCanvas.h"

namespace epdgrey {

enum class DitherMode : uint8_t { Threshold, Bayer4, Bayer8, FloydSteinberg, Atkinson };

// Perceived brightness of levels 0..3 (0 = white). Defaults assume even steps.
struct LumaTable {
  uint8_t v[4] = {255, 170, 85, 0};
};

// Brightness of the 7 virtual levels in the 2-pass mode:
// 0 W, 1 W+nudge, 2 L, 3 L+nudge, 4 D, 5 D+nudge, 6 B
struct Luma7Table {
  uint8_t v[7] = {255, 212, 170, 127, 85, 42, 0};
};

// Draw a luminance image at (x0, y0) in rotated canvas coordinates, 4 levels.
void drawLumaImage(GreyCanvas& canvas, const uint8_t* src, int w, int h, int x0, int y0,
                   DitherMode mode, const LumaTable& luma);

// Same, 7 virtual levels: base level goes to the canvas, "+half step" pixels to `nudge`.
void drawLumaImage7(GreyCanvas& canvas, NativeMask& nudge, const uint8_t* src, int w, int h,
                    int x0, int y0, DitherMode mode, const Luma7Table& luma);

// Black/white only (2 levels), e.g. for fast-refresh content.
void drawLumaImage2(GreyCanvas& canvas, const uint8_t* src, int w, int h, int x0, int y0,
                    DitherMode mode);

// Fill a rectangle with one luminance value using ordered dithering.
void fillRectLuma(GreyCanvas& canvas, int x, int y, int w, int h, uint8_t value,
                  const LumaTable& luma);

const char* ditherName(DitherMode m);

}  // namespace epdgrey
