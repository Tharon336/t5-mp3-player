#include "Arduino.h"
#include "hw.h"
HardwareSerialStub Serial;
#include "fps_test.cpp"
using namespace epdgrey;
static void dump(const char* path) {
  FILE* f = fopen(path, "wb"); int w = canvas.width(), h = canvas.height();
  fprintf(f, "P5\n%d %d\n255\n", w, h);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) fputc(canvas.getPixel(x, y) >= 2 ? 0 : 255, f);
  fclose(f);
}
int main() {
  epdgrey::GreyConfig c; c.rotation = 1; display.begin(c);
  fpstest::RunStats s; s.frames = 10; s.totalUs = 1000000;
  for (int sc = 0; sc < 3; sc++) {
    fpstest::scene = sc;
    for (int f : {0, 7, 33}) { fpstest::drawFrame(f, s); char p[64]; snprintf(p, sizeof p, "out/fps_s%d_f%02d.pgm", sc, f); dump(p); }
  }
  return 0;
}
