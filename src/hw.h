// Shared hardware objects (one display, one framebuffer).
#pragma once
#include <EpdSSD1680.h>
#include <GreyCanvas.h>
#include <GreyDisplay.h>

extern epdgrey::EpdSSD1680 epd;
extern epdgrey::GreyDisplay display;
extern epdgrey::GreyCanvas canvas;
extern epdgrey::NativeMask nudgeMask;
