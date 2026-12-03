// Minimal SSD1680 driver with full control over waveform (LUT) and voltages.
// Panel: DEPG0213BN 2.13" 122x250 (LilyGO T5 V2.3.1), RAM is 128x250.

#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "Lut.h"

namespace epdgrey {

class EpdSSD1680 {
 public:
  static constexpr uint16_t RAM_WIDTH = 128;
  static constexpr uint16_t VISIBLE_WIDTH = 122;
  static constexpr uint16_t HEIGHT = 250;
  static constexpr uint16_t ROW_BYTES = RAM_WIDTH / 8;
  static constexpr uint16_t PLANE_BYTES = ROW_BYTES * HEIGHT;  // 4000

  static constexpr uint8_t RAM_LOW = 0x24;   // "BW" RAM  : low bit / new frame
  static constexpr uint8_t RAM_HIGH = 0x26;  // "RED" RAM : high bit / previous frame

  // Display Update Control 2 (0x22) sequences
  static constexpr uint8_t SEQ_OTP_FULL = 0xF7;     // load temp + OTP LUT, display, power down
  static constexpr uint8_t SEQ_LOAD_OTP = 0xB1;     // load temp + OTP LUT/voltages only
  static constexpr uint8_t SEQ_CUSTOM = 0xC7;       // use written LUT, display, power down
  static constexpr uint8_t SEQ_CUSTOM_KEEP = 0xC4;  // use written LUT, display, keep power on
  static constexpr uint8_t SEQ_POWER_OFF = 0x83;

  EpdSSD1680(int8_t sck, int8_t mosi, int8_t cs, int8_t dc, int8_t rst, int8_t busy,
             SPIClass& spi = SPI);

  void begin(uint32_t spiHz = 10000000UL, uint16_t resetPulseMs = 2);
  void setSpiHz(uint32_t hz);

  void hardwareReset();
  void initController(uint8_t border);  // soft reset + base registers, RAM window = full
  void setBorder(uint8_t value);

  void writeVoltages(const Voltages& v);
  bool loadOtpWaveform();  // fills LUT + voltage registers from the panel OTP
  void writeLut(const uint8_t lut[LUT_SIZE]);

  void writePlane(uint8_t ramCmd, const uint8_t* plane);  // PLANE_BYTES
  void fillPlane(uint8_t ramCmd, uint8_t value);

  // Runs one update sequence and waits for BUSY. Returns BUSY time in ms (0 on timeout).
  uint32_t update(uint8_t sequence, uint32_t timeoutMs = 15000);

  void powerOff();
  void deepSleep();  // needs hardwareReset() + initController() to wake
  bool asleep() const { return _asleep; }
  bool powerIsOn() const { return _powerOn; }

  // Optional callback invoked on each 1 ms tick of every busy-wait.
  // Use it to keep background work (e.g. audio decode) running during long
  // display updates without a separate RTOS task.
  static void setBusyYield(void (*cb)()) { _busyYield = cb; }

  uint32_t lastTransferUs() const { return _lastXferUs; }
  bool lastTimedOut() const { return _timedOut; }

 private:
  static void (*_busyYield)();
  void command(uint8_t c);
  void data(uint8_t d);
  void dataBlock(const uint8_t* buf, size_t len);
  bool waitBusy(uint32_t timeoutMs, uint32_t* elapsedMs = nullptr);
  void setFullRamWindow();

  int8_t _sck, _mosi, _cs, _dc, _rst, _busy;
  SPIClass& _spi;
  SPISettings _settings;
  uint16_t _resetPulseMs = 2;
  bool _powerOn = false;
  bool _asleep = true;
  bool _timedOut = false;
  uint32_t _lastXferUs = 0;
};

}  // namespace epdgrey
