// Host simulation: runs the real calibration/fps drawing code and dumps the canvas.
#include "Arduino.h"
#include "hw.h"
#include "config.h"
HardwareSerialStub Serial;
namespace greycal { void setup(); void loop(); }
namespace fpstest { void setup(); void loop(); }
using namespace epdgrey;
static void dump(const char* path, bool withNudge) {
  FILE* f = fopen(path, "wb");
  int w = canvas.width(), h = canvas.height();
  fprintf(f, "P5\n%d %d\n255\n", w, h);
  const uint8_t lv[4] = {255, 170, 85, 0};
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    int v = lv[canvas.getPixel(x, y)];
    if (withNudge) { int16_t nx, ny; canvas.toNative(x, y, nx, ny); if (nudgeMask.get(nx, ny)) v -= 42; }
    fputc(v < 0 ? 0 : v, f);
  }
  fclose(f);
}
int main(int argc, char** argv) {
  std::string mode = argc > 1 ? argv[1] : "cal";
  if (mode == "cal") {
    greycal::setup(); dump("out/cal_p0.pgm", false);
    for (int p = 1; p < 4; p++) { char cmd[16]; snprintf(cmd, sizeof cmd, "p %d\n", p); Serial.feed(cmd); greycal::loop(); dump((std::string("out/cal_p") + char('0'+p) + ".pgm").c_str(), p == 2); }
  }
  return 0;
}
