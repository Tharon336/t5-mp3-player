// Player buttons: play/pause (on-board GPIO39), next, prev, vol+, vol-, menu.
// OFF until FEATURE_BUTTONS = 1. Wiring: each button between the GPIO and GND.
//
// Planned actions (the player main decides, this module only reports events):
//   PLAY   short: play/pause        long: power off (deep sleep, wake with PLAY)
//   NEXT   short: next track        held: seek forward (repeats)
//   PREV   short: restart / prev    held: seek back (repeats)
//   VOL+/- short: one step          held: repeats
//   MENU   short: shuffle/repeat    long: Bluetooth re-pair
#pragma once
#include "config.h"

#if FEATURE_BUTTONS
#include <Arduino.h>

namespace buttons {

enum class Id : uint8_t { Play, Next, Prev, VolUp, VolDown, Menu, Count };
enum class Kind : uint8_t { Short, Long, Repeat };

struct Event {
  Id id;
  Kind kind;
};

void begin();
bool poll(Event& out);  // call often from loop(); returns one event at a time
bool anyDown();
void enableWakeup();    // wake from deep sleep on PLAY (GPIO39, ext0)
const char* name(Id id);

}  // namespace buttons
#endif
