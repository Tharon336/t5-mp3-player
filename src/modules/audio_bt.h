// MP3 from SD -> Helix decoder -> Bluetooth A2DP headphones (ESP32 classic BT).
// OFF until FEATURE_AUDIO_BT = 1 (needs FEATURE_SD too).
// Pull model: the Bluetooth task asks for PCM, we decode just in time.
// A2DP runs at 44.1 kHz stereo: mono files are upmixed, other sample rates
// play at the wrong pitch (logged as a warning).
#pragma once
#include "config.h"

#if FEATURE_AUDIO_BT
#include "storage.h"

namespace audio {

bool begin(const char* sinkName = BT_SINK_NAME);  // starts BT, connects in the background
bool connected();

bool open(const storage::TrackInfo& track);  // loads a track, paused at the start
void pump();  // call every loop() — decodes compressed MP3 into the PCM ring buffer
void play();
void pause();
void toggle();
bool isPlaying();
bool finished();  // end of file reached

void setVolume(uint8_t percent);  // 0..100
uint8_t volume();

void seekRelativeMs(int32_t deltaMs);
uint32_t positionMs();
uint32_t durationMs();
size_t   pcmFill();      // bytes currently in the decoded PCM ring buffer
uint32_t pcmCbCount();  // how many times the BT data callback was called (since last open)
bool     decoderReady(); // false if mp3.begin() failed (OOM)

// AVRCP pass-through commands forwarded from the headphone's touch controls.
// Polled from the main loop; returns None if nothing is pending.
enum class AvrcCmd : uint8_t { None, Toggle, Next, Prev, VolUp, VolDown };
AvrcCmd pollAvrc();

}  // namespace audio
#endif
