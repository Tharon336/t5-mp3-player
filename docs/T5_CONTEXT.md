# T5 MP3 player: tot contextul

Tot ce s-a discutat despre placa LilyGO T5 2.13" și playerul MP3, adunat într-un singur loc, pentru lucrul în Claude Code. Partea despre cod e în `README.md`. Aici sunt hardware-ul, deciziile și ce a rămas de făcut.

Ultima actualizare: 1 decembrie 2026.

---

## 0. Pe scurt

- **Placa:** LilyGO T5 V2.3.1, e-paper 2.13", panoul **DEPG0213BN** (controller SSD1680, 122×250).
- **Scopul:** un MP3 player cu ecran e-paper. Muzica stă pe card microSD și se ascultă pe **căști Bluetooth**, prin A2DP. Merge pentru că T5 are ESP32-ul original, care are Bluetooth clasic. Ca opțiune, se poate adăuga și ieșire pe fir, cu un DAC PCM5102.
- **Prioritate pe ecran:** cât mai multe nuanțe de gri. FPS-ul contează puțin, fiind doar un MP3 player.
- **Stadiul acum:** proiectul PlatformIO e gata. Rulează doar calibrarea grayscale (`greycal`) și testul FPS/ghosting (`fpstest`). Modulele playerului sunt scrise, dar oprite. **Nimic n-a rulat încă pe placă**, doar s-a compilat.
- **Bateria:** LiPo 1S de 500 mAh, care se potrivește în conector și a mai fost folosită. Procentul de baterie se calibrează după ce se alege bateria finală.
- **Mod în lucru:** port USB-C în locul celui micro-USB (modul GroundStudio). Vezi secțiunea 6: **nu** se alimentează prin pinul „5V”.

---

## 1. Placa: LilyGO T5 V2.3.1 2.13"

### Cum am identificat panoul

Panoul l-am aflat din proiectele vechi din `Archive.zip` (folderele `Eink`, `Eink_Battery_V1`, `Eink_BatteryIcon_V1`, `testeBitmap`, `EinkEXPD2`):

- sketch-urile cu vechea bibliotecă GxEPD (fork-ul LilyGO, cu `boards.h`) aveau `#include <GxDEPG0213BN/GxDEPG0213BN.h>`
- în `EinkEXPD2/GxEPD2_HelloWorld/GxEPD2_display_selection_new_style.h`, linia activă era `#define GxEPD2_DRIVER_CLASS GxEPD2_213_BN`

Concluzia: **DEPG0213BN**, 2.13", 122×250, controller **SSD1680**, banda flex marcată FPC-7528B.

### Componente (din schema T5 V2.3, `docs/hardware/T5_V2.3.pdf`)

| ce | detaliu |
|---|---|
| MCU | ESP32 original (D0WDQ6): Wi-Fi + **Bluetooth clasic** + BLE. Fără PSRAM, după specificații; verifică în log-ul de boot |
| USB-serial | **CP2104** |
| încărcător | **TP4054**, rezistența PROG R25 = 2 kΩ, deci curent de încărcare de ~500 mA |
| conector baterie | 2 pini, **1.25 mm** (pe schemă: `2P_1.25mm`) |
| măsurare baterie | divizor 100k/100k (R42/R43) spre **GPIO35** |
| LED-uri | albastru = încărcare (CHRG); verde pe GPIO19 (activ HIGH) |
| butoane | unul pe **GPIO39** (are pull-up pe placă) + RST |
| microSD | SPI separat: SCK 14, MISO 2, MOSI 15, CS 13 |

### Pinii e-paper

| semnal | GPIO |
|---|---|
| SCK | 18 |
| MOSI | 23 |
| CS | 5 |
| DC | 17 |
| RST | 16 |
| BUSY | 4 |

Varianta cu GxEPD2: `GxEPD2_BW<GxEPD2_213_BN, GxEPD2_213_BN::HEIGHT> display(GxEPD2_213_BN(5, 17, 16, 4));`

### Header-ele

- **U12:** IO0, IO12, IO27, IO26, IO25, IO33, IO32, 3V3, IO34, RST, S_VN (39), S_VP (36)
- **U14:** VBAT, 5V, IO13, IO15, IO2, IO14, IO19, IO22, RXD, TXD, IO21, GND, 3V3

Observații:

