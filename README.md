# T5 MP3 player (LilyGO T5 V2.3.1, 2.13" DEPG0213BN)

> Tot contextul (placa, grayscale, audio, baterie, mod-ul USB-C, ce urmează): **`docs/T5_CONTEXT.md`**. Pentru Claude Code: `CLAUDE.md`. Simulator pe Mac, fără placă: `tools/hostsim/run.sh`.

Proiect PlatformIO. Momentan rulează doar uneltele pentru display:

| env | ce face | stare |
|---|---|---|
| `greycal` (default) | calibrare grayscale pe panoul tău | **activ** |
| `fpstest` | test FPS pe refresh rapid + cât ghosting se adună | **activ** |
| `modules` | toate modulele playerului pornite (SD, ID3, copertă, BT, butoane, baterie, UI) | pentru mai târziu, doar ca să verificăm că se compilează |

```
pio run -e greycal -t upload -t monitor
pio run -e fpstest -t upload -t monitor
```

Toate trei se compilează pe Arduino-ESP32 2.0.17 (același core ca `espressif32@6.12.0`): greycal ≈ 305 KB, fpstest ≈ 299 KB, modules ≈ 1,48 MB (de aceea `huge_app.csv`). **Pe placă nu au rulat încă**, deci primul flash e și primul test real.

---

## 1. Calibrarea grayscale (`greycal`)

Driverul e scris de la zero în `lib/EpdGrey`, ca să poți modifica waveform-ul (LUT-ul) în timp ce rulează, din serial. Valorile implicite reproduc exact LUT-ul Good Display / GxEPD2_4G pentru GDEY0213B74, adică setup-ul cu care cineva a scos 4 nuanțe pe un DEPG0213BN.

**Pagini** (butonul de pe placă, GPIO39: apăsare scurtă = pagina următoare, ținut apăsat = redesenare):

0. **bars**: 4 bare pure (alb, gri deschis, gri închis, negru), o rampă în 16 trepte și parametrii curenți
1. **photo**: o sferă procedurală pe post de copertă, rampe cu 3 tipuri de dithering și text gri
2. **7-level**: experiment cu 7 nuanțe: refresh în 4 nuanțe, apoi o a doua trecere scurtă care închide puțin pixelii „impari”
3. **ghost**: tablă de șah cu toate tranzițiile între niveluri; la fiecare redesenare se mută, ca să vezi ghostingul

**Ce urmărești:** pe pagina 0, cele 4 bare să fie clar diferite și cu pași cam egali între ele, iar rampa să arate lin.

**Cum reglezi** (scrii comanda în monitor + Enter; `h` = help):

```
l 4      gri deschis mai închis   (cadre VSH1 pentru nivelul 1, implicit 3)
d +1     gri închis mai închis    (implicit 8)
b 25     negru                     w 10  alb
s 20     durata shake-ului         k 3   repetări shake
fr 2     frame rate (valoare brută)
volt otp folosește tensiunile din OTP-ul panoului tău (implicit: gd)
preset ws  LUT-ul fix Waveshare Gray4, ca să compari
clean off  fără refresh alb înainte (vezi ghostingul real)
border 05  dacă apare o ramă în jurul imaginii
```

LUT-ul generat rămâne echilibrat DC (grupul 0 e inversul grupului 2), orice valori ai pune la `l/d/b/w`. Așa că poți experimenta liniștit cu cadrele. Tensiunile sunt altă poveste: există doar trei seturi cunoscute (`gd`, `ws`, `otp`) și nu se pot regla liber.

Când îți place cum arată:

```
save     salvează în NVS; playerul o va încărca singur
dump     afișează LUT-ul ca array C, ca să-l ai și în cod
```

Opțional, dacă la final griurile nu ies egal distanțate, poți face o poză și estima luminozitatea reală a fiecărei bare, apoi `luma 255 190 95 0`. Dithering-ul se adaptează la valorile astea.

## 2. Testul FPS / ghosting (`fpstest`)

