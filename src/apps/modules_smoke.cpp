#include "modules_smoke.h"

#include <Arduino.h>
#include <CalibStore.h>
#include "config.h"

#if APP_MODE == APP_MODULES
#include "hw.h"
#include "EpdSSD1680.h"

#if FEATURE_BATTERY
#include "modules/battery.h"
#endif
#if FEATURE_BUTTONS
#include "modules/buttons.h"
#endif
#if FEATURE_SD
#include "modules/storage.h"
#endif
#if FEATURE_AUDIO_BT
#include "modules/audio_bt.h"
#endif
#if FEATURE_ALBUM_ART
#include "modules/album_art.h"
#endif
#if FEATURE_UI
#include "modules/ui_nowplaying.h"
#endif

using namespace epdgrey;

namespace modsmoke {
namespace {

// ---- Play order (always shuffle) ----
static uint16_t order[MUSIC_MAX_TRACKS];
static size_t   orderLen = 0;
static size_t   orderPos = 0;

void buildOrder() {
  orderLen = storage::count();
  for (size_t i = 0; i < orderLen; i++) order[i] = uint16_t(i);
  for (size_t i = orderLen - 1; i > 0; i--) {
    size_t j = esp_random() % (i + 1);
    uint16_t t = order[i]; order[i] = order[j]; order[j] = t;
  }
  orderPos = 0;
  Serial.printf("[player] %u tracks shuffled\n", (unsigned)orderLen);
}

// ---- Track state ----
static storage::TrackInfo nowInfo;
static bool btWas = false;    // last known BT connected state
static bool wasPlaying = false;  // last known playing state

// ---- Display helpers ----

static bool firstBoot = true;

static void bootMsg(const char* line) {
  canvas.setRotation(display.config().rotation);
  canvas.fillScreen(GREY_WHITE);
  canvas.setFont(nullptr);
  canvas.setTextSize(1);
  canvas.setTextColor(GREY_BLACK);
  canvas.setCursor(4, 4);
  canvas.print("T5 MP3");
  canvas.drawFastHLine(0, 14, canvas.width(), GREY_DARK);
  canvas.setCursor(4, 20);
  canvas.print(line);
  if (firstBoot) {
    display.showGrey(canvas);  // full refresh clears previous artwork
    firstBoot = false;
  } else {
    display.showFast(canvas);
  }
}

// Full 4-grey refresh — called on track change.
// Artwork on left half, title/artist/battery/icons on right half.
static void fullRefresh() {
  canvas.setRotation(display.config().rotation);
  canvas.fillScreen(GREY_WHITE);

#if FEATURE_ALBUM_ART && FEATURE_SD
  albumart::draw(nowInfo, canvas, 0, 0, ui::ART_SIZE, display.config().luma);
#endif

#if FEATURE_UI && FEATURE_SD
  ui::NowPlaying np;
  np.title   = nowInfo.title;
  np.artist  = nowInfo.artist;
  np.playing = audio::isPlaying();
#if FEATURE_BATTERY
  np.batteryPercent = battery::percent();
#endif
#if FEATURE_AUDIO_BT
  np.btConnected = audio::connected();
#endif
  ui::drawPanel(canvas, np);
#endif

  display.showGrey(canvas);
  btWas      = audio::connected();
  wasPlaying = audio::isPlaying();
}

// Fast differential refresh — only for play/pause icon or BT indicator change.
// Does NOT reload artwork or title; just redraws the right panel into the
// existing canvas and updates only the changed pixels on screen.
static void statusRefresh() {
#if FEATURE_UI && FEATURE_SD
  ui::NowPlaying np;
  np.title   = nowInfo.title;
  np.artist  = nowInfo.artist;
  np.playing = audio::isPlaying();
#if FEATURE_BATTERY
  np.batteryPercent = battery::percent();
#endif
#if FEATURE_AUDIO_BT
  np.btConnected = audio::connected();
#endif
  ui::drawPanel(canvas, np);
  display.showFast(canvas);
  btWas      = np.btConnected;
  wasPlaying = np.playing;
#endif
}

// ---- Track loading ----

static void loadTrack(size_t idx) {
#if FEATURE_SD && FEATURE_AUDIO_BT
  storage::readInfo(idx, nowInfo);
  Serial.printf("[player] track %u: %s / %s\n",
                (unsigned)idx, nowInfo.title.c_str(), nowInfo.artist.c_str());
  audio::open(nowInfo);
  audio::play();
  fullRefresh();
#endif
}

static void nextTrack() {
  if (!orderLen) return;
  orderPos = (orderPos + 1) % orderLen;
  loadTrack(order[orderPos]);
}

static void prevTrack() {
  if (!orderLen) return;
  // If >3s in, restart; otherwise go to previous.
  if (audio::positionMs() > 3000) {
    loadTrack(order[orderPos]);
  } else {
    orderPos = (orderPos + orderLen - 1) % orderLen;
    loadTrack(order[orderPos]);
  }
}

}  // namespace

// ---- setup ----

void setup() {
  Serial.begin(115200);
  delay(300);

  GreyConfig cfg;
  cfg.rotation = DISPLAY_ROTATION;
  cfg.spiMHz   = DISPLAY_SPI_MHZ;
  CalibStore::load(cfg);
  cfg.cleanBeforeGrey = true;
  display.begin(cfg);

  // Let the RTOS yield while display is busy — the pump task fills the ring.
  EpdSSD1680::setBusyYield([]() { vTaskDelay(1); });

#if FEATURE_BATTERY
  battery::begin();
#endif
#if FEATURE_BUTTONS
  buttons::begin();
#endif

  bootMsg("Mounting SD...");

#if FEATURE_SD
  if (!storage::begin()) {
    bootMsg("No SD card — insert and reset");
    return;
  }
  bootMsg("Reading ledger...");
  storage::scan(MUSIC_ROOT);
  buildOrder();
  Serial.printf("[sd] %u tracks\n", (unsigned)storage::count());
#endif

#if FEATURE_AUDIO_BT
  bootMsg("Connecting BT...");
  audio::begin();
#endif

  if (orderLen > 0) {
    loadTrack(order[0]);
  }
}

// ---- loop ----

void loop() {
#if FEATURE_BUTTONS
  buttons::Event ev;
  while (buttons::poll(ev)) {
    using buttons::Id; using buttons::Kind;
    switch (ev.id) {
      case Id::Play:
        if (ev.kind == Kind::Short) {
          audio::toggle();
          statusRefresh();
        }
        if (ev.kind == Kind::Long) {
          display.hibernate();
          buttons::enableWakeup();
          esp_deep_sleep_start();
        }
        break;
      case Id::Next:
        if (ev.kind == Kind::Short) nextTrack();
        else { audio::seekRelativeMs(10000); statusRefresh(); }
        break;
      case Id::Prev:
        if (ev.kind == Kind::Short) prevTrack();
        else { audio::seekRelativeMs(-10000); statusRefresh(); }
        break;
      case Id::VolUp:
        audio::setVolume(audio::volume() + VOLUME_STEP);
        break;
      case Id::VolDown:
        audio::setVolume(audio::volume() > VOLUME_STEP ? audio::volume() - VOLUME_STEP : 0);
        break;
      default: break;
    }
  }
#endif

#if FEATURE_AUDIO_BT
  // AVRCP commands from XM4 touch controls.
  auto cmd = audio::pollAvrc();
  switch (cmd) {
    case audio::AvrcCmd::Toggle:  audio::toggle(); statusRefresh(); break;
    case audio::AvrcCmd::Next:    nextTrack(); break;
    case audio::AvrcCmd::Prev:    prevTrack(); break;
    case audio::AvrcCmd::VolUp:   audio::setVolume(audio::volume() + VOLUME_STEP); break;
    case audio::AvrcCmd::VolDown: audio::setVolume(audio::volume() > VOLUME_STEP ? audio::volume() - VOLUME_STEP : 0); break;
    default: break;
  }

  // Auto-advance on track end.
  if (audio::finished()) {
    nextTrack();
    return;
  }

  // Partial refresh when BT connect/disconnect or play state changes.
  bool btNow      = audio::connected();
  bool playNow    = audio::isPlaying();
  if (btNow != btWas || playNow != wasPlaying) {
    statusRefresh();
  }
#endif

  delay(50);
}

}  // namespace modsmoke
#endif  // APP_MODE == APP_MODULES
