# CLAUDE.md — T5 MP3 player

Context for Claude Code. Full background (hardware, decisions, research, wiring): `docs/T5_CONTEXT.md`. Code docs: `README.md`.

## The user
- Soare Andrei, telecom student (UPT Timișoara). Writes casual Romanian, often from his phone; **reply in Romanian**, short and direct.
- Uses **PlatformIO** (not Arduino IDE) on a MacBook Pro M4 Pro (macOS).

## Hardware
- LilyGO **T5 V2.3.1 2.13"**, panel **DEPG0213BN** (SSD1680, 122×250, officially black/white only), original **ESP32** (classic BT → A2DP to headphones), CP2104 USB-UART, TP4054 charger (~500 mA), 500 mAh LiPo.
- All pins live in `include/config.h` (single source of truth). EPD: SCK18 MOSI23 CS5 DC17 RST16 BUSY4. SD (HSPI): 14/2/15/13. Button GPIO39 (board pull-up). LED GPIO19. VBAT ADC GPIO35 (÷2).
- Planned external buttons to GND: NEXT 32, PREV 33, VOL+ 25, VOL− 26, MENU 27. Never use GPIO0/12 for anything pulled at boot.
- **Never suggest powering/charging through the header "5V" pin**: the charger is on VBUS before diode D13, and Q2 (SI2307) connects VBAT to the 5V rail when VBUS is absent, so 5 V there would back-feed the LiPo. USB-C mod must go to the micro-USB VBUS/D+/D−/GND pads (+5.1 kΩ on each CC).

## Project state (Dec 2026)
- Phase 1 = **display calibration**. Only `env:greycal` (default) and `env:fpstest` are meant to be flashed.
- Player modules in `src/modules/` (battery, buttons, storage/ID3, audio_bt, album_art, ui_nowplaying) are written but **disabled** via `FEATURE_*` = 0 in `config.h`. `env:modules` turns them all on only to compile / smoke-test. The user wants them wired into `main.cpp` **after** the grey calibration is done; don't enable them in the default env before that.
- Everything compiled with Arduino-ESP32 2.0.17 (= `espressif32@6.12.0`) via arduino-cli; **never run on hardware yet** and `pio run` itself was not tried. Expect first-flash issues; ask for serial logs / photos of the panel.
- Battery shows **percent text only** in a corner (no icon); calibrate `BATT_CAL`/`BATT_PROFILE` once the final cell is chosen.

## Commands
```bash
pio run -e greycal -t upload -t monitor   # calibration (serial: h = help, save, dump)
pio run -e fpstest -t upload -t monitor   # FPS + ghosting sweep
pio run -e modules                        # compile check of all player modules
tools/hostsim/run.sh                      # render pages/scenes/UI to PNG on the Mac (needs a prior pio build for Adafruit GFX)
```

## Code map
- `lib/EpdGrey/` own SSD1680 driver: `Lut.*` (parametric 4-grey LUT = Good Display/GxEPD2_4G defaults byte-for-byte, fast differential LUT, 7-level nudge LUT, Waveshare Gray4), `EpdSSD1680.*` (low level), `GreyCanvas.*` (Adafruit_GFX, 2 bit planes → RAM 0x24 low / 0x26 high), `Dither.*`, `GreyDisplay.*` (showGrey / showGrey7 / showFast / clean), `CalibStore.h` (NVS).
- Grey level encoding: 0 white, 1 light, 2 dark, 3 black; LUT row index = bit(0x26)*2 + bit(0x24). VSH1 darkens, VSL lightens.
- `src/apps/` grey_calib, fps_test, modules_smoke (draft player loop), patterns, serial_cmd, simple_button.
- Core 2.0.17 compiles as gnu++11: no aggregate init with default member initializers, etc.

## Conventions
- Keep waveforms DC-balanced for the grey LUT (group 0 is the inverse of group 2 — `buildGreyLut` does this by construction).
- Don't change voltage registers beyond the known sets (`gd`, `ws`, `otp`).
- After code changes: build all three envs, and run `tools/hostsim/run.sh` when drawing code changes.
