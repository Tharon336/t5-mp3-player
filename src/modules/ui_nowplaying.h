// Now-playing screen, landscape 250x122:
//   left 122x122 cover (4-grey dithered)
//   right: title (2 lines bold), artist, battery % top-right corner, play/pause icon
// Grey refresh on track load; no fast refresh while playing.
// OFF until FEATURE_UI = 1.
#pragma once
#include "config.h"

#if FEATURE_UI
#include <Arduino.h>
#include <GreyCanvas.h>

namespace ui {

struct NowPlaying {
  String title, artist;
  bool playing      = false;
  bool btConnected  = false;
  int16_t batteryPercent = -1;  // -1 = hide
};

constexpr int ART_SIZE = 122;
constexpr int PANEL_X  = 126;

// Right panel only (title, artist, play icon, battery). Clears its area first.
void drawPanel(epdgrey::GreyCanvas& c, const NowPlaying& np);
// Battery "87%" in the top-right corner of the full canvas.
void drawBattery(epdgrey::GreyCanvas& c, int16_t percent);
// Simple full-screen message (boot, "no SD card", "pairing...").
void drawMessage(epdgrey::GreyCanvas& c, const char* line1, const char* line2 = nullptr);

}  // namespace ui
#endif
