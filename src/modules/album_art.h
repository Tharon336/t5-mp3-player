// Embedded cover (ID3 APIC, baseline JPEG) -> 8-bit grey square -> dithered levels.
// OFF until FEATURE_ALBUM_ART = 1 (needs FEATURE_SD).
// Progressive JPEGs and PNG covers fall back to the placeholder.
#pragma once
#include "config.h"

#if FEATURE_ALBUM_ART
#include <Dither.h>
#include <GreyCanvas.h>

#include "storage.h"

namespace albumart {

// Decode to `out` (size*size bytes, 255 = white), centre-cropped to a square.
bool decode(const storage::TrackInfo& track, uint8_t* out, int size);

// Decode + dither into the canvas. Returns false and draws the placeholder if there is no usable cover.
bool draw(const storage::TrackInfo& track, epdgrey::GreyCanvas& canvas, int x, int y, int size,
          const epdgrey::LumaTable& luma, epdgrey::DitherMode mode = epdgrey::DitherMode::FloydSteinberg);

void drawPlaceholder(epdgrey::GreyCanvas& canvas, int x, int y, int size);

}  // namespace albumart
#endif