- 13, 15, 2 și 14 sunt luați de slotul SD; 19 e LED-ul.
- **Nu folosi pentru butoane** GPIO0 și GPIO12 (decid modul de boot) și nici 34, 36, 39 fără rezistență de pull-up externă (n-au pull-up intern).

---

## 2. Grayscale pe DEPG0213BN: ce am aflat

### Răspunsul scurt

**Oficial, panoul are doar 2 niveluri (alb-negru).** LilyGO vinde T5 V2.3.1 în două variante: **DEPG0213BN (Gray: 2)** și **GDEM0213B74 (Gray: 4)**. Tu o ai pe cea cu 2.

> Corecție față de un chat mai vechi: acolo îți spusesem că 4 nuanțe sunt „maximul realist” și că 8 nuanțe merită încercate pentru coperți. Pe panoul tău chiar și 4 nuanțe sunt neoficiale; vin doar dintr-un waveform custom.

### Ce s-a găsit

- **GxEPD2_4G** (ZinggJM) suportă pe SSD1680 la 2.13" doar **GDEY0213B74**. DEPG0213BN nu e în listă.
- **Issue-ul #5 din Xinyuan-LilyGO/LilyGo-T5-Grayscale:** un utilizator (shi-314) cu **exact placa ta (T5 V2.3.1, DEPG0213BN [Q299])** a scos **4 nuanțe** cu GxEPD2_4G folosind clasa pentru B74 și aceiași pini (CS 5, DC 17, RST 16, BUSY 4):
  ```cpp
  GxEPD2_4G_4G<GxEPD2_213_GDEY0213B74, GxEPD2_213_GDEY0213B74::HEIGHT>
    display(GxEPD2_213_GDEY0213B74(SS, 17, 16, 4));
  ```
  I-a rămas o **ramă în jurul ecranului** unde nu se desena nimic. Maintainer-ul LilyGO zice că Q299 e doar alb-negru. Nimeni n-a confirmat o soluție completă.
- În același thread mai apar două LUT-uri, din GxEPD_G4 și dintr-un script Waveshare pentru un panou de 2.9". Ambele scot gri, dar nuanțele diferă de la un panou la altul și adesea nu sunt optime.
- **Fastwave-Eink-Driver** (bootdsc, Apache 2.0): 4 niveluri native pe SSD1683, SSD1677 și SSD1681. SSD1680 nu e în listă, dar există un ghid de portare. SSD1681 e foarte apropiat de SSD1680.
- **SSD1680** permite încărcarea unui LUT scris de MCU, nu doar a celui din OTP. Pe asta se bazează tot proiectul.

### Opțiunile discutate

1. **Dithering** (Floyd–Steinberg sau Atkinson) pe alb-negru: varianta sigură, fără probleme de temperatură.
2. **Schimbi panoul cu un GDEY0213B74:** 4 nuanțe oficial, același SSD1680, aceeași rezoluție, FPC de 24 de pini. LilyGO montează ambele panouri pe aceeași placă, deci ar trebui să fie doar o schimbare pe conector (nu e verificat fizic).
3. **Waveform custom** pe panoul tău. Asta face proiectul: calibrare live din serial.

### Cum funcționează grayscale-ul în proiect (pe scurt)

