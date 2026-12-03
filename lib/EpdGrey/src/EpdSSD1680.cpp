#include "EpdSSD1680.h"

namespace epdgrey {

void (*EpdSSD1680::_busyYield)() = nullptr;

EpdSSD1680::EpdSSD1680(int8_t sck, int8_t mosi, int8_t cs, int8_t dc, int8_t rst, int8_t busy,
                       SPIClass& spi)
    : _sck(sck), _mosi(mosi), _cs(cs), _dc(dc), _rst(rst), _busy(busy), _spi(spi),
      _settings(10000000UL, MSBFIRST, SPI_MODE0) {}

void EpdSSD1680::begin(uint32_t spiHz, uint16_t resetPulseMs) {
  _resetPulseMs = resetPulseMs;
  pinMode(_cs, OUTPUT);
  digitalWrite(_cs, HIGH);
  pinMode(_dc, OUTPUT);
  digitalWrite(_dc, HIGH);
  pinMode(_busy, INPUT);
  if (_rst >= 0) {
    pinMode(_rst, OUTPUT);
    digitalWrite(_rst, HIGH);
  }
  _spi.begin(_sck, -1, _mosi, -1);  // no MISO on this board
  setSpiHz(spiHz);
}

void EpdSSD1680::setSpiHz(uint32_t hz) { _settings = SPISettings(hz, MSBFIRST, SPI_MODE0); }

void EpdSSD1680::hardwareReset() {
  if (_rst >= 0) {
    digitalWrite(_rst, LOW);
    delay(_resetPulseMs);
    digitalWrite(_rst, HIGH);
    delay(10);
  }
  waitBusy(200);
  _asleep = false;
  _powerOn = false;
}

void EpdSSD1680::initController(uint8_t border) {
  if (_asleep) hardwareReset();
  command(0x12);  // SW reset
  delay(10);
  waitBusy(200);
  command(0x74);  // analog block control (as in the GD/Waveshare 4-grey init)
  data(0x54);
  command(0x7E);  // digital block control
  data(0x3B);
  command(0x01);  // driver output control: 296 gates (same as GxEPD2 for this panel)
  data(0x27);
  data(0x01);
  data(0x00);
  command(0x11);  // data entry: x+, y+
  data(0x03);
  setFullRamWindow();
  setBorder(border);
  command(0x21);  // display update control 1: normal RAM use, source S8..S167
  data(0x00);
  data(0x80);
  command(0x18);  // internal temperature sensor
  data(0x80);
  _powerOn = false;
}

void EpdSSD1680::setBorder(uint8_t value) {
  command(0x3C);
  data(value);
}

void EpdSSD1680::writeVoltages(const Voltages& v) {
  command(0x3F);  // EOPQ
  data(v.eopq);
  command(0x03);  // gate voltage
  data(v.vgh);
  command(0x04);  // source voltages
  data(v.vsh1);
  data(v.vsh2);
  data(v.vsl);
  command(0x2C);  // VCOM
  data(v.vcom);
}

bool EpdSSD1680::loadOtpWaveform() {
  update(SEQ_LOAD_OTP, 2000);
  return !_timedOut;
}

void EpdSSD1680::writeLut(const uint8_t lut[LUT_SIZE]) {
  command(0x32);
  dataBlock(lut, LUT_SIZE);
  waitBusy(200);
}

void EpdSSD1680::writePlane(uint8_t ramCmd, const uint8_t* plane) {
  uint32_t t0 = micros();
  setFullRamWindow();
  command(ramCmd);
  dataBlock(plane, PLANE_BYTES);
  _lastXferUs = micros() - t0;
}

void EpdSSD1680::fillPlane(uint8_t ramCmd, uint8_t value) {
  uint8_t row[ROW_BYTES];
  memset(row, value, sizeof(row));
  setFullRamWindow();
  command(ramCmd);
  digitalWrite(_dc, HIGH);
  _spi.beginTransaction(_settings);
  digitalWrite(_cs, LOW);
  for (uint16_t y = 0; y < HEIGHT; y++) _spi.writeBytes(row, sizeof(row));
  digitalWrite(_cs, HIGH);
  _spi.endTransaction();
}

uint32_t EpdSSD1680::update(uint8_t sequence, uint32_t timeoutMs) {
  command(0x22);
  data(sequence);
  command(0x20);
  uint32_t elapsed = 0;
  bool ok = waitBusy(timeoutMs, &elapsed);
  // bit1/bit0 = disable analog / oscillator at the end of the sequence
  _powerOn = (sequence & 0x03) == 0;
  return ok ? elapsed : 0;
}

void EpdSSD1680::powerOff() {
  if (_powerOn && !_asleep) update(SEQ_POWER_OFF, 500);
  _powerOn = false;
}

void EpdSSD1680::deepSleep() {
  if (_asleep) return;
  powerOff();
  command(0x10);
  data(0x01);
  _asleep = true;
}

void EpdSSD1680::command(uint8_t c) {
  _spi.beginTransaction(_settings);
  digitalWrite(_dc, LOW);
  digitalWrite(_cs, LOW);
  _spi.transfer(c);
  digitalWrite(_cs, HIGH);
  digitalWrite(_dc, HIGH);
  _spi.endTransaction();
}

void EpdSSD1680::data(uint8_t d) {
  _spi.beginTransaction(_settings);
  digitalWrite(_cs, LOW);
  _spi.transfer(d);
  digitalWrite(_cs, HIGH);
  _spi.endTransaction();
}

void EpdSSD1680::dataBlock(const uint8_t* buf, size_t len) {
  _spi.beginTransaction(_settings);
  digitalWrite(_cs, LOW);
  _spi.writeBytes(buf, len);
  digitalWrite(_cs, HIGH);
  _spi.endTransaction();
}

bool EpdSSD1680::waitBusy(uint32_t timeoutMs, uint32_t* elapsedMs) {
  uint32_t start = millis();
  _timedOut = false;
  while (digitalRead(_busy) == HIGH) {
    if (millis() - start > timeoutMs) {
      _timedOut = true;
      log_w("EPD busy timeout (%u ms)", (unsigned)timeoutMs);
      break;
    }
    if (_busyYield) _busyYield();
    delay(1);
  }
  if (elapsedMs) *elapsedMs = millis() - start;
  return !_timedOut;
}

void EpdSSD1680::setFullRamWindow() {
  command(0x44);  // X range in bytes
  data(0x00);
  data(ROW_BYTES - 1);
  command(0x45);  // Y range
  data(0x00);
  data(0x00);
  data((HEIGHT - 1) & 0xFF);
  data((HEIGHT - 1) >> 8);
  command(0x4E);  // X counter
  data(0x00);
  command(0x4F);  // Y counter
  data(0x00);
  data(0x00);
}

}  // namespace epdgrey
