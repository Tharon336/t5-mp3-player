// Fast black/white refresh: how many FPS, and how much ghosting builds up.
//
// On boot it runs a sweep: for each "frames" value (drive length of the fast
// waveform) it animates FRAMES_PER_RUN frames without any full refresh, then
// draws plain white with the same fast waveform and holds it, so what stays
// on screen is the accumulated ghosting. Take a photo of each hold screen.
//
// On-board button: short = run the sweep again, hold = next scene.
// Serial "h" for commands (live mode, single runs, waveform knobs).

#include "fps_test.h"

#include <Arduino.h>
#include <CalibStore.h>

#include "config.h"
#include "hw.h"
#include "serial_cmd.h"
#include "simple_button.h"

using namespace epdgrey;

namespace fpstest {
namespace {

enum Scene : uint8_t { SCENE_BOUNCE, SCENE_PLAYER, SCENE_FLIP, SCENE_COUNT };
const char* SCENE_NAMES[SCENE_COUNT] = {"bounce", "player-ui", "flip"};

uint8_t scene = SCENE_BOUNCE;
uint8_t sweepFrames[] = {2, 3, 4, 5, 6, 8, 10, 15};
uint16_t framesPerRun = 40;
uint16_t fullEvery = 0;  // 0 = never during a run
uint32_t ghostHoldMs = 5000;
SimpleButton button(PIN_BTN_ONBOARD);

struct RunStats {
  uint8_t driveFrames = 0;
  uint16_t frames = 0;
  uint32_t busyMs = 0;
  uint32_t xferUs = 0;
  uint32_t totalUs = 0;
  float avgBusy() const { return frames ? float(busyMs) / frames : 0; }
  float avgXferMs() const { return frames ? xferUs / 1000.f / frames : 0; }
  float avgTotalMs() const { return frames ? totalUs / 1000.f / frames : 0; }
  float fps() const { return totalUs ? frames * 1e6f / totalUs : 0; }
};

GreyConfig& cfg() { return display.config(); }

bool interrupted() {
  if (Serial.available()) return true;
  return button.isDown();
}

// ---------------------------------------------------------------- scenes --
void drawHud(uint16_t frame, const RunStats& s) {
  char t[40];
  snprintf(t, sizeof t, "N=%u f%u %.1ffps", cfg().fast.frames, frame, s.fps());
  canvas.setTextSize(1);
  canvas.setTextColor(GREY_BLACK);
  canvas.setCursor(2, 2);
  canvas.print(t);
}

void drawBounce(uint16_t f) {
  const int w = canvas.width(), h = canvas.height(), r = 12;
  // triangle-wave motion, ~7 px per frame
  int spanX = w - 2 * r, spanY = h - 2 * r - 12;
  int px = (f * 7) % (2 * spanX), py = (f * 5) % (2 * spanY);
  int x = r + (px < spanX ? px : 2 * spanX - px);
  int y = 12 + r + (py < spanY ? py : 2 * spanY - py);
  canvas.fillCircle(x, y, r, GREY_BLACK);
  canvas.setTextSize(4);
  canvas.setTextColor(GREY_BLACK);
  canvas.setCursor(w - 100, h - 34);
  canvas.printf("%03u", f % 1000);
}

void drawPlayerUi(uint16_t f) {
  const int w = canvas.width();
  // scrolling title, like a long song name
  static const char* title = "Artist Name - A Very Long Song Title That Scrolls   ";
  int len = strlen(title);
  int textW = len * 12;
  int off = (f * 6) % textW;
  canvas.setTextSize(2);
  canvas.setTextColor(GREY_BLACK);
  for (int rep = 0; rep < 2; rep++) {
    canvas.setCursor(106 - off + rep * textW, 20);
    canvas.print(title);
  }
  // album art placeholder, drawn after the marquee so it clips the text on the left
  canvas.fillRect(0, 12, 106, 100, GREY_WHITE);
  canvas.drawRect(0, 12, 100, 100, GREY_BLACK);
  canvas.drawLine(0, 12, 99, 111, GREY_BLACK);
  canvas.drawLine(99, 12, 0, 111, GREY_BLACK);
  // progress bar + time
  int barX = 106, barW = w - barX - 4, prog = (f * 2) % barW;
  canvas.drawRect(barX, 70, barW, 8, GREY_BLACK);
  canvas.fillRect(barX, 70, prog, 8, GREY_BLACK);
  uint16_t secs = f / 2;
  canvas.setTextSize(1);
  canvas.setCursor(barX, 84);
  canvas.printf("%u:%02u / 3:45", secs / 60, secs % 60);
  canvas.setCursor(w - 26, 2);
  canvas.print("87%");
}

void drawFlip(uint16_t f) {
  if (f & 1) canvas.fillScreen(GREY_BLACK);
  canvas.setTextSize(3);
  canvas.setTextColor((f & 1) ? GREY_WHITE : GREY_BLACK);
  canvas.setCursor(60, 50);
  canvas.printf("FLIP %u", f);
}

void drawFrame(uint16_t f, const RunStats& s) {
  canvas.setRotation(cfg().rotation);
  canvas.setTextWrap(false);
  canvas.fillScreen(GREY_WHITE);
  switch (scene) {
    case SCENE_BOUNCE: drawBounce(f); break;
    case SCENE_PLAYER: drawPlayerUi(f); break;
    case SCENE_FLIP: drawFlip(f); break;
  }
  drawHud(f, s);
}

// ------------------------------------------------------------------ runs --
RunStats runFrames(uint16_t count, bool stopOnInput) {
  RunStats s;
  s.driveFrames = cfg().fast.frames;
  for (uint16_t f = 0; count == 0 || f < count; f++) {
    if (stopOnInput && f > 0 && interrupted()) break;
    uint32_t t0 = micros();
    drawFrame(f, s);
    if (fullEvery && f && f % fullEvery == 0) display.clean();
    display.showFast(canvas, true);
    const GreyDisplay::Timing& t = display.lastTiming();
    s.busyMs += t.busyMs;
    s.xferUs += t.transferUs;
    s.totalUs += micros() - t0;
    s.frames++;
    if (count == 0 && s.frames % 50 == 0)
      Serial.printf("  live: %u frames, %.2f fps, busy %.1f ms\n", s.frames, s.fps(), s.avgBusy());
  }
  display.endFast();
  return s;
}

void ghostReveal(const RunStats& s) {
  canvas.setRotation(cfg().rotation);
  canvas.fillScreen(GREY_WHITE);
  char t[48];
  snprintf(t, sizeof t, "GHOST N=%u %.1ffps %s", s.driveFrames, s.fps(), SCENE_NAMES[scene]);
  canvas.fillRect(0, canvas.height() - 12, canvas.width(), 12, GREY_BLACK);
  canvas.setTextSize(1);
  canvas.setTextColor(GREY_WHITE);
  canvas.setCursor(2, canvas.height() - 10);
  canvas.print(t);
  display.showFast(canvas, false);
  Serial.printf("  holding ghost screen %u ms - take a photo\n", (unsigned)ghostHoldMs);
  uint32_t start = millis();
  while (millis() - start < ghostHoldMs) delay(10);
}

void printRow(const RunStats& s) {
  Serial.printf("%5u %7u %9.1f %8.2f %9.1f %7.2f\n", s.driveFrames, s.frames, s.avgBusy(), s.avgXferMs(),
                s.avgTotalMs(), s.fps());
}

void printHeader() {
  Serial.printf("\nscene=%s volt=%s reinforce=%u fr=%u spi=%uMHz framesPerRun=%u\n", SCENE_NAMES[scene],
                voltName(cfg().volt), cfg().fast.reinforce, cfg().fast.frameRate, cfg().spiMHz, framesPerRun);
  Serial.println("    N  frames   busy_ms  spi_ms  frame_ms     fps");
}

void sweep() {
  uint8_t saved = cfg().fast.frames;
  RunStats results[sizeof(sweepFrames)];
  display.clean();
  for (size_t i = 0; i < sizeof(sweepFrames); i++) {
    cfg().fast.frames = sweepFrames[i];
    display.configChanged();
    Serial.printf("run N=%u ...\n", sweepFrames[i]);
    results[i] = runFrames(framesPerRun, false);
    ghostReveal(results[i]);
    display.clean();
  }
  printHeader();
  for (size_t i = 0; i < sizeof(sweepFrames); i++) printRow(results[i]);
  cfg().fast.frames = saved;
  display.configChanged();
  Serial.println("sweep done. Lower N = faster but fainter blacks and more ghosting.");
}

void single(uint16_t count) {
  delay(50);
  while (Serial.available()) Serial.read();  // drop the rest of the command line
  display.clean();
  RunStats s = runFrames(count, count == 0);
  printHeader();
  printRow(s);
  ghostReveal(s);
  display.clean();
}

void printHelp() {
  Serial.println(F(
      "\n=== Fast refresh FPS / ghosting test ===\n"
      "  sweep            run every N in the sweep list, ghost hold after each\n"
      "  run <frames>     one run with the current N (then ghost hold)\n"
      "  live             run until a key or the button is pressed\n"
      "  n <frames>       drive frames of the fast waveform (current N)\n"
      "  re <frames>      reinforce: extra frames on ALL pixels (less drift, slower)\n"
      "  fr <n>           frame-rate nibble (raw 0-15)\n"
      "  scene <0-2>      0 bounce, 1 player-ui (marquee + progress), 2 flip (worst case)\n"
      "  count <n>        frames per run in the sweep (now 40)\n"
      "  full <k>         OTP clean every k frames during a run (0 = never)\n"
      "  hold <ms>        how long the ghost screen stays\n"
      "  volt gd|ws|otp   voltage source   spi <MHz>  SPI clock\n"
      "  calib            use the voltages/rotation saved by the grey calibration\n"
      "  clean            OTP clean refresh now\n"));
}

void handle(const String& line) {
  String tok[4];
  int n = serialcmd::split(line, tok, 4);
  if (n == 0) return;
  String cmd = tok[0];
  cmd.toLowerCase();
  GreyConfig& c = cfg();
  if (cmd == "h" || cmd == "help" || cmd == "?") printHelp();
  else if (cmd == "sweep") sweep();
  else if (cmd == "run") single(n > 1 ? uint16_t(serialcmd::number(tok[1], framesPerRun, 1, 2000)) : framesPerRun);
  else if (cmd == "live") single(0);
  else if (cmd == "n" && n > 1) c.fast.frames = uint8_t(serialcmd::number(tok[1], c.fast.frames, 1, 60));
  else if (cmd == "re" && n > 1) c.fast.reinforce = uint8_t(serialcmd::number(tok[1], c.fast.reinforce, 0, 30));
  else if (cmd == "fr" && n > 1) c.fast.frameRate = uint8_t(serialcmd::number(tok[1], c.fast.frameRate, 0, 15));
  else if (cmd == "scene" && n > 1) scene = uint8_t(serialcmd::number(tok[1], scene, 0, SCENE_COUNT - 1));
  else if (cmd == "count" && n > 1) framesPerRun = uint16_t(serialcmd::number(tok[1], framesPerRun, 1, 2000));
  else if (cmd == "full" && n > 1) fullEvery = uint16_t(serialcmd::number(tok[1], fullEvery, 0, 1000));
  else if (cmd == "hold" && n > 1) ghostHoldMs = uint32_t(serialcmd::number(tok[1], ghostHoldMs, 0, 60000));
  else if (cmd == "volt" && n > 1)
    c.volt = tok[1] == "otp" ? VoltSource::PanelOtp : tok[1] == "ws" ? VoltSource::Waveshare : VoltSource::GoodDisplay;
  else if (cmd == "spi" && n > 1) c.spiMHz = uint8_t(serialcmd::number(tok[1], c.spiMHz, 1, 20));
  else if (cmd == "calib") {
    GreyConfig saved;
    if (CalibStore::load(saved)) {
      c.volt = saved.volt;
      c.rotation = saved.rotation;
      c.border = saved.border;
      Serial.println("using saved voltages / rotation / border");
    } else {
      Serial.println("no saved calibration yet");
    }
  } else if (cmd == "save") {
    GreyConfig toSave;
    if (!CalibStore::load(toSave)) toSave = GreyConfig();
    toSave.fast = c.fast;
    toSave.spiMHz = c.spiMHz;
    Serial.println(CalibStore::save(toSave) ? "fast params saved to NVS" : "save FAILED");
  } else if (cmd == "clean") display.clean();
  else {
    Serial.println("unknown command, h = help");
    return;
  }
  display.configChanged();
  Serial.printf("N=%u reinforce=%u fr=%u scene=%s volt=%s count=%u full=%u\n", c.fast.frames, c.fast.reinforce,
                c.fast.frameRate, SCENE_NAMES[scene], voltName(c.volt), framesPerRun, fullEvery);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  pinMode(PIN_LED, OUTPUT);
  button.begin(false);
  GreyConfig c;
  c.rotation = DISPLAY_ROTATION;
  c.spiMHz = DISPLAY_SPI_MHZ;
  c.cleanBeforeGrey = false;
  display.begin(c);
  printHelp();
  Serial.println("Starting the sweep in 2 s...");
  delay(2000);
  sweep();
}

void loop() {
  String line;
  if (serialcmd::readLine(line)) handle(line);
  switch (button.poll()) {
    case SimpleButton::SHORT: sweep(); break;
    case SimpleButton::LONG:
      scene = (scene + 1) % SCENE_COUNT;
      Serial.printf("scene: %s\n", SCENE_NAMES[scene]);
      break;
    default: break;
  }
  delay(5);
}

}  // namespace fpstest
