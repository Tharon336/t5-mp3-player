#!/bin/bash
# Randează pe calculator (fără placă) paginile de calibrare, scenele din testul FPS
# și ecranul now-playing, folosind exact codul de desenare din proiect.
# Rezultatul: tools/hostsim/out/*.pgm (+ *.png dacă există python3 cu Pillow).
#
# Nevoie: g++ sau clang++ (Xcode CLT pe Mac), plus Adafruit GFX. Scriptul îl caută
# în .pio/libdeps (după un `pio run -e greycal`) sau ia calea din GFX_DIR.
set -e
cd "$(dirname "$0")"
PROJ=$(cd ../.. && pwd)
GFX=${GFX_DIR:-$(dirname "$(find "$PROJ/.pio/libdeps" -name Adafruit_GFX.cpp 2>/dev/null | head -1)")}
if [ ! -f "$GFX/Adafruit_GFX.cpp" ]; then
  echo "Nu găsesc Adafruit GFX. Rulează întâi 'pio run -e greycal' sau setează GFX_DIR=/cale/la/Adafruit-GFX-Library/src"; exit 1
fi
CXX=${CXX:-c++}
INC="-Istubs -I$PROJ/include -I$PROJ/src -I$PROJ/src/apps -I$PROJ/src/modules -I$PROJ/lib/EpdGrey/src -I$GFX"
COMMON="$PROJ/src/hw.cpp $PROJ/lib/EpdGrey/src/Lut.cpp $PROJ/lib/EpdGrey/src/EpdSSD1680.cpp $PROJ/lib/EpdGrey/src/GreyCanvas.cpp $PROJ/lib/EpdGrey/src/Dither.cpp $PROJ/lib/EpdGrey/src/GreyDisplay.cpp $GFX/Adafruit_GFX.cpp"
FLAGS="-std=gnu++17 -O1 -w -DARDUINO=200"
mkdir -p out bin
$CXX $FLAGS -DAPP_MODE=1 $INC sim_cal.cpp $PROJ/src/apps/grey_calib.cpp $PROJ/src/apps/patterns.cpp $COMMON -o bin/sim_cal
$CXX $FLAGS -DAPP_MODE=2 $INC sim_fps.cpp $COMMON -o bin/sim_fps
$CXX $FLAGS -DFEATURE_UI=1 $INC sim_ui.cpp $PROJ/src/modules/ui_nowplaying.cpp $PROJ/src/apps/patterns.cpp $COMMON -o bin/sim_ui
./bin/sim_cal cal 2> out/serial_cal.txt
./bin/sim_fps 2>/dev/null
./bin/sim_ui 2>/dev/null
python3 - <<'PY' 2>/dev/null || echo "(fără Pillow: deschide fișierele .pgm direct sau instalează: pip3 install pillow)"
from PIL import Image
import glob
for f in glob.glob('out/*.pgm'):
    im = Image.open(f)
    im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(f[:-4] + '.png')
print("PNG-uri scrise în tools/hostsim/out/")
PY
ls out
