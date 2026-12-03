#include "Arduino.h"
#include "hw.h"
#include "modules/ui_nowplaying.h"
#include "patterns.h"
#include <Dither.h>
HardwareSerialStub Serial;
using namespace epdgrey;
int main() {
  canvas.setRotation(1); canvas.fillScreen(0);
  static uint8_t art[122*122]; patterns::sphere(art,122,122);
  LumaTable l; drawLumaImage(canvas, art, 122, 122, 0, 0, DitherMode::FloydSteinberg, l);
  ui::NowPlaying np; np.title="Dragostea din tei"; np.artist="O-Zone"; np.album="DiscO-Zone (2004)";
  np.positionMs=83000; np.durationMs=213000; np.playing=true; np.btConnected=true; np.volume=60; np.batteryPercent=87; np.trackIndex=4; np.trackCount=57;
  ui::drawPanel(canvas, np);
  FILE* f=fopen("out/ui.pgm","wb"); fprintf(f,"P5\n250 122\n255\n"); const uint8_t lv[4]={255,170,85,0};
  for(int y=0;y<122;y++)for(int x=0;x<250;x++)fputc(lv[canvas.getPixel(x,y)],f); fclose(f);
}
