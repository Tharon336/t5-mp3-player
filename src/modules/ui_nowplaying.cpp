#include "ui_nowplaying.h"

#if FEATURE_UI
#include <Fonts/FreeSansBold9pt7b.h>

#if FEATURE_SD
#include "storage.h"
#define FOLD(s) storage::asciiFold(s)
#else
#define FOLD(s) (s)
#endif

using namespace epdgrey;

namespace ui {
namespace {

constexpr int PANEL_W    = 250 - PANEL_X;  // 124
constexpr int TITLE_COLS = 13;             // max chars per title line (bold 9pt ~8px/char)

// Split a string into two lines at a word boundary near TITLE_COLS.
// line2 is empty if the whole string fits on one line.
static void splitTitle(const String& s, String& line1, String& line2) {
  if (int(s.length()) <= TITLE_COLS) {
    line1 = s; line2 = ""; return;
  }
  int split = TITLE_COLS;
  while (split > 0 && s[split] != ' ') split--;
  if (split == 0) split = TITLE_COLS;  // no space found, hard-cut
  line1 = s.substring(0, split);
  String rest = s.substring(split + (s[split] == ' ' ? 1 : 0));
  if (int(rest.length()) > TITLE_COLS) rest = rest.substring(0, TITLE_COLS);
  line2 = rest;
}

void drawPlayIcon(GreyCanvas& c, int x, int y, bool playing) {
  if (playing) {
    c.fillTriangle(x, y, x, y + 10, x + 9, y + 5, GREY_BLACK);
  } else {
    c.fillRect(x, y, 3, 11, GREY_BLACK);
    c.fillRect(x + 6, y, 3, 11, GREY_BLACK);
  }
}

}  // namespace

void drawBattery(GreyCanvas& c, int16_t percent) {
  if (percent < 0) return;
  char b[8];
  snprintf(b, sizeof b, "%d%%", percent);
  c.setFont(nullptr);
  c.setTextSize(1);
  c.setTextColor(GREY_BLACK);
  int w = strlen(b) * 6;
  c.fillRect(c.width() - w - 3, 0, w + 3, 10, GREY_WHITE);
  c.setCursor(c.width() - w - 1, 1);
  c.print(b);
}

void drawPanel(GreyCanvas& c, const NowPlaying& np) {
  c.fillRect(PANEL_X - 2, 0, PANEL_W + 2, c.height(), GREY_WHITE);
  c.setTextWrap(false);

  drawBattery(c, np.batteryPercent);

  // Title: two lines, bold 9pt
  String line1, line2;
  splitTitle(FOLD(np.title), line1, line2);
  c.setFont(&FreeSansBold9pt7b);
  c.setTextColor(GREY_BLACK);
  c.setCursor(PANEL_X, 22);
  c.print(line1);
  if (line2.length()) {
    c.setCursor(PANEL_X, 38);
    c.print(line2);
  }

  // Artist: small font below title
  c.setFont(nullptr);
  c.setTextSize(1);
  c.setTextColor(GREY_DARK);
  c.setCursor(PANEL_X, 54);
  String artist = FOLD(np.artist);
  if (int(artist.length()) > 20) artist = artist.substring(0, 20);
  c.print(artist);

  // BT indicator: small "BT" top-left of panel, only when connected.
  c.setFont(nullptr);
  c.setTextSize(1);
  c.fillRect(PANEL_X, 0, 14, 10, GREY_WHITE);
  if (np.btConnected) {
    c.setTextColor(GREY_BLACK);
    c.setCursor(PANEL_X, 1);
    c.print("BT");
  }

  // Play / pause icon bottom of panel — clear area first so fast-refresh
  // correctly detects the change when switching between ▶ and ⏸.
  c.fillRect(PANEL_X, 104, 20, 14, GREY_WHITE);
  drawPlayIcon(c, PANEL_X, 106, np.playing);
  c.setFont(nullptr);
}

void drawMessage(GreyCanvas& c, const char* line1, const char* line2) {
  c.fillScreen(GREY_WHITE);
  c.setFont(&FreeSansBold9pt7b);
  c.setTextColor(GREY_BLACK);
  c.setCursor(8, 52);
  c.print(line1);
  if (line2) {
    c.setFont(nullptr);
    c.setCursor(8, 70);
    c.print(line2);
  }
  c.setFont(nullptr);
}

}  // namespace ui
#endif
