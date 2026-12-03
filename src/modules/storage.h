// microSD (HSPI): finds MP3 files, reads ID3 tags (title/artist/album/cover
// position) and MP3 timing (duration from Xing/Info header or bitrate).
// OFF until FEATURE_SD = 1.
#pragma once
#include "config.h"

#if FEATURE_SD
#include <Arduino.h>
#include <FS.h>
#include <SD.h>
#include <vector>

namespace storage {

struct TrackInfo {
  String path;
  String title;   // UTF-8 from ID3, falls back to the file name
  String artist;
  String album;
  uint32_t fileSize = 0;
  uint32_t audioOffset = 0;  // first byte after the ID3v2 tag
  uint32_t artOffset = 0;    // embedded cover (APIC/PIC) data, 0 = none
  uint32_t artSize = 0;
  bool artIsJpeg = false;
  uint32_t durationMs = 0;
  uint16_t bitrateKbps = 0;
  uint32_t sampleRate = 0;
  uint8_t channels = 0;
  bool vbr = false;
};

typedef void (*ScanProgressCb)(size_t found);

bool begin();                       // mounts the card
bool mounted();
size_t scan(const char* root = MUSIC_ROOT, ScanProgressCb cb = nullptr);  // fills the playlist
size_t count();
const String& path(size_t index);
bool readInfo(size_t index, TrackInfo& out);  // opens the file and parses tags + header
String asciiFold(const String& utf8);         // "Ștefan Bănică" -> "Stefan Banica" for GFX fonts

}  // namespace storage
#endif
