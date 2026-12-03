// Waveform (LUT) builders for SSD1680 panels (DEPG0213BN / GDEY0213B74 class).
//
// SSD1680 LUT layout (153 bytes written with command 0x32):
//   [  0.. 59]  VS rows L0..L4, 12 bytes each (one byte per group 0..11).
//               Each byte = 4 phases A,B,C,D x 2 bits: 00 VSS, 01 VSH1, 10 VSL, 11 VSH2.
//   [ 60..143]  12 groups x 7 bytes: TP[A], TP[B], SR[AB], TP[C], TP[D], SR[CD], RP.
//               TP = frames per phase (0 = phase skipped), RP = extra repeats of the group.
//   [144..149]  frame-rate nibbles, [150..152] XON.
//
// Which row (L0..L3) a pixel uses is chosen by its two RAM bits:
//   index = (bit in RAM 0x26) * 2 + (bit in RAM 0x24)
// 4-grey convention used everywhere here (same as GxEPD2_4G and Waveshare):
//   level 0 white  -> 0x26=0 0x24=0 -> L0
//   level 1 light  -> 0x26=0 0x24=1 -> L1
//   level 2 dark   -> 0x26=1 0x24=0 -> L2
//   level 3 black  -> 0x26=1 0x24=1 -> L3
// VSH1 pushes a pixel darker, VSL pushes it lighter.

#pragma once
#include <stdint.h>
#include <stddef.h>

namespace epdgrey {

constexpr size_t LUT_SIZE = 153;

enum VsCode : uint8_t { VSS = 0, VSH1 = 1, VSL = 2, VSH2 = 3 };

// Voltage registers: EOPQ(0x3F), VGH(0x03), VSH1/VSH2/VSL(0x04), VCOM(0x2C)
struct Voltages {
  uint8_t eopq, vgh, vsh1, vsh2, vsl, vcom;
};

// Good Display demo values for GDEY0213B74 (also used by GxEPD2_4G).
constexpr Voltages VOLT_GD = {0x22, 0x17, 0x41, 0x00, 0x32, 0x1C};
// Waveshare 2.9" V2 "Gray4" values (SSD1680 too).
constexpr Voltages VOLT_WS = {0x22, 0x17, 0x41, 0xAE, 0x32, 0x28};

// Parametric 4-grey waveform. Defaults reproduce the Good Display / GxEPD2_4G
// GDEY0213B74 LUT byte for byte. Structure:
//   group 0: inverse pre-drive (DC balance)  group 1: shake  group 2: final drive
//   group 3: 1 frame hold.
// Tuning knobs = frames each level gets in group 0 and 2:
struct GreyParams {
  uint8_t white = 10;       // VSL frames for white pixels
  uint8_t light = 3;        // VSH1 frames for light grey  (more = darker light grey)
  uint8_t dark = 8;         // VSH1 frames for dark grey   (more = darker dark grey)
  uint8_t black = 25;       // VSH1 frames for black
  uint8_t shake = 20;       // frames per half-period of the shake
  uint8_t shakeRepeat = 3;  // RP of the shake group (runs RP+1 times)
  uint8_t frameRate = 2;    // raw FR nibble written for every group
};

// Differential black/white waveform for fast updates.
// RAM 0x26 = previous frame, RAM 0x24 = new frame, bit 1 = black.
struct FastParams {
  uint8_t frames = 10;     // drive frames for pixels that change
  uint8_t reinforce = 0;   // extra frames for ALL pixels toward their target (less grey drift, slower)
  uint8_t frameRate = 2;   // raw FR nibble
};

void buildGreyLut(const GreyParams& p, uint8_t out[LUT_SIZE]);
void buildFastLut(const FastParams& p, uint8_t out[LUT_SIZE]);
// Second pass for the experimental 7-level mode: pixels with RAM 0x24 bit = 1
// (and 0x26 = 0) get VSH1 for `frames`, everything else is left alone.
void buildNudgeLut(uint8_t frames, uint8_t frameRate, uint8_t out[LUT_SIZE]);

// Waveshare EPD_2in9_V2 "Gray4" LUT (first 153 bytes), for comparison.
extern const uint8_t LUT_WAVESHARE_GRAY4[LUT_SIZE];

}  // namespace epdgrey
