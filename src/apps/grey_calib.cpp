// Grey level calibration for the DEPG0213BN panel.
//
// Pages (on-board button = next page, hold = redraw):
//   0 BARS   4 pure levels + 16-step dithered ramp + current waveform values
//   1 PHOTO  "album art" sphere and ramps with 3 dither methods, grey text
//   2 7-LVL  experimental 7 levels: 4-grey refresh + short "nudge" pass
//   3 GHOST  checkerboard of all level transitions; each redraw shifts it
//
// Serial (115200, type a command + Enter, "h" for help). Values can be
// absolute ("l 4") or relative ("l +1").

#include "grey_calib.h"

#include <Arduino.h>
#include <CalibStore.h>
#include <Dither.h>

#include "config.h"
#include "hw.h"
#include "patterns.h"
#include "serial_cmd.h"
#include "simple_button.h"

using namespace epdgrey;

namespace greycal {
namespace {

enum Page : uint8_t { PAGE_BARS, PAGE_PHOTO, PAGE_7LEVEL, PAGE_GHOST, PAGE_COUNT };
const char* PAGE_NAMES[PAGE_COUNT] = {"bars", "photo", "7-level", "ghost"};

uint8_t page = PAGE_BARS;
uint8_t ghostPhase = 0;
uint32_t lastBusyMs = 0;
SimpleButton button(PIN_BTN_ONBOARD);

GreyConfig& cfg() { return display.config(); }

// ---------------------------------------------------------------- drawing --
void textAt(int x, int y, uint8_t level, const char* s, uint8_t size = 1) {
  canvas.setTextSize(size);
  canvas.setTextColor(level);
  canvas.setCursor(x, y);
  canvas.print(s);
}

void drawParamLines(int y) {
  char line[48];
  const GreyConfig& c = cfg();
  if (c.preset == LutPreset::Parametric)
    snprintf(line, sizeof line, "lut gd  W%u L%u D%u B%u", c.grey.white, c.grey.light, c.grey.dark,
             c.grey.black);
  else
    snprintf(line, sizeof line, "lut ws (fixed Waveshare Gray4)");
  textAt(2, y, GREY_BLACK, line);
  snprintf(line, sizeof line, "shake %ux%u fr%u volt %s", c.grey.shake, c.grey.shakeRepeat + 1,
           c.grey.frameRate, voltName(c.volt));
  textAt(2, y + 9, GREY_BLACK, line);
  snprintf(line, sizeof line, "border %02X clean %s rot%u nudge%u", c.border,
           c.cleanBeforeGrey ? "on" : "off", c.rotation, c.nudgeFrames);
  textAt(2, y + 18, GREY_BLACK, line);
  snprintf(line, sizeof line, "#%u last %ums  pg %s", (unsigned)display.refreshCount(),
           (unsigned)lastBusyMs, PAGE_NAMES[page]);
  textAt(2, y + 27, GREY_BLACK, line);
}

void drawBars() {
  const int w = canvas.width();
  const char* labels[4] = {"0 W", "1 L", "2 D", "3 B"};
  for (int i = 0; i < 4; i++) {
    int x0 = i * w / 4, x1 = (i + 1) * w / 4;
    canvas.fillRect(x0, 0, x1 - x0, 62, i);
    textAt(x0 + 4, 50, i < 2 ? GREY_BLACK : GREY_WHITE, labels[i]);
  }
  canvas.drawRect(0, 0, w / 4, 62, GREY_BLACK);  // outline the white bar
  // 16-step dithered ramp
  for (int s = 0; s < 16; s++) {
    int x0 = s * w / 16, x1 = (s + 1) * w / 16;
    fillRectLuma(canvas, x0, 65, x1 - x0, 20, uint8_t(255 - s * 17), cfg().luma);
  }
  drawParamLines(86);
}

void drawPhoto() {
  const int art = 122;
  uint8_t* buf = (uint8_t*)malloc(art * art);
  if (!buf) return;
  patterns::sphere(buf, art, art);
  drawLumaImage(canvas, buf, art, art, 0, 0, DitherMode::FloydSteinberg, cfg().luma);
  free(buf);

  const int x0 = 126, rw = 110, rh = 14;
  uint8_t* ramp = (uint8_t*)malloc(rw * rh);
  if (!ramp) return;
  patterns::ramp(ramp, rw, rh);
  const DitherMode modes[3] = {DitherMode::FloydSteinberg, DitherMode::Atkinson, DitherMode::Bayer8};
  const char* tags[3] = {"FS", "AT", "B8"};
  for (int i = 0; i < 3; i++) {
    int y = 2 + i * (rh + 3);
    textAt(x0, y + 4, GREY_BLACK, tags[i]);
    drawLumaImage(canvas, ramp, rw, rh, x0 + 14, y, modes[i], cfg().luma);
  }
  free(ramp);

  textAt(x0, 58, GREY_LIGHT, "Light grey text", 1);
  textAt(x0, 70, GREY_DARK, "Dark grey text", 1);
  canvas.fillRect(x0 - 2, 82, 126, 14, GREY_BLACK);
  textAt(x0, 85, GREY_WHITE, "White on black", 1);
  canvas.fillRect(x0 - 2, 98, 126, 14, GREY_DARK);
  textAt(x0, 101, GREY_WHITE, "White on dark", 1);
  char line[32];
  snprintf(line, sizeof line, "#%u %ums", (unsigned)display.refreshCount(), (unsigned)lastBusyMs);
  textAt(x0, 114, GREY_BLACK, line);
}

void draw7Level() {
  nudgeMask.clear();
  const int w = canvas.width();
  // 7 bars: base level v/2, odd = nudged
  for (int v = 0; v < 7; v++) {
    int x0 = v * w / 7, x1 = (v + 1) * w / 7;
    canvas.fillRect(x0, 0, x1 - x0, 58, v / 2);
    if (v & 1)
      for (int y = 0; y < 58; y++)
        for (int x = x0; x < x1; x++) canvas.maskPixel(nudgeMask, x, y, true);
    char t[3] = {char('0' + v), 0, 0};
    textAt(x0 + 3, 48, v < 4 ? GREY_BLACK : GREY_WHITE, t);
  }
  canvas.drawRect(0, 0, w / 7, 58, GREY_BLACK);
  // ramp with 7 virtual levels
  const int rw = w, rh = 24;
  uint8_t* ramp = (uint8_t*)malloc(rw * rh);
  if (ramp) {
    patterns::ramp(ramp, rw, rh);
    drawLumaImage7(canvas, nudgeMask, ramp, rw, rh, 0, 61, DitherMode::FloydSteinberg, cfg().luma7);
    free(ramp);
  }
  drawParamLines(86);
}

void drawGhost() {
  const int cols = 8, rows = 3;
  const int w = canvas.width(), h = 84;
  for (int r = 0; r < rows; r++)
    for (int c = 0; c < cols; c++) {
      int x0 = c * w / cols, x1 = (c + 1) * w / cols;
      int y0 = r * h / rows, y1 = (r + 1) * h / rows;
      canvas.fillRect(x0, y0, x1 - x0, y1 - y0, (c + r + ghostPhase) & 3);
    }
  drawParamLines(86);
}

// --------------------------------------------------------------- refresh --
void render() {
  canvas.setRotation(cfg().rotation);
  canvas.setTextWrap(false);
  canvas.fillScreen(GREY_WHITE);
  switch (page) {
    case PAGE_BARS: drawBars(); break;
    case PAGE_PHOTO: drawPhoto(); break;
    case PAGE_7LEVEL: draw7Level(); break;
    case PAGE_GHOST: drawGhost(); break;
  }
  digitalWrite(PIN_LED, HIGH);
  if (page == PAGE_7LEVEL)
    display.showGrey7(canvas, nudgeMask);
  else
    display.showGrey(canvas);
  digitalWrite(PIN_LED, LOW);
  const GreyDisplay::Timing& t = display.lastTiming();
  lastBusyMs = t.busyMs;
  Serial.printf("[refresh #%u] page=%s busy=%ums spi=%.1fms total=%.0fms%s\n",
                (unsigned)display.refreshCount(), PAGE_NAMES[page], (unsigned)t.busyMs,
                t.transferUs / 1000.f, t.totalUs / 1000.f, epd.lastTimedOut() ? "  BUSY TIMEOUT!" : "");
  if (page == PAGE_GHOST) ghostPhase++;
}

// --------------------------------------------------------------- serial ---
void printHelp() {
  Serial.println(F(
      "\n=== Grey calibration (DEPG0213BN) ===\n"
      "Goal: 4 bars clearly different and evenly spaced, ramp smooth.\n"
      "  p [0-3]        page: 0 bars, 1 photo, 2 7-level, 3 ghost (no arg = next)\n"
      "  r              redraw\n"
      "  l|d|b|w <n>    frames for light / dark / black / white (e.g. l 4, d +1)\n"
      "  s <n>          shake frames      k <n>  shake repeats (RP)\n"
      "  fr <n>         frame-rate nibble (raw, 0-15)\n"
      "  preset gd|ws   parametric GoodDisplay LUT or fixed Waveshare Gray4\n"
      "  volt gd|ws|otp voltages: GoodDisplay, Waveshare, or the panel's own OTP\n"
      "  border <hex>   0x3C border waveform (e.g. border 0x05)\n"
      "  clean on|off   OTP white refresh before every grey image\n"
      "  nudge <n>      frames of the 2nd pass on page 2\n"
      "  luma a b c d   perceived brightness of levels 0..3 (for dithering)\n"
      "  rot <0-3>      rotation   spi <MHz>  SPI clock\n"
      "  show | dump    print settings | print the LUT as a C array\n"
      "  save | load | reset   NVS (the player will load what you save)\n"
      "  clear          OTP clean refresh now\n"));
}

void printStatus() {
  const GreyConfig& c = cfg();
  Serial.printf(
      "preset=%s volt=%s  W=%u L=%u D=%u B=%u  shake=%u x%u  fr=%u\n"
      "border=0x%02X clean=%s nudge=%u rot=%u spi=%uMHz  luma=%u/%u/%u/%u  page=%s\n",
      presetName(c.preset), voltName(c.volt), c.grey.white, c.grey.light, c.grey.dark, c.grey.black,
      c.grey.shake, c.grey.shakeRepeat + 1, c.grey.frameRate, c.border,
      c.cleanBeforeGrey ? "on" : "off", c.nudgeFrames, c.rotation, c.spiMHz, c.luma.v[0], c.luma.v[1],
      c.luma.v[2], c.luma.v[3], PAGE_NAMES[page]);
}

void dumpLut() {
  uint8_t lut[LUT_SIZE];
  display.currentGreyLut(lut);
  Voltages v = display.currentVoltages();
  Serial.println("// calibrated 4-grey LUT for DEPG0213BN");
  Serial.println("const uint8_t LUT_GREY_CALIBRATED[153] = {");
  for (size_t i = 0; i < LUT_SIZE; i++) {
    Serial.printf("0x%02X,%s", lut[i], ((i + 1) % 12 == 0 || i + 1 == LUT_SIZE) ? "\n" : " ");
  }
  Serial.println("};");
  if (cfg().volt == VoltSource::PanelOtp)
    Serial.println("// voltages: panel OTP (load with 0x22=0xB1 before writing the LUT)");
  else
    Serial.printf("// EOPQ VGH VSH1 VSH2 VSL VCOM: 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X\n", v.eopq,
                  v.vgh, v.vsh1, v.vsh2, v.vsl, v.vcom);
}

void handle(const String& line) {
  String tok[6];
  int n = serialcmd::split(line, tok, 6);
  if (n == 0) return;
  String cmd = tok[0];
  cmd.toLowerCase();
  GreyConfig& c = cfg();
  bool redraw = false;

  if (cmd == "h" || cmd == "help" || cmd == "?") {
    printHelp();
  } else if (cmd == "p") {
    page = (n > 1) ? uint8_t(serialcmd::number(tok[1], page, 0, PAGE_COUNT - 1)) : uint8_t((page + 1) % PAGE_COUNT);
    redraw = true;
  } else if (cmd == "r") {
    redraw = true;
  } else if (n > 1 && (cmd == "l" || cmd == "d" || cmd == "b" || cmd == "w")) {
    uint8_t* f = cmd == "l" ? &c.grey.light : cmd == "d" ? &c.grey.dark : cmd == "b" ? &c.grey.black : &c.grey.white;
    *f = uint8_t(serialcmd::number(tok[1], *f, 0, 120));
    if (c.preset != LutPreset::Parametric) {
      c.preset = LutPreset::Parametric;
      Serial.println("(switched to preset gd, the frame knobs only apply there)");
    }
    redraw = true;
  } else if (cmd == "s" && n > 1) {
    c.grey.shake = uint8_t(serialcmd::number(tok[1], c.grey.shake, 0, 120));
    redraw = true;
  } else if (cmd == "k" && n > 1) {
    c.grey.shakeRepeat = uint8_t(serialcmd::number(tok[1], c.grey.shakeRepeat, 0, 20));
    redraw = true;
  } else if (cmd == "fr" && n > 1) {
    c.grey.frameRate = uint8_t(serialcmd::number(tok[1], c.grey.frameRate, 0, 15));
    redraw = true;
  } else if (cmd == "preset" && n > 1) {
    c.preset = tok[1] == "ws" ? LutPreset::Waveshare : LutPreset::Parametric;
    redraw = true;
  } else if (cmd == "volt" && n > 1) {
    c.volt = tok[1] == "otp" ? VoltSource::PanelOtp : tok[1] == "ws" ? VoltSource::Waveshare : VoltSource::GoodDisplay;
    redraw = true;
  } else if (cmd == "border" && n > 1) {
    c.border = uint8_t(strtol(tok[1].c_str(), nullptr, 16));
    redraw = true;
  } else if (cmd == "clean" && n > 1) {
    c.cleanBeforeGrey = tok[1] == "on" || tok[1] == "1";
    redraw = true;
  } else if (cmd == "nudge" && n > 1) {
    c.nudgeFrames = uint8_t(serialcmd::number(tok[1], c.nudgeFrames, 0, 60));
    page = PAGE_7LEVEL;
    redraw = true;
  } else if (cmd == "luma" && n >= 5) {
    for (int i = 0; i < 4; i++) c.luma.v[i] = uint8_t(serialcmd::number(tok[i + 1], c.luma.v[i], 0, 255));
    redraw = true;
  } else if (cmd == "rot" && n > 1) {
    c.rotation = uint8_t(serialcmd::number(tok[1], c.rotation, 0, 3));
    redraw = true;
  } else if (cmd == "spi" && n > 1) {
    c.spiMHz = uint8_t(serialcmd::number(tok[1], c.spiMHz, 1, 20));
  } else if (cmd == "show") {
    printStatus();
  } else if (cmd == "dump") {
    dumpLut();
  } else if (cmd == "save") {
    Serial.println(CalibStore::save(c) ? "saved to NVS" : "save FAILED");
  } else if (cmd == "load") {
    GreyConfig loaded;
    if (CalibStore::load(loaded)) {
      c = loaded;
      Serial.println("loaded from NVS");
      redraw = true;
    } else {
      Serial.println("nothing saved yet");
    }
  } else if (cmd == "reset") {
    c = GreyConfig();
    c.rotation = DISPLAY_ROTATION;
    c.spiMHz = DISPLAY_SPI_MHZ;
    Serial.println("defaults restored (NVS untouched, use save to overwrite)");
    redraw = true;
  } else if (cmd == "clear") {
    Serial.printf("OTP clean: %ums\n", (unsigned)display.clean());
  } else {
    Serial.println("unknown command, h = help");
    return;
  }
  display.configChanged();
  if (redraw) {
    printStatus();
    render();
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  button.begin(false);  // GPIO39 has no internal pull-up, the board has one

  GreyConfig c;
  c.rotation = DISPLAY_ROTATION;
  c.spiMHz = DISPLAY_SPI_MHZ;
  bool loaded = CalibStore::load(c);
  display.begin(c);
  printHelp();
  Serial.println(loaded ? "Loaded saved calibration from NVS." : "No saved calibration, using defaults.");
  printStatus();
  render();
}

void loop() {
  String line;
  if (serialcmd::readLine(line)) handle(line);

  switch (button.poll()) {
    case SimpleButton::SHORT:
      page = (page + 1) % PAGE_COUNT;
      render();
      break;
    case SimpleButton::LONG:
      render();
      break;
    default:
      break;
  }
  delay(5);
}

}  // namespace greycal
