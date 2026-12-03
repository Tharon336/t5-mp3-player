#include "Lut.h"
#include <string.h>

namespace epdgrey {

namespace {

constexpr int VS_ROW_BYTES = 12;
constexpr int TP_OFFSET = 60;
constexpr int TP_ROW_BYTES = 7;
constexpr int FR_OFFSET = 144;

inline uint8_t vs(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  return uint8_t((a << 6) | (b << 4) | (c << 2) | d);
}

inline void setVs(uint8_t* lut, int level, int group, uint8_t value) {
  lut[level * VS_ROW_BYTES + group] = value;
}

inline void setTp(uint8_t* lut, int group, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t rp) {
  uint8_t* row = lut + TP_OFFSET + group * TP_ROW_BYTES;
  row[0] = a;
  row[1] = b;
  row[2] = 0;  // SR[AB]
  row[3] = c;
  row[4] = d;
  row[5] = 0;  // SR[CD]
  row[6] = rp;
}

inline void setFrameRate(uint8_t* lut, uint8_t fr) {
  fr &= 0x0F;
  for (int i = 0; i < 6; i++) lut[FR_OFFSET + i] = uint8_t((fr << 4) | fr);
  lut[150] = lut[151] = lut[152] = 0;  // XON
}

}  // namespace

void buildGreyLut(const GreyParams& p, uint8_t out[LUT_SIZE]) {
  memset(out, 0, LUT_SIZE);
  // group 0: inverse of the final drive (keeps the waveform DC balanced)
  setVs(out, 0, 0, vs(VSH1, VSS, VSS, VSS));  // white : A
  setVs(out, 1, 0, vs(VSS, VSS, VSL, VSS));   // light : C
  setVs(out, 2, 0, vs(VSS, VSS, VSS, VSL));   // dark  : D
  setVs(out, 3, 0, vs(VSS, VSL, VSS, VSS));   // black : B
  setTp(out, 0, p.white, p.black, p.light, p.dark, 0);
  // group 1: shake, same for every level
  for (int level = 0; level < 4; level++) setVs(out, level, 1, vs(VSH1, VSS, VSL, VSS));
  setTp(out, 1, p.shake, 1, p.shake, 1, p.shakeRepeat);
  // group 2: final drive
  setVs(out, 0, 2, vs(VSL, VSS, VSS, VSS));   // white : A
  setVs(out, 1, 2, vs(VSS, VSH1, VSS, VSS));  // light : B
  setVs(out, 2, 2, vs(VSS, VSS, VSH1, VSS));  // dark  : C
  setVs(out, 3, 2, vs(VSS, VSS, VSS, VSH1));  // black : D
  setTp(out, 2, p.white, p.light, p.dark, p.black, 0);
  // group 3: short hold
  setTp(out, 3, 1, 0, 0, 0, 1);
  setFrameRate(out, p.frameRate);
}

void buildFastLut(const FastParams& p, uint8_t out[LUT_SIZE]) {
  memset(out, 0, LUT_SIZE);
  // index = old*2 + new, bit 1 = black
  setVs(out, 0, 0, vs(VSS, VSL, VSS, VSS));    // W->W : optional reinforce to white
  setVs(out, 1, 0, vs(VSH1, VSH1, VSS, VSS));  // W->B
  setVs(out, 2, 0, vs(VSL, VSL, VSS, VSS));    // B->W
  setVs(out, 3, 0, vs(VSS, VSH1, VSS, VSS));   // B->B : optional reinforce to black
  setTp(out, 0, p.frames, p.reinforce, 0, 0, 0);  // TP=0 skips the phase
  setFrameRate(out, p.frameRate);
}

void buildNudgeLut(uint8_t frames, uint8_t frameRate, uint8_t out[LUT_SIZE]) {
  memset(out, 0, LUT_SIZE);
  setVs(out, 1, 0, vs(VSH1, VSS, VSS, VSS));
  setTp(out, 0, frames, 0, 0, 0, 0);
  setFrameRate(out, frameRate);
}

// From Waveshare e-Paper library, EPD_2in9_V2.c (Gray4), first 153 bytes.
const uint8_t LUT_WAVESHARE_GRAY4[LUT_SIZE] = {
    0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // VS L0
    0x20, 0x60, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // VS L1
    0x28, 0x60, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // VS L2
    0x2A, 0x60, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // VS L3
    0x00, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // VS L4
    0x00, 0x02, 0x00, 0x05, 0x14, 0x00, 0x00,                                // group 0
    0x1E, 0x1E, 0x00, 0x00, 0x00, 0x00, 0x01,                                // group 1
    0x00, 0x02, 0x00, 0x05, 0x14, 0x00, 0x00,                                // group 2
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 3
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 4
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 5
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 6
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 7
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 8
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 9
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 10
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                                // group 11
    0x24, 0x22, 0x22, 0x22, 0x23, 0x32, 0x00, 0x00, 0x00,                    // FR, XON
};

}  // namespace epdgrey
