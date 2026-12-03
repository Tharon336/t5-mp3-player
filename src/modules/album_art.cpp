#include "album_art.h"

#if FEATURE_ALBUM_ART
#include <JPEGDEC.h>
#include <SD.h>

using namespace epdgrey;

namespace albumart {
namespace {

// ---- .t5a reader (pre-dithered, no JPEG decode needed) ---------------------

bool drawT5a(const String& mp3path, GreyCanvas& canvas, int x, int y, int size) {
  int dot = mp3path.lastIndexOf('.');
  if (dot < 0) return false;
  String t5aPath = mp3path.substring(0, dot) + ".t5a";

  File f = SD.open(t5aPath, FILE_READ);
  if (!f) return false;

  uint8_t hdr[12];
  if (f.read(hdr, 12) < 12 || memcmp(hdr, "T5A1", 4) != 0) { f.close(); return false; }

  uint16_t w   = uint16_t(hdr[4]) | (uint16_t(hdr[5]) << 8);
  uint16_t h   = uint16_t(hdr[6]) | (uint16_t(hdr[7]) << 8);
  uint8_t  bpp = hdr[9];
  if (bpp != 2) { f.close(); return false; }

  int rowBytes = (int(w) * bpp + 7) / 8;  // 32 for 125 px @ 2 bpp
  uint8_t row[64];
  int drawW = int(w) < size ? int(w) : size;
  int drawH = int(h) < size ? int(h) : size;

  for (int ry = 0; ry < int(h); ry++) {
    if (f.read(row, rowBytes) < rowBytes) break;
    if (ry >= drawH) continue;
    for (int px = 0; px < drawW; px++) {
      // 2 bpp, MSB first: pixel px occupies bits [(6-(px%4)*2) : (7-(px%4)*2)] of row[px/4]
      uint8_t pxval = (row[px / 4] >> (6 - (px % 4) * 2)) & 0x03;
      canvas.drawPixel(x + px, y + ry, pxval);  // 0=GREY_WHITE … 3=GREY_BLACK
    }
  }
  f.close();
  return true;
}

// ---- JPEG fallback ---------------------------------------------------------

struct Source { File file; uint32_t base; uint32_t size; };
struct Target { uint16_t* sum; uint8_t* cnt; int size; int cropX, cropY, crop; };

int32_t onRead(JPEGFILE* h, uint8_t* buf, int32_t len) {
  Source* s = (Source*)h->fHandle;
  uint32_t pos = s->file.position() - s->base;
  if (pos >= s->size) return 0;
  if (uint32_t(len) > s->size - pos) len = s->size - pos;
  return s->file.read(buf, len);
}
int32_t onSeek(JPEGFILE* h, int32_t position) {
  Source* s = (Source*)h->fHandle;
  return s->file.seek(s->base + position) ? position : -1;
}
void onClose(void*) {}
int onDraw(JPEGDRAW* d) {
  Target* t = (Target*)d->pUser;
  const uint8_t* px = (const uint8_t*)d->pPixels;
  for (int j = 0; j < d->iHeight; j++) {
    int sy = d->y + j - t->cropY;
    if (sy < 0 || sy >= t->crop) continue;
    int oy = sy * t->size / t->crop;
    for (int i = 0; i < d->iWidthUsed; i++) {
      int sx = d->x + i - t->cropX;
      if (sx < 0 || sx >= t->crop) continue;
      int ox = sx * t->size / t->crop;
      int o = oy * t->size + ox;
      t->sum[o] += px[j * d->iWidth + i];
      if (t->cnt[o] < 255) t->cnt[o]++;
    }
  }
  return 1;
}

bool decodeJpeg(const storage::TrackInfo& track, uint8_t* out, int size) {
  if (!track.artOffset || !track.artSize || !track.artIsJpeg) return false;
  Source src{SD.open(track.path, FILE_READ), track.artOffset, track.artSize};
  if (!src.file) return false;
  src.file.seek(src.base);
  JPEGDEC* jpeg = new (std::nothrow) JPEGDEC();
  uint16_t* sum = (uint16_t*)calloc(size * size, sizeof(uint16_t));
  uint8_t*  cnt = (uint8_t*) calloc(size * size, 1);
  bool ok = false;
  if (jpeg && sum && cnt && jpeg->open(&src, int(src.size), onClose, onRead, onSeek, onDraw)) {
    int w = jpeg->getWidth(), h = jpeg->getHeight();
    int shortSide = w < h ? w : h, scale = 1, opt = 0;
    while (scale < 8 && shortSide / (scale * 2) >= size) scale *= 2;
    if (scale == 2) opt = JPEG_SCALE_HALF;
    if (scale == 4) opt = JPEG_SCALE_QUARTER;
    if (scale == 8) opt = JPEG_SCALE_EIGHTH;
    int sw = w / scale, sh = h / scale;
    Target t{sum, cnt, size, 0, 0, 0};
    t.crop = sw < sh ? sw : sh;
    t.cropX = (sw - t.crop) / 2;
    t.cropY = (sh - t.crop) / 2;
    jpeg->setPixelType(EIGHT_BIT_GRAYSCALE);
    jpeg->setUserPointer(&t);
    ok = jpeg->decode(0, 0, opt) == 1;
    jpeg->close();
    if (!ok) log_w("cover decode failed (err %d)", jpeg->getLastError());
    if (ok) {
      for (int i = 0; i < size * size; i++) out[i] = cnt[i] ? uint8_t(sum[i] / cnt[i]) : 255;
      for (int yy = 0; yy < size; yy++)
        for (int xx = 0; xx < size; xx++) {
          int o = yy * size + xx;
          if (cnt[o]) continue;
          if (xx > 0) out[o] = out[o - 1];
          else if (yy > 0) out[o] = out[o - size];
        }
    }
  }
  src.file.close();
  free(sum); free(cnt); delete jpeg;
  return ok;
}

}  // namespace

bool draw(const storage::TrackInfo& track, GreyCanvas& canvas, int x, int y, int size,
          const LumaTable& luma, DitherMode mode) {
  // Fast path: pre-dithered .t5a file (always present for tracks prepared with t5prep.py)
  if (drawT5a(track.path, canvas, x, y, size)) return true;

  // Slow fallback: decode embedded JPEG from the MP3 ID3 tag
  uint8_t* buf = (uint8_t*)malloc(size * size);
  bool ok = buf && decodeJpeg(track, buf, size);
  if (ok)
    drawLumaImage(canvas, buf, size, size, x, y, mode, luma);
  else
    drawPlaceholder(canvas, x, y, size);
  free(buf);
  return ok;
}

void drawPlaceholder(GreyCanvas& c, int x, int y, int size) {
  c.fillRect(x, y, size, size, GREY_LIGHT);
  c.drawRect(x, y, size, size, GREY_DARK);
  int cx = x + size / 2, cy = y + size / 2, r = size / 10;
  c.fillCircle(cx - r, cy + size / 6, r, GREY_BLACK);
  c.fillRect(cx - 1, cy - size / 4, 3, size / 4 + size / 6, GREY_BLACK);
  c.fillTriangle(cx + 1, cy - size / 4, cx + size / 6, cy - size / 6, cx + 1, cy - size / 8, GREY_BLACK);
}

}  // namespace albumart
#endif
