#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstdarg>
#include <string>
#include <algorithm>
#define PROGMEM
#define F(x) x
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#define pgm_read_pointer(a) (*(void* const*)(a))
typedef bool boolean;
typedef uint8_t byte;
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#define radians(d) ((d)*0.017453292519943295)
#define degrees(r) ((r)*57.29577951308232)
#define MSBFIRST 1
#define SPI_MODE0 0
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return 0; }
inline void delay(uint32_t) {}
inline uint32_t millis() { static uint32_t t=0; return t+=1; }
inline uint32_t micros() { static uint32_t t=0; return t+=100; }
#define log_w(...) 
using std::min; using std::max;
class __FlashStringHelper;
class Print {
public:
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t* b, size_t n) { size_t k=0; while(n--) k+=write(*b++); return k; }
  size_t print(const char* s) { return write((const uint8_t*)s, strlen(s)); }
  template <class T, class = decltype(std::declval<T>().c_str())> size_t print(const T& s) { return print(s.c_str()); }
  size_t printf(const char* fmt, ...) { char b[256]; va_list a; va_start(a,fmt); vsnprintf(b,sizeof b,fmt,a); va_end(a); return print((const char*)b); }
};
#include <deque>
#include <utility>
class String {
  std::string s;
public:
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  String(char c) : s(1, c) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  unsigned length() const { return s.size(); }
  const char* c_str() const { return s.c_str(); }
  char operator[](unsigned i) const { return s[i]; }
  String& operator+=(char c) { s += c; return *this; }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  friend String operator+(const String& a, const String& b) { return String(a.s + b.s); }
  friend String operator+(const String& a, const char* b) { return String(a.s + b); }
  bool operator==(const char* o) const { return s == o; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator!=(const char* o) const { return s != o; }
  String substring(unsigned a, unsigned b) const { if (a > s.size()) return String(); return String(s.substr(a, b - a)); }
  String substring(unsigned a) const { return a > s.size() ? String() : String(s.substr(a)); }
  bool startsWith(const char* p) const { return s.rfind(p, 0) == 0; }
  bool endsWith(const char* p) const { size_t n = strlen(p); return s.size() >= n && s.compare(s.size() - n, n, p) == 0; }
  int indexOf(const char* p) const { auto r = s.find(p); return r == std::string::npos ? -1 : int(r); }
  int lastIndexOf(char c) const { auto r = s.rfind(c); return r == std::string::npos ? -1 : int(r); }
  int compareTo(const String& o) const { return s.compare(o.s); }
  void toLowerCase() { for (auto& c : s) c = tolower(c); }
  void trim() { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); size_t i = 0; while (i < s.size() && isspace((unsigned char)s[i])) i++; s.erase(0, i); }
};
class Stream : public Print {};
class HardwareSerialStub : public Stream {
public:
  std::deque<char> in;
  void begin(int) {}
  int available() { return in.size(); }
  int read() { if (in.empty()) return -1; char c = in.front(); in.pop_front(); return c; }
  size_t write(uint8_t c) override { fputc(c, stderr); return 1; }
  size_t println(const char* s = "") { print(s); return print("\n"); }
  void feed(const char* s) { while (*s) in.push_back(*s++); }
};
extern HardwareSerialStub Serial;