La pornire rulează singur un sweep: pentru fiecare N din {2, 3, 4, 5, 6, 8, 10, 15} (cadre de drive ale waveform-ului rapid b/w) animează 40 de cadre **fără niciun full refresh**. Apoi desenează alb cu același waveform și ține ecranul 5 s. Ce rămâne pe ecran e ghostingul adunat. **Fă poză la fiecare ecran „GHOST”.** La final, în serial apare un tabel cu N, timpul de BUSY, timpul SPI, timpul per cadru și FPS.

- buton scurt = sweep din nou, ținut = scena următoare (`bounce`, `player-ui` cu titlu care derulează + progress bar, `flip` = cel mai rău caz)
- `live` = rulează până apeși ceva, `n 4`, `re 2` (reinforce: mai puțin drift, dar mai lent), `full 50` (curățare la fiecare 50 de cadre), `calib` (ia tensiunile salvate din calibrare)

Ca reper: LUT-ul de grayscale are ~262 de cadre și durează ~5,5 s, deci la `fr 2` un cadru e cam 20 ms. Cu N=4 ar trebui să ajungi la vreo 8–10 FPS teoretic, minus timpul de SPI. Cifrele reale le vezi în tabel.

## 3. Modulele playerului (scrise, dar oprite)

Sunt în `src/modules`, fiecare sub un `#if FEATURE_X` din `include/config.h` (toate pe 0):

| modul | ce face |
|---|---|
| `battery` | „87%” într-un colț, fără iconiță; GPIO35, divizor 1:2, curbe LiPo / 18650 / custom, netezire + histerezis ca să nu pâlpâie |
| `buttons` | play/pause (GPIO39 de pe placă), next 32, prev 33, vol+ 25, vol- 26, menu 27; scurt / lung / repetare la ținut apăsat; trezire din deep sleep pe PLAY |
| `storage` | SD pe HSPI (14/2/15/13), scanare recursivă, ID3v2.2/2.3/2.4 (titlu, artist, album, poziția copertei), durata din header-ul Xing/Info sau din bitrate, diacritice românești → ASCII pentru font |
| `audio_bt` | MP3 de pe SD → decoder Helix → A2DP spre căști (BT clasic, pe care ESP32-ul original îl are); play/pause, volum, seek, upmix mono → stereo |
| `album_art` | coperta JPEG din tag → grayscale, crop pătrat 122×122, apoi dithering în 4 nuanțe cu luma calibrată; dacă nu există copertă, desenează un placeholder |
| `ui_nowplaying` | coperta în stânga; în dreapta titlu, artist, album, progres, timp, play state, volum, baterie |

Planul de refresh: la piesă nouă, refresh grayscale complet. Cât rulează, refresh rapid b/w doar pe panoul din dreapta. `GreyDisplay::showFast` lasă coperta neatinsă, pentru că pixelii care nu se schimbă primesc 0 V.

**Butoane externe:** fiecare între GPIO și GND (pull-up intern). Am evitat GPIO0 și GPIO12 (strapping la boot) și 34/36 (n-au pull-up).

**Bateria** o calibrăm după ce o alegi: `BATT_PROFILE` și `BATT_CAL` în `config.h`, iar `battery::printCalibration()` afișează mV și % ca să compari cu un multimetru.

## Structură

```
include/config.h          pini, flag-uri, setări
lib/EpdGrey/              driver SSD1680 + LUT parametric + canvas 2-bit + dithering + salvare NVS
src/main.cpp              alege aplicația după APP_MODE
src/apps/grey_calib.*     calibrarea
src/apps/fps_test.*       testul FPS
src/apps/modules_smoke.*  primul draft de player, doar pentru env:modules
src/modules/*             modulele playerului (oprite)
```

## Limitări cunoscute

- LilyGO zice oficial că DEPG0213BN e doar alb-negru. Griurile vin dintr-un waveform custom și pot varia cu temperatura și de la un panou la altul.
- Trecerea a doua pentru 7 nuanțe și waveform-ul rapid nu sunt echilibrate DC (ca orice refresh parțial rapid). Fă un `clear` din când în când; playerul oricum face refresh complet la fiecare piesă.
- A2DP merge doar la 44,1 kHz: un MP3 la 48 kHz se aude cu pitch greșit (se scrie un warning în log). Copertele progressive JPEG și PNG nu sunt suportate, apare placeholder-ul.