- Fiecare pixel are 2 biți, scriși în cele două RAM-uri ale controllerului: bitul de jos în `0x24`, cel de sus în `0x26`. Controllerul alege rândul din LUT după cei doi biți (L0 alb, L1 gri deschis, L2 gri închis, L3 negru).
- Waveform-ul are 3 grupuri: (0) inversul impulsului final, pentru echilibru DC; (1) „shake” ca să se curețe pixelii; (2) impulsul final. Fiecare nivel primește un număr diferit de cadre: **W=10, L=3, D=8, B=25** (valorile Good Display). Mai multe cadre VSH1 = pixel mai închis.
- `buildGreyLut()` generează exact LUT-ul Good Display / GxEPD2_4G. Am verificat byte cu byte: identic. Calibrarea înseamnă să reglezi L și D până când nuanțele ies egal distanțate.
- **Tensiuni** (3 variante): `gd` (Good Display, folosite de GxEPD2_4G), `ws` (Waveshare 2.9" V2) sau `otp`. Varianta `otp` încarcă din panou waveform-ul lui original (`0x22 = 0xB1`), care aduce și tensiunile proprii, apoi înlocuiește doar LUT-ul.
- **7 nuanțe (experimental):** după refresh-ul în 4 nuanțe, o a doua trecere scurtă (2 cadre VSH1) închide puțin pixelii marcați. Rezultă W, W+, L, L+, D, D+, B.
- **Refresh rapid b/w (diferențial):** RAM `0x26` = cadrul vechi, `0x24` = cadrul nou. Doar pixelii care se schimbă primesc tensiune, deci coperta gri rămâne neatinsă când se schimbă doar textul.
- Durata: LUT-ul de gri are ~262 de cadre și durează ~5,5 s, deci un cadru e ~20 ms la `fr 2`. Waveform-ul rapid cu N cadre ar trebui să dea teoretic ~1000/(N×20) FPS, minus SPI și overhead.

---

## 3. Proiectul PlatformIO

Detaliile sunt în `README.md`. Rezumat:

| env | ce face |
|---|---|
| `greycal` (default) | 4 pagini: bars, photo, 7-level, ghost; reglaje din serial; `save` scrie în NVS |
| `fpstest` | sweep N = 2, 3, 4, 5, 6, 8, 10, 15 × 40 de cadre, ecran „GHOST” după fiecare, tabel FPS în serial |
| `modules` | toate modulele pornite; doar pentru verificat compilarea / smoke test mai târziu |

**Starea compilării:** compilat cu arduino-cli pe **Arduino-ESP32 2.0.17**, adică același core ca `espressif32@6.12.0` din `platformio.ini`. În mediul meu, registry-ul PlatformIO era blocat, așa că `pio run` propriu-zis **nu** l-am rulat. Pe Mac ar trebui să meargă direct; la primul build se descarcă toolchain-ul.

| env | flash | RAM global |
|---|---|---|
| greycal | ~305 KB | 42 KB |
| fpstest | ~299 KB | 38 KB |
| modules | ~1,48 MB (de aceea `huge_app.csv`) | 67 KB |

Bibliotecile sunt fixate pe commit (git URL), pentru ca build-ul să fie identic cu ce am compilat. Dacă `env:modules` dă erori de LDF în PlatformIO, schimbă `lib_ldf_mode = deep+` în `chain+`.

**Simulator** (`tools/hostsim/run.sh`): rulează codul real de desenare pe Mac și scoate imagini PNG cu paginile de calibrare, scenele FPS și ecranul now-playing. Util ca să verifici layout-ul fără placă.

### Ce să faci pe placă (ordinea)

1. `pio run -e greycal -t upload -t monitor`, apoi uită-te la pagina 0: se văd 4 nuanțe distincte?
   - Dacă nu, încearcă `volt otp`, apoi `preset ws`.
   - Dacă apare ramă: `border 05` sau alte valori.
2. Reglează `l` și `d` până când barele sunt egal distanțate și rampa e lină. Testează și paginile 1, 2 și 3.
3. `save`, apoi `dump` (păstrează LUT-ul afișat).
4. `pio run -e fpstest -t upload -t monitor`: fă poze la ecranele GHOST și salvează tabelul din serial.
5. Cu rezultatele, decidem cum facem refresh-ul în player și abia apoi legăm modulele în `main.cpp`.

---

## 4. Audio: Bluetooth și ieșire pe fir

### De ce T5 e potrivit

- **Doar ESP32-ul original** (inclusiv PICO-D4) are **Bluetooth clasic**, deci poate trimite A2DP spre căști. S3, C3, C5 și C6 au doar BLE; H2 și H4 au BLE + Zigbee/Thread; P4 n-are radio deloc.
- Alternativa pentru plăci S3: un transmițător BT separat, ca **KCX_BT_EMITTER** (estimat la ~20–40 mA), alimentat din ieșirea audio. E mai complicat, iar per total consumul iese cam la fel.

### Pipeline-ul din cod (`src/modules/audio_bt.*`)

MP3 de pe SD → decoder Helix (arduino-libhelix) → `BluetoothA2DPSource` (ESP32-A2DP). În modelul „pull”, task-ul Bluetooth cere PCM și se decodează la cerere. Pauza trimite liniște, ca să nu se deconecteze căștile. Mono se transformă în stereo. A2DP merge la 44,1 kHz; fișierele la 48 kHz se aud cu pitch greșit (apare un warning în log).

### Ieșire pe fir (opțional, nu e în cod)

Pe T5 nu există jack. Soluția discutată e un **modul DAC PCM5102(A)** pe I2S, cu jack de 3,5 mm. Are nevoie de 3 semnale: BCK, LRCK și DIN, plus VIN și GND.

- **Propunere de pini** (de verificat la implementare):
  - BCK = GPIO21, LRCK = GPIO22, DIN = GPIO27
  - butonul MENU se mută de pe 27 pe **GPIO0**. Merge ca buton spre GND; singurul efect e că, ținut apăsat la reset, intră în modul de flash.
- La modulele PCM5102 obișnuite:
  - SCK la GND (folosește PLL-ul intern)
  - FMT pe Low (format I2S)
  - **XSMT pe High** (altfel e pe mute)
  - verifică jumperii de pe spate
- În cod: AudioTools are `I2SStream` cu pini configurabili. Ieșirea s-ar alege din setări (BT sau fir), una singură o dată.

### Plăci alternative discutate (și de ce nu)

| placă | de ce nu |
|---|---|
| M5Stack PaperS3 | ecran frumos de 4.7" cu 16 nuanțe, dar are doar buzzer și e pe S3, deci fără căști BT |
| Waveshare ESP32-S3-ePaper-1.54G | codec ES8311, microfon și difuzor, dar fără jack și pe S3 |
| Ai-Thinker ESP32-Audio-Kit (ESP32-A1S, ES8388) | are jack și ESP32 original, dar e un kit de dezvoltare audio prea complex pentru ce vrei, cu doar ~9 GPIO libere |

**Concluzia:** rămâi pe T5 și adaugi PCM5102 dacă vrei și ieșire pe fir.

---

## 5. Baterie

- **Tip:** LiPo 1S de 3,7 V, conector JST de **1,25 mm** cu 2 pini. Verifică polaritatea la fiecare cablu nou, pentru că nu există un standard unic.
- **Ce ai:** **500 mAh**; se potrivește și a mai fost folosită pe placă.
- **Variantă mai mare:** Sigmanortec, 1000 mAh, 40×30×8 mm, cu protecție, cu fire libere (trebuie sertizat sau lipit conectorul). Prețul nu l-am putut vedea.
  - https://sigmanortec.ro/en/lithium-battery-37v-1000mah
- **Autonomie estimată**, la ~100–130 mA cu streaming BT (estimare brută, de măsurat):
  - 500 mAh ≈ **3,5–4,5 h**
  - 1000 mAh ≈ **7–9 h**
  - pe fir, cu DAC și BT oprit, ar trebui să țină mai mult.
- **Curent de încărcare:** TP4054 cu R25 = 2 kΩ dă ~500 mA. Pentru 500 mAh e 1C, ceea ce majoritatea celulelor acceptă (verifică specificațiile). **Nu pune o celulă mai mică**, de exemplu 400 mAh, fără să mărești R25.
- **Procentul pe ecran:** doar text („87%”) într-un colț, fără iconiță. Cod gata în `src/modules/battery.*`.
  - Măsoară VBAT cu un multimetru și setează `BATT_CAL` în `config.h`.
  - Alege `BATT_PROFILE` (LiPo / 18650 / custom). Pentru curba custom, cel mai bine faci un test de descărcare.
  - Placa nu poate citi starea de încărcare din cod: pinul CHRG merge doar la LED.

---

## 6. Modificarea USB-C (micro-USB → USB-C)

**Modulul:** GroundStudio USB-C Module Rev 2.00, cu pinii CC2, SBU1, D+, D−, CC1, SBU2, VBUS, GND.

### ⚠️ Corecție importantă: nu folosi pinul „5V” de pe header

Din schemă (secțiunea VBUS/VBAT-VIN, vezi `docs/img/schema_alimentare_T5_V2.3.png`):

- **VBUS** (de la micro-USB) intră direct în **TP4054**, deci încărcătorul e alimentat doar din VBUS.
- VBUS trece apoi prin dioda Schottky **D13 (BAT20J)** spre railul **5V**.
- Între **VBAT** și railul **5V** e un P-MOSFET **Q2 (SI2307)** cu gate-ul pe VBUS (R91 10k spre GND). Fără USB, gate-ul e la 0 V, Q2 conduce și bateria alimentează railul 5V.

Ce rezultă:

- 5 V băgați pe pinul „5V” **nu încarcă bateria**, pentru că ocolesc TP4054.
- Dacă bateria e conectată și pe micro-USB nu e nimic, Q2 e deschis și **cei 5 V ar intra direct în baterie, fără control**. Așa ceva nu se face pe un LiPo.

Ce ți s-a spus mai devreme în chatul vocal („leagă VBUS-ul modulului la pinul 5V”) **e greșit pentru încărcare și riscant cu bateria conectată**. Orientarea lui Q2 am dedus-o din pinout-ul standard SI2307 (1 = G, 2 = S, 3 = D). Dacă ai multimetru, verifică.

### Cum se leagă corect (încărcare + date)

Pe pad-urile conectorului micro-USB sau pe traseele imediat lângă el:

| USB-C modul | micro-USB (pin) | merge spre |
|---|---|---|
| VBUS | 1 (VBUS) | TP4054 + D13, exact ca înainte |
| D− | 2 (D−) | CP2104 |
| D+ | 3 (D+) | CP2104 |
| GND | 5 (GND) | GND |
| CC1 | — | **5,1 kΩ separat spre GND** |
| CC2 | — | **încă un 5,1 kΩ separat spre GND** |
| SBU1, SBU2 | — | nelegate |

- **CC:** măsoară cu multimetrul între CC1 și GND, apoi între CC2 și GND. Dacă vezi ~5,1 kΩ, rezistențele sunt deja pe modul; dacă nu, adaugă câte una pe fiecare pin. Nu le lega pe amândouă la o singură rezistență: asta a fost greșeala de la Raspberry Pi 4. Fără ele, încărcătoarele USB-C la USB-C nu dau curent; un cablu USB-A la USB-C merge oricum.
- **D+ / D−:** fire scurte și de lungime egală, una lângă alta. La câțiva centimetri, USB Full Speed (CP2104) nu are nevoie de fire răsucite.
- Dacă lași și micro-USB-ul montat, nu le folosi pe amândouă deodată.

---

## 7. Alte lucruri discutate

- **T-Display S3**, idei de proiecte asemănătoare:
  - telecomandă muzicală pe BLE, care afișează ce cântă iPhone-ul prin Apple Media Service (titlu, artist, butoane)
  - MP3 player pe fir cu copertă color, plus PCM5102 (S3-ul nu poate trimite spre căști BT)
- **Referințe YouTube** trimise pentru proiect, pe care nu le-am putut deschide (rămâne de văzut ce arată):
  - https://youtu.be/XiZmM6hwwAU
  - https://youtu.be/oPbOK90aJEo

---

## 8. De făcut (în ordine)

- [ ] Flash `greycal`: există 4 nuanțe pe panoul tău? Apare ramă?
- [ ] Calibrare: `l`/`d`/`volt`/`preset`, apoi `save` și `dump`
- [ ] `fpstest`: poze la ecranele GHOST + tabelul din serial
- [ ] Decizie de refresh pentru player (cât de des refresh rapid, când curățare)
- [ ] Legat modulele în `main.cpp`: SD → info piesă → copertă → UI → audio BT → butoane → baterie
- [ ] Butoane externe pe 32 / 33 / 25 / 26 / 27, spre GND
- [ ] Mod-ul USB-C, legat pe VBUS-ul micro-USB, **nu** pe pinul 5V
- [ ] Calibrarea bateriei (`BATT_CAL`, profil) după ce alegi celula finală
- [ ] Opțional: DAC PCM5102 pentru jack (pini propuși în secțiunea 4)

---

## Surse

- LilyGO T5 V2.3.1 (variantele de display): https://www.lilygo.cc/products/t5-v2-3-1
- GxEPD2_4G (panouri suportate): https://github.com/ZinggJM/GxEPD2_4G
- Issue-ul cu 4 nuanțe pe DEPG0213BN: https://github.com/Xinyuan-LilyGO/LilyGo-T5-Grayscale/issues/5
- Fastwave-Eink-Driver: https://github.com/bootdsc/Fastwave-Eink-Driver
- Datasheet SSD1680: https://www.crystalfontz.com/controllers/uploaded/SSD1680.pdf
- GDEY0213B74 (4 nuanțe): https://www.buyepaper.com/products/fast-refresh-213-inch-hd-250x122-eink-display-esp32-module-small-screen-spi-epaper-gdey0213b74esp32-lc02
- Schema și exemplele LilyGO T5: https://github.com/Xinyuan-LilyGO/LilyGo-T5-Epaper-Series
- Waveshare e-Paper (LUT-ul Gray4 din EPD_2in9_V2.c): https://github.com/waveshareteam/e-Paper
- Rezistențele CC la USB-C: https://hackaday.com/2023/01/04/all-about-usb-c-resistors-and-emarkers
