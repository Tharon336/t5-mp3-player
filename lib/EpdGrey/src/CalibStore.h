// Saves / loads the display calibration (GreyConfig) in NVS so the player
// firmware can reuse what was tuned with the calibration app.

#pragma once
#include <Preferences.h>
#include "GreyDisplay.h"

namespace epdgrey {

class CalibStore {
 public:
  static bool load(GreyConfig& out) {
    Preferences p;
    if (!p.begin(NS, true)) return false;
    GreyConfig tmp;
    size_t n = p.getBytes(KEY, &tmp, sizeof(tmp));
    p.end();
    if (n != sizeof(tmp) || tmp.magic != GreyConfig::MAGIC || tmp.version != GreyConfig::VERSION)
      return false;
    out = tmp;
    return true;
  }

  static bool save(const GreyConfig& cfg) {
    Preferences p;
    if (!p.begin(NS, false)) return false;
    size_t n = p.putBytes(KEY, &cfg, sizeof(cfg));
    p.end();
    return n == sizeof(cfg);
  }

  static void erase() {
    Preferences p;
    if (p.begin(NS, false)) {
      p.remove(KEY);
      p.end();
    }
  }

 private:
  static constexpr const char* NS = "epdgrey";
  static constexpr const char* KEY = "cfg";
};

}  // namespace epdgrey
