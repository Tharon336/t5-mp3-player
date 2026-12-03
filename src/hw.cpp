#include "hw.h"
#include "config.h"

epdgrey::EpdSSD1680 epd(PIN_EPD_SCK, PIN_EPD_MOSI, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY);
epdgrey::GreyDisplay display(epd);
epdgrey::GreyCanvas canvas;
epdgrey::NativeMask nudgeMask;
