// Line-based serial commands: "l 4", "d +1", "volt otp" ...
#pragma once
#include <Arduino.h>

namespace serialcmd {

// Collects characters; returns true once a full line is available.
inline bool readLine(String& out) {
  static String buf;
  while (Serial.available()) {
    char c = char(Serial.read());
    if (c == '\r' || c == '\n') {
      if (buf.length() == 0) continue;
      out = buf;
      buf = "";
      out.trim();
      return true;
    }
    if (buf.length() < 96) buf += c;
  }
  return false;
}

// Splits "cmd arg1 arg2..." ; returns number of tokens (max n).
inline int split(const String& line, String* tok, int n) {
  int count = 0, i = 0, len = line.length();
  while (i < len && count < n) {
    while (i < len && line[i] == ' ') i++;
    if (i >= len) break;
    int s = i;
    while (i < len && line[i] != ' ') i++;
    tok[count++] = line.substring(s, i);
  }
  return count;
}

// "5" -> 5, "+2" -> current+2, "-1" -> current-1; clamped.
inline int number(const String& s, int current, int lo, int hi) {
  int v;
  if (s.startsWith("+") || (s.startsWith("-") && current != INT32_MIN))
    v = current + int(strtol(s.c_str(), nullptr, 0));
  else
    v = int(strtol(s.c_str(), nullptr, 0));
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return v;
}

}  // namespace serialcmd
