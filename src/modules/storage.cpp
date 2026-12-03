#include "storage.h"

#if FEATURE_SD
#include <SPI.h>
#include <algorithm>

namespace storage {
namespace {

SPIClass sdSpi(HSPI);
bool isMounted = false;
std::vector<String> tracks;
const String EMPTY;
ScanProgressCb scanCb = nullptr;

bool hasMp3Ext(const String& name) {
  String n = name;
  n.toLowerCase();
  return n.endsWith(".mp3");
}

void scanDir(fs::FS& fs, const char* dirPath, uint8_t depth) {
  if (tracks.size() >= MUSIC_MAX_TRACKS) return;
  Serial.printf("SD: open '%s'...\n", dirPath);
  File dir = fs.open(dirPath);
  Serial.printf("SD: open '%s' %s\n", dirPath, (bool)dir ? "OK" : "FAIL");
  if (!dir || !dir.isDirectory()) return;
  int n = 0;
  File f = dir.openNextFile();
  while (f && tracks.size() < MUSIC_MAX_TRACKS) {
    n++;
    if (n % 20 == 0) Serial.printf("SD:  ... %d entries so far\n", n);
    String p = f.path();
    String base = p.substring(p.lastIndexOf('/') + 1);
    if (!base.startsWith(".")) {  // skip macOS "._" files and hidden folders
      if (f.isDirectory()) {
        if (depth < MUSIC_MAX_DEPTH) scanDir(fs, p.c_str(), depth + 1);
      } else if (hasMp3Ext(base)) {
        tracks.push_back(p);
        if (scanCb && tracks.size() % 20 == 0) scanCb(tracks.size());
      }
    }
    f = dir.openNextFile();
  }
  Serial.printf("SD: done '%s' %d entries, %u mp3\n", dirPath, n, (unsigned)tracks.size());
}

// ---- small helpers for tag parsing ----
uint32_t be32(const uint8_t* b) { return (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | b[3]; }
uint32_t be24(const uint8_t* b) { return (uint32_t(b[0]) << 16) | (uint32_t(b[1]) << 8) | b[2]; }
uint32_t syncsafe(const uint8_t* b) {
  return (uint32_t(b[0] & 0x7F) << 21) | (uint32_t(b[1] & 0x7F) << 14) | (uint32_t(b[2] & 0x7F) << 7) | (b[3] & 0x7F);
}

void appendUtf8(String& s, uint32_t cp) {
  if (cp < 0x80) {
    s += char(cp);
  } else if (cp < 0x800) {
    s += char(0xC0 | (cp >> 6));
    s += char(0x80 | (cp & 0x3F));
  } else {
    s += char(0xE0 | (cp >> 12));
    s += char(0x80 | ((cp >> 6) & 0x3F));
    s += char(0x80 | (cp & 0x3F));
  }
}

// ID3 text frame payload -> UTF-8 (encoding byte first)
String decodeText(const uint8_t* p, size_t len) {
  String out;
  if (len < 1) return out;
  uint8_t enc = p[0];
  p++;
  len--;
  if (enc == 0 || enc == 3) {  // ISO-8859-1 or UTF-8
    for (size_t i = 0; i < len && p[i]; i++) {
      if (enc == 3 || p[i] < 0x80) out += char(p[i]);
      else appendUtf8(out, p[i]);
    }
  } else {  // 1 = UTF-16 with BOM, 2 = UTF-16BE
    bool bigEndian = (enc == 2);
    size_t i = 0;
    if (enc == 1 && len >= 2) {
      if (p[0] == 0xFF && p[1] == 0xFE) { bigEndian = false; i = 2; }
      else if (p[0] == 0xFE && p[1] == 0xFF) { bigEndian = true; i = 2; }
    }
    for (; i + 1 < len; i += 2) {
      uint16_t u = bigEndian ? (p[i] << 8 | p[i + 1]) : (p[i + 1] << 8 | p[i]);
      if (u == 0) break;
      if (u >= 0xD800 && u <= 0xDFFF) { out += '?'; i += 2; continue; }  // skip surrogate pairs (emoji)
      appendUtf8(out, u);
    }
  }
  out.trim();
  return out;
}

// Finds where the picture bytes start inside an APIC/PIC payload.
bool locatePicture(File& f, uint32_t payloadPos, uint32_t payloadLen, bool v22, TrackInfo& t) {
  uint8_t head[96];
  size_t n = std::min<size_t>(sizeof(head), payloadLen);
  f.seek(payloadPos);
  if (f.read(head, n) != n) return false;
  uint8_t enc = head[0];
  size_t i = 1;
  if (v22) {
    t.artIsJpeg = (memcmp(head + 1, "JPG", 3) == 0);
    i = 4;  // 3-char image format
  } else {
    String mime;
    while (i < n && head[i]) mime += char(head[i++]);
    i++;  // terminator
    mime.toLowerCase();
    t.artIsJpeg = mime.indexOf("jp") >= 0;  // image/jpeg, image/jpg
  }
  i++;  // picture type
  // description, terminated by 0 (or 00 00 for UTF-16)
  bool wide = (enc == 1 || enc == 2);
  while (i + (wide ? 1 : 0) < n) {
    if (!wide && head[i] == 0) { i += 1; break; }
    if (wide && head[i] == 0 && head[i + 1] == 0) { i += 2; break; }
    i += wide ? 2 : 1;
  }
  if (i >= n) return false;
  t.artOffset = payloadPos + i;
  t.artSize = payloadLen - i;
  return true;
}

void parseId3(File& f, TrackInfo& t) {
  uint8_t h[10];
  f.seek(0);
  if (f.read(h, 10) != 10 || memcmp(h, "ID3", 3) != 0) return;
  uint8_t ver = h[3];
  uint32_t tagSize = syncsafe(h + 6);
  bool footer = h[5] & 0x10;
  t.audioOffset = 10 + tagSize + (footer ? 10 : 0);
  uint32_t pos = 10;
  if (h[5] & 0x40) {  // extended header
    uint8_t e[4];
    f.read(e, 4);
    pos += (ver == 4) ? syncsafe(e) : be32(e) + 4;
  }
  const bool v22 = (ver == 2);
  const uint32_t frameHeader = v22 ? 6 : 10;
  const uint32_t end = 10 + tagSize;
  uint8_t fh[10];
  while (pos + frameHeader < end) {
    f.seek(pos);
    if (f.read(fh, frameHeader) != frameHeader || fh[0] == 0) break;  // padding
    char id[5] = {0};
    memcpy(id, fh, v22 ? 3 : 4);
    uint32_t size = v22 ? be24(fh + 3) : (ver == 4 ? syncsafe(fh + 4) : be32(fh + 4));
    uint32_t payload = pos + frameHeader;
    if (size == 0 || payload + size > end) break;
    bool isTitle = !strcmp(id, "TIT2") || !strcmp(id, "TT2");
    bool isArtist = !strcmp(id, "TPE1") || !strcmp(id, "TP1");
    bool isAlbum = !strcmp(id, "TALB") || !strcmp(id, "TAL");
    bool isPic = !strcmp(id, "APIC") || !strcmp(id, "PIC");
    if ((isTitle || isArtist || isAlbum) && size < 512) {
      uint8_t buf[512];
      f.seek(payload);
      size_t got = f.read(buf, size);
      String s = decodeText(buf, got);
      if (isTitle) t.title = s;
      else if (isArtist) t.artist = s;
      else t.album = s;
    } else if (isPic && t.artOffset == 0) {
      locatePicture(f, payload, size, v22, t);
    }
    pos = payload + size;
  }
}

// MPEG audio frame header + Xing/Info for duration
void parseMpeg(File& f, TrackInfo& t) {
  static const uint16_t BR_V1_L3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
  static const uint16_t BR_V2_L3[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
  static const uint32_t SR[3][3] = {{44100, 48000, 32000}, {22050, 24000, 16000}, {11025, 12000, 8000}};
  uint8_t buf[512];
  f.seek(t.audioOffset);
  size_t n = f.read(buf, sizeof(buf));
  for (size_t i = 0; i + 4 < n; i++) {
    if (buf[i] != 0xFF || (buf[i + 1] & 0xE0) != 0xE0) continue;
    uint8_t verBits = (buf[i + 1] >> 3) & 3;  // 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
    uint8_t layer = (buf[i + 1] >> 1) & 3;    // 1 = Layer III
    uint8_t brIdx = buf[i + 2] >> 4, srIdx = (buf[i + 2] >> 2) & 3;
    if (verBits == 1 || layer != 1 || brIdx == 0 || brIdx == 15 || srIdx == 3) continue;
    bool mpeg1 = (verBits == 3);
    int srRow = mpeg1 ? 0 : (verBits == 2 ? 1 : 2);
    t.sampleRate = SR[srRow][srIdx];
    t.bitrateKbps = mpeg1 ? BR_V1_L3[brIdx] : BR_V2_L3[brIdx];
    bool mono = ((buf[i + 3] >> 6) & 3) == 3;
    t.channels = mono ? 1 : 2;
    uint32_t samplesPerFrame = mpeg1 ? 1152 : 576;
    size_t side = mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17);
    size_t x = i + 4 + side;
    uint32_t audioBytes = t.fileSize > t.audioOffset ? t.fileSize - t.audioOffset : 0;
    if (x + 12 < n && (!memcmp(buf + x, "Xing", 4) || !memcmp(buf + x, "Info", 4))) {
      uint32_t flags = be32(buf + x + 4);
      if (flags & 1) {
        uint32_t frames = be32(buf + x + 8);
        t.durationMs = uint32_t(uint64_t(frames) * samplesPerFrame * 1000ULL / t.sampleRate);
        t.vbr = !memcmp(buf + x, "Xing", 4);
        if (t.durationMs) t.bitrateKbps = uint16_t(uint64_t(audioBytes) * 8ULL / t.durationMs);
        return;
      }
    }
    if (t.bitrateKbps) t.durationMs = uint32_t(uint64_t(audioBytes) * 8ULL / t.bitrateKbps);
    return;
  }
}

}  // namespace

bool begin() {
  pinMode(PIN_SD_MISO, INPUT_PULLUP);
  delay(100);
  sdSpi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  // Phase 1: get the card to init at any speed (SDXC can be picky at first)
  static const uint32_t initSpeeds[] = {400000, 1000000, 400000, 1000000};
  for (uint32_t spd : initSpeeds) {
    delay(200);
    SD.end();
    isMounted = SD.begin(PIN_SD_CS, sdSpi, spd);
    Serial.printf("SD: begin @%lukHz -> %d\n", spd / 1000, isMounted);
    if (isMounted) break;
  }
  if (!isMounted) {
    // Last-chance attempt at 4MHz (works for some SDXC cards)
    delay(200);
    SD.end();
    isMounted = SD.begin(PIN_SD_CS, sdSpi, 4000000);
    Serial.printf("SD: begin @4000kHz -> %d\n", isMounted);
    return isMounted;
  }
  // Phase 2: bump to 4MHz — required for real-time audio streaming
  delay(50);
  SD.end();
  if (SD.begin(PIN_SD_CS, sdSpi, 4000000)) {
    Serial.println("SD: running at 4MHz");
  } else {
    // 4MHz failed, try 1MHz as fallback
    delay(100);
    SD.end();
    isMounted = SD.begin(PIN_SD_CS, sdSpi, 1000000);
    Serial.printf("SD: fallback @1000kHz -> %d\n", isMounted);
  }
  return isMounted;
}

bool mounted() { return isMounted; }

size_t scan(const char* root, ScanProgressCb cb) {
  tracks.clear();
  if (!isMounted) return 0;

  // Fast path: read /MUSIC/ledger.txt generated by t5prep.py
  // Format: "NNN|title|artist|seconds" (lines starting with '#' are comments)
  File ledger = SD.open("/MUSIC/ledger.txt", FILE_READ);
  if (ledger) {
    while (ledger.available()) {
      String line = ledger.readStringUntil('\n');
      line.trim();
      if (line.length() == 0 || line[0] == '#') continue;
      int sep = line.indexOf('|');
      if (sep < 1 || sep > 4) continue;
      String num = line.substring(0, sep);
      while (num.length() < 3) num = "0" + num;
      if (tracks.size() < MUSIC_MAX_TRACKS) tracks.push_back("/MUSIC/" + num + ".mp3");
    }
    ledger.close();
    Serial.printf("ledger: %u tracks\n", (unsigned)tracks.size());
    if (cb) cb(tracks.size());
    return tracks.size();
  }

  // Fallback: full directory scan (slow on large cards)
  scanCb = cb;
  if (scanCb) scanCb(0);
  Serial.printf("SD: scanDir %s ...\n", root);
  scanDir(SD, root, 0);
  scanCb = nullptr;
  Serial.printf("SD: scanDir done, %u files\n", (unsigned)tracks.size());
  std::sort(tracks.begin(), tracks.end(), [](const String& a, const String& b) { return a.compareTo(b) < 0; });
  return tracks.size();
}

size_t count() { return tracks.size(); }

const String& path(size_t index) { return index < tracks.size() ? tracks[index] : EMPTY; }

bool readInfo(size_t index, TrackInfo& t) {
  t = TrackInfo();
  if (index >= tracks.size()) return false;
  t.path = tracks[index];
  File f = SD.open(t.path);
  if (!f) return false;
  t.fileSize = f.size();
  parseId3(f, t);
  parseMpeg(f, t);
  f.close();
  if (t.title.length() == 0) {
    String base = t.path.substring(t.path.lastIndexOf('/') + 1);
    int dot = base.lastIndexOf('.');
    t.title = dot > 0 ? base.substring(0, dot) : base;
  }
  return true;
}

String asciiFold(const String& s) {
  String out;
  const char* p = s.c_str();
  while (*p) {
    uint8_t c = uint8_t(*p);
    if (c < 0x80) {
      out += char(c);
      p++;
      continue;
    }
    // decode 2/3-byte UTF-8
    uint32_t cp = 0;
    int extra = (c >= 0xE0) ? 2 : 1;
    cp = (extra == 2) ? (c & 0x0F) : (c & 0x1F);
    p++;
    for (int k = 0; k < extra && *p; k++, p++) cp = (cp << 6) | (uint8_t(*p) & 0x3F);
    char r = '?';
    switch (cp) {
      case 0x0103: case 0x00E2: case 0x00E1: case 0x00E0: case 0x00E4: case 0x00E3: case 0x00E5: r = 'a'; break;
      case 0x0102: case 0x00C2: case 0x00C1: case 0x00C0: case 0x00C4: case 0x00C3: case 0x00C5: r = 'A'; break;
      case 0x00EE: case 0x00ED: case 0x00EC: case 0x00EF: r = 'i'; break;
      case 0x00CE: case 0x00CD: case 0x00CC: case 0x00CF: r = 'I'; break;
      case 0x0219: case 0x015F: case 0x0161: r = 's'; break;
      case 0x0218: case 0x015E: case 0x0160: r = 'S'; break;
      case 0x021B: case 0x0163: r = 't'; break;
      case 0x021A: case 0x0162: r = 'T'; break;
      case 0x00E9: case 0x00E8: case 0x00EA: case 0x00EB: r = 'e'; break;
      case 0x00C9: case 0x00C8: case 0x00CA: case 0x00CB: r = 'E'; break;
      case 0x00F3: case 0x00F2: case 0x00F4: case 0x00F6: case 0x00F5: case 0x0151: r = 'o'; break;
      case 0x00D3: case 0x00D2: case 0x00D4: case 0x00D6: case 0x00D5: case 0x0150: r = 'O'; break;
      case 0x00FA: case 0x00F9: case 0x00FB: case 0x00FC: case 0x0171: r = 'u'; break;
      case 0x00DA: case 0x00D9: case 0x00DB: case 0x00DC: case 0x0170: r = 'U'; break;
      case 0x00E7: r = 'c'; break;
      case 0x00C7: r = 'C'; break;
      case 0x00F1: r = 'n'; break;
      case 0x00D1: r = 'N'; break;
      case 0x2019: case 0x2018: r = '\''; break;
      case 0x201C: case 0x201D: r = '"'; break;
      case 0x2013: case 0x2014: r = '-'; break;
      case 0x00DF: out += "ss"; continue;
      default: break;
    }
    out += r;
  }
  return out;
}

}  // namespace storage
#endif
