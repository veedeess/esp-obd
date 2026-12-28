/*
  ESP-OBD  —  Fiesta OBD box
  ---------------------------------------------------------------------------
  Phone page (Bluetooth): gauges, G-meter + performance timers, check-engine
  codes, Ford module scan + per-module codes (UDS), recording + file download, live
  CAN bus view, setup. Hosted on GitHub Pages, talks to the box over BLE.
  WiFi page (hotspot): saved files (view/download/delete) + firmware upload.
  Windshield strip: rev needle + gear dots (80 x WS2812B, 160/m FCOB).

  Board : Seeed XIAO ESP32-C3   (Tools > USB CDC On Boot: Enabled)
          Tools > Partition Scheme: "Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)"
  Core  : esp32 by Espressif 3.3.12
  Libs  : install from Library Manager:
            Adafruit NeoPixel   by Adafruit
            NimBLE-Arduino      by h2zero        (2.x)
          included with the ESP32 board package (nothing to install):
            WiFi, WebServer, ESPmDNS, ArduinoOTA, Update, Preferences, Wire, SPI, SD

  Use   : Bluetooth page: open it from the home screen, tap Connect, pair once with BLE_PIN
          Files/firmware: phone joins hotspot "ESP-OBD", then open http://192.168.4.1
  OTA   : laptop joins "ESP-OBD", Arduino IDE > Port > Network > esp-obd
          or upload a .bin from the WiFi page (Firmware update)

  Save as  ESP-OBD/ESP-OBD.ino  with  webpage.h  in the same folder.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <NimBLEDevice.h>
#include <Update.h>
#include <string>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_NeoPixel.h>
#include <sys/time.h>
#include <time.h>
#include "driver/twai.h"
#include "driver/rmt_tx.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "webpage.h"

// ===================== types =====================
// Every struct, class, enum and typedef lives here, before anything else (v43: moved together, nothing changed).

// --- settings, saved in flash ---
// Adding a setting: put it at the END, bump CFG_VER, and set its default in loadCfg() for the older version.
// Don't rely on the default below for that: the struct is saved with its padding bytes, so a new field can land
// on a byte an older save already filled with 0 (v36/v37: the upshift reminder came up off, its pedal floor 0).
const uint8_t CFG_VER = 12;
struct Config {
  uint8_t  ver      = CFG_VER;
  uint16_t rpmLo    = 1000;   // strip left end
  uint16_t rpmHi    = 6500;   // strip right end
  uint16_t shiftRpm = 6200;
  uint8_t  bri      = 40;     // day brightness cap, 0-255
  uint8_t  briNight = 6;
  uint8_t  night    = 0;
  uint8_t  flip     = 0;      // strip wired right-to-left
  uint8_t  flash    = 1;      // flash whole strip red at shift rpm
  uint8_t  dots     = 1;      // gear dots: 0 off, 1 all gears, 2 one up/one down
  // rpm per mph in each gear, all five measured from the Nov 30 captures
  float    k[5]     = {240.0f, 122.0f, 76.0f, 56.0f, 45.0f};
  uint8_t  fwd      = 1;      // IMU axis pointing forward: 0 +X, 1 -X, 2 +Y, 3 -Y  (this box: -X)
  uint8_t  flipZ    = 0;      // IMU up-axis sign (sets lateral sign); this box: 0 since v24, checked against the car sensor
  float    ox = 0, oy = 0;    // IMU zero offsets (g)
  uint8_t  logHz    = 10;
  uint8_t  demo     = 0;      // fake data for bench testing (never saved as on)
  // added 2026-11-25. Appended so settings saved by older firmware still load.
  float    lat      = 42.73f;  // for sunset auto-dim. Default: mid-Michigan
  float    lon      = -84.55f;
  uint8_t  autoDim  = 1;       // 0 off, 1 sunset
  // added 2026-11-26
  uint8_t  canTx    = 0;       // 0 = listen-only: never ACKs, never sends, can't disturb the bus
  // added 2026-11-30: strip look
  uint8_t  motion   = 0;         // 0 snap (whole LEDs, steady), 1 glide (smooth, split across LEDs)
  uint8_t  tachW    = 1;         // tach band width, LEDs (1-5), centered on the rpm
  uint8_t  gearW    = 1;         // gear dot width, LEDs (1-5)
  uint8_t  colors   = 0;         // 0 per gear (1st red .. 5th blue, white tach, overlaps add), 1 tach + gear color
  uint32_t tachCol  = 0xFFFFFF;  // colors = 1: tach color, drawn over the gear dots
  uint32_t gearCol  = 0xFF0000;  // colors = 1: every gear dot
  // added 2026-11-30 (v12)
  float    accTrim  = 0;         // zero trim for the car's own forward-g signal (0x090), set by Zero
  // added v13
  float    accTrimLat = 0;       // zero trim for the car's lateral-g signal (0x090 b4-5), set by Zero
  uint8_t  lvOk     = 0;         // 1 = IMU level rotation found (auto at a standstill, or Zero)
  float    lv[9]    = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // IMU level rotation: board axes -> level axes
  // added v22
  uint8_t  stripOff = 0;         // 1 = strip dark (page header "Strip" button); stays off until turned back on
  // added v27
  uint8_t  tcAutoOff = 0;        // 1 = send "TC off" once per key cycle when the engine is running and TC is on
  // added v36: upshift reminder (see upTick)
  uint8_t  upOn     = 1;         // 1 = blink the tach and the next gear's dot when cruising in too low a gear
  uint16_t upRpm    = 2200;      // ... if the next gear would still give at least this rpm
  uint8_t  upSec    = 20;        // ... after cruising this long (s)
  uint8_t  upPedal  = 30;        // cruising = pedal under this % ...
  uint8_t  upMph    = 5;         // ... and speed within +/- this many mph of where it started
  uint8_t  upHz     = 2;         // blink rate, flashes per second
  // added v37
  uint8_t  upPedalMin = 5;       // cruising also needs pedal above this %, so coasting / engine braking doesn't count
  // added v44: tires. The car works out speed for 185/60R15, so taller tires make it read low (see spdK)
  uint8_t  tireSel  = 0;         // tires on the car: 0 = 185/60R15, 1 = 195/60R15
  int8_t   tireAdj[2] = {0, 20}; // speed correction for each size, 0.1 % steps (195/60R15: 615 mm against 603 = 2.0 %)
  uint8_t  tpOn     = 1;         // 1 = low tire warning from the wheel speeds (see tireTick)
  uint8_t  tpLim    = 25;        // ... when a wheel turns this much faster than learned, 0.01 % steps
};
static_assert(sizeof(Config) == 140, "Config changed: bump CFG_VER and set the new field's default in loadCfg()");

// --- OBD data ---
// P_MON (PID 01: check-engine light + code count) is polled but not logged or shown as a gauge
enum { P_RPM, P_SPD, P_ECT, P_IAT, P_ADV, P_TPS, P_LOAD, P_VOLT, P_STFT, P_LTFT, P_MON, P_N };

// Up here because the Arduino IDE puts its auto-made function prototypes before the first function, and
// modParse()/modPn() take a Module&.
struct Module { uint16_t req; char pn[28]; char codes[320]; char msg[48]; };   // codes: room for ~30 DTCs

// v6: one CAN frame handed from the CAN task to loop(), stamped the moment it happened.
// own = a frame this box sent (stamped when the controller confirmed it went out).
struct CapItem { twai_message_t m; uint32_t tHi, tLo; bool own; };   // stamp: esp_timer us (monotonic), 32 bytes

// --- Bluetooth requests and messages, saved data, shift log ---
struct BleReq { char s[256]; };
struct BleOut { uint8_t kind; std::string data; size_t off; uint8_t frag; uint32_t t0; };   // t0: when queued (v30)
struct Route  { const char* path; void (*fn)(); };
struct Tank {                // v32: fuel since the last fill-up, saved in NVS ("tank")
  uint8_t  startRaw, lowRaw;  // 0x430 b0 at the fill-up / lowest since (0 = never seen)
  uint8_t  pad[2];
  float    miles, lastMpg;    // miles since the fill-up; mpg of the tank before (0 = none)
};
struct DriveSum {            // one drive, key on to key off (v18). Saved in NVS (last 10) and drives.csv.
  uint32_t start;            // unix time at engine start (0 = clock never set)
  uint32_t durS, moveS, idleS;
  float    dist, topMph;     // miles, mph
  uint16_t maxRpm, shifts, hardStops, heelToe, wotS;
  uint16_t gearS[5];         // seconds in each gear while moving
  int16_t  ectMax, ectAvg, iatMax, iatAvg;   // F; -32768 = no data
  int16_t  gFwd, gBrk, gLat; // milli-g
  uint8_t  pedalMax;         // %
  uint16_t clAvg, clBest, clWorst, dropAvg;  // clutch-in ms, rpm/s fall (0 = no shifts)
  // added v39 (68 bytes before; driveLoad() converts saved drives from older firmware)
  uint16_t mgal;             // fuel used, thousandths of a gallon (0 = unknown)
  int16_t  oat;              // outside temperature, average F; -32768 = no data
  uint16_t corners;          // corners over 0.2 g
  uint8_t  usMax, osMax;     // strongest understeer / oversteer, %
  uint8_t  usN, osN;         // corners that had understeer / oversteer
};
static_assert(offsetof(DriveSum, mgal) == 68 && sizeof(DriveSum) == 80, "DriveSum changed: update driveLoad()");
struct Econ {                // v39: live mpg, matched to the fuel gauge. Saved in NVS ("econ") along with Tank
  uint8_t  ver, startRaw;    // 2 (v41: counted from the car's own fuel count); fuel level when this count began (0 = not yet)
  uint8_t  pad[2];
  float    est, mi;          // gallons counted from the engine since then (before matching), miles since then
  uint32_t odo;              // odometer then, km (0 = unknown)
  float    used, calc;       // gallons by the gauge / by the engine count over past tanks, newest ~15 gal
};
struct PidSup {              // v41: which PIDs the engine computer answers, read once. NVS "pids"
  uint8_t  ver, have;        // 1; bit k = list k is known
  uint8_t  pad[2];
  uint32_t m[4];             // lists 00, 20, 40, 60: bit 31 = the first PID after it ... bit 0 = the next list exists
};
struct BalFit {              // v39: this car's normal steering, learned in gentle curves. NVS "balfit"
  uint8_t  ver, pad[3];
  float    s11, s12, s22, r1, r2, secs;   // least-squares sums; seconds of curves learned from
};
struct TireFit {             // v44: low tire warning, what the wheels do with the pressures set. NVS "tires"
  uint8_t  ver, st;          // 1; 0 = not learned, 1 = learning, 2 = watching
  uint8_t  n, warn;          // blocks learned; low tires, bits 0-3 = FL FR RL RR (kept over a restart)
  float    a, b, c;          // left against right, front (a) and rear (b), and front against rear (c), %; sums while learning
  float    aLo, aHi, bLo, bHi;   // spread of the blocks while learning
};
struct ShiftPt { uint32_t ms; uint16_t rpm, mph10; uint8_t pedal, tps, brk; };   // brk: 0 off, 1 on; pedal 0-200 (/2 %), tps 0-254; 0xFF/0xFFFF = no value

// --- Bluetooth callbacks (their code is in the Bluetooth link section) ---
class BleSrvCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& ci) override;
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& ci, int reason) override;
  void onMTUChange(uint16_t mtu, NimBLEConnInfo& ci) override;
  uint32_t onPassKeyDisplay() override;
  void onAuthenticationComplete(NimBLEConnInfo& ci) override;
};
class BleRxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& ci) override;
};
class BleTxCb : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic* c, NimBLEConnInfo& ci, uint16_t sub) override;
};

// --- box state, performance timers ---
enum { S_LISTEN, S_IDLE, S_RUN };
enum { T_WAIT, T_ARMED, T_RUN };
struct Roll { float lo, hi; bool on; float t0; float val; };

// --- live CAN ID table, diagnostics ---
struct IdStat { uint32_t id; uint8_t dlc, chg, chgShow; uint16_t cnt, rate; uint8_t d[8]; bool seen; };
enum { DG_IDLE, DG_SEND, DG_WAIT };
enum { J_NONE, J_OBD, J_SCAN, J_MODS };

// ===================== names / network =====================
#define FW_VERSION "2026-12-28 v45"
#define HOSTNAME  "esp-obd"        // http://esp-obd.local, OTA port name
#define AP_SSID   "ESP-OBD"
#define AP_PASS   "your-password"  // WPA2, 8+ characters: set your own (public copy)
#define BLE_NAME  "ESP-OBD"
#define BLE_PIN   000000           // 6-digit Bluetooth pairing PIN: set your own (public copy)
#define BLE_SVC   "251bd19c-5681-4e39-a7d2-a72479e263ed"
#define BLE_TX    "9e4e5595-8349-4640-8bad-6d1fff01095c"   // box -> phone, notify
#define BLE_RX    "27ea4118-58eb-4fab-bd3b-70998e5e898f"   // phone -> box, requests

// ===================== pins (XIAO label -> GPIO) =====================
#define PIN_CAN_RX    4    // D2  SN65 CRX  (must be GPIO0-5: deep-sleep wake)
#define PIN_CAN_TX    5    // D3  SN65 CTX
#define PIN_SDA       6    // D4  IMU SDA
#define PIN_SCL       7    // D5  IMU SCL
#define PIN_LED       10   // D10 strip DIN
#define PIN_SD_CS     3    // D1  SD CS
#define PIN_SD_MOSI   20   // D7  SD MOSI / DI
#define PIN_SD_SCK    8    // D8  SD SCK / CLK
#define PIN_SD_MISO   9    // D9  SD MISO / DO
#define PIN_STATUS_LED 2   // D0  "awake" LED, active-LOW: 3V3 -> LED -> 1k -> D0. Strapping pin: no pull-down, no hold
#define PIN_STRIP_PWR -1   // optional strip 5V switch (only D6 / GPIO21 is free now). -1 = not fitted

#define NUM_LEDS  80       // v31: BTF-LIGHTING FCOB WS2812B, 5 V, 160 LEDs/m, cut to 80 (~0.5 m). Was 60 (1 m)
#define IMU_ADDR  0x6B     // LSM6DS3, SA0 high

// ===================== timing =====================
const uint32_t POLL_GAP_MS     = 30;      // quiet gap after each reply/timeout, so another tool always gets a turn
const uint32_t POLL_TIMEOUT_MS = 50;      // stop waiting for a reply after this (PCM answers in ~28 ms)
const uint32_t OTHER_TOOL_MS   = 2000;    // another tool's request seen this recently: box stays silent
const uint32_t BC_STALE_MS     = 1000;    // a broadcast value older than this: fall back to polling its PID
const uint32_t POLL_SLOT_MS    = 200;     // broadcast covers the fast stuff: one request per 200 ms, ~1 Hz per polled PID
const uint32_t GEAR_HOLD_MS    = 300;     // a new gear reading must hold this long before it's shown
const uint16_t ENGINE_ON_RPM   = 500;     // engine counts as running at this rpm and above (v26)
const uint32_t RUN_EXIT_MS     = 10000;   // under ENGINE_ON_RPM this long -> engine off, all polling stops (v26: was 30 s)
const uint32_t ENGINE_OFF_SLEEP_MS = 120000;  // engine off this long -> deep sleep, even if the bus is still awake (v26)
const uint32_t PEEK_MS         = 20000;   // that sleep with the bus awake: wake on a timer this often to check (v26)
const uint32_t PEEK_LISTEN_MS  = 600;     // how long each check listens for the rpm frame (0x201 is 100 Hz)
const uint32_t BUS_ALIVE_MS    = 500;     // only transmit if we heard the bus this recently
const uint32_t SLEEP_QUIET_MS  = 30000;   // bus silent this long -> deep sleep
const uint32_t WAKE_LISTEN_MS  = 10000;   // woke up but heard nothing -> back to sleep
const uint32_t PHONE_HOLD_MS   = 600000;  // phone on hotspot: allow 10 min of dead bus
const uint32_t BOOT_HOLD_MS    = 300000;  // after power-on (not a wake): stay up 5 min
const uint32_t PUSH_MS         = 50;      // web page updates, 20 Hz

// ===================== settings (saved in flash) =====================
Config   cfg;                 // struct Config is at the top of the file

Preferences prefs;
WebServer server(80);
Adafruit_NeoPixel strip(NUM_LEDS, PIN_LED, NEO_GRB + NEO_KHZ800);

// ===================== OBD data =====================
const int P_LOGN = P_MON;   // PIDs before this one go to the page and the log
const uint8_t PID_CODE[P_N] = {0x0C, 0x0D, 0x05, 0x0F, 0x0E, 0x11, 0x04, 0x42, 0x06, 0x07, 0x01};
const char*   PID_KEY[P_N]  = {"rpm", "mph", "ect", "iat", "adv", "tps", "load", "volt", "stft", "ltft", "mon"};
const uint8_t PID_DEC[P_N]  = {0, 1, 0, 0, 1, 0, 0, 2, 1, 1, 0};   // decimals in the recording (volts 2 since v38)
float    pv[P_N];       // value in display units (mph, °F, %)
uint32_t pt[P_N];       // millis() of last good reply, 0 = never
uint8_t  pmiss[P_N];
bool     pdead[P_N];    // ECU says unsupported -> stop asking
bool     milOn = false;
uint8_t  dtcCnt = 0;

// ===================== Bluetooth (BLE) link =====================
// Every notification on BLE_TX is [kind][flags][payload]. flags: 0x40 first fragment,
// 0x80 last fragment. Messages longer than one notification are split; the page joins them.
//   kind 1 live data (binary, 20 Hz)   kind 2 strip pixels (R,G,B x NUM_LEDS = 240 bytes, one notification)
//   kind 3 reply to a request ("<id> <http code> <body>")   kind 4 info JSON (1 Hz)
//   kind 5 file data for a Bluetooth download (v28): [u32 byte offset][up to DL_CHUNK bytes]
// Requests are written to BLE_RX as "<id> <path>?<query>", the same paths as the HTTP API.

NimBLECharacteristic* bleTxChr = nullptr;
QueueHandle_t         bleReqQ;
volatile uint16_t     bleConn = 0xFFFF;     // no connection
volatile uint16_t     bleMtu = 23;
volatile bool         bleSubbed = false, bleSecure = false;
const int             BLE_QMAX = 12;          // v30: was 8
const size_t          BLE_FRAG = 240;         // v30: max bytes per notification after the 2-byte header. 514-byte
                                              // pieces took 3 of NimBLE's 12 small buffers each and big replies
                                              // (drives, shift chart, file list) never arrived. 242 fits one.
BleOut                bleOutQ[BLE_QMAX];
uint32_t              bleBusyN = 0, bleDropN = 0, bleBigBytes = 0, bleBigMs = 0;   // v30 counters for the page
int                   bleOutN = 0;
// request context, so the same handlers answer over WiFi and over Bluetooth
bool   bleReq = false;
String bleArgK[16], bleArgV[16];
int    bleArgN = 0, bleRespCode = 200;
String bleRespBody;

void BleSrvCb::onConnect(NimBLEServer* s, NimBLEConnInfo& ci) {
  bleConn = ci.getConnHandle(); bleMtu = ci.getMTU(); bleSubbed = false; bleSecure = ci.isEncrypted();
}
void BleSrvCb::onDisconnect(NimBLEServer* s, NimBLEConnInfo& ci, int reason) {
  bleConn = 0xFFFF; bleSubbed = false; bleSecure = false;
}
void BleSrvCb::onMTUChange(uint16_t mtu, NimBLEConnInfo& ci) { bleMtu = mtu; }
uint32_t BleSrvCb::onPassKeyDisplay() { return BLE_PIN; }
void BleSrvCb::onAuthenticationComplete(NimBLEConnInfo& ci) {
  bleSecure = ci.isEncrypted();
  if (!bleSecure) NimBLEDevice::getServer()->disconnect(ci.getConnHandle());   // wrong PIN: drop it
}

void BleRxCb::onWrite(NimBLECharacteristic* c, NimBLEConnInfo& ci) {
  BleReq r;
  NimBLEAttValue v = c->getValue();
  size_t n = v.length() < sizeof r.s ? v.length() : sizeof r.s - 1;
  memcpy(r.s, v.data(), n);
  r.s[n] = 0;
  xQueueSend(bleReqQ, &r, 0);              // handled in loop(), never in the BLE task
}

void BleTxCb::onSubscribe(NimBLECharacteristic* c, NimBLEConnInfo& ci, uint16_t sub) {
  bleSubbed = sub & 1;
  bleMtu = ci.getMTU();
}

// How long a value counts as current: 2 s. Volts come from the car's broadcast since v40 (0x428). Only if that frame
// is missing they get 8 s (v25): with the UltraGauge on the bus, PID 42 then comes back every ~5.1 s, because the box
// stays quiet and reads the UltraGauge's replies. An explicit maxAge always wins.
extern uint32_t bcT[P_N];
const uint32_t FRESH_MS = 2000, FRESH_VOLT_MS = 8000;
// v44: real speed / speed the car reports. The car counts wheel turns, so taller tires cover more road than it thinks.
// Used for everything shown or added up: speed, miles, mpg, timers. NOT for the gears (cfg.k is rpm per reported mph: gear
// detection, strip dots, upshift reminder), nor where the car's own numbers are compared with each other.
float spdK() { return 1 + cfg.tireAdj[cfg.tireSel ? 1 : 0] * 0.001f; }
float realMph() { return pv[P_SPD] * spdK(); }
bool fresh(int i, uint32_t maxAge = 0) {
  if (!maxAge) maxAge = i == P_VOLT && (!bcT[i] || millis() - bcT[i] > 10000) ? FRESH_VOLT_MS : FRESH_MS;
  return pt[i] && (millis() - pt[i] < maxAge);
}

// Values the car broadcasts on its own (confirmed from drive captures, live in listen-only):
//   0x201 100 Hz: bytes 0-1 rpm, bytes 4-5 speed /100 km/h     0x420 10 Hz: byte 0 coolant -40 C
//   0x424 10 Hz: byte 2 load, byte 6 throttle (x100/255), byte 7 intake air -40 C
//   0x4B0 100 Hz: 4 wheel speeds (raw-10000)/100 km/h          0x428 10 Hz: byte 1 volts x10 (v40)
// Only advance, fuel trims and the check-engine status need polling (Transmit on).
// A broadcast value that goes stale joins the polling until it comes back.
const bool BC_PID[P_N] = {1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0};   // rpm mph ect iat adv tps load volt stft ltft mon
uint8_t rrI = 0;              // nextPid(): round-robin position over the PIDs

// ===================== state =====================
const char* STATE_NAME[] = {"LISTEN", "ENGINE OFF", "RUN"};
uint8_t  state = S_LISTEN;
bool     wokeFromSleep = false, canUp = false;
uint32_t bootMs = 0, lastRxFrame = 0, lastRunning = 0;
uint32_t frameCount = 0, busFps = 0;
int8_t   waitIdx = -1;
uint32_t sentAt = 0, lastSend = 0;

bool     apUp = false, otaStarted = false, otaActive = false;
uint32_t lastStaSeen = 0;

bool     imuOk = false;
float    axF = 0, ayF = 0, lonG = 0, latG = 0;

int8_t   curGear = -1;      // 0-4, -1 unknown

// broadcast signals (no polling needed) and other-tool detection
uint32_t bcT[P_N];          // when each value last came from a broadcast frame
uint32_t otherToolT = 0, pollDoneT = 0, whlT = 0;
float    whl[4];             // 0x4B0 wheel speeds, mph as the car has them: FL FR RL RR
// more broadcast signals (v12). Confirmed unless marked probable.
uint8_t  pcmGear = 0;        // 0x231 b0 high nibble: 1-5 gear, 15 = clutch in or neutral
uint8_t  lastPcmGear = 0;    // last real gear (1-5) the PCM reported
uint32_t pcmGearT = 0;
uint8_t  pedalRaw = 0;       // 0x0FD b3: accelerator pedal 0-200 (/2 = %)
uint32_t pedalT = 0;
float    accCarRaw = 0;      // 0x090 b6-7: (raw-6110)/1024 g, + = speeding up (before accTrim)
float    accLatRaw = 0;      // 0x090 b4-5: (raw-51156)/1024 g, + = turning left (before accTrimLat)
uint32_t accCarT = 0;
float    imuLon = 0, imuLat = 0;   // box IMU after leveling (fallback G source, and logged)
bool     gCar = false;       // G-meter is on the car's sensor (else the box IMU)
uint8_t  b190 = 0;           // 0x190 byte 2: bit 4 clutch pedal down, bit 6 brake switch (both confirmed)
uint32_t b190T = 0;
uint16_t yaw2Raw = 0, steerRaw = 0, yawRaw = 0;   // 0x091 b4-5 yaw rate, 0.01 deg/s, + left (follows steering 0.94 at 73 mph,
                                                  // Dec 11); 0x073 b0-1 same, coarser; 0x080 b0-1 steering, offset form
uint32_t yaw2T = 0, steerT = 0, yawT = 0;
float    steerDeg = 0;       // 0x080 b2-3: steering wheel angle, deg, + = left (confirmed, ~453 deg to each lock)
uint16_t brkP20F = 0, brkP212 = 0;   // probable brake pressure: 0x20F b0-1, 0x212 b6-7 (raw; 0x212/100 = bar?)
float    mapKpa = 0;                 // 0x364 b1 / 2 = MAP kPa, 33 Hz (confirmed Dec 1 vs PID 0B, within 2 kPa)
uint32_t mapT = 0;
uint8_t  hbRaw = 0;                  // v30: 0x433 b3 bit 0 = parking (hand) brake applied (confirmed Dec 3)
uint32_t hbT = 0;
// fuel (v32): 0x430 b0 = filtered fuel level, 10 Hz (confirmed Dec 8 fill-up: 16 nearly empty with the low-fuel
// light on, 197 brim full). Gallons confirmed from the receipt (v33, Dec 10): 10.58 gal pumped over 181 counts,
// brim full anchored to the 12.4 gal tank.
uint8_t  fuelRaw = 0;
uint32_t fuelT = 0, fuelSince = 0;    // fuelSince: start of the current unbroken run of readings
const float   FUEL_GAL_PER = 0.0585f, FUEL_GAL_OFS = 0.89f, TANK_GAL = 12.4f;   // v33: were 0.0581 / 0.95
const uint8_t FUEL_LOW_RAW = 18;      // ~2 gal left = FUEL LOW (the car's light was on at 16)
const uint8_t FUEL_FILL_RISE = 15;    // up 15+ counts (~0.9 gal) from the lowest since the last fill = fill-up
Tank     tank = {0, 0, {0, 0}, 0, 0};
float    tankSavedMi = 0;
// v40: battery voltage, 0x428 b1 / 10, 10 Hz, from the engine computer. Agrees with its own PID 42 within 0.13 V in the
// Dec 3 and Dec 11 recordings (14.3-14.6 V, engine running) and reads 12.2 V with the engine off (Dec 8).
uint8_t  voltLow = 0;                 // 1 = not charging (engine running), 2 = battery low (engine off)
float    startRest = -1, startMin = -1;   // last engine start: volts just before, lowest while cranking; -1 = not seen
// v39, from the Dec 3 and Dec 11 recordings:
// 0x430 b2-3 (low 10 bits) = outside temperature as the cluster has it, raw / 4 - 60 C. 58 F / 57 F / 34 F against
// 57 / 57 / 30 F at the nearest airports. The raw sensor is 0x433 b1-2, same scale, but it climbs while parked with
// the engine hot (62 F at the 57 F stop); the cluster's value doesn't.
uint16_t oatRaw = 0;
uint32_t oatT = 0;
uint32_t odoKm = 0, odoT = 0;         // 0x4F2 b0-2: probable odometer, km (counts up at the right pace in all three recordings)
int16_t  tqRaw = 0;                   // 0x200 b4-5 - 10000: engine torque, probably lb-ft. -14 = fuel cut, coasting
uint32_t tqT = 0;
// v41: fuel the engine computer has injected, 0x280 b2: a running count 0-254 (255 is never sent, so it wraps at 255),
// about 1/32 ml a count, new value every 100 ms. 0x420 b2 is the same count in steps 8 times as big. In the Dec 3 and
// Dec 11 recordings: 0 while coasting in gear (fuel cut), 6 a second at idle, 82 at 73 mph, 138 at full throttle at 2,900 rpm.
uint8_t  fcLast = 0;
uint32_t fcT = 0, fcSum = 0;          // last frame; counts since the box started
const float FUEL_CNT_GAL = 0.03125f / 3785.41f;
PidSup   pidSup = {1, 0, {0, 0}, {0, 0, 0, 0}};
bool     pidSupFail = false;          // asked, no answer (until the next start of the box)
Econ     econ = {2, 0, {0, 0}, 0, 0, 0, 0, 0};
float    gphNow = -1, mpgNow = -1;    // gallons per hour / miles per gallon right now; -1 = unknown (mpg: also when stopped)
float    dGal = 0;                    // this drive, gallons before matching
BalFit   balFit = {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0};
float    balA = 35.0f, balB = 0.080f; // normal steering: wheel deg = yaw deg/s x (balA / v + balB x v), v in m/s
int8_t   balPct = -128;               // + understeer, - oversteer, %; -128 = not cornering
uint8_t  balState = 0;                // 0 neutral, 1 understeer, 2 oversteer
uint8_t  crnN = 0, crnUs = 0, crnOs = 0, crnMph = 0;   // last corner: count, understeer %, oversteer % (0 = not counted), speed in
uint8_t  crnPkU = 0, crnPkO = 0;      // v42: highest balance either way, counted or not, %
float    crnEsc = 0, crnAbs = 0;      // v42: seconds of ESC / ABS in it
int8_t   crnDir = 0;                  // 1 left, -1 right
float    crnG = 0;
// traction control (v27, confirmed Dec 3). Status works listen-only:
//   0x212 b4 bit 0 = TC on (10 Hz), backed by 0x211 b5 (0x48 on, 0x00 off, 100 Hz; changes ~60 ms after a request).
// The radio's menu asks with 0x1A1 (event only, no counter/checksum): a command, then all zeros 23 ms later.
//   off: 0C 01 40 00 00 00 00 00     on: 08 02 80 00 00 00 00 00
// v42: 0x211 b4 says when the ABS module steps in (0x48 = it doesn't). Both confirmed Dec 22:
//   bit 2 (0x4C) stability control ("ESC" here), once, set off on purpose: braked the spinning front wheel and cut the throttle
//   for 0.1 s, with TC switched off in the menu.   bit 5 (0x68) ABS, twice: braking hard into a turn, and a straight panic stop.
// [0] = ESC, [1] = ABS
uint32_t slipN[2] = {0, 0};           // frames with the flag since the box started, 10 ms each
uint32_t slipT[2] = {0, 0};           // last one
bool     slipRow[2] = {false, false}; // seen since the last recording row: 0.1 s would fall between two rows
uint8_t  tc212 = 0, tc211 = 0;
uint32_t tc212T = 0, tc211T = 0, radio1A1T = 0;
const uint32_t TC_AUTO_DELAY_MS = 8000;   // "Turn TC off at every start" waits this long after the engine starts (v29)
const uint8_t TCR_IDLE = 0, TCR_CMD = 1, TCR_ZERO = 2, TCR_WAIT = 3;   // request steps
uint8_t  tcrSt = TCR_IDLE, tcrTries = 0, tcrResult = 0, tcrCount = 0;  // result: 2 confirmed, 3 not accepted
bool     tcrWant = false, tcrAuto = false, tcAutoDone = false;
uint32_t tcrT = 0;
char     tcMsg[48] = "";
uint32_t brkP20FT = 0, brkP212T = 0;
// tires (v44, see tireTick)
TireFit  tireFit = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
bool     tpGood = false;     // driving steadily enough right now to compare the wheels
float    tpDa = 0, tpDb = 0; // left against right now, minus learned: front, rear, %. + = the left wheel turns faster
bool     tpHave = false;     // ... enough driving since the start to say
void     tireSee();
bool     upRemind = false;   // v36: upshift reminder active (upTick)
bool     clutchIn = false;   // clutch in (pedal switch, or PCM F if the switch is missing) while moving
int8_t   prevGear = -1;      // last real gear before the clutch went in (0-4)
// shift log: every clutch-in while moving, 50 Hz, 0.5 s before to 0.5 s after the new gear
const int SHIFT_MAX = 350, SHIFT_PRE = 25, SHIFT_POST = 25;   // 7 s max
ShiftPt  shBuf[SHIFT_MAX], shRing[SHIFT_PRE], shLast[SHIFT_MAX];
int      shN = 0, shRingN = 0, shRingI = 0, shIn = 0, shOut = 0, shPost = 0, shPhase = 0;   // phase 0 idle, 1 clutch in, 2 after
uint8_t  shFrom = 0, shTo = 0;
time_t   shWall = 0;
uint32_t shWallUp = 0;
// last finished shift, for the page
int      slN = 0, slIn = 0, slOut = 0;
uint8_t  slFrom = 0, slTo = 0;
uint16_t shCount = 0;        // shifts finished since power-on (the page re-reads when it changes)
float    slDur = 0, slDrop = 0, slPeak = -1;   // clutch-in s, rpm/s drop, peak throttle % with pedal at 0
bool     slBrake = false, slHeelToe = false;   // braked during the clutch-in; downshift with brake + throttle blip
char     slClock[24] = "";
int      shWriteI = -1;      // next row of shLast to append to /shifts.csv (-1 = nothing pending)
uint16_t shFileN = 0;

// CAN bus health (Setup, Car connection)
bool     canListen = true;  // controller currently in listen-only mode
uint32_t busErrPs = 0, busErrLast = 0;
uint8_t  canTec = 0, canRec = 0, canSt = 0;
char     canMsg[64] = "";

float    sunEl = 0;         // sun elevation, degrees
float    nightAmt = 0;      // 0 = day brightness, 1 = night brightness (auto-dim)

// clock from the phone; survives deep sleep (not a power loss)
RTC_DATA_ATTR bool    timeSet = false;
RTC_DATA_ATTR int16_t tzOffMin = 0;   // JS getTimezoneOffset(): minutes behind UTC
// v26 peek sleep: set when the box slept on a timer because the bus was still awake (key on/accessory)
RTC_DATA_ATTR uint32_t peekMark = 0;
const uint32_t PEEK_MARK = 0x9EE4B0B0;

// ===================== performance timers =====================
uint8_t  tState = T_WAIT;
uint32_t tStart = 0, stopSince = 0;
float    t30 = -1, t60 = -1, best60 = -1, t8 = -1, trap8 = -1, runDist = 0, runMax = 0;
Roll     roll[2] = {{30, 50, false, 0, -1}, {50, 70, false, 0, -1}};
bool     brkOn = false;
float    brkT0 = 0, brkDist = 0, brkMinG = 0, b60ft = -1, b60s = -1;
float    prevV = -1;
uint32_t prevT = 0;
const float MPH_FTS = 1.46667f;   // mph -> feet per second

// ===================== SD: drive logs =====================
bool     sdOk = false;
File     logF;
char     logName[40] = "";
uint32_t lastLogLine = 0, logStart = 0;
uint16_t markN = 0;
bool     markPending = false;

// ===================== SD: recording buffer, Bluetooth download =====================
// Bluetooth download (v28): one file at a time, streamed as kind-5 messages from bleTick
File     dlF;
uint32_t dlOff = 0, dlSize = 0, dlStartT = 0;
const int DL_CHUNK = 2048;
const uint32_t DL_HOLD_MS = 1800000;  // a running download keeps the box awake, 30 min at most (v38)
static char capBuf[4096];            // recording write buffer (flushed when full and once a second)
int      capLen = 0;
uint32_t capFlushAt = 0;

// ===================== v6: CAN task (receive stamping + arbitration retry) =====================
// A small task reads the controller's alerts the instant they happen, so frames are time-stamped
// on arrival instead of when loop() gets round to them (SD writes stall loop() 15-40 ms).
// Requests are still single-shot (never hammer a sleeping bus), but one that only LOST
// ARBITRATION to a higher-priority frame is sent again, up to TX_MAX_TRIES times.
QueueHandle_t     rxQ;
volatile bool     canPause = true, canTaskIdle = true;
portMUX_TYPE      txMux = portMUX_INITIALIZER_UNLOCKED;
twai_message_t    txPend;
volatile bool     txPendOn = false;
uint8_t           txTries = 0;
volatile uint32_t txRetries = 0, txGaveUp = 0, txFailErr = 0, rxQDrop = 0;
const uint8_t     TX_MAX_TRIES = 50;

// ===================== live CAN ID table (only while the page is looking) =====================
const int MAX_IDS = 96;
IdStat   ids[MAX_IDS];
int      idN = 0;
uint32_t idViewAt = 0;

// ===================== diagnostics: OBD codes + Ford module (UDS) jobs =====================
// One request at a time owns the bus; live polling pauses until the job is done.
uint8_t  dgState = DG_IDLE, job = J_NONE;
uint16_t dgReq = 0, dgResp = 0;          // current request ID and its reply ID (request + 8)
uint8_t  dgLen = 0, dgD[7];              // current request bytes
uint32_t dgSentAt = 0, dgStartAt = 0, dgWaitMs = 1500;
uint8_t  isoBuf[512];                    // ISO-TP reassembly for multi-frame replies
uint16_t isoLen = 0, isoGot = 0;
uint8_t  isoSeq = 0;

// generic OBD codes from the PCM (modes 03 / 07 / 0A, clear = 04)
uint8_t  dgQ[4], dgQLen = 0, dgQPos = 0;
char     dgList[3][220];                 // JSON arrays: stored, pending, permanent ("null" = no answer)
char     dgMsg[96] = "";                // the longest text here is 68 characters

// Ford modules found on HS-CAN (struct Module is at the top)
const int MAX_MODS = 14;               // the Fiesta has ~8 modules on HS-CAN
Module   mods[MAX_MODS];
int      modN = 0;
char     modMsg[96] = "";
uint8_t  scanPhase = 0, idTry = 0;       // scan: 0 listen, 1 ping addresses, 2 read part numbers
uint16_t scanId = 0;
int      scanIdx = 0;
bool     scanListen = false;
uint32_t scanListenT = 0;
uint8_t  seenBits[32];                   // IDs 0x700-0x7FF other nodes already use
uint8_t  mq[MAX_MODS * 2];               // module job list: index, | 0x80 = clear first
int      mqLen = 0, mqPos = 0;

// ===================== settings =====================
void loadCfg() {
  size_t n = prefs.getBytesLength("cfg");
  if (n && n <= sizeof(Config)) {
    prefs.getBytes("cfg", &cfg, n);   // a shorter, older save leaves the newer fields at their defaults
    if (cfg.ver == 4) { cfg.canTx = 0; cfg.ver = 5; }         // older saves: start listen-only
    if (cfg.ver == 5) {                                       // v8, from the Nov 29 drive:
      cfg.fwd ^= 1;          // reverse the forward axis and the up axis together: longitudinal G
      cfg.flipZ ^= 1;        // changes sign, lateral stays as it was
      const float k[5] = {231.0f, 122.5f, 76.5f, 57.1f, 45.6f};
      memcpy(cfg.k, k, sizeof k);
      cfg.ver = 6;
    }
    if (cfg.ver == 6) cfg.ver = 7;                            // v11 strip fields: defaults (shorter save)
    if (cfg.ver == 7) {                                       // v12: all five gears measured
      const float k[5] = {240.0f, 122.0f, 76.0f, 56.0f, 45.0f};
      memcpy(cfg.k, k, sizeof k);
      cfg.ver = 8;
    }
    if (cfg.ver == 8) cfg.ver = 9;                            // v13 fields: defaults (shorter save)
    if (cfg.ver == 9) {                                       // v24, from the Dec 1 recordings: box IMU lateral
      cfg.flipZ ^= 1;        // was the opposite sign to the car's sensor (fit -1.02). Flipping the up
      cfg.ver = 10;          // axis flips lateral only; longitudinal (correct, fit 1.09) doesn't use it
    }
    if (cfg.ver == 10) {                                      // v38: these two loaded as 0 from older saves (see CFG_VER)
      cfg.upOn = 1;
      if (!cfg.upPedalMin) cfg.upPedalMin = 5;
      cfg.ver = 11;
    }
    if (cfg.ver == 11) {                                      // v44: tires. 195/60R15 are on the car as of Dec 28
      cfg.tireSel = 1; cfg.tireAdj[0] = 0; cfg.tireAdj[1] = 20;
      cfg.tpOn = 1; cfg.tpLim = 25;
      cfg.ver = 12;
    }
    if (cfg.ver != CFG_VER) cfg = Config();
  }
  cfg.demo = 0;   // never boot into demo — it ignores the car
}

void saveCfg() {
  cfg.ver = CFG_VER;
  prefs.putBytes("cfg", &cfg, sizeof(Config));
}

// ===================== clock =====================
void applyTz() {
  char tz[24];
  int off = tzOffMin;   // e.g. 300 for EST; POSIX "LOC+5:00" means 5 h behind UTC
  snprintf(tz, sizeof tz, "LOC%c%d:%02d", off >= 0 ? '+' : '-', abs(off) / 60, abs(off) % 60);
  setenv("TZ", tz, 1);
  tzset();
}

// "/2026-11-04_1832.csv" once the phone has set the clock, else "/drive0014.csv"
void makeName(char* out, size_t cap, const char* datedPrefix, const char* countPrefix, const char* ext) {
  char base[32];
  if (timeSet) {
    time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    snprintf(base, sizeof base, "/%s%04d-%02d-%02d_%02d%02d", datedPrefix,
             tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
  } else {
    uint16_t n = prefs.getUShort("logn", 0) + 1;
    prefs.putUShort("logn", n);
    snprintf(base, sizeof base, "/%s%04u", countPrefix, n);
  }
  snprintf(out, cap, "%s%s", base, ext);
  for (char c = 'b'; SD.exists(out) && c <= 'z'; c++) snprintf(out, cap, "%s%c%s", base, c, ext);
}

// ===================== WiFi (hotspot only — this box lives in the car) =====================
void closeLog();
bool sdMount();
void recFrame(const twai_message_t& m, int64_t us, bool own);
void loadMods();

void startOta() {
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.onStart([]() { driveEnd(millis(), "a firmware update"); otaActive = true; closeLog(); strip.clear(); ledShow(); });
  ArduinoOTA.onEnd([]() { otaActive = false; });
  ArduinoOTA.onError([](ota_error_t e) { otaActive = false; });
  ArduinoOTA.begin();                  // also starts mDNS as esp-obd.local
  MDNS.addService("http", "tcp", 80);
  otaStarted = true;
}

// Two modes, one per boot (Bluetooth and the WiFi hotspot don't both fit in memory):
//   Bluetooth mode (normal)   phone gauge page; no WiFi at all
//   Files mode                WiFi hotspot + files page + firmware updates; Bluetooth off
// The page's "Files & firmware" button restarts the box into Files mode. It comes back to
// Bluetooth by itself when the phone leaves the WiFi, after 10 minutes with no requests, from the
// files page's button, or at any power loss, crash or sleep. CAN, strip, trips and logging run in both.
RTC_NOINIT_ATTR uint32_t bootMark;             // what the next software restart should come up as
RTC_NOINIT_ATTR uint32_t keepTimeMark;         // the phone's clock survives a mode switch
RTC_NOINIT_ATTR int16_t  keepTz;
const uint32_t FILES_MARK = 0xF11E5A11, BT_MARK = 0xB7B7B7B7, TIME_MARK = 0x71AE5E7;
bool     filesMode = false;     // this boot is Files mode
bool     filesAuto = true;      // false when Files mode was the fallback for a failed Bluetooth start
bool     hadClient = false;     // a phone joined the hotspot at some point this boot
uint32_t lastWebReq = 0;        // last WiFi page request (Files mode idle timer)
uint32_t restartAt = 0, restartTo = 0;
const uint32_t FILES_IDLE_MS = 600000, FILES_LEFT_MS = 20000;

// Hotspot start, checked. If it fails (e.g. short on memory) it retries every 5 s from wifiTick.
uint32_t apTryT = 0;
bool apSkip = false;

void heapNote(const char* what) {
  Serial.printf("%s: free heap %u, largest block %u\n", what,
                (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

bool startHotspot() {
  if (apSkip) return false;
  apTryT = millis();
  Serial.printf("WiFi: starting hotspot (free heap %u, largest block %u)\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  bool ok = WiFi.mode(WIFI_AP) && WiFi.softAP(AP_SSID, AP_PASS, 6, 0, 2);   // ch 6, visible, 2 clients
  if (!ok) { Serial.println("WiFi: hotspot failed to start, retrying in 5 s"); return false; }
  WiFi.softAPsetHostname(HOSTNAME);
  WiFi.setTxPower(WIFI_POWER_11dBm);        // phone is <1 m away; easier on the 3V3 regulator
  return true;
}

// Restart into the other mode in delayMs (lets a reply go out first).
void modeSwitch(bool toFiles, uint32_t delayMs, const char* why) {
  if (restartAt) return;
  Serial.printf("Switching to %s mode: %s\n", toFiles ? "Files" : "Bluetooth", why);
  restartTo = toFiles ? FILES_MARK : BT_MARK;
  restartAt = millis() + delayMs;
  if (!restartAt) restartAt = 1;
}

void restartTick(uint32_t now) {
  if (!restartAt || otaActive || (int32_t)(now - restartAt) < 0) return;
  driveEnd(now, "a WiFi/Bluetooth mode switch");   // a restart clears RAM: save the drive and close any recording first
  closeLog();
  strip.clear(); ledShow();
  bootMark = restartTo;
  keepTimeMark = timeSet ? TIME_MARK : 0;
  keepTz = tzOffMin;
  if (filesMode) { server.stop(); WiFi.softAPdisconnect(true); }
  Serial.flush();
  delay(100);
  ESP.restart();
}

void wifiTick() {
  uint32_t now = millis();
  static bool noted = false;
  if (!noted && now > 8000) { noted = true; heapNote("Running"); }
  if (!filesMode) return;
  if (!apUp && !apSkip && now - apTryT > 5000 && WiFi.softAPIP() == IPAddress(0, 0, 0, 0)) startHotspot();
  if (!apUp && WiFi.softAPIP() != IPAddress(0, 0, 0, 0)) {
    apUp = true;
    Serial.printf("Hotspot %s up: http://%s  or  http://%s.local\n",
                  AP_SSID, WiFi.softAPIP().toString().c_str(), HOSTNAME);
  }
  if (apUp && !otaStarted) startOta();

  static uint32_t lastCheck = 0;
  if (now - lastCheck > 1000) {
    lastCheck = now;
    if (WiFi.softAPgetStationNum() > 0) { lastStaSeen = now; hadClient = true; }
    if (filesAuto && !otaActive) {
      if (hadClient && now - lastStaSeen > FILES_LEFT_MS) modeSwitch(false, 0, "phone left the WiFi");
      else if (now - lastWebReq > FILES_IDLE_MS)        modeSwitch(false, 0, "10 minutes idle");
    }
  }
}

// ===================== CAN basics =====================
bool canStart(bool listen) {
  canListen = listen;
  busErrLast = 0;
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX,
                                                        listen ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len   = 64;     // the CAN task drains this within a millisecond; rxQ rides out SD pauses
  g.tx_queue_len   = 4;
  g.alerts_enabled = TWAI_ALERT_RX_DATA | TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_ARB_LOST |
                     TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) != ESP_OK) return false;
  if (twai_start() != ESP_OK) { twai_driver_uninstall(); return false; }
  canPause = false;          // let the CAN task use the driver
  return true;
}

// park the CAN task before the driver goes away (it must not be inside a driver call)
void canTaskPark() {
  canPause = true;
  uint32_t t = millis();
  while (!canTaskIdle && millis() - t < 50) delay(1);
  taskENTER_CRITICAL(&txMux); txPendOn = false; taskEXIT_CRITICAL(&txMux);
}

void canStop() {
  canTaskPark();
  if (!canUp) return;
  twai_status_info_t s;   // can't stop or uninstall mid-recovery: wait it out (~3 ms on a working bus)
  for (int i = 0; i < 100 && twai_get_status_info(&s) == ESP_OK && s.state == TWAI_STATE_RECOVERING; i++) delay(1);
  twai_stop();
  twai_driver_uninstall();
  canUp = false;
}

// Runs on its own: stamps every received frame the moment the controller has it, confirms our own
// frames went out (they go in the capture with that time), and re-sends a single-shot frame that
// lost arbitration. A frame that failed for any other reason (no ACK = bus asleep, bit error)
// is NOT retried: that's what single-shot is for.
void canTask(void*) {
  bool arbLost = false;
  for (;;) {
    if (canPause) { canTaskIdle = true; arbLost = false; vTaskDelay(2); continue; }
    canTaskIdle = false;
    uint32_t a = 0;
    if (twai_read_alerts(&a, pdMS_TO_TICKS(10)) != ESP_OK) continue;
    int64_t nowUs = esp_timer_get_time();      // monotonic: a clock set from the phone can't jump it
    CapItem it;

    if (a & TWAI_ALERT_ARB_LOST) arbLost = true;
    if (a & TWAI_ALERT_TX_SUCCESS) {
      bool on = false;
      taskENTER_CRITICAL(&txMux);
      if (txPendOn) { it.m = txPend; txPendOn = false; on = true; }
      taskEXIT_CRITICAL(&txMux);
      if (on) { it.tHi = nowUs >> 32; it.tLo = (uint32_t)nowUs; it.own = true; if (xQueueSend(rxQ, &it, 0) != pdTRUE) rxQDrop = rxQDrop + 1; }
      arbLost = false;
    }
    if (a & TWAI_ALERT_TX_FAILED) {
      bool go = false;
      twai_message_t m;
      taskENTER_CRITICAL(&txMux);
      if (txPendOn) {
        if (arbLost && txTries < TX_MAX_TRIES) { txTries = txTries + 1; m = txPend; go = true; }
        else { txPendOn = false; if (arbLost) txGaveUp = txGaveUp + 1; else txFailErr = txFailErr + 1; }
      }
      taskEXIT_CRITICAL(&txMux);
      arbLost = false;
      if (go) {
        txRetries = txRetries + 1;
        if (twai_transmit(&m, 0) != ESP_OK) { taskENTER_CRITICAL(&txMux); txPendOn = false; taskEXIT_CRITICAL(&txMux); }
      }
    }
    if (a & TWAI_ALERT_RX_DATA) {
      twai_message_t m;
      while (twai_receive(&m, 0) == ESP_OK) {
        it.m = m; it.own = false;
        int64_t us = esp_timer_get_time();
        it.tHi = us >> 32; it.tLo = (uint32_t)us;
        if (xQueueSend(rxQ, &it, 0) != pdTRUE) rxQDrop = rxQDrop + 1;
      }
    }
    if (a & TWAI_ALERT_BUS_OFF) twai_initiate_recovery();
    if (a & TWAI_ALERT_BUS_RECOVERED) twai_start();
  }
}

// Every second: read the controller's error counters. If the box is transmitting and sees
// bus errors, it drops itself to listen-only and stays there until turned back on (Setup, Car connection).
void busHealthTick(uint32_t now) {
  static uint32_t t = 0;
  if (cfg.demo || now - t < 1000) return;
  t = now;
  if (!canUp) {                                             // didn't start (v38): try again every 5 s
    static uint8_t n = 0;
    if (++n >= 5) { n = 0; canUp = canStart(!cfg.canTx); }
    return;
  }
  twai_status_info_t st;
  if (twai_get_status_info(&st) != ESP_OK) return;
  busErrPs = st.bus_error_count - busErrLast;
  busErrLast = st.bus_error_count;
  canTec = min(255u, (unsigned)st.tx_error_counter);
  canRec = min(255u, (unsigned)st.rx_error_counter);
  canSt = st.state;
  if (!canListen && (busErrPs > 5 || canTec >= 96 || canRec >= 96 || st.state == TWAI_STATE_BUS_OFF)) {
    snprintf(canMsg, sizeof canMsg, "Bus errors (%lu/s): dropped to listen-only", (unsigned long)busErrPs);
    Serial.println(canMsg);
    cfg.canTx = 0;
    saveCfg();
    jobDone();
    waitIdx = -1;
    canStop();
    canUp = canStart(true);
  }
}

// one 8-byte single-shot frame. The CAN task re-sends it only if it lost arbitration,
// and puts it in the capture once the controller confirms it actually went out.
bool canTx8(uint16_t id, const uint8_t* d8) {
  twai_message_t m = {};
  m.identifier       = id;
  m.flags            = TWAI_MSG_FLAG_SS;
  m.data_length_code = 8;
  memcpy(m.data, d8, 8);
  taskENTER_CRITICAL(&txMux); txPend = m; txTries = 0; txPendOn = true; taskEXIT_CRITICAL(&txMux);
  bool ok = twai_transmit(&m, 0) == ESP_OK;
  if (!ok) { taskENTER_CRITICAL(&txMux); txPendOn = false; taskEXIT_CRITICAL(&txMux); }
  return ok;
}

// one request to the PCM (0x7E0)
bool canSend(uint8_t b0, uint8_t b1, uint8_t b2) {
  const uint8_t d[8] = {b0, b1, b2, 0, 0, 0, 0, 0};
  return canTx8(0x7E0, d);
}

int pidIndex(uint8_t pid) {
  for (int i = 0; i < P_N; i++) if (PID_CODE[i] == pid) return i;
  return -1;
}

bool decodePid(uint8_t pid, const uint8_t* d, float& out) {
  switch (pid) {
    case 0x0C: out = ((d[0] << 8) | d[1]) / 4.0f;          return true;   // rpm
    case 0x0D: out = d[0] * 0.621371f;                      return true;   // km/h -> mph
    case 0x05:
    case 0x0F: out = (d[0] - 40) * 1.8f + 32;               return true;   // °C -> °F
    case 0x0E: out = d[0] / 2.0f - 64;                      return true;   // ° BTDC
    case 0x04:
    case 0x11: out = d[0] * 100.0f / 255;                   return true;   // %
    case 0x42: out = ((d[0] << 8) | d[1]) / 1000.0f;        return true;   // volts
    case 0x06:
    case 0x07: out = (d[0] - 128) * 100.0f / 128;           return true;   // fuel trim %
    case 0x01: out = d[0];                                  return true;   // MIL bit + code count
  }
  return false;
}

// ===================== diagnostics engine =====================
void canSendTo(uint16_t id, const uint8_t* d8) { canTx8(id, d8); }

void dgSend(uint16_t req, uint8_t len, const uint8_t* d, uint32_t waitMs) {
  dgReq = req; dgResp = req + 8;
  dgLen = len; memcpy(dgD, d, len);
  dgWaitMs = waitMs;
  dgState = DG_SEND;
}

void jobDone() { job = J_NONE; dgState = DG_IDLE; isoLen = 0; scanListen = false; }

const char* modName(uint16_t req) {      // Ford's usual addresses; the part number is the real tell
  switch (req) {
    case 0x7E0: return "PCM (engine)";
    case 0x7E1: return "TCM (transmission)";
    case 0x760: return "ABS";
    case 0x737: return "RCM (airbag)";
    case 0x720: return "IPC (cluster)";
    case 0x730: return "PSCM (steering)";
    case 0x726: return "BCM (body)";
    case 0x724: return "SCCM (column)";
    case 0x727: return "ACM (radio)";
    case 0x733: return "HVAC";
    case 0x7D0: return "APIM (SYNC)";
    case 0x716: return "GWM (gateway)";
  }
  return "Module";
}

void saveMods() {
  if (!modN) { prefs.remove("modr"); prefs.remove("modp"); return; }
  uint16_t r[MAX_MODS];
  static char p[MAX_MODS][28];
  for (int i = 0; i < modN; i++) { r[i] = mods[i].req; memcpy(p[i], mods[i].pn, 28); }
  prefs.putBytes("modr", r, modN * 2);
  prefs.putBytes("modp", p, modN * 28);
}

void loadMods() {
  modN = min((int)(prefs.getBytesLength("modr") / 2), MAX_MODS);
  uint16_t r[MAX_MODS];
  static char p[MAX_MODS][28];
  if (modN) prefs.getBytes("modr", r, modN * 2);
  bool havePn = prefs.getBytesLength("modp") == (size_t)modN * 28;
  if (havePn && modN) prefs.getBytes("modp", p, modN * 28);
  for (int i = 0; i < modN; i++) {
    mods[i].req = r[i];
    if (havePn) { memcpy(mods[i].pn, p[i], 28); mods[i].pn[27] = 0; } else mods[i].pn[0] = 0;
    strcpy(mods[i].codes, "null");
    mods[i].msg[0] = 0;
  }
}

int modIndex(uint16_t req) {
  for (int i = 0; i < modN; i++) if (mods[i].req == req) return i;
  return -1;
}

void addMod(uint16_t req) {
  if (modN >= MAX_MODS || modIndex(req) >= 0) return;
  Module& M = mods[modN++];
  M.req = req; M.pn[0] = 0; M.msg[0] = 0;
  strcpy(M.codes, "null");
}

bool seenBit(uint16_t id) { return id >= 0x700 && id <= 0x7FF && (seenBits[(id - 0x700) >> 3] >> (id & 7)) & 1; }

int dgSlot(uint8_t mode) { return mode == 0x03 ? 0 : mode == 0x07 ? 1 : mode == 0x0A ? 2 : -1; }

void dgParse(int slot, const uint8_t* b, uint16_t len) {   // [0x43, count, hi, lo, hi, lo ...]
  if (slot < 0) return;
  char* o = dgList[slot];
  const int cap = sizeof dgList[0];
  int n = snprintf(o, cap, "[");
  uint8_t cnt = len >= 2 ? b[1] : 0;
  bool first = true;
  for (int i = 0; i < cnt && 3 + i * 2 < len && n < cap - 12; i++) {
    uint8_t hi = b[2 + i * 2], lo = b[3 + i * 2];
    if (!hi && !lo) continue;
    n += snprintf(o + n, cap - n, "%s\"%c%d%X%02X\"", first ? "" : ",", "PCBU"[hi >> 6], (hi >> 4) & 3, hi & 0x0F, lo);
    first = false;
  }
  snprintf(o + n, cap - n, "]");
}

// UDS 59 02 <mask> then 4-byte records: DTC high, DTC mid, failure type, status
void modParse(Module& M, const uint8_t* b, uint16_t len) {
  const int cap = sizeof M.codes;
  int n = snprintf(M.codes, cap, "[");
  bool first = true;
  for (uint16_t i = 3; i + 3 < len && n < cap - 48; i += 4) {
    uint8_t h = b[i], m = b[i + 1], ft = b[i + 2], st = b[i + 3];
    if (!(h | m | ft) || !(st & 0xAF)) continue;
    const char* s = (st & 0x01) ? "active now" : (st & 0x08) ? "stored" : (st & 0x04) ? "pending" : "history";
    n += snprintf(M.codes + n, cap - n, "%s{\"c\":\"%c%d%X%02X:%02X\",\"s\":\"%s%s\"}", first ? "" : ",",
                  "PCBU"[h >> 6], (h >> 4) & 3, h & 0x0F, m, ft, s, (st & 0x80) ? ", lamp on" : "");
    first = false;
  }
  snprintf(M.codes + n, cap - n, "]");
}

void modPn(Module& M, const uint8_t* b, uint16_t len) {   // 62 <DID hi> <DID lo> ASCII...
  int n = 0;
  for (uint16_t i = 3; i < len && n < 27; i++) {
    char c = b[i];
    if (c >= 0x20 && c <= 0x7E && c != '"' && c != '\\') M.pn[n++] = c;
  }
  while (n && M.pn[n - 1] == ' ') n--;
  M.pn[n] = 0;
}

// decide the next request for the running job, or finish it
void jobStep() {
  isoLen = 0;
  dgState = DG_IDLE;
  switch (job) {
    case J_OBD:
      if (dgQPos >= dgQLen) { jobDone(); return; }
      { uint8_t d[1] = {dgQ[dgQPos]}; dgSend(0x7E0, 1, d, 1500); }
      return;

    case J_SCAN:
      if (scanPhase == 1) {
        while (++scanId <= 0x7F7 && modN < MAX_MODS) {
          if (scanId == 0x7DF) continue;                          // functional broadcast address
          if (scanId != 0x7E0 && seenBit(scanId)) continue;       // someone already talks on it
          bool isReply = false;
          for (int i = 0; i < modN; i++) if (mods[i].req + 8 == scanId) isReply = true;
          if (isReply) continue;
          uint8_t d[2] = {0x3E, 0x00};                            // TesterPresent: "anyone home?"
          dgSend(scanId, 2, d, 50);
          return;
        }
        scanPhase = 2; scanIdx = 0; idTry = 0;
      }
      while (scanIdx < modN && idTry >= 3) { scanIdx++; idTry = 0; }
      if (scanIdx >= modN) {
        saveMods();
        snprintf(modMsg, sizeof modMsg, "Found %d module%s", modN, modN == 1 ? "" : "s");
        jobDone();
        return;
      }
      {
        static const uint16_t DIDS[3] = {0xF113, 0xF111, 0xF188};  // assembly, core, software part numbers
        uint8_t d[3] = {0x22, (uint8_t)(DIDS[idTry] >> 8), (uint8_t)DIDS[idTry]};
        dgSend(mods[scanIdx].req, 3, d, 400);
      }
      return;

    case J_MODS:
      if (mqPos >= mqLen) { jobDone(); return; }
      {
        Module& M = mods[mq[mqPos] & 0x7F];
        if (mq[mqPos] & 0x80) { uint8_t d[4] = {0x14, 0xFF, 0xFF, 0xFF}; dgSend(M.req, 4, d, 2500); }   // clear all codes
        else                  { uint8_t d[3] = {0x19, 0x02, 0xAF}; dgSend(M.req, 3, d, 1500); }         // read codes
      }
      return;
  }
  jobDone();
}

void jobPositive(const uint8_t* b, uint16_t len) {
  switch (job) {
    case J_OBD:
      if (dgD[0] == 0x04) strcpy(dgMsg, "Codes cleared");
      else dgParse(dgSlot(dgD[0]), b, len);
      dgQPos++;
      break;
    case J_SCAN:
      if (scanPhase == 1) addMod(dgReq);
      else { modPn(mods[scanIdx], b, len); scanIdx++; idTry = 0; }
      break;
    case J_MODS: {
      Module& M = mods[mq[mqPos] & 0x7F];
      if (dgD[0] == 0x14) strcpy(M.msg, "Cleared");
      else modParse(M, b, len);
      mqPos++;
      break;
    }
  }
  jobStep();
}

void jobNegative(uint8_t nrc) {
  switch (job) {
    case J_OBD:
      if (dgD[0] == 0x04) {
        if (nrc == 0x22) strcpy(dgMsg, "ECU won't clear with the engine running");
        else snprintf(dgMsg, sizeof dgMsg, "ECU refused to clear (code %02X)", nrc);
      }
      dgQPos++;                                                   // mode 0A unsupported just stays "null"
      break;
    case J_SCAN:
      if (scanPhase == 1) addMod(dgReq);                          // a refusal still means "I'm here"
      else idTry++;
      break;
    case J_MODS: {
      Module& M = mods[mq[mqPos] & 0x7F];
      if (dgD[0] == 0x14) {
        if (nrc == 0x22) strcpy(M.msg, "Won't clear right now (engine running?)");
        else snprintf(M.msg, sizeof M.msg, "Refused to clear (code %02X)", nrc);
      } else snprintf(M.msg, sizeof M.msg, "Refused to read codes (code %02X)", nrc);
      mqPos++;
      break;
    }
  }
  jobStep();
}

void jobTimeout() {
  switch (job) {
    case J_OBD:
      if (dgD[0] == 0x04) strcpy(dgMsg, "No answer to the clear request");
      dgQPos++;
      break;
    case J_SCAN:
      if (scanPhase == 2) idTry++;                                // phase 1: nobody at this address
      break;
    case J_MODS:
      strcpy(mods[mq[mqPos] & 0x7F].msg, "No answer");
      mqPos++;
      break;
  }
  jobStep();
}

// ---- which PIDs the engine computer has (v41) ----
// Read once and kept: list 00 names PIDs 01-20, list 20 names 21-40, and so on. Its main use is to see if air-fuel ratio
// (24 / 34 measured, 44 target) can be asked for. Another tool's replies count too, so this can fill in without Transmit.
int pidSupNext() {                       // next list to read, -1 = all known
  if (!(pidSup.have & 1)) return 0;
  for (int k = 1; k < 4; k++) {
    if (!(pidSup.m[k - 1] & 1)) return -1;                 // the list before says there's no more
    if (!(pidSup.have >> k & 1)) return k;
  }
  return -1;
}
void pidSupSee(int k, uint32_t v) {
  if ((pidSup.have >> k & 1) && pidSup.m[k] == v) return;
  pidSup.have |= 1 << k; pidSup.m[k] = v;
  pidSupFail = false;
  prefs.putBytes("pids", &pidSup, sizeof pidSup);
  char ev[48];
  snprintf(ev, sizeof ev, "PID list %02X: %08lX", k << 5, (unsigned long)v);
  recText(0x12, ev, strlen(ev));
  Serial.println(ev);
}
// Called from the poller when the bus is ours and the engine runs. True = a list was just asked for, or its reply is due.
bool pidSupAsk(uint32_t now) {
  static uint32_t at = 0;
  static uint8_t tries = 0;              // 8 per start of the box: 4 lists and some spare
  static int8_t asked = -1;
  int k = pidSupNext();
  if (asked >= 0 && asked == k && now - at < POLL_TIMEOUT_MS) return true;
  asked = -1;
  if (k < 0 || (at && now - at < 1000)) return false;      // one a second, between the normal requests
  if (tries >= 8) { pidSupFail = true; return false; }
  if (!canSend(0x02, 0x01, k << 5)) return false;
  asked = k; at = lastSend = now; tries++;
  return true;
}

// ---- live data replies (Mode 01) ----
void mode01(const uint8_t* b, uint16_t len, uint32_t now) {
  if (b[0] == 0x41 && len >= 6 && !(b[1] & 0x1F) && b[1] <= 0x60)        // a "which PIDs do you have" list (v41)
    pidSupSee(b[1] >> 5, ((uint32_t)b[2] << 24) | ((uint32_t)b[3] << 16) | (b[4] << 8) | b[5]);
  if (b[0] == 0x41 && len >= 3) {
    int i = pidIndex(b[1]);
    uint8_t need = (b[1] == 0x0C || b[1] == 0x42) ? 2 : 1;
    float v;
    if (i >= 0 && len >= 2 + need && decodePid(b[1], b + 2, v)) {
      if (!bcFresh(i)) { pv[i] = v; pt[i] = now; }          // a fresh broadcast beats a polled reply
      pmiss[i] = 0; pdead[i] = false;
      if (i == P_MON) { milOn = b[2] & 0x80; dtcCnt = b[2] & 0x7F; }
      if (i == waitIdx) { waitIdx = -1; pollDoneT = now; }
    }
  } else if (b[0] == 0x7F && len >= 3 && b[1] == 0x01 && waitIdx >= 0) {   // PID not supported
    if (waitIdx > P_SPD) pdead[waitIdx] = true;
    waitIdx = -1; pollDoneT = now;
  }
}

// ---- a complete reply to the running job ----
void jobReply(const uint8_t* b, uint16_t len, uint32_t now) {
  if (len < 1) return;
  if (b[0] == 0x41) { mode01(b, len, now); return; }               // UltraGauge chatter on 7E8
  uint8_t svc = dgD[0];
  if (b[0] == 0x7F && len >= 3 && b[1] == svc) {
    if (b[2] == 0x78) { dgSentAt = now; if (dgWaitMs < 3000) dgWaitMs = 3000; return; }   // "busy, wait"
    jobNegative(b[2]);
    return;
  }
  if (b[0] == svc + 0x40) jobPositive(b, len);
}

// ---- ISO-TP receive for the running job (single, first and consecutive frames) ----
void isoRx(const uint8_t* d, uint8_t dlc, uint32_t now) {
  uint8_t pci = d[0] >> 4;
  if (pci == 0) {
    uint8_t len = d[0] & 0x0F;
    if (len && len < dlc) jobReply(d + 1, len, now);
  } else if (pci == 1) {
    isoLen = ((d[0] & 0x0F) << 8) | d[1];
    if (isoLen < 8 || isoLen > sizeof isoBuf) { isoLen = 0; return; }
    memcpy(isoBuf, d + 2, 6);
    isoGot = 6; isoSeq = 1;
    const uint8_t fc[8] = {0x30, 0x00, 0x00, 0, 0, 0, 0, 0};        // flow control: send the rest, no delay
    canSendTo(dgReq, fc);
    dgSentAt = now;
  } else if (pci == 2 && isoLen) {
    if ((d[0] & 0x0F) != (isoSeq & 0x0F)) { isoLen = 0; return; }
    isoSeq++;
    uint16_t take = min((uint16_t)7, (uint16_t)(isoLen - isoGot));
    memcpy(isoBuf + isoGot, d + 1, take);
    isoGot += take;
    dgSentAt = now;
    if (isoGot >= isoLen) { uint16_t L = isoLen; isoLen = 0; jobReply(isoBuf, L, now); }
  }
}

// ---- starting jobs ----
bool jobBusy() { return job != J_NONE; }

void dgStart(bool clear) {                 // generic OBD codes from the PCM
  if (jobBusy()) { strcpy(dgMsg, "Busy with another request, try again"); return; }
  dgQLen = 0;
  if (clear) dgQ[dgQLen++] = 0x04;        // clear, then read everything back
  dgQ[dgQLen++] = 0x03;                    // stored
  dgQ[dgQLen++] = 0x07;                    // pending
  dgQ[dgQLen++] = 0x0A;                    // permanent
  dgQPos = 0;
  for (int i = 0; i < 3; i++) strcpy(dgList[i], "null");
  dgMsg[0] = 0;
  if (cfg.demo) {
    strcpy(dgList[0], "[\"P0133\"]"); strcpy(dgList[1], "[]"); strcpy(dgList[2], "[]");
    strcpy(dgMsg, clear ? "Demo: pretended to clear" : "Demo codes");
    return;
  }
  if (!cfg.canTx) { strcpy(dgMsg, "Listen-only: turn on Transmit (Setup, Car connection) to read codes"); return; }
  if (otherTool()) { strcpy(dgMsg, "Another scan tool is talking to the car: unplug it or wait"); return; }
  job = J_OBD; dgStartAt = millis();
  jobStep();
}

void modsScan() {
  if (jobBusy()) { strcpy(modMsg, "Busy with another request, try again"); return; }
  modN = 0; modMsg[0] = 0;
  if (cfg.demo) {
    const uint16_t r[5] = {0x720, 0x730, 0x737, 0x760, 0x7E0};
    const char* p[5] = {"DEMO-10849-AA", "DEMO-3F964-AB", "DEMO-14B321-AC", "DEMO-2C405-AD", "DEMO-12A650-AE"};
    for (int i = 0; i < 5; i++) { addMod(r[i]); strcpy(mods[i].pn, p[i]); }
    strcpy(modMsg, "Demo: found 5 modules");
    return;
  }
  if (!cfg.canTx) { strcpy(modMsg, "Listen-only: turn on Transmit (Setup, Car connection) to scan"); loadMods(); return; }
  if (otherTool()) { strcpy(modMsg, "Another scan tool is talking to the car: unplug it or wait"); loadMods(); return; }
  memset(seenBits, 0, sizeof seenBits);
  job = J_SCAN; scanPhase = 0; scanId = 0x6FF;
  scanListen = true; scanListenT = dgStartAt = millis();   // listen first so we skip IDs already in use
}

void modsQueue(int i, bool clear) {
  if (i < 0 || i >= modN || mqLen > (int)sizeof mq - 2) return;
  mods[i].msg[0] = 0;
  if (clear) mq[mqLen++] = i | 0x80;
  mq[mqLen++] = i;
}

void modsRun() {
  if (!mqLen) return;
  if (cfg.demo) {
    for (int k = 0; k < mqLen; k++) {
      Module& M = mods[mq[k] & 0x7F];
      if (mq[k] & 0x80) { strcpy(M.codes, "[]"); strcpy(M.msg, "Cleared"); }
      else if (strcmp(M.codes, "[]") || !M.msg[0]) strcpy(M.codes, M.req == 0x760 ? "[{\"c\":\"C1145:24\",\"s\":\"stored\"}]" : "[]");
    }
    mqLen = 0;
    return;
  }
  if (!cfg.canTx) { strcpy(modMsg, "Listen-only: turn on Transmit (Setup, Car connection)"); mqLen = 0; return; }
  if (otherTool()) { strcpy(modMsg, "Another scan tool is talking to the car: unplug it or wait"); mqLen = 0; return; }
  job = J_MODS; mqPos = 0; dgStartAt = millis();
  jobStep();
}

// ===================== recording (.rec) + ID table =====================
// Record writes ONE file with everything on one clock: decoded log rows, every raw CAN frame,
// marks and notes. Layout (little-endian): "ESPOBDR1", u32 header length, header text
// (key=value lines: firmware, start time, settings, CSV column names), then records, each
// [type u8][t u32 = 10 us units since start] + payload:
//   0x01 std frame rx  [id u16][dlc u8][data]     0x02 ext frame rx  [id u32][dlc u8][data]
//   0x03 std frame tx  (as 0x01, sent by the box)  0x04 ext frame tx  (as 0x02)
//   0x10 decoded row   [len u16][CSV text]         0x11 mark          [n u16]
//   0x12 note          [len u16][text]             0x13 clock         [unix s u32][us u32]
// No index and nothing written at the end: a recording cut off by power loss stays readable up
// to the last flush (once a second). The box's WiFi page can split it into CSV and candump text.
int64_t  recT0 = 0;
uint32_t recFrames = 0;

void recWrite() {
  if (!logF || !capLen) { capLen = 0; return; }
  if (logF.write((const uint8_t*)capBuf, capLen) != (size_t)capLen) { logF.close(); logName[0] = 0; sdOk = false; }
  capLen = 0;
}
uint32_t recT(int64_t us) { return (uint32_t)((us - recT0) / 10); }
void recRoom(int n) { if (capLen + n > (int)sizeof capBuf) recWrite(); }
void recHead(uint8_t type, uint32_t t) { capBuf[capLen++] = type; memcpy(capBuf + capLen, &t, 4); capLen += 4; }

void recFrame(const twai_message_t& m, int64_t us, bool own) {
  if (!logF || us < recT0) return;        // v38: a frame from just before Record would get a time ~12 h ahead
  bool ext = m.flags & TWAI_MSG_FLAG_EXTD;
  uint8_t n = min((int)m.data_length_code, 8);
  recRoom(18);
  recHead(ext ? (own ? 4 : 2) : (own ? 3 : 1), recT(us));
  if (ext) { uint32_t id = m.identifier; memcpy(capBuf + capLen, &id, 4); capLen += 4; }
  else     { uint16_t id = m.identifier; memcpy(capBuf + capLen, &id, 2); capLen += 2; }
  capBuf[capLen++] = n;
  memcpy(capBuf + capLen, m.data, n); capLen += n;
  recFrames++;
}

void recText(uint8_t type, const char* txt, int n) {
  if (!logF) return;
  n = min(n, 2000);
  recRoom(7 + n);
  recHead(type, recT(esp_timer_get_time()));
  uint16_t L = n; memcpy(capBuf + capLen, &L, 2); capLen += 2;
  memcpy(capBuf + capLen, txt, n); capLen += n;
}

void recMark(uint16_t k) {
  if (!logF) return;
  recRoom(7);
  recHead(0x11, recT(esp_timer_get_time()));
  memcpy(capBuf + capLen, &k, 2); capLen += 2;
}

void recClock() {                        // ties the recording clock to wall-clock time
  if (!logF) return;
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  int64_t us = esp_timer_get_time();
  recRoom(13);
  recHead(0x13, recT(us));
  uint32_t a = timeSet ? tv.tv_sec : 0, b = tv.tv_usec;
  memcpy(capBuf + capLen, &a, 4); memcpy(capBuf + capLen + 4, &b, 4); capLen += 8;
}

void capTick(uint32_t now) {
  static uint32_t lost = 0;               // v43: frames that didn't fit in rxQ get a note in the recording
  uint32_t d = rxQDrop;
  if (d != lost) {
    char ev[48];
    snprintf(ev, sizeof ev, "CAN frames lost: %lu", (unsigned long)(d - lost));
    recText(0x12, ev, strlen(ev));
    lost = d;
  }
  if (logF && now - capFlushAt > 1000) { recWrite(); if (logF) logF.flush(); capFlushAt = now; }
}

void idTrack(const twai_message_t& m, uint32_t now) {
  if (now - idViewAt > 3000) return;
  int k = 0;
  while (k < idN && ids[k].id != m.identifier) k++;
  if (k == idN) {
    if (idN >= MAX_IDS) return;
    ids[k] = IdStat();
    ids[k].id = m.identifier;
    idN++;
  }
  IdStat& s = ids[k];
  for (int b = 0; b < m.data_length_code && b < 8; b++) if (s.seen && s.d[b] != m.data[b]) s.chg |= 1 << b;
  memcpy(s.d, m.data, 8);
  s.seen = true;
  s.dlc = m.data_length_code;
  s.cnt++;
}

void idTick(uint32_t now) {
  static uint32_t t = 0;
  if (now - t < 1000) return;
  t = now;
  for (int k = 0; k < idN; k++) { ids[k].rate = ids[k].cnt; ids[k].cnt = 0; ids[k].chgShow = ids[k].chg; ids[k].chg = 0; }
}

// Reads every frame on the bus: keeps the "bus alive" clock, feeds capture + ID table,
// and decodes PCM replies. Replies to the UltraGauge's requests get picked up too.
void canRx() {
  CapItem it;
  while (xQueueReceive(rxQ, &it, 0) == pdTRUE) {
    const twai_message_t& m = it.m;
    int64_t itUs = ((int64_t)it.tHi << 32) | it.tLo;
    if (it.own) { if (logF) recFrame(m, itUs, true); continue; }   // our own frame, confirmed sent
    uint32_t now = millis();
    lastRxFrame = now;
    frameCount++;
    if (logF) recFrame(m, itUs, false);
    idTrack(m, now);
    if ((m.flags & TWAI_MSG_FLAG_EXTD) || m.data_length_code < 2) continue;
    uint16_t id = m.identifier;
    if (scanListen && id >= 0x700 && id <= 0x7FF) seenBits[(id - 0x700) >> 3] |= 1 << (id & 7);
    if (id == 0x7DF || (id >= 0x7E0 && id <= 0x7E7)) otherToolT = now;   // a request we didn't send
    if (id == 0x201 && m.data_length_code >= 6) {            // rpm + vehicle speed, 100 Hz
      uint16_t r = (m.data[0] << 8) | m.data[1];
      if (r < 10000) bcSet(P_RPM, r, now);
      uint16_t s = (m.data[4] << 8) | m.data[5];
      if (s < 30000) bcSet(P_SPD, s * (0.621371f / 100), now);
    } else if (id == 0x4B0 && m.data_length_code >= 8) {     // 4 wheel speeds
      for (int k = 0; k < 4; k++) whl[k] = (((m.data[k * 2] << 8) | m.data[k * 2 + 1]) - 10000) * (0.621371f / 100);
      whlT = now;
      if (tpGood) tireSee();
    } else if (id == 0x424 && m.data_length_code >= 8) {     // load, throttle, intake air, 10 Hz
      bcSet(P_LOAD, m.data[2] * 100 / 255.0f, now);
      bcSet(P_TPS, m.data[6] * 100 / 255.0f, now);
      bcSet(P_IAT, (m.data[7] - 40) * 1.8f + 32, now);
    } else if (id == 0x428 && m.data_length_code >= 2) {     // battery volts, 10 Hz (v40)
      voltSee(m.data[1], now);
    } else if (id == 0x280 && m.data_length_code >= 3) {     // fuel used, running count (v41)
      fuelSee(m.data[2], now);
    } else if (id == 0x420 && m.data_length_code >= 1) {     // coolant, 10 Hz
      bcSet(P_ECT, (m.data[0] - 40) * 1.8f + 32, now);
    } else if (id == 0x231) {                                // PCM gear, 100 Hz: 1-5, F = clutch in / neutral
      pcmGear = m.data[0] >> 4; pcmGearT = now;
      if (pcmGear >= 1 && pcmGear <= 5) lastPcmGear = pcmGear;
    } else if (id == 0x0FD && m.data_length_code >= 4) {     // accelerator pedal 0-200, 50 Hz
      pedalRaw = m.data[3]; pedalT = now;
    } else if (id == 0x090 && m.data_length_code >= 8) {     // car's own forward g (b6-7), 100 Hz
      accCarRaw = (((m.data[6] << 8) | m.data[7]) - 6110) / 1024.0f;
      accLatRaw = (((m.data[4] << 8) | m.data[5]) - 51156) / 1024.0f; accCarT = now;
    } else if (id == 0x190 && m.data_length_code >= 3) {     // b2: bit4 clutch pedal down, bit6 brake switch
      b190 = m.data[2]; b190T = now;
    } else if (id == 0x091 && m.data_length_code >= 6) {     // probable second yaw rate (flat when steering parked)
      yaw2Raw = (m.data[4] << 8) | m.data[5]; yaw2T = now;
    } else if (id == 0x080 && m.data_length_code >= 4) {     // steering wheel angle, ~70 Hz
      steerRaw = (m.data[0] << 8) | m.data[1];               // offset form, 0.1 deg/count, centre ~10078
      float mag = (((m.data[2] & 0x7F) << 8) | m.data[3]) * (360.0f / 8192);   // signed form: b2 bit7 = right
      steerDeg = (m.data[2] & 0x80) ? -mag : mag;
      steerT = now;
    } else if (id == 0x20F && m.data_length_code >= 2) {     // probable brake pressure
      brkP20F = (m.data[0] << 8) | m.data[1]; brkP20FT = now;
    } else if (id == 0x212 && m.data_length_code >= 8) {     // probable brake pressure; b4 bit 0 = TC on (v27)
      brkP212 = (m.data[6] << 8) | m.data[7]; brkP212T = now;
      tc212 = m.data[4]; tc212T = now;
    } else if (id == 0x211 && m.data_length_code >= 6) {     // ABS/ESC status: b5 0x48 = TC on, 0x00 = off (v27)
      tc211 = m.data[5]; tc211T = now;
      slipSee(m.data[4], now);                               // b4: ABS / ESC working (v42)
    } else if (id == 0x1A1) {                                // the radio asking for a TC change (v27)
      radio1A1T = now;
    } else if (id == 0x433 && m.data_length_code >= 4) {     // hand brake, 10 Hz (v30)
      hbRaw = m.data[3]; hbT = now;
    } else if (id == 0x430 && m.data_length_code >= 1) {     // fuel level (filtered), 10 Hz (v32)
      if (!fuelT || now - fuelT > 3000) fuelSince = now;
      fuelRaw = m.data[0]; fuelT = now;
      if (m.data_length_code >= 4) {                         // outside temperature (v39); -50 to 60 C, else no reading
        uint16_t o = ((m.data[2] << 8) | m.data[3]) & 0x3FF;
        if (o >= 40 && o <= 480) { oatRaw = o; oatT = now; }
      }
    } else if (id == 0x200 && m.data_length_code >= 6) {     // engine torque (v39)
      tqRaw = (int16_t)(((m.data[4] << 8) | m.data[5]) - 10000); tqT = now;
    } else if (id == 0x4F2 && m.data_length_code >= 3) {     // odometer (v39)
      odoKm = ((uint32_t)m.data[0] << 16) | (m.data[1] << 8) | m.data[2]; odoT = now;
    } else if (id == 0x364 && m.data_length_code >= 2) {     // MAP, kPa
      mapKpa = m.data[1] / 2.0f; mapT = now;
    } else if (id == 0x073 && m.data_length_code >= 2) {     // probable yaw rate
      yawRaw = (m.data[0] << 8) | m.data[1]; yawT = now;
    }
    if (dgState == DG_WAIT && id == dgResp) { isoRx(m.data, m.data_length_code, now); continue; }
    if (id == 0x7E8 && (m.data[0] >> 4) == 0) {                   // single-frame live data reply
      uint8_t len = m.data[0] & 0x0F;
      if (len && len < m.data_length_code) mode01(m.data + 1, len, now);
    }
  }
}

// ===================== polling =====================
bool bcFresh(int i)  { return bcT[i] && millis() - bcT[i] < BC_STALE_MS; }
bool bcRpmFresh()    { return bcFresh(P_RPM); }
void bcSet(int i, float v, uint32_t now) { pv[i] = v; pt[i] = now; bcT[i] = now; }
// Battery volts from the broadcast (v40). It flips between two 0.1 V steps several times a second, so the gauge gets
// about a 1 s average that only moves once it's clearly in the next step.
// LOW VOLTS: engine running under 12.8 V for 20 s = the alternator isn't charging (this car's normal is 14.3-14.6; the
// 20 s let it come up after a start). Engine off under 11.8 V for 10 s = the battery is low.
// Engine start: volts just before, and the lowest while cranking (a dip of 0.7 V or more in the 5 s before it runs).
const float VOLT_NOCHARGE = 12.8f, VOLT_LOW_OFF = 11.8f;
void voltSee(uint8_t raw, uint32_t now) {
  static float avg = 0, shown = 0, rest = 0, dip = 99;
  static uint32_t last = 0, badT = 0, dipT = 0;
  static int restN = 0;
  static bool wasRun = false;
  if (raw < 50 || raw > 180) return;                      // 5-18 V, else not a reading
  float v = raw / 10.0f;
  bool gap = !last || now - last > 1000;
  last = now;
  if (gap) { avg = shown = v; badT = 0; restN = 0; dip = 99; }
  avg += (v - avg) * 0.1f;
  if (fabsf(avg - shown) > 0.06f) shown = roundf(avg * 10) / 10;
  bcSet(P_VOLT, shown, now);

  bool known = fresh(P_RPM, 1000), run = known && pv[P_RPM] >= ENGINE_ON_RPM;
  if (run != wasRun) {
    if (run && !gap && restN >= 3) {                      // the engine just started, and the box saw it
      startRest = rest;
      startMin = dip < rest - 0.7f ? dip : -1;
      char ev[80];
      if (startMin > 0) snprintf(ev, sizeof ev, "Engine start: %.1f V before, lowest %.1f V cranking", startRest, startMin);
      else              snprintf(ev, sizeof ev, "Engine start: %.1f V before, cranking not seen", startRest);
      recText(0x12, ev, strlen(ev));
    }
    wasRun = run; badT = 0; voltLow = 0; restN = 0; dip = 99;
  }
  if (known && !run) {
    if (dip < 99 && now - dipT > 5000) { dip = 99; restN = 0; }        // no start came of it: blower, lights
    if (!restN) rest = v;
    if (v > rest - 0.5f) { rest += (v - rest) * 0.1f; if (restN < 100) restN++; }
    else { if (dip == 99) dipT = now; dip = min(dip, v); }
  }
  bool bad = known && avg < (run ? VOLT_NOCHARGE : VOLT_LOW_OFF);
  if (voltLow) { if (avg > (run ? VOLT_NOCHARGE : VOLT_LOW_OFF) + 0.3f) { voltLow = 0; badT = 0; } }
  else if (!bad) badT = 0;
  else if (!badT) badT = now;
  else if (now - badT > (run ? 20000u : 10000u)) {
    voltLow = run ? 1 : 2;
    char ev[80];
    snprintf(ev, sizeof ev, run ? "Low volts: %.1f V with the engine running" : "Low volts: %.1f V, engine off", avg);
    recText(0x12, ev, strlen(ev));
  }
}
bool wantPoll(int i) { return !pdead[i] && !(BC_PID[i] && bcFresh(i)); }
bool otherTool()  { return otherToolT && millis() - otherToolT < OTHER_TOOL_MS; }

// Normal: the car broadcasts rpm/speed/load/throttle/temps, so poll only what's left
// (advance, trims, check-engine status), one request per POLL_SLOT_MS, round robin.
// No rpm/speed broadcast (stale): those two go back in every other slot at full speed.
bool fastPoll() { return !bcFresh(P_RPM) || !bcFresh(P_SPD); }
int nextPid() {
  static bool fastTurn = false, rpmNext = false;
  if (fastPoll() && (fastTurn = !fastTurn)) {
    rpmNext = !rpmNext;
    int a = rpmNext ? P_RPM : P_SPD, b = rpmNext ? P_SPD : P_RPM;
    if (!bcFresh(a)) return a;
    if (!bcFresh(b)) return b;
  }
  for (int n = 0; n < P_N; n++) {
    int p = rrI;
    rrI = (rrI + 1) % P_N;
    if (wantPoll(p)) return p;
  }
  return P_MON;
}

void sendRequest(int i) {
  if (canSend(0x02, 0x01, PID_CODE[i])) { waitIdx = i; sentAt = lastSend = millis(); }
}

void pollTick(uint32_t now) {
  bool alive = lastRxFrame && now - lastRxFrame <= BUS_ALIVE_MS;
  if (waitIdx >= 0 && now - sentAt >= POLL_TIMEOUT_MS) {
    if (waitIdx > P_SPD && ++pmiss[waitIdx] >= 10) pdead[waitIdx] = true;
    waitIdx = -1; pollDoneT = now;
  }

  if (!cfg.canTx || canListen) return;                    // listen-only: never transmit
  if (tcrSt == TCR_CMD || tcrSt == TCR_ZERO) return;       // a TC request pair is going out (v27)

  if (otherTool()) {                                       // UltraGauge etc. on the bus: stay silent,
    waitIdx = -1;                                          // just read the PCM's replies to it
    if (job != J_NONE) {
      strcpy(job == J_OBD ? dgMsg : modMsg, "Another scan tool started talking: stopped");
      if (job == J_SCAN) loadMods();
      jobDone();
    }
    return;
  }

  if (job != J_NONE) {                                     // a diagnostics job has the bus to itself
    if (!alive) {
      if (now - dgStartAt > 3000 && now - lastRxFrame > 3000) {
        const char* m = "Car is asleep. Turn the key on and try again.";
        strcpy(job == J_OBD ? dgMsg : modMsg, m);
        if (job == J_SCAN) loadMods();                     // keep the last good list
        jobDone();
      }
      return;
    }
    if (job == J_SCAN && scanPhase == 0) {                   // listening before we ping anyone
      if (now - scanListenT > 1500) { scanListen = false; scanPhase = 1; jobStep(); }
      return;
    }
    if (dgState == DG_SEND && waitIdx < 0) {
      uint8_t f[8] = {dgLen, 0, 0, 0, 0, 0, 0, 0};
      memcpy(f + 1, dgD, dgLen);
      canSendTo(dgReq, f);
      dgState = DG_WAIT; dgSentAt = now; isoLen = 0;
    } else if (dgState == DG_WAIT && now - dgSentAt > dgWaitMs) {
      jobTimeout();
    }
    return;
  }

  if (!alive) { waitIdx = -1; return; }                   // bus asleep: say nothing
  if (waitIdx >= 0) return;
  // Engine off (under ENGINE_ON_RPM for RUN_EXIT_MS): no polling at all, just listen (v26). Rpm comes
  // from the 0x201 broadcast, so the box still sees the engine start. Code read/clear jobs (above) still run.
  if (state == S_RUN && now - pollDoneT >= POLL_GAP_MS && (fastPoll() || now - lastSend >= POLL_SLOT_MS)) {
    if (!pidSupAsk(now)) sendRequest(nextPid());           // v41: the PID lists first, until they're known
  }
}

// ===================== traction control (v27) =====================
// Status from the ABS module's broadcasts (works listen-only). A change is asked for the same way the
// radio's menu does it: 0x1A1 command, all zeros 23 ms later. CAN frames carry no sender, so the ABS
// module can't tell the box from the radio. Needs Transmit on; allowed while the UltraGauge is active
// (this isn't a PCM request). One retry, then "not accepted". Never sent while the radio is sending one.
int8_t tcState() {                       // 1 on, 0 off, -1 unknown
  uint32_t now = millis();
  if (tc212T && now - tc212T < 1000) return tc212 & 1;
  if (tc211T && now - tc211T < 500) return (tc211 & 0x48) ? 1 : 0;
  return -1;
}

bool tcShows(bool on) {                  // either status signal already shows the wanted setting
  uint32_t now = millis();
  bool a = tc211T && now - tc211T < 500 && ((tc211 & 0x48) != 0) == on;
  bool b = tc212T && now - tc212T < 1000 && (tc212 & 1) == on;
  return a || b;
}

const char* tcBlocked() {                // why a request can't go out right now (nullptr = it can)
  uint32_t now = millis();
  if (cfg.demo) return "Demo data is on";
  if (!cfg.canTx || canListen) return "Needs Transmit on (Setup, Car connection)";
  if (!lastRxFrame || now - lastRxFrame > BUS_ALIVE_MS) return "Car is asleep";
  if (job != J_NONE) return "Busy reading codes, try again";
  if (radio1A1T && now - radio1A1T < 1000) return "The radio is changing TC right now";
  if (tcrSt != TCR_IDLE) return "Already sending";
  return nullptr;
}

bool tcRequest(bool on, bool autoReq) {
  const char* why = tcBlocked();
  if (why) { snprintf(tcMsg, sizeof tcMsg, "%s", why); return false; }
  tcMsg[0] = 0;
  tcrWant = on; tcrAuto = autoReq; tcrTries = 0; tcrSt = TCR_CMD; tcrT = millis();
  return true;
}

void tcFinish(uint8_t result, const char* ev) {
  tcrSt = TCR_IDLE; tcrResult = result; tcrCount++;
  strncpy(tcMsg, ev, sizeof tcMsg - 1); tcMsg[sizeof tcMsg - 1] = 0;
  recText(0x12, ev, strlen(ev));
  Serial.println(ev);
}

void tcTick(uint32_t now) {
  // Turn TC off at every start (Setup, default off): decided once per key cycle, the first time the engine
  // runs with the TC status known. So a TC you turn back on mid-drive stays on. The ABS frames stopping
  // for 3 s (key off) starts a new key cycle.
  static uint32_t runT = 0;                              // engine running for 8 s (v29: 2 s was accepted only half the
                                                         // time; the ABS module takes ~6-7 s after start, about when the radio boots)
  if (state != S_RUN) runT = 0; else if (!runT) runT = now ? now : 1;
  if (tc212T && now - tc212T > 3000) tcAutoDone = false;
  if (!tcAutoDone && tcrSt == TCR_IDLE && runT && now - runT > TC_AUTO_DELAY_MS && tcState() >= 0 &&
      job == J_NONE) {                                  // v38: reading codes just then: wait for it, don't skip this start
    tcAutoDone = true;
    if (cfg.tcAutoOff && tcState() == 1) tcRequest(false, true);
  }
  if (tcrSt == TCR_IDLE) return;
  if (!cfg.canTx || canListen) { tcFinish(3, "TC request not accepted (Transmit went off)"); return; }
  static const uint8_t OFF[8] = {0x0C, 0x01, 0x40, 0, 0, 0, 0, 0}, ON[8] = {0x08, 0x02, 0x80, 0, 0, 0, 0, 0}, ZERO[8] = {0};
  switch (tcrSt) {
    case TCR_CMD:                                          // command frame, once the last frame has gone out
      if (txPendOn && now - tcrT < 100) return;
      if (canTx8(0x1A1, tcrWant ? ON : OFF)) {
        char ev[40];
        snprintf(ev, sizeof ev, "TC %s sent%s%s", tcrWant ? "on" : "off", tcrAuto ? " (auto)" : "", tcrTries ? " (retry)" : "");
        recText(0x12, ev, strlen(ev));
        tcrT = now; tcrSt = TCR_ZERO;
      } else if (now - tcrT > 200) tcFinish(3, "TC request not accepted (couldn't send)");
      return;
    case TCR_ZERO:                                         // all zeros 23 ms later, like the radio
      if (now - tcrT < 23 || (txPendOn && now - tcrT < 60)) return;
      canTx8(0x1A1, ZERO);
      tcrT = now; tcrSt = TCR_WAIT;
      return;
    case TCR_WAIT:                                         // ABS answers in 0x211 ~60 ms, 0x212 ~150 ms
      if (tcShows(tcrWant)) { tcFinish(2, tcrWant ? "TC confirmed on" : "TC confirmed off"); return; }
      if (now - tcrT > 500) {
        if (++tcrTries < 2 && !(radio1A1T && now - radio1A1T < 1000)) { tcrSt = TCR_CMD; tcrT = now; }
        else tcFinish(3, "TC request not accepted");
      }
      return;
  }
}

void handleTc() {                        // /tc?set=0|1 asks for a change; /tc alone = status
  if (hasA("set")) {
    if (!tcRequest(argA("set") == "1", false)) { reply(409, "text/plain", tcMsg); return; }
  }
  int8_t ts = tcState();
  char b[120];
  snprintf(b, sizeof b, "{\"tc\":%s,\"busy\":%d,\"msg\":\"%s\",\"auto\":%u}",
           ts < 0 ? "null" : ts ? "1" : "0", tcrSt != TCR_IDLE, tcMsg, cfg.tcAutoOff);
  reply(200, "application/json", b);
}

// ===================== IMU (LSM6DS3, raw registers, no library) =====================
void imuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

bool imuInit() {
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(0x0F);                                      // WHO_AM_I
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)IMU_ADDR, (uint8_t)1) != 1) return false;
  uint8_t who = Wire.read();
  if (who != 0x69 && who != 0x6A) { Serial.printf("IMU WHO_AM_I = 0x%02X ?\n", who); return false; }
  imuWrite(0x12, 0x44);   // CTRL3_C: block data update + register auto-increment
  imuWrite(0x10, 0x58);   // CTRL1_XL: 208 Hz, +/-4 g
  return true;
}

// G-meter source: the car's own sensor (0x090, 100 Hz, works listen-only). The box IMU is the
// fallback when 0x090 is stale for more than 500 ms.
// The box sits on a sloped panel (~25 deg, facing back), so the IMU is leveled first: averaging
// the accel vector for 2 s at a standstill gives "down", and a rotation turns that into -Z. That
// also stops bumps leaking into the forward axis. It re-levels at every 2 s standstill with the
// engine running, and Zero forces it. After leveling the old fwd/flipZ axis choice still applies.
bool carGFresh() { return accCarT && millis() - accCarT < 500; }
bool gOk()       { return carGFresh() || imuOk; }
bool brakeKnown() { return b190T && millis() - b190T < 500; }
bool brakeOn()    { return brakeKnown() && ((b190 >> 6) & 1); }
bool clutchKnown() { return brakeKnown(); }                      // same frame (0x190)
bool clutchDown()  { return clutchKnown() && ((b190 >> 4) & 1); }

float lvSum[3];
int   lvN = 0, lvForce = 0;
float lvMin = 9, lvMax = 0;

void startZero() { lvForce = 1; lvN = 0; }

// Rotation taking the measured "up" (at rest) to whichever of +Z / -Z is nearer, so only the
// mounting tilt is removed (never more than 90 deg) and the axes keep the directions the
// fwd/flipZ settings were checked against.
void levelFrom(const float m[3]) {
  float n = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
  if (n < 0.5f) return;
  if (m[2] < 0) n = -n;                  // board Z points down: level to -Z (R(-u) = +Z)
  float u[3] = {m[0] / n, m[1] / n, m[2] / n};
  float k[3] = {u[1], -u[0], 0};         // u x (0,0,1)
  float sn = sqrtf(k[0] * k[0] + k[1] * k[1]), c = u[2];
  float R[9];
  if (sn < 1e-4f) {                      // already level
    float I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    memcpy(R, I, sizeof R);
  } else {                               // Rodrigues: R = I + K + K^2 (1-c)/s^2
    float K[9] = {0, -k[2], k[1], k[2], 0, -k[0], -k[1], k[0], 0};
    float q = (1 - c) / (sn * sn);
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++) {
        float kk = 0;
        for (int t = 0; t < 3; t++) kk += K[i * 3 + t] * K[t * 3 + j];
        R[i * 3 + j] = (i == j) + K[i * 3 + j] + kk * q;
      }
  }
  float diff = 0;
  for (int i = 0; i < 9; i++) diff = max(diff, fabsf(R[i] - cfg.lv[i]));
  memcpy(cfg.lv, R, sizeof R);
  bool first = !cfg.lvOk;
  cfg.lvOk = 1; cfg.ox = cfg.oy = 0;
  if (first || lvForce || diff > 0.02f) {               // ~1 deg change before it writes flash again
    saveCfg();
    Serial.printf("IMU leveled: tilt %.1f deg\n", acosf(constrain(c, -1.0f, 1.0f)) * 57.2958f);
  }
}

void imuTick(uint32_t now) {
  static uint32_t last = 0;
  if (!imuOk || now - last < 10) return;                 // 100 Hz
  last = now;
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(0x28);                                      // OUTX_L_XL
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)IMU_ADDR, (uint8_t)6) != 6) return;
  int16_t r[3];
  for (int i = 0; i < 3; i++) { uint8_t lo = Wire.read(), hi = Wire.read(); r[i] = (int16_t)(lo | (hi << 8)); }
  const float S = 0.000122f;                             // g per LSB at +/-4 g
  float v[3] = {r[0] * S, r[1] * S, r[2] * S};

  // standstill with the engine running (or Zero pressed): average 2 s, level if it was steady
  bool still = lvForce || (fresh(P_SPD, 500) && pv[P_SPD] < 0.3f && fresh(P_RPM, 500) && pv[P_RPM] >= ENGINE_ON_RPM);
  if (still) {
    float mag = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!lvN) { lvSum[0] = lvSum[1] = lvSum[2] = 0; lvMin = 9; lvMax = 0; }
    for (int i = 0; i < 3; i++) lvSum[i] += v[i];
    lvMin = min(lvMin, mag); lvMax = max(lvMax, mag);
    if (++lvN >= 200) {
      if (lvMax - lvMin < 0.08f || lvForce) { float m[3] = {lvSum[0] / lvN, lvSum[1] / lvN, lvSum[2] / lvN}; levelFrom(m); }
      lvN = 0; lvForce = 0;
    }
  } else lvN = 0;

  float x, y;
  if (cfg.lvOk) {
    x = cfg.lv[0] * v[0] + cfg.lv[1] * v[1] + cfg.lv[2] * v[2];
    y = cfg.lv[3] * v[0] + cfg.lv[4] * v[1] + cfg.lv[5] * v[2];
  } else { x = v[0] - cfg.ox; y = v[1] - cfg.oy; }       // not leveled yet: old zero offsets

  const float a = 0.15f;                                 // light smoothing
  axF += a * (x - axF);
  ayF += a * (y - ayF);

  // board flat: Z is up (or down if flipped). left = up x forward
  float fx = 0, fy = 0;
  switch (cfg.fwd) { case 0: fx = 1; break; case 1: fx = -1; break; case 2: fy = 1; break; default: fy = -1; }
  float up = cfg.flipZ ? -1 : 1;
  float lx = -fy * up, ly = fx * up;
  imuLon = axF * fx + ayF * fy;    // + = speeding up, - = braking
  imuLat = axF * lx + ayF * ly;    // + = turning left
}

void gTick(uint32_t now) {               // pick the G-meter source, 100 Hz
  static uint32_t last = 0;
  static float lo = 0, la = 0;
  if (now - last < 10) return;
  last = now;
  gCar = carGFresh();
  if (gCar) {
    const float a = 0.3f;                // light smoothing; the car's signal is already clean
    lo += a * ((accCarRaw - cfg.accTrim) - lo);
    la += a * ((accLatRaw - cfg.accTrimLat) - la);
    lonG = lo; latG = la;
  } else {
    lo = lonG = imuLon; la = latG = imuLat;
  }
}

// ===================== gear =====================
// Live gear comes from the rpm/speed ratio (reacts at once). The PCM's own gear (0x231) fills in
// when the ratio finds no match, and its F means clutch in / neutral: then the dots show the
// rev-match targets from the gear before the shift. A new reading has to hold GEAR_HOLD_MS.
bool pcmFresh() { return pcmGearT && millis() - pcmGearT < 500; }
void gearTick() {
  static int8_t cand = -1;
  static uint32_t candT = 0;
  int8_t g = -1;
  bool moving = fresh(P_SPD, 500) && pv[P_SPD] > 3;
  clutchIn = moving && (clutchKnown() ? clutchDown() : (pcmFresh() && pcmGear == 15));
  if (!clutchIn && fresh(P_RPM, 500) && fresh(P_SPD, 500)) {
    float mph = pv[P_SPD], rpm = pv[P_RPM];
    if (mph >= 8 && rpm >= 600) {
      float ratio = rpm / mph, bestErr = 0.07f;
      for (int k = 0; k < 5; k++) {
        float e = fabsf(ratio / cfg.k[k] - 1);
        if (e < bestErr) { bestErr = e; g = k; }
      }
    }
    if (g < 0 && moving && pcmFresh() && pcmGear >= 1 && pcmGear <= 5) g = pcmGear - 1;   // PCM confirms
  }
  uint32_t now = millis();
  if (g != cand) { cand = g; candT = now; }
  if (cand != curGear && now - candT >= GEAR_HOLD_MS) curGear = cand;
  if (curGear >= 0) prevGear = curGear;
  if (!moving && !clutchIn && curGear < 0) prevGear = -1;
}

// ===================== upshift reminder (v36) =====================
// Cruising in a gear when the next one up would still give at least cfg.upRpm (e.g. 4th at 2,750 ->
// 5th at 2,210): after cfg.upSec of light pedal and steady speed (within +/- cfg.upMph of where it started,
// same gear, clutch out), the strip blinks the tach and the next gear's dot together at cfg.upHz and the page
// shows UPSHIFT. It stops on upshift, clutch in, a speed change, or when the pedal stays outside the limits.
// Light pedal = between cfg.upPedalMin % (coasting and engine braking don't count) and cfg.upPedal % (climbing
// doesn't either). On cruise control the pedal reads 0 (Dec 11 recording: 24 s at 73 mph, pedal 0, MAP 66-79),
// so with the pedal below the floor the manifold pressure decides (v38): engine braking is under 30 kPa.
// A pedal change shorter than UP_GRACE_MS doesn't restart the time, but the reminder never starts during one (v43: it came
// on while coasting, up to 2 s after the pedal was let go, Dec 24). Needs the pedal signal (0x0FD); not in Demo.
const uint32_t UP_GRACE_MS = 2000;
const float    UP_MAP_LO = 35, UP_MAP_HI = 85;            // kPa: the engine is pulling / is climbing
bool upLight(uint32_t now) {                              // light pedal, or cruise control holding the speed
  if (pedalRaw > cfg.upPedal * 2) return false;
  if (pedalRaw >= cfg.upPedalMin * 2) return true;
  return mapT && now - mapT < 500 && mapKpa >= UP_MAP_LO && mapKpa <= UP_MAP_HI;
}
void upTick(uint32_t now) {
  static uint32_t last = 0, t0 = 0, lightT = 0;
  static float spd0 = 0;
  static int8_t g0 = -1;
  if (now - last < 100) return;                           // 10 Hz
  last = now;
  bool ok = cfg.upOn && !cfg.demo && !clutchIn && curGear >= 0 && curGear < 4 &&
            fresh(P_RPM, 1000) && pv[P_RPM] >= ENGINE_ON_RPM && fresh(P_SPD, 1000) &&
            pedalT && now - pedalT < 500 && pv[P_SPD] * cfg.k[curGear + 1] >= cfg.upRpm;
  if (ok && upLight(now)) lightT = now;
  if (!ok || !lightT || now - lightT > UP_GRACE_MS) { t0 = 0; upRemind = false; return; }
  float spd = pv[P_SPD];
  if (!t0 || curGear != g0 || fabsf(spd - spd0) > cfg.upMph) { t0 = now; spd0 = spd; g0 = curGear; }
  bool on = now - t0 >= cfg.upSec * 1000UL && (upRemind || lightT == now);   // v43: starts only with the pedal light right now
  if (on && !upRemind) {                                  // note it in the recording once per reminder
    char ev[80];
    snprintf(ev, sizeof ev, "Upshift reminder: gear %d at %.0f rpm, %.0f mph (gear %d would be %.0f rpm)",
             curGear + 1, pv[P_RPM], realMph(), curGear + 2, spd * cfg.k[curGear + 1]);
    recText(0x12, ev, strlen(ev));
  }
  upRemind = on;
}

// ===================== shift log =====================
// Every clutch-in while moving: record at 50 Hz from 0.5 s before until 0.5 s after the PCM reports
// the new gear. The clutch pedal switch (0x190) marks the clutch-in window; without it, the PCM's F
// (which lags the pedal) is used instead. Finished shifts are kept for the page and appended to
// /shifts.csv a few rows per loop, so the SD card never stalls the CAN reading.
ShiftPt shSample(uint32_t now) {
  ShiftPt p;
  p.ms = now;
  p.rpm = fresh(P_RPM, 500) ? (uint16_t)pv[P_RPM] : 0xFFFF;
  p.mph10 = fresh(P_SPD, 500) ? (uint16_t)lroundf(pv[P_SPD] * 10) : 0xFFFF;
  p.pedal = (pedalT && now - pedalT < 500) ? min(pedalRaw, (uint8_t)200) : 0xFF;
  p.tps = fresh(P_TPS, 1000) ? (uint8_t)min(254L, lroundf(pv[P_TPS] * 2.55f)) : 0xFF;
  p.brk = brakeKnown() ? (brakeOn() ? 1 : 0) : 0xFF;
  return p;
}

void shFinish() {
  // summary over the clutch-in window
  const ShiftPt& a = shBuf[shIn];
  slDur = (shBuf[shOut].ms - a.ms) / 1000.0f;
  slDrop = 0; slPeak = -1;
  // heel-toe: a downshift with the brake on and the throttle blipped during the clutch-in
  slBrake = false; slHeelToe = false;
  for (int i = shIn; i <= shOut; i++)
    if (shBuf[i].brk == 1) { slBrake = true; if (shBuf[i].pedal != 0xFF && shBuf[i].pedal > 20) slHeelToe = true; }
  slHeelToe = slHeelToe && shTo < shFrom;
  // rpm fall rate: best-fit slope while the engine is free (clutch in, rpm not yet matched to the
  // new gear). Samples where the clutch has bitten and rpm matches the new gear are left out.
  double n = 0, st = 0, sr = 0, stt = 0, str_ = 0;
  for (int i = shIn; i <= shOut; i++) {
    const ShiftPt& q = shBuf[i];
    if (q.pedal == 0 && q.tps != 0xFF) slPeak = max(slPeak, q.tps / 2.55f);
    if (q.rpm == 0xFFFF || q.mph10 == 0xFFFF || q.mph10 < 30) continue;
    if (fabsf(q.rpm / (q.mph10 / 10.0f * cfg.k[shTo - 1]) - 1) < 0.07f) continue;   // matched: engaged
    double t = (q.ms - a.ms) / 1000.0;
    n++; st += t; sr += q.rpm; stt += t * t; str_ += t * q.rpm;
  }
  if (n >= 5 && n * stt - st * st > 1e-6) slDrop = -(n * str_ - st * sr) / (n * stt - st * st);   // + = falling
  memcpy(shLast, shBuf, shN * sizeof(ShiftPt));
  slN = shN; slIn = shIn; slOut = shOut; slFrom = shFrom; slTo = shTo;
  if (shWall) { struct tm tm; localtime_r(&shWall, &tm); strftime(slClock, sizeof slClock, "%Y-%m-%d %H:%M:%S", &tm); }
  else snprintf(slClock, sizeof slClock, "boot+%lus", (unsigned long)(shWallUp / 1000));
  shCount++;
  if (slTo != slFrom) driveShift(slDur, slDrop, slHeelToe);   // v38: back into the same gear isn't a shift
  shWriteI = sdOk ? 0 : -1;
  Serial.printf("Shift %u-%u: clutch %.2f s, rpm -%.0f/s, peak throttle %.1f%%\n", slFrom, slTo, slDur, slDrop, slPeak);
}

void shWriteTick() {                     // a few rows per loop pass
  if (shWriteI < 0) return;
  if (!sdMount()) { shWriteI = -1; return; }
  File f = SD.open("/shifts.csv", FILE_APPEND);
  if (!f) { shWriteI = -1; return; }
  if (f.size() == 0) f.println("shift,clock,from_gear,to_gear,heel_toe,ms,clutch,rpm,pedal_pct,throttle_pct,mph,brake");
  if (shWriteI == 0) shFileN++;
  char line[112];
  for (int k = 0; k < 20 && shWriteI < slN; k++, shWriteI++) {
    const ShiftPt& p = shLast[shWriteI];
    int n = snprintf(line, sizeof line, "%u,%s,%u,%u,%d,%ld,%d,", shFileN, slClock, slFrom, slTo, slHeelToe ? 1 : 0,
                     (long)p.ms - (long)shLast[slIn].ms, shWriteI >= slIn && shWriteI <= slOut ? 1 : 0);
    n += p.rpm != 0xFFFF ? snprintf(line + n, sizeof line - n, "%u,", p.rpm) : snprintf(line + n, sizeof line - n, ",");
    n += p.pedal != 0xFF ? snprintf(line + n, sizeof line - n, "%.1f,", p.pedal / 2.0f) : snprintf(line + n, sizeof line - n, ",");
    n += p.tps != 0xFF ? snprintf(line + n, sizeof line - n, "%.1f,", p.tps / 2.55f) : snprintf(line + n, sizeof line - n, ",");
    n += p.mph10 != 0xFFFF ? snprintf(line + n, sizeof line - n, "%.1f,", p.mph10 / 10.0f * spdK()) : snprintf(line + n, sizeof line - n, ",");
    if (p.brk != 0xFF) n += snprintf(line + n, sizeof line - n, "%u", p.brk);
    f.println(line);
  }
  f.close();
  if (shWriteI >= slN) shWriteI = -1;
}

void shiftTick(uint32_t now) {
  shWriteTick();
  static uint32_t tS = 0;
  if (now - tS < 20) return;            // 50 Hz
  tS = now;
  ShiftPt p = shSample(now);
  bool moving = fresh(P_SPD, 500) && pv[P_SPD] > 3;
  if (shPhase == 0) {
    bool cin = clutchKnown() ? clutchDown() : (pcmFresh() && pcmGear == 15);
    if (cin && moving && lastPcmGear) {                                  // clutch in: start
      shN = 0;
      for (int k = 0; k < shRingN; k++) shBuf[shN++] = shRing[(shRingI - shRingN + k + SHIFT_PRE) % SHIFT_PRE];
      shIn = shN; shFrom = lastPcmGear; shPhase = 1;
      shWall = timeSet ? time(nullptr) : 0; shWallUp = now;
    } else {                                                            // keep the last 0.5 s
      shRing[shRingI] = p; shRingI = (shRingI + 1) % SHIFT_PRE;
      if (shRingN < SHIFT_PRE) shRingN++;
      return;
    }
  }
  if (shN >= SHIFT_MAX || !pcmFresh() || (shPhase == 1 && !moving)) {   // too long, signal lost, or stopped: drop it
    shPhase = 0; shRingN = 0;
    return;
  }
  shBuf[shN++] = p;
  static uint32_t relT = 0;
  bool pcmGearNow = pcmGear >= 1 && pcmGear <= 5;
  if (shPhase == 1) {
    if (clutchKnown()) {                 // pedal released: end of the clutch-in window
      if (!clutchDown()) { shOut = shN - 1; shPhase = 3; relT = now; }
    } else if (pcmGearNow) { shOut = shN - 1; shTo = pcmGear; shPhase = 2; shPost = SHIFT_POST; }
  }
  if (shPhase == 3) {                    // clutch out: wait for the PCM to name the gear (up to 1.5 s)
    if (pcmGearNow) shTo = pcmGear;
    else if (now - relT > 1500) shTo = curGear >= 0 ? curGear + 1 : lastPcmGear;
    if (pcmGearNow || now - relT > 1500) { shPhase = 2; shPost = SHIFT_POST; }
  } else if (shPhase == 2 && --shPost <= 0) {
    if (shTo >= 1 && shTo <= 5) shFinish();
    shPhase = 0; shRingN = 0;
  }
}

// ===================== drive summary =====================
// What starts and ends a drive: see driveTick (hand brake, or engine start / 2 min off without that signal).
// The box going to sleep, a mode switch or a firmware update also ends one. Stats count while the engine runs.
const int DRIVE_HIST = 10;
const uint32_t DRIVE_END_MS = 120000;
DriveSum dHist[DRIVE_HIST];
int      dHistN = 0;
uint16_t dCount = 0;              // drives finished since power-on
bool     dActive = false, dInStop = false;
uint32_t dStartMs = 0, dLastRunMs = 0, dLastT = 0, dStart = 0, dTempT = 0;
uint32_t dMoveMs, dIdleMs, dWotMs, dGearMs[5];
float    dDist, dTop, dGf, dGb, dGl, dEctMax, dIatMax, dPedMax;
double   dEctSum, dIatSum;
uint32_t dEctN, dIatN, dClSum, dClN, dDropN;
uint16_t dMaxRpm, dShifts, dStops, dHeel, dClBest, dClWorst;
double   dDropSum;
uint16_t dCorners; uint8_t dUsMax, dOsMax, dUsN, dOsN;   // v39
float    dOatSum; uint32_t dOatN;
float kFuel(); bool oatOk(); float oatF(); void balSave(); void balLearn(float v, float z, float w);

void driveStart(uint32_t now) {
  dActive = true; dInStop = false;
  dStartMs = dLastRunMs = dLastT = now; dStart = timeSet ? time(nullptr) : 0; dTempT = 0;
  dMoveMs = dIdleMs = dWotMs = 0; for (int g = 0; g < 5; g++) dGearMs[g] = 0;
  dDist = dTop = dGf = dGb = dGl = dPedMax = 0; dEctMax = dIatMax = -999;
  dEctSum = dIatSum = dDropSum = 0; dEctN = dIatN = dClSum = dClN = dDropN = 0;
  dMaxRpm = dShifts = dStops = dHeel = dClWorst = 0; dClBest = 0xFFFF;
  dGal = dOatSum = 0; dOatN = 0; dCorners = 0; dUsMax = dOsMax = dUsN = dOsN = 0;
  Serial.println("Drive started");
}

void driveShift(float dur, float drop, bool heel) {
  if (!dActive) return;
  dShifts++;
  uint16_t ms = (uint16_t)min(60000.0f, dur * 1000);
  dClSum += ms; dClN++;
  dClBest = min(dClBest, ms); dClWorst = max(dClWorst, ms);
  if (drop > 0) { dDropSum += drop; dDropN++; }
  if (heel) dHeel++;
}

void driveCorner(uint8_t us, uint8_t os) {   // v39: a corner over 0.2 g ended; its understeer / oversteer %, 0 = not counted
  if (!dActive) return;
  dCorners++;
  dUsMax = max(dUsMax, us); dOsMax = max(dOsMax, os);
  if (us && dUsN < 255) dUsN++;
  if (os && dOsN < 255) dOsN++;
}

DriveSum driveSnap(uint32_t now) {       // the drive so far, as a summary
  DriveSum d;
  memset(&d, 0, sizeof d);
  d.start = dStart; d.durS = (dLastRunMs - dStartMs) / 1000;
  d.moveS = dMoveMs / 1000; d.idleS = dIdleMs / 1000; d.wotS = dWotMs / 1000;
  d.dist = dDist; d.topMph = dTop; d.maxRpm = dMaxRpm; d.shifts = dShifts; d.hardStops = dStops; d.heelToe = dHeel;
  for (int g = 0; g < 5; g++) d.gearS[g] = min(65535UL, (unsigned long)(dGearMs[g] / 1000));
  d.ectMax = dEctN ? (int16_t)lroundf(dEctMax) : -32768; d.ectAvg = dEctN ? (int16_t)lround(dEctSum / dEctN) : -32768;
  d.iatMax = dIatN ? (int16_t)lroundf(dIatMax) : -32768; d.iatAvg = dIatN ? (int16_t)lround(dIatSum / dIatN) : -32768;
  d.gFwd = (int16_t)lroundf(dGf * 1000); d.gBrk = (int16_t)lroundf(dGb * 1000); d.gLat = (int16_t)lroundf(dGl * 1000);
  d.pedalMax = (uint8_t)lroundf(dPedMax);
  d.clAvg = dClN ? dClSum / dClN : 0; d.clBest = dClN ? dClBest : 0; d.clWorst = dClWorst;
  d.dropAvg = dDropN ? (uint16_t)lround(dDropSum / dDropN) : 0;
  d.mgal = (uint16_t)min(65535.0f, dGal * kFuel() * 1000 + 0.5f);
  d.oat = dOatN ? (int16_t)lroundf(dOatSum / dOatN) : -32768;
  d.corners = dCorners; d.usMax = dUsMax; d.osMax = dOsMax; d.usN = dUsN; d.osN = dOsN;
  return d;
}

float driveMpg(const DriveSum& d) { return d.mgal >= 10 && d.dist >= 0.3f ? min(99.9f, d.dist / (d.mgal / 1000.0f)) : 0; }   // 0 = too short

const char DRIVE_COLS[] =
  "start,duration_s,moving_s,idle_s,miles,avg_mph,top_mph,max_rpm,gear1_s,gear2_s,gear3_s,gear4_s,gear5_s,"
  "shifts,coolant_max_f,coolant_avg_f,intake_max_f,intake_avg_f,g_accel,g_brake,g_corner,hard_stops,"
  "pedal_max_pct,full_throttle_s,clutch_avg_ms,clutch_best_ms,clutch_worst_ms,rpm_fall_avg,heel_toe,"
  "gallons,mpg,outside_f,corners,understeer_max_pct,oversteer_max_pct,understeer_corners,oversteer_corners";   // last 8: v39

// v39 added columns: give an older drives.csv the new first line, keep its rows. If anything fails, the old file stays.
void driveCsvUpgrade() {
  File in = SD.open("/drives.csv", FILE_READ);
  if (!in) return;
  String head = in.readStringUntil('\n');
  if (in.size() == 0 || head.indexOf(",gallons") >= 0) { in.close(); return; }
  SD.remove("/drives.new");
  File out = SD.open("/drives.new", FILE_WRITE);
  if (!out) { in.close(); return; }
  bool ok = out.println(DRIVE_COLS) > 0;
  uint8_t b[256];
  for (int n; ok && (n = in.read(b, sizeof b)) > 0; ) ok = out.write(b, n) == (size_t)n;
  in.close(); out.close();
  if (ok && SD.rename("/drives.csv", "/drives_old.csv")) {
    if (SD.rename("/drives.new", "/drives.csv")) SD.remove("/drives_old.csv");
    else SD.rename("/drives_old.csv", "/drives.csv");
  } else SD.remove("/drives.new");
}

void driveCsv(const DriveSum& d) {
  if (!sdMount()) return;
  driveCsvUpgrade();
  File f = SD.open("/drives.csv", FILE_APPEND);
  if (!f) return;
  if (f.size() == 0) f.println(DRIVE_COLS);
  char when[24] = "unknown";
  if (d.start) { time_t t = d.start; struct tm tm; localtime_r(&t, &tm); strftime(when, sizeof when, "%Y-%m-%d %H:%M", &tm); }
  auto tv = [](int16_t v, char* b) { if (v == -32768) b[0] = 0; else snprintf(b, 8, "%d", v); };
  char em[8], ea[8], im[8], ia[8], oa[8];
  tv(d.ectMax, em); tv(d.ectAvg, ea); tv(d.iatMax, im); tv(d.iatAvg, ia); tv(d.oat, oa);
  f.printf("%s,%lu,%lu,%lu,%.2f,%.1f,%.1f,%u,%u,%u,%u,%u,%u,%u,%s,%s,%s,%s,%.2f,%.2f,%.2f,%u,%u,%u,%u,%u,%u,%u,%u,"
           "%.3f,%.1f,%s,%u,%u,%u,%u,%u\n",
           when, (unsigned long)d.durS, (unsigned long)d.moveS, (unsigned long)d.idleS, d.dist,
           d.moveS ? d.dist / (d.moveS / 3600.0f) : 0.0f, d.topMph, d.maxRpm,
           d.gearS[0], d.gearS[1], d.gearS[2], d.gearS[3], d.gearS[4], d.shifts, em, ea, im, ia,
           d.gFwd / 1000.0f, d.gBrk / 1000.0f, d.gLat / 1000.0f, d.hardStops, d.pedalMax, d.wotS,
           d.clAvg, d.clBest, d.clWorst, d.dropAvg, d.heelToe,
           d.mgal / 1000.0f, driveMpg(d), oa, d.corners, d.usMax, d.osMax, d.usN, d.osN);
  f.close();
}

// why = what ended it. The outcome is saved in flash ("dlast", v28) so the Drives tab can say why the
// last drive was or wasn't kept, even after the box slept or lost power.
void driveEnd(uint32_t now, const char* why) {
  if (!dActive) return;
  dActive = false;
  balSave();                                     // v39: what it learned about the steering on this drive
  DriveSum d = driveSnap(now);
  char msg[96];
  if (d.durS < 30) {
    snprintf(msg, sizeof msg, "Not kept: only %lu s of engine running (needs 30). Ended by %s.", (unsigned long)d.durS, why);
    prefs.putString("dlast", msg);
    Serial.println(msg);
    return;
  }
  memmove(&dHist[1], &dHist[0], sizeof(DriveSum) * (DRIVE_HIST - 1));
  dHist[0] = d;
  if (dHistN < DRIVE_HIST) dHistN++;
  size_t want = sizeof(DriveSum) * dHistN, wrote = prefs.putBytes("drives", dHist, want);
  driveCsv(d);
  dCount++;
  if (wrote != want) snprintf(msg, sizeof msg, "Kept until restart only: saving to flash failed (%u of %u bytes). Ended by %s.", (unsigned)wrote, (unsigned)want, why);
  else snprintf(msg, sizeof msg, "Kept: %.1f mi, %lu min. Ended by %s.", d.dist, (unsigned long)(d.durS / 60), why);
  prefs.putString("dlast", msg);
  Serial.println(msg);
}

void driveLoad() {
  size_t n = prefs.getBytesLength("drives");
  if (n && n % sizeof(DriveSum) == 0 && n <= sizeof dHist) { prefs.getBytes("drives", dHist, n); dHistN = n / sizeof(DriveSum); }
  else if (n && n % 68 == 0 && n <= 68 * DRIVE_HIST) {   // saved before v39: 68 bytes each, no fuel / corners yet
    uint8_t old[68 * DRIVE_HIST];
    prefs.getBytes("drives", old, n);
    dHistN = n / 68;
    for (int i = 0; i < dHistN; i++) {
      memset(&dHist[i], 0, sizeof(DriveSum));
      memcpy(&dHist[i], old + i * 68, 68);
      dHist[i].oat = -32768;
    }
  }
}

// v30: with the hand brake signal, a drive runs from releasing the hand brake to pulling it again (the car
// starts parked with it up). If the hand brake is already down when the engine starts, that starts one too.
// Without the signal (not seen for 3 s): the old rule, engine start until 2 min with the engine off.
// The box going to sleep, a mode switch or a firmware update ends a drive either way.
bool hbKnown() { return hbT && millis() - hbT < 3000; }
bool hbOn()    { return hbKnown() && (hbRaw & 1); }

void driveTick(uint32_t now) {
  if (cfg.demo) return;
  bool running = fresh(P_RPM, 1000) && pv[P_RPM] >= ENGINE_ON_RPM;
  static int8_t hbPrev = -1;                     // -1 unknown, 0 down, 1 up
  bool hbMode = hbKnown();
  int8_t hbNow = hbMode ? (hbOn() ? 1 : 0) : -1;
  if (hbMode && !dActive && hbNow == 0 && (hbPrev == 1 || running)) driveStart(now);
  else if (hbMode && dActive && hbNow == 1 && hbPrev == 0) { hbPrev = hbNow; driveEnd(now, "the hand brake"); return; }
  hbPrev = hbNow;
  if (!dActive) { if (!hbMode && running) driveStart(now); else return; }
  uint32_t dt = min(500UL, (unsigned long)(now - dLastT));
  if (dt < 100) return;                          // 10 Hz
  dLastT = now;
  if (!dStart && timeSet) dStart = time(nullptr) - (now - dStartMs) / 1000;   // clock arrived later
  if (!running) {
    if (hbMode) dLastRunMs = now;                // hand-brake drives count their time with the engine off too
    else if (now - dLastRunMs > DRIVE_END_MS) driveEnd(now, "engine off 2 min");
    return;
  }
  dLastRunMs = now;
  float spd = fresh(P_SPD, 1000) ? realMph() : 0;         // v44: corrected for the tires
  dDist += spd * dt / 3600000.0f;
  if (spd >= 1) { dMoveMs += dt; if (curGear >= 0) dGearMs[curGear] += dt; } else dIdleMs += dt;
  dTop = max(dTop, spd);
  dMaxRpm = max(dMaxRpm, (uint16_t)pv[P_RPM]);
  if (pedalT && now - pedalT < 500) { float ped = pedalRaw / 2.0f; dPedMax = max(dPedMax, ped); if (ped >= 90) dWotMs += dt; }
  if (gOk()) {
    dGf = max(dGf, lonG); dGb = min(dGb, lonG); dGl = max(dGl, fabsf(latG));
    if (!dInStop && lonG < -0.4f) { dInStop = true; dStops++; }
    else if (dInStop && lonG > -0.15f) dInStop = false;
  }
  if (now - dTempT >= 1000) {
    dTempT = now;
    if (fresh(P_ECT)) { dEctMax = max(dEctMax, pv[P_ECT]); dEctSum += pv[P_ECT]; dEctN++; }
    if (fresh(P_IAT)) { dIatMax = max(dIatMax, pv[P_IAT]); dIatSum += pv[P_IAT]; dIatN++; }
    if (oatOk()) { dOatSum += oatF(); dOatN++; }
  }
}

void driveJson(String& j, const DriveSum& d) {
  char b[520];
  snprintf(b, sizeof b, "{\"t\":%lu,\"d\":%lu,\"m\":%lu,\"i\":%lu,\"mi\":%.2f,\"top\":%.1f,\"rpm\":%u,"
           "\"gs\":[%u,%u,%u,%u,%u],\"sh\":%u,\"em\":%d,\"ea\":%d,\"im\":%d,\"ia\":%d,"
           "\"gf\":%d,\"gb\":%d,\"gl\":%d,\"hs\":%u,\"pm\":%u,\"wot\":%u,\"ca\":%u,\"cb\":%u,\"cw\":%u,\"dr\":%u,\"ht\":%u,"
           "\"gal\":%.3f,\"mpg\":%.1f,\"oat\":%d,\"cn\":%u,\"us\":%u,\"os\":%u,\"un\":%u,\"on\":%u}",
           (unsigned long)d.start, (unsigned long)d.durS, (unsigned long)d.moveS, (unsigned long)d.idleS, d.dist, d.topMph,
           d.maxRpm, d.gearS[0], d.gearS[1], d.gearS[2], d.gearS[3], d.gearS[4], d.shifts,
           d.ectMax, d.ectAvg, d.iatMax, d.iatAvg, d.gFwd, d.gBrk, d.gLat, d.hardStops, d.pedalMax, d.wotS,
           d.clAvg, d.clBest, d.clWorst, d.dropAvg, d.heelToe,
           d.mgal / 1000.0f, driveMpg(d), d.oat, d.corners, d.usMax, d.osMax, d.usN, d.osN);
  j += b;
}

void handleDrives() {                    // current drive (or null) + the last 10 finished, newest first
  String j;
  j.reserve(6000);
  j += "{\"n\":"; j += String(dCount); j += ",\"cur\":";
  if (dActive) driveJson(j, driveSnap(millis())); else j += "null";
  j += ",\"list\":[";
  for (int i = 0; i < dHistN; i++) { if (i) j += ','; driveJson(j, dHist[i]); }
  String last = prefs.getString("dlast", "");             // v28: how the last drive ended
  last.replace("\"", "'");
  j += "],\"last\":\""; j += last;
  j += "\",\"mode\":\""; j += hbKnown() ? "hb" : "engine";                 // v30: what starts/ends a drive
  j += "\",\"hb\":"; j += hbKnown() ? (hbOn() ? "1" : "0") : "null"; j += "}";
  reply(200, "application/json", j);
}

void handleShift() {                     // last shift, at most ~200 points
  if (!slN) { reply(200, "application/json", "{\"n\":0}"); return; }
  int step = (slN + 199) / 200;
  String j;
  j.reserve(6800);
  char b[200];
  snprintf(b, sizeof b, "{\"n\":%u,\"from\":%u,\"to\":%u,\"clock\":\"%s\",\"dur\":%.2f,\"drop\":%.0f,\"peak\":%.1f,\"in\":%ld,\"out\":%ld,\"brake\":%d,\"ht\":%d",
           shCount, slFrom, slTo, slClock, slDur, slDrop, slPeak, 0L, (long)(shLast[slOut].ms - shLast[slIn].ms), slBrake, slHeelToe);
  j += b;
  const char* key[6] = {"t", "rpm", "ped", "tps", "mph", "brk"};
  for (int c = 0; c < 6; c++) {
    j += ",\""; j += key[c]; j += "\":[";
    for (int i = 0; i < slN; i += step) {
      const ShiftPt& p = shLast[i];
      if (i) j += ',';
      switch (c) {
        case 0: j += String((long)p.ms - (long)shLast[slIn].ms); break;
        case 1: j += p.rpm == 0xFFFF ? String("null") : String(p.rpm); break;
        case 2: j += p.pedal == 0xFF ? String("null") : String(p.pedal / 2.0f, 1); break;
        case 3: j += p.tps == 0xFF ? String("null") : String(p.tps / 2.55f, 1); break;
        case 4: j += p.mph10 == 0xFFFF ? String("null") : String(p.mph10 / 10.0f * spdK(), 1); break;
        case 5: j += p.brk == 0xFF ? String("null") : String((int)p.brk); break;
      }
    }
    j += ']';
  }
  j += '}';
  reply(200, "application/json", j);
}

// ===================== performance timers =====================
// launch from a stop: 0-30, 0-60, 1/8 mile (time + trap speed)
// roll-ons: 30-50, 50-70 any time speed climbs through them
// 60-0: braking distance + time (only counted if the G sensor saw a real stop, 0.35 g+).
//       With the brake switch (0x190): the brake has to be on as speed passes 60, and letting
//       off the brake before the stop ends the attempt.
void timersReset() {
  t30 = t60 = best60 = t8 = trap8 = -1;
  for (Roll& r : roll) { r.on = false; r.val = -1; }
  brkOn = false; b60ft = b60s = -1;
  tState = T_WAIT; stopSince = 0;
}

void startRun(uint32_t t) { tStart = t; t30 = t60 = t8 = trap8 = -1; runDist = runMax = 0; tState = T_RUN; }
void endRun() { tState = T_WAIT; stopSince = 0; }

float crossAt(uint32_t t1, float v1, uint32_t t2, float v2, float target) {   // ms when speed passed target
  if (v2 == v1) return t2;
  return t1 + (target - v1) / (v2 - v1) * (float)(t2 - t1);
}

void timerTick(uint32_t now) {
  if (!fresh(P_SPD, 500)) {
    if (tState == T_RUN) endRun(); else tState = T_WAIT;
    stopSince = 0; prevV = -1; brkOn = false;
    for (Roll& r : roll) r.on = false;
    return;
  }
  if (tState == T_ARMED && gOk() && lonG > 0.15f) startRun(now);   // the G sensor sees the launch first
  if (pt[P_SPD] == prevT) return;                                   // no new speed sample
  float v = realMph(), v0 = prevV;                                  // v44: corrected for the tires
  uint32_t t = pt[P_SPD], tp = prevT;
  float dt = (v0 >= 0 && t - tp < 500) ? (t - tp) / 1000.0f : 0;
  prevV = v; prevT = t;
  bool stopped = v < 0.3f;

  switch (tState) {
    case T_WAIT:
      if (stopped) { if (!stopSince) stopSince = t; if (t - stopSince > 1000) tState = T_ARMED; }
      else stopSince = 0;
      break;
    case T_ARMED:
      if (!stopped) startRun(t);
      break;
    case T_RUN:
      runDist += (v0 + v) / 2 * dt * MPH_FTS;
      if (v > runMax) runMax = v;
      if (stopped && (int32_t)(t - tStart) > 2000 && runDist < 3) { tState = T_ARMED; break; }   // false start
      if ((int32_t)(t - tStart) < 0) break;                                           // sample from before the launch
      if (t30 < 0 && v >= 30) t30 = (t - tStart) / 1000.0f;
      if (t60 < 0 && v >= 60) { t60 = (t - tStart) / 1000.0f; if (best60 < 0 || t60 < best60) best60 = t60; }
      if (t8 < 0 && runDist >= 660) { t8 = (t - tStart) / 1000.0f; trap8 = v; }
      if (t8 >= 0 && t60 >= 0) endRun();                                               // got both
      else if (v < runMax - 5 || t - tStart > 40000) endRun();                       // lifted or gave up
      break;
  }
  if (dt <= 0) return;

  for (Roll& r : roll) {
    if (!r.on) {
      if (v0 < r.lo && v >= r.lo) { r.on = true; r.t0 = crossAt(tp, v0, t, v, r.lo); }
    } else if (v < r.lo - 1 || t - r.t0 > 20000) {
      r.on = false;
    } else if (v >= r.hi) {
      r.val = (crossAt(tp, v0, t, v, r.hi) - r.t0) / 1000.0f;
      r.on = false;
    }
  }

  if (!brkOn) {
    if (v0 >= 60 && v < 60 && (!brakeKnown() || brakeOn())) {
      brkOn = true;
      brkT0 = crossAt(tp, v0, t, v, 60);
      brkDist = (60 + v) / 2 * ((t - brkT0) / 1000.0f) * MPH_FTS;
      brkMinG = 0;
    }
  } else {
    brkDist += (v0 + v) / 2 * dt * MPH_FTS;
    if (lonG < brkMinG) brkMinG = lonG;
    if (v > v0 + 1.5f || t - brkT0 > 15000 || (brakeKnown() && !brakeOn() && !stopped)) brkOn = false;
    else if (stopped) {
      if (!gOk() || brkMinG < -0.35f) { b60ft = brkDist; b60s = (t - brkT0) / 1000.0f; }
      brkOn = false;
    }
  }
}

// ===================== shift light strip =====================
// Sending to the LEDs. Adafruit's show() uses the smallest RMT buffer, which must be refilled every
// 30 us; a Bluetooth interrupt that runs longer makes the RMT repeat old bits, and the LEDs just
// past a lit one show stray yellow/green. This sends the same pixel buffer with all of the C3's RMT
// memory (refill every 120 us) at the highest interrupt priority. Adafruit still holds the pixels.
rmt_channel_handle_t ledCh = NULL;
rmt_encoder_handle_t ledEnc = NULL;
size_t ledMem = 0;

void ledInit() {
  for (size_t mem : {192, 96, 48}) {                    // biggest that the driver will give
    rmt_tx_channel_config_t cc = {};
    cc.gpio_num = (gpio_num_t)PIN_LED;
    cc.clk_src = RMT_CLK_SRC_DEFAULT;
    cc.resolution_hz = 10000000;                        // 0.1 us ticks
    cc.mem_block_symbols = mem;
    cc.trans_queue_depth = 1;
    cc.intr_priority = 3;
    if (rmt_new_tx_channel(&cc, &ledCh) == ESP_OK) { ledMem = mem; break; }
    ledCh = NULL;
  }
  if (ledCh) {
    rmt_bytes_encoder_config_t ec = {};
    ec.bit0.level0 = 1; ec.bit0.duration0 = 4; ec.bit0.level1 = 0; ec.bit0.duration1 = 8;   // 0.4 us high, 0.8 low
    ec.bit1.level0 = 1; ec.bit1.duration0 = 8; ec.bit1.level1 = 0; ec.bit1.duration1 = 4;   // 0.8 us high, 0.4 low
    ec.flags.msb_first = 1;
    if (rmt_new_bytes_encoder(&ec, &ledEnc) != ESP_OK || rmt_enable(ledCh) != ESP_OK) {
      rmt_del_channel(ledCh); ledCh = NULL;
    }
  }
  if (ledCh) Serial.printf("Strip: RMT, %u-bit buffer\n", (unsigned)ledMem);
  else       Serial.println("Strip: RMT setup failed, using Adafruit show()");
}

void ledShow() {
  if (!ledCh) { strip.show(); return; }
  rmt_transmit_config_t tc = {};
  rmt_transmit(ledCh, ledEnc, strip.getPixels(), strip.numPixels() * 3, &tc);
  rmt_tx_wait_all_done(ledCh, 20);                      // ~2.4 ms at 80 LEDs; pixels can't change mid-send
}

const uint8_t GEAR_RGB[5][3] = {{255, 0, 0}, {255, 90, 0}, {255, 220, 0}, {0, 255, 40}, {0, 90, 255}};

void px(int i, float r, float g, float b) {             // additive, so dots and needle can overlap
  if (i < 0 || i >= NUM_LEDS) return;
  if (cfg.flip) i = NUM_LEDS - 1 - i;
  uint32_t c = strip.getPixelColor(i);
  strip.setPixelColor(i, min(255, (int)((c >> 16) & 255) + (int)lroundf(r)),     // v34: rounded, not cut off
                         min(255, (int)((c >> 8) & 255) + (int)lroundf(g)),
                         min(255, (int)(c & 255) + (int)lroundf(b)));
}

// Sets LED i to its old color blended toward (r,g,b) by a (onTop), or adds (r,g,b)*a to it.
void pxPut(int i, float r, float g, float b, float a, bool onTop) {
  if (i < 0 || i >= NUM_LEDS) return;
  if (!onTop) { px(i, r * a, g * a, b * a); return; }
  int j = cfg.flip ? NUM_LEDS - 1 - i : i;
  uint32_t c = strip.getPixelColor(j);
  float o[3] = {float((c >> 16) & 255), float((c >> 8) & 255), float(c & 255)};
  strip.setPixelColor(j, min(255, (int)lroundf(o[0] + (r - o[0]) * a)), min(255, (int)lroundf(o[1] + (g - o[1]) * a)),
                         min(255, (int)lroundf(o[2] + (b - o[2]) * a)));
}

// A band w LEDs wide, centered on strip position p.
// Snap: whole LEDs. It only steps once p is 0.75 LED past where it sits (hold), so jitter
//       on a boundary can't make it flicker between two LEDs.
// Glide: the end LEDs light in proportion to how much of the band covers them, so it slides.
//       v34 (flicker at night, Dec 11 recording at a steady 3,270 rpm, night brightness 5):
//       - The band follows p with a dead zone of GLIDE_HOLD LED (~18 rpm): it only moves once p pushes it, then
//         trails by that much. Tach noise at a steady rpm (+/-10 rpm) can't wiggle it any more.
//       - It moves in steps the LEDs can show: at brightness 5 an LED has only 5 levels, so the split between
//         two LEDs goes in 1/5-LED steps, and each LED gets a whole level. The levels add up to the band's full
//         brightness (they used to be cut off, so a split needle lost a level and dimmed: 5 -> 4).
//       Recording replayed: the split changed ~11 times a second at brightness 5, now not once in 24 s; in day
//       brightness it still slides smoothly, 18 rpm behind.
const float NO_HOLD = -1e9f;
const float GLIDE_HOLD = 0.25f;
void band(float p, int w, float r, float g, float b, bool onTop, float& hold) {
  float L = p - (w - 1) / 2.0f;                          // left edge, in LED positions
  if (cfg.motion == 0) {
    if (hold == NO_HOLD || fabsf(L - hold) > 0.75f) hold = lroundf(L);
    for (int k = 0; k < w; k++) pxPut((int)hold + k, r, g, b, 1, onTop);
    return;
  }
  float n = roundf(max(r, max(g, b)));                   // levels of the brightest color channel
  if (n < 1) { hold = NO_HOLD; return; }                  // too dim to show anything
  if (hold == NO_HOLD) hold = L;
  else if (L > hold + GLIDE_HOLD) hold = L - GLIDE_HOLD;
  else if (L < hold - GLIDE_HOLD) hold = L + GLIDE_HOLD;
  float Lq = roundf(hold * n) / n, R = Lq + w;             // left edge in 1/n-LED steps
  for (int j = (int)floorf(Lq); j < R; j++) {
    float a = (roundf(min(R, j + 1.0f) * n) - roundf(max(Lq, (float)j) * n)) / n;   // whole levels per LED
    if (a > 0) pxPut(j, r, g, b, a, onTop);
  }
}

float rpmToPos(float rpm) { return (rpm - cfg.rpmLo) * (NUM_LEDS - 1) / float(cfg.rpmHi - cfg.rpmLo); }

void stripTick(uint32_t now) {
  static uint32_t last = 0;
  static bool dark = false;
  if (now - last < 15) return;                           // ~60 fps
  last = now;
  if (cfg.stripOff) {                                    // switched off from the page: blank it once
    if (!dark) { strip.clear(); ledShow(); dark = true; }
    return;
  }
  dark = false;
  strip.clear();
  bool live = (state == S_RUN || cfg.demo) && fresh(P_RPM, 1000);

  // eased values so nothing on the strip jumps
  static float spdS = 0, briS = -1, rpmS = 0, vis[5] = {0, 0, 0, 0, 0};
  static float holdT = NO_HOLD, holdG[5] = {NO_HOLD, NO_HOLD, NO_HOLD, NO_HOLD, NO_HOLD};
  float briT = cfg.night ? cfg.briNight : cfg.bri + (cfg.briNight - cfg.bri) * nightAmt;
  briS = (briS < 0) ? briT : briS + (briT - briS) * 0.08f;            // ~0.2 s brightness fade
  bool spdOk = fresh(P_SPD, 1000);
  if (spdOk) spdS += (pv[P_SPD] - spdS) * 0.15f;                      // smooths OBD's 0.6 mph steps
  // upshift reminder (v36): tach and next gear's dot blink together; that dot shows even with dots off
  int8_t upG = upRemind ? curGear + 1 : -1;
  bool upDark = upRemind && ((now / (500u / cfg.upHz)) & 1);   // off half of each flash
  for (int g = 0; g < 5; g++) {
    int8_t ref = clutchIn ? prevGear : curGear;       // clutch in: targets from the gear before the shift
    bool want = (live && cfg.dots && spdOk && pv[P_SPD] > 3 && g != ref &&
                !(cfg.dots == 2 && ref >= 0 && abs(g - ref) != 1)) || (live && g == upG);
    vis[g] += ((want ? 1.0f : 0.0f) - vis[g]) * 0.12f;                // dots fade in and out
  }

  if (live) {
    float rpm = pv[P_RPM];
    float bri = briS / 255.0f;
    if (cfg.flash && rpm >= cfg.shiftRpm) {
      if ((now / 60) & 1) for (int i = 0; i < NUM_LEDS; i++) px(i, 255 * bri, 0, 0);
    } else {
      // gear dots: where the needle would land in each other gear at this road speed
      bool two = cfg.colors == 1;
      for (int g = 0; g < 5; g++) {
        float p = rpmToPos(spdS * cfg.k[g]);
        if (vis[g] < 0.01f || p < 0 || p > NUM_LEDS - 1) { holdG[g] = NO_HOLD; continue; }
        if (g == upG && upDark) continue;                 // blink off phase
        float s = bri * 0.6f * vis[g];
        if (two) band(p, cfg.gearW, (cfg.gearCol >> 16 & 255) * s, (cfg.gearCol >> 8 & 255) * s, (cfg.gearCol & 255) * s, false, holdG[g]);
        else     band(p, cfg.gearW, GEAR_RGB[g][0] * s, GEAR_RGB[g][1] * s, GEAR_RGB[g][2] * s, false, holdG[g]);
      }
      // rev needle. Glide eases the 100 Hz rpm a little so it doesn't shimmer; snap uses it raw.
      rpmS = (cfg.motion == 1 && rpmS > 0) ? rpmS + (rpm - rpmS) * 0.35f : rpm;
      if (rpm >= ENGINE_ON_RPM && !upDark) {
        float p = constrain(rpmToPos(rpmS), 0.0f, (float)(NUM_LEDS - 1));
        uint32_t c = two ? cfg.tachCol : 0xFFFFFF;
        band(p, cfg.tachW, (c >> 16 & 255) * bri, (c >> 8 & 255) * bri, (c & 255) * bri, two, holdT);
      } else if (!upDark) holdT = NO_HOLD;
    }
  } else {
    holdT = NO_HOLD; rpmS = 0;
    for (int g = 0; g < 5; g++) holdG[g] = NO_HOLD;
  }
  ledShow();
}

// ===================== sunset auto-dim =====================
// Sun elevation from the phone-set clock and the location in Setup.
// Day brightness with the sun up, fading to night brightness between sunset (-0.8°)
// and civil dusk (-6°), about 30 min in Michigan; the reverse at dawn.
// DST needs nothing: the clock is UTC, and only file names use local time.
float sunElevation(time_t t, float lat, float lon) {
  double d = (t - 946728000.0) / 86400.0;                     // days since 2000-01-01 12:00 UTC
  double g = radians(357.529 + 0.98560028 * d);               // mean anomaly
  double q = 280.459 + 0.98564736 * d;                        // mean longitude
  double L = radians(q + 1.915 * sin(g) + 0.020 * sin(2 * g));
  double e = radians(23.439 - 0.00000036 * d);
  double ra = atan2(cos(e) * sin(L), cos(L));
  double dec = asin(sin(e) * sin(L));
  double gmst = 18.697374558 + 24.06570982441908 * d;         // hours
  double ha = radians(fmod(gmst * 15.0 + lon, 360.0)) - ra;
  double la = radians(lat);
  return degrees(asin(sin(la) * sin(dec) + cos(la) * cos(dec) * cos(ha)));
}

void dimTick(uint32_t now) {
  static uint32_t last = 0;
  if (last && now - last < 1000) return;
  last = now;
  if (!cfg.autoDim || !timeSet) { nightAmt = 0; return; }
  sunEl = sunElevation(time(nullptr), cfg.lat, cfg.lon);
  nightAmt = constrain((-0.8f - sunEl) / 5.2f, 0.0f, 1.0f);
}

// ===================== SD logging (only when started from the page) =====================
bool sdMount() {
  if (sdOk) return true;
  SD.end();
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOk = SD.begin(PIN_SD_CS, SPI, 8000000, "/sd", 3);   // 3 open files max (default 5 = ~8 KB more RAM)
  return sdOk;
}

const char LOG_COLS[] =
  "ms,rpm,mph,coolant_F,iat_F,adv_deg,tps_pct,load_pct,volts,stft_pct,ltft_pct,gear,lon_g,lat_g,mark,fl_mph,fr_mph,rl_mph,rr_mph,"
  "pedal_pct,gear_pcm,acc_car_lon,acc_car_lat,imu_lon,imu_lat,brake,clutch,steer_deg,steer_raw,yaw_raw,yaw2_raw,"
  "brkp_20f,brkp_212,map_kpa,tc_on,hand_brake,fuel_raw,fuel_pct,fuel_gal,upshift,"
  "gal_per_h,mpg,drive_mpg,outside_f,balance_pct,torque_raw,"      // v39
  "esc,abs,"                                                       // v42
  "real_mph";                                                      // v44: mph corrected for the tires (mph, fl_mph... stay as the car has them)

void openLog() {                         // starts a recording (.rec)
  if (logF || !sdMount()) return;
  makeName(logName, sizeof logName, "rec_", "rec", ".rec");
  logF = SD.open(logName, FILE_WRITE);
  if (!logF) { sdOk = false; logName[0] = 0; return; }
  recT0 = esp_timer_get_time(); capLen = 0; recFrames = 0;
  logStart = capFlushAt = millis();
  markN = 0;
  markPending = false;
  slipRow[0] = slipRow[1] = false;
  String h = "format=ESP-OBD recording 1\nfw=" FW_VERSION "\n";
  h += "start_unix=" + String((unsigned long)(timeSet ? time(nullptr) : 0)) + "\n";
  h += "tz_offset_min=" + String(tzOffMin) + "\n";
  h += "can_mode=" + String(canListen ? "listen-only" : "transmit") + "\n";
  h += "log_hz=" + String(cfg.logHz) + "\n";
  h += "time_unit_us=10\n";
  h += "columns="; h += LOG_COLS; h += "\n";
  h += "settings=" + cfgJson() + "\n";
  uint32_t L = h.length();
  logF.write((const uint8_t*)"ESPOBDR1", 8);
  logF.write((const uint8_t*)&L, 4);
  logF.write((const uint8_t*)h.c_str(), L);
  recClock();
  recText(0x12, "start", 5);
  Serial.printf("Recording to %s\n", logName);
}

void closeLog() {
  if (logF) {
    recText(0x12, "stop", 4);
    recWrite();
    if (logF) logF.close();
    Serial.printf("Recording closed (%lu frames)\n", (unsigned long)recFrames);
  }
  logName[0] = 0;
}

void logTick(uint32_t now) {
  if (!logF || now - lastLogLine < 1000u / cfg.logHz) return;
  lastLogLine = now;
  char line[480];
  int n = snprintf(line, sizeof line, "%lu", (unsigned long)(now - logStart));
  for (int i = 0; i < P_LOGN; i++) {
    if (fresh(i)) n += snprintf(line + n, sizeof line - n, ",%.*f", PID_DEC[i], pv[i]);
    else          n += snprintf(line + n, sizeof line - n, ",");
  }
  n += snprintf(line + n, sizeof line - n, ",%d,%.3f,%.3f,", curGear + 1, lonG, latG);   // gear 0 = unknown
  if (markPending) { n += snprintf(line + n, sizeof line - n, "%u", markN); markPending = false; }
  bool wOk = whlT && now - whlT < 1000;                    // wheel speeds (0x4B0)
  for (int k = 0; k < 4; k++) n += wOk ? snprintf(line + n, sizeof line - n, ",%.1f", whl[k]) : snprintf(line + n, sizeof line - n, ",");
  auto ok = [&](uint32_t t) { return t && now - t < 1000; };      // v12 columns, blank when stale
  auto col = [&](bool on, const char* fmt, double v) {
    n += on ? snprintf(line + n, sizeof line - n, fmt, v) : snprintf(line + n, sizeof line - n, ",");
  };
  col(ok(pedalT), ",%.1f", pedalRaw / 2.0);
  col(ok(pcmGearT), ",%.0f", pcmGear);
  col(ok(accCarT), ",%.3f", accCarRaw - cfg.accTrim);
  col(ok(accCarT), ",%.3f", accLatRaw - cfg.accTrimLat);
  col(imuOk, ",%.3f", imuLon);
  col(imuOk, ",%.3f", imuLat);
  col(ok(b190T), ",%.0f", (b190 >> 6) & 1);
  col(ok(b190T), ",%.0f", (b190 >> 4) & 1);  // clutch pedal down
  col(ok(steerT), ",%.1f", steerDeg);        // steering wheel angle, deg, + = left
  col(ok(steerT), ",%.0f", steerRaw);        // same, offset raw (0x080 b0-1)
  col(ok(yawT), ",%.0f", yawRaw);            // yaw rate? (0x073 b0-1)
  col(ok(yaw2T), ",%.0f", yaw2Raw);          // second yaw rate? (0x091 b4-5)
  col(ok(brkP20FT), ",%.0f", brkP20F);       // brake pressure? (0x20F b0-1)
  col(ok(brkP212T), ",%.0f", brkP212);       // brake pressure? (0x212 b6-7)
  col(ok(mapT), ",%.1f", mapKpa);            // MAP kPa (0x364 b1)
  col(tcState() >= 0, ",%.0f", tcState());   // v27: traction control 1 on, 0 off (0x212 b4 bit 0)
  col(hbKnown(), ",%.0f", hbOn() ? 1 : 0);   // v30: hand brake 1 applied (0x433 b3 bit 0)
  col(fuelOk(), ",%.0f", fuelRaw);           // v32: fuel level raw (0x430 b0)
  col(fuelOk(), ",%.1f", fuelGal(fuelRaw) * 100 / TANK_GAL);   // % of the tank
  col(fuelOk(), ",%.2f", fuelGal(fuelRaw)); // gallons
  col(true, ",%.0f", upRemind ? 1 : 0);      // v36: upshift reminder on
  col(gphNow >= 0, ",%.2f", gphNow);         // v39: fuel use, mpg now, mpg this drive
  col(mpgNow >= 0, ",%.1f", mpgNow);
  col(dMpgNow() >= 0, ",%.1f", dMpgNow());
  col(oatOk(), ",%.1f", oatF());             // outside temperature (0x430 b2-3)
  col(balPct != -128, ",%.0f", balPct);      // + understeer, - oversteer, blank = straight
  col(ok(tqT), ",%.0f", tqRaw);              // engine torque, raw (0x200 b4-5 - 10000)
  for (int i = 0; i < 2; i++) { col(ok(tc211T), ",%.0f", slipRow[i] ? 1 : 0); slipRow[i] = false; }   // v42: ESC, ABS at any time since the last row
  col(fresh(P_SPD), ",%.1f", realMph());     // v44
  recText(0x10, line, n);
}

// ===================== engine state / sleep =====================
void enterRun() {
  state = S_RUN;
  lastRunning = millis();
  for (int i = 0; i < P_N; i++) { pdead[i] = false; pmiss[i] = 0; }
  Serial.println("Engine running");
}

void exitRun() {
  state = S_IDLE;
  Serial.println("Engine off");
}

// ===================== understeer / oversteer (v39) =====================
// The steering wheel says how much turn the driver asks for, the yaw sensor how much the car really turns.
// With grip to spare the two go together:   wheel deg = yaw deg/s x (a / v + b x v),  v in m/s
//   a = steering ratio x wheelbase (all that counts in slow turns), b = the understeer built into the car.
// Turning less than asked = understeer (front tires sliding, the car runs wide). More than asked = oversteer
// (the rear stepping out). balPct is the difference in % of the larger of the two.
// Starting values: 14:1 x 2.489 m = 35, and b = 0.080 from two highway recordings (both gave the same b, ~3 deg/g).
// The car answers the wheel 0.1-0.3 s late, more at speed. So the yaw is compared with everything the wheel asked for
// in the last 0.3 s, and only the part outside that range counts: quick hands or a lane change don't look like a slide.
// The box then learns a and b from gentle curves (under 0.3 g, steady wheel, no brakes) and keeps them.
// Speed comes from the rear wheels, which only roll, so front wheelspin can't fool it (hand brake up: 0x201).
const float BAL_A0 = 35.0f, BAL_B0 = 0.080f;
const float BAL_MIN_G = 0.15f, BAL_MIN_MPH = 10;   // less than this (asked for or real) counts as straight
// % to call it understeer / oversteer, and for how long. v42: was 25 % for 0.3 s, which missed real power understeer that
// peaked at 25 for 0.2 s (Dec 22). Ordinary driving that day stayed within -8 and +12.
const float BAL_LIMIT = 15, BAL_HOLD_MS = 200;
float yawZero = 32530, balOfs = 0;                 // yaw at a standstill, wheel angle driving straight

void balReset() {                                  // defaults, weighted like 20 s of curves at 16 and 67 mph
  balFit.ver = 1;
  balFit.s11 = balFit.s12 = balFit.s22 = balFit.r1 = balFit.r2 = balFit.secs = 0;
  for (float v : {7.0f, 30.0f}) balLearn(v, 1, 10);
  balFit.secs = 0;
}
// share of geometry (u1) and built-in understeer (u2) in the wheel angle at this speed; z = angle used / default angle
void balLearn(float v, float z, float w) {
  float g = BAL_A0 / v, u = BAL_B0 * v, u1 = g / (g + u), u2 = u / (g + u);
  balFit.s11 += w * u1 * u1; balFit.s12 += w * u1 * u2; balFit.s22 += w * u2 * u2;
  balFit.r1 += w * u1 * z; balFit.r2 += w * u2 * z; balFit.secs += w;
  if (balFit.s11 + 2 * balFit.s12 + balFit.s22 > 600) {     // keep about the newest 10 min: tires and roads change
    balFit.s11 /= 2; balFit.s12 /= 2; balFit.s22 /= 2; balFit.r1 /= 2; balFit.r2 /= 2;
  }
}
void balSolve() {
  float det = balFit.s11 * balFit.s22 - balFit.s12 * balFit.s12;
  if (det < 0.01f) return;
  balA = BAL_A0 * constrain((balFit.r1 * balFit.s22 - balFit.r2 * balFit.s12) / det, 0.75f, 1.35f);
  balB = BAL_B0 * constrain((balFit.r2 * balFit.s11 - balFit.r1 * balFit.s12) / det, 0.4f, 2.0f);
}
void balLoad() {
  if (prefs.getBytesLength("balfit") == sizeof balFit) prefs.getBytes("balfit", &balFit, sizeof balFit);
  if (balFit.ver != 1) balReset();
  balSolve();
}
void balSave() {
  static float saved = -1;
  if (balFit.secs - saved < 5 && saved >= 0) return;        // nothing much new
  saved = balFit.secs;
  prefs.putBytes("balfit", &balFit, sizeof balFit);
}

// v42: ABS / ESC flags, 100 Hz. One frame alone doesn't count (a single 0x4C showed up in the middle of the ABS stop).
void slipSee(uint8_t b4, uint32_t now) {
  static uint8_t row[2] = {0, 0};
  bool moving = fresh(P_SPD, 1000) && pv[P_SPD] >= 2;       // not during the key-on self-test
  for (int i = 0; i < 2; i++) {
    if (!moving || !(b4 & (i ? 0x20 : 0x04))) { row[i] = 0; continue; }
    if (row[i] < 255) row[i]++;
    if (row[i] < 2) continue;
    slipN[i] += row[i] == 2 ? 2 : 1;
    slipT[i] = now; slipRow[i] = true;
  }
}
// seconds as text: 0.1 steps, finer below that
int secTxt(char* b, size_t n, const char* name, float s) { return snprintf(b, n, "%s %.*f s", name, s < 0.095f ? 2 : 1, s); }
void slipTick(uint32_t now) {                               // one note in the recording per intervention, corner or not
  static uint32_t seen[2] = {0, 0};
  static float mph[2];
  static bool act[2] = {false, false};
  for (int i = 0; i < 2; i++) {
    if (slipN[i] == seen[i]) continue;
    if (!act[i]) { act[i] = true; mph[i] = realMph(); }
    if (now - slipT[i] <= 500) continue;
    char ev[48];
    int n = secTxt(ev, sizeof ev, i ? "ABS" : "ESC", (slipN[i] - seen[i]) / 100.0f);
    n += snprintf(ev + n, sizeof ev - n, " at %.0f mph", mph[i]);
    recText(0x12, ev, n);
    seen[i] = slipN[i]; act[i] = false;
  }
}

void balTick(uint32_t now) {
  static uint32_t last = 0, stopT = 0, cT = 0, cOnT = 0;
  static float s1 = 0, s2 = 0, y1 = 0, y2 = 0, bs = 0, usMs = 0, osMs = 0, cPk = 0, pkU = 0, pkO = 0, cMph = 0, cYaw = 0;
  static uint32_t c0[2];                                    // ESC / ABS frames when the corner began
  static bool cOn = false, was = false, hitU = false, hitO = false;
  const int NA = 7;
  static float asked[NA], sl = 0;                           // what the wheel asked for, newest 0.3 s
  uint32_t dtm = now - last;
  if (dtm < 50) return;                                     // 20 Hz
  last = now;
  float dt = min(dtm, (uint32_t)200) / 1000.0f;
  if (cfg.demo) return;                                     // demoTick fakes these
  auto lp = [&](float& f, float x, float tau) { f += (x - f) * min(1.0f, dt / (tau + dt)); };
  // corner over. Counted as understeer / oversteer when it was past the limit, or when ESC or ABS stepped in: then it's
  // whichever way the balance leaned most.
  auto corner = [&]() {
    cOn = false;
    float esc = (slipN[0] - c0[0]) / 100.0f, ab = (slipN[1] - c0[1]) / 100.0f;
    bool help = esc > 0 || ab > 0;
    if (cT - cOnT < 500 && !help) return;
    if (cPk < 0.2f && !hitU && !hitO && !help) return;
    uint8_t u = (uint8_t)lroundf(pkU), o = (uint8_t)lroundf(pkO);
    if (help && !hitU && !hitO) { hitU = u > o; hitO = o > u; }
    crnN++; crnG = cPk; crnMph = (uint8_t)min(255.0f, cMph * spdK()); crnDir = cYaw >= 0 ? 1 : -1;
    crnPkU = u; crnPkO = o; crnUs = hitU ? u : 0; crnOs = hitO ? o : 0; crnEsc = esc; crnAbs = ab;
    driveCorner(crnUs, crnOs);
    char ev[144];
    int n = snprintf(ev, sizeof ev, "Corner %s: %.2f g, %u mph in, understeer %u%% peak%s, oversteer %u%% peak%s", crnDir > 0 ? "left" : "right",
                     crnG, crnMph, u, hitU ? " (counted)" : "", o, hitO ? " (counted)" : "");
    if (esc > 0) n += secTxt(ev + n, sizeof ev - n, ", ESC", esc);
    if (ab > 0) n += secTxt(ev + n, sizeof ev - n, ", ABS", ab);
    recText(0x12, ev, n);
  };
  bool ok = steerT && now - steerT < 300 && yaw2T && now - yaw2T < 300 && fresh(P_SPD, 500);
  bool rear = whlT && now - whlT < 300 && !hbOn();
  float mph = !ok ? 0 : rear ? (whl[2] + whl[3]) / 2 : pv[P_SPD];
  if (!ok || mph < 1) {
    if (cOn) corner();                                      // v42: braked to a stop out of it (was dropped before)
    balPct = -128; balState = 0; was = false;
    if (ok && mph < 0.1f && pv[P_SPD] < 0.1f) {             // standing still: the yaw sensor's zero
      if (!stopT) stopT = now;
      else if (now - stopT > 1000) lp(yawZero, yaw2Raw, 1);
    } else stopT = 0;
    return;
  }
  stopT = 0;
  float v = mph * 0.44704f, k = balA / v + balB * v;
  float st = steerDeg - balOfs, yw = (yaw2Raw - yawZero) * 0.01f, s0 = s2;
  if (!was) { s1 = s2 = sl = st; y1 = y2 = yw; bs = 0; was = true; s0 = st; for (float& a : asked) a = st / k; }
  lp(s1, st, 0.12f); lp(s2, s1, 0.06f);                     // delayed like the car's answer
  lp(y1, yw, 0.02f); lp(y2, y1, 0.06f);
  float ask = s2 / k, toG = v * (float)DEG_TO_RAD / 9.81f;  // deg/s asked for
  float gAsk = fabsf(ask) * toG, gIs = fabsf(y2) * toG;
  bool on = mph >= BAL_MIN_MPH && max(gAsk, gIs) >= BAL_MIN_G;
  lp(sl, st, 0.03f);
  for (int i = NA - 1; i > 0; i--) asked[i] = asked[i - 1];
  asked[0] = sl / k;
  if (on) {
    float dir = (gIs >= gAsk ? y2 : ask) >= 0 ? 1 : -1, lo = 1e9f, hi = -1e9f, yd = dir * y2;
    for (float a : asked) { lo = min(lo, dir * a); hi = max(hi, dir * a); }
    float off = yd < lo ? lo - yd : yd > hi ? hi - yd : 0;  // + turns less than asked, - turns more
    lp(bs, constrain(off / max(fabsf(ask), fabsf(y2)) * 100, -100.0f, 100.0f), 0.1f);
    usMs = bs >= BAL_LIMIT ? usMs + dtm : 0; osMs = bs <= -BAL_LIMIT ? osMs + dtm : 0;
    balPct = (int8_t)lroundf(bs);
    balState = usMs >= BAL_HOLD_MS ? 1 : osMs >= BAL_HOLD_MS ? 2 : 0;
    if (!cOn) { cOn = true; cOnT = now; cPk = pkU = pkO = cYaw = 0; cMph = mph; hitU = hitO = false; c0[0] = slipN[0]; c0[1] = slipN[1]; }
    cT = now; cYaw += y2 * dt;
    cPk = max(cPk, gOk() ? min(fabsf(latG), 1.5f) : gIs);
    pkU = max(pkU, bs); pkO = max(pkO, -bs);
    hitU |= balState == 1; hitO |= balState == 2;
  } else { bs = usMs = osMs = 0; balPct = -128; balState = 0; }
  if (cOn && now - cT > 600) corner();
  // learning: gentle, steady curves only, and nothing far from what it already knows (that would be a slide)
  float rate = fabsf(s2 - s0) / dt;
  if (mph >= 8 && fabsf(y2) >= 2 && gIs < 0.3f && gAsk < 0.4f && rate < 40 && !brakeOn() && !hbOn()) {
    float z = s2 / (y2 * (BAL_A0 / v + BAL_B0 * v)), fit = s2 / (y2 * k);
    if (fabsf(fit - 1) < (balFit.secs < 60 ? 0.4f : 0.2f)) {
      balLearn(v, z, dt);
      static uint8_t n = 0;
      if (++n >= 20) { n = 0; balSolve(); }
    }
  }
  if (v > 15 && fabsf(y2) < 0.7f && fabsf(s2) < 6) lp(balOfs, constrain(steerDeg - y2 * k, -5.0f, 5.0f), 20);   // wheel angle straight ahead
}

// ===================== low tire warning (v44) =====================
// No pressure sensors: a soft tire sits lower, so its wheel turns a little faster than the others. The box compares left
// with right on each axle, which cancels what moves both the same way (engine pull, speed, load in the trunk).
// Which side is faster names the wheel. What it can't see: all four tires, or both on one axle, losing air together.
// First the pressures have to be right, then "Tires are set" on the page (/tires?learn=1) starts learning what is normal
// for these wheels: tires never match exactly. From 10 recordings: Dec 1-10 the front pair read -0.16 to -0.24 %, the rear
// -0.03 to -0.09 %; Dec 22-24 +0.04 to +0.11 % and +0.22 to +0.27 %, which looks like a wheel change in between. Within one
// set it held to a few hundredths. How much a soft tire adds isn't measured on this car yet: 0.25 % is a starting point.
// Seconds of steady driving are averaged (100 readings each), 20 of them make a block (the middle one counts, a scattered
// block is thrown out: slippery or rough road), and the middle of the last 5 blocks decides. So it takes 1-2 min of steady
// driving over 25 mph to notice.
const int   TP_SEC = 20, TP_RING = 5;                       // seconds in a block, blocks looked at
const unsigned TP_LEARN = 15;                               // blocks to learn = 5 min of steady driving
const float TP_MIN_MPH = 25, TP_SCATTER = 0.20f, TP_SPREAD = 0.20f;
const float TP_TRK_F = 1.6f, TP_TRK_R = 1.95f;              // curves: outer wheel faster by this x yaw / speed (m), fitted
const char* TP_NAME[4] = {"front left", "front right", "rear left", "rear right"};
float    tpSum[4], tpYaw = 0, tpS[3][TP_SEC], tpR[2][TP_RING];
int      tpN = 0, tpSn = 0, tpRn = 0;                       // readings in this second, seconds in this block, blocks since start

float midOf(const float* x, int n, float* scatter = nullptr) {   // the middle value; scatter = width of the middle two thirds
  float s[TP_SEC];
  for (int i = 0; i < n; i++) { int j = i; for (; j > 0 && s[j - 1] > x[i]; j--) s[j] = s[j - 1]; s[j] = x[i]; }
  if (scatter) *scatter = s[n - 1 - n / 6] - s[n / 6];
  return n & 1 ? s[n / 2] : (s[n / 2 - 1] + s[n / 2]) / 2;
}
void tireSave() { prefs.putBytes("tires", &tireFit, sizeof tireFit); }
void tireReset(uint8_t st) {                                // 0 = not learned, 1 = start learning
  tireFit = {1, st, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  tpN = tpSn = tpRn = 0; tpHave = false; tpDa = tpDb = 0;
  tireSave();
}
void tireLoad() {
  if (prefs.getBytesLength("tires") == sizeof tireFit) prefs.getBytes("tires", &tireFit, sizeof tireFit);
  if (tireFit.ver != 1) tireFit = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
}
void tireNote(const char* t) { recText(0x12, t, strlen(t)); Serial.println(t); }

void tireBlock(float a, float b, float c) {                 // 20 good seconds
  char ev[120];
  TireFit& f = tireFit;
  snprintf(ev, sizeof ev, "Tires: front L/R %+.3f%%, rear L/R %+.3f%%, front/rear %+.3f%%", a, b, c);
  recText(0x12, ev, strlen(ev));
  if (f.st == 1) {
    if (!f.n) { f.aLo = f.aHi = a; f.bLo = f.bHi = b; }
    f.aLo = min(f.aLo, a); f.aHi = max(f.aHi, a); f.bLo = min(f.bLo, b); f.bHi = max(f.bHi, b);
    if (f.aHi - f.aLo > TP_SPREAD || f.bHi - f.bLo > TP_SPREAD) {   // it moved while learning: that isn't "normal"
      tireReset(1);
      tireNote("Tires: readings moved while learning, starting over");
      return;
    }
    f.a += a; f.b += b; f.c += c;
    if (++f.n >= TP_LEARN) {
      f.a /= f.n; f.b /= f.n; f.c /= f.n; f.st = 2; tpRn = 0;
      snprintf(ev, sizeof ev, "Tires learned: front L/R %+.3f%%, rear L/R %+.3f%%, front/rear %+.3f%%", f.a, f.b, f.c);
      tireNote(ev);
    }
    tireSave();
    return;
  }
  if (f.st != 2) return;
  tpR[0][tpRn % TP_RING] = a; tpR[1][tpRn % TP_RING] = b; tpRn++;
  if (tpRn >= 1000) tpRn -= 500;                            // still a multiple of the ring, never overflows
  int n = min(tpRn, TP_RING);
  if (n < 3) return;
  tpDa = midOf(tpR[0], n) - f.a; tpDb = midOf(tpR[1], n) - f.b; tpHave = true;
  float lim = cfg.tpLim * 0.01f;
  uint8_t w = f.warn;
  for (int i = 0; i < 2; i++) {
    float d = i ? tpDb : tpDa;
    uint8_t side = (d > 0 ? 1 : 2) << (i * 2), both = 3 << (i * 2);
    if (fabsf(d) >= lim) w = (w & ~both) | side;
    else if (fabsf(d) < lim * 0.6f || !(w & side)) w &= ~both;   // clears well under the limit, so it can't flicker
  }
  if (w == f.warn) return;
  for (int i = 0; i < 4; i++) if ((w & ~f.warn) >> i & 1) {
    snprintf(ev, sizeof ev, "Low tire? %s turns %.2f%% faster than learned", TP_NAME[i], fabsf(i < 2 ? tpDa : tpDb));
    tireNote(ev);
  }
  if (!w) tireNote("Tires: back to normal");
  f.warn = w;
  tireSave();
}

void tireSee() {                                            // every wheel speed frame (100 Hz) while driving steadily
  for (int k = 0; k < 4; k++) tpSum[k] += whl[k];
  tpYaw += (yaw2Raw - yawZero) * 0.01f;
  if (++tpN < 100) return;
  float k = tpYaw / 100 * (float)DEG_TO_RAD / ((tpSum[2] + tpSum[3]) / 200 * 0.44704f) * 100;   // curve, % per m of track
  tpS[0][tpSn] = 100 * logf(tpSum[0] / tpSum[1]) + TP_TRK_F * k;
  tpS[1][tpSn] = 100 * logf(tpSum[2] / tpSum[3]) + TP_TRK_R * k;
  tpS[2][tpSn] = 50 * logf(tpSum[0] * tpSum[1] / (tpSum[2] * tpSum[3]));
  tpN = 0; tpYaw = 0; for (float& x : tpSum) x = 0;
  if (++tpSn < TP_SEC) return;
  tpSn = 0;
  float sa, sb, a = midOf(tpS[0], TP_SEC, &sa), b = midOf(tpS[1], TP_SEC, &sb), c = midOf(tpS[2], TP_SEC);
  if (sa <= TP_SCATTER && sb <= TP_SCATTER) tireBlock(a, b, c);
}

void tireTick(uint32_t now) {                               // 10 Hz: is this steady driving?
  static uint32_t last = 0;
  if (now - last < 100) return;
  last = now;
  bool ok = cfg.tpOn && !cfg.demo && tireFit.st && whlT && now - whlT < 200 && yaw2T && now - yaw2T < 200;
  if (ok) {
    float lo = min(min(whl[0], whl[1]), min(whl[2], whl[3])), v = (whl[2] + whl[3]) / 2 * 0.44704f;
    ok = lo >= TP_MIN_MPH && !brakeOn() && !hbOn() && gOk() && fabsf(lonG) < 0.12f &&
         fabsf((yaw2Raw - yawZero) * 0.01f * (float)DEG_TO_RAD * v / 9.81f) < 0.08f;   // curves under 0.08 g
    for (uint32_t t : slipT) if (t && now - t < 3000) ok = false;                      // ESC / ABS just worked
  }
  if (!ok && tpGood) { tpN = 0; tpYaw = 0; for (float& x : tpSum) x = 0; }             // drop the unfinished second
  tpGood = ok;
}

void handleTires() {                      // /tires?learn=1 = "pressures are set, learn these tires"; /tires alone = status
  if (hasA("learn")) { tireReset(1); tireNote("Tires: learning started"); }
  char b[120];
  snprintf(b, sizeof b, "{\"st\":%u,\"n\":%u,\"need\":%u,\"warn\":%u,\"front\":%.3f,\"rear\":%.3f}",
           tireFit.st, tireFit.n, TP_LEARN, tireFit.warn, tpDa, tpDb);
  reply(200, "application/json", b);
}

// ===================== fuel tank mpg and range (v32) =====================
// The fuel byte moves ~0.06 gal (~2 miles) per count, useless for one drive but fine over a tank: miles since the
// last fill-up / gallons used since. A rise of FUEL_FILL_RISE counts from the lowest level since starts a new tank
// (fill-up seen at key-on or with the engine running); Setup has an "I filled up" button for small top-offs.
bool  fuelOk()         { return fuelT && millis() - fuelT < 3000 && fuelRaw >= 1; }   // v38: was 8, which blanked the gauge under ~1.4 gal
float fuelGal(int raw) { return constrain(FUEL_GAL_PER * raw + FUEL_GAL_OFS, 0.0f, TANK_GAL); }
float tankUsed()       { return tank.startRaw > tank.lowRaw ? (tank.startRaw - tank.lowRaw) * FUEL_GAL_PER : 0; }
float tankMpg()        { float u = tankUsed(); return (u >= 1.0f && tank.miles >= 20) ? tank.miles / u : 0; }   // 0 = too early
float tankRange() {                                       // miles to empty, -1 = unknown
  float m = tankMpg() > 0 ? tankMpg() : tank.lastMpg;
  return (fuelOk() && m > 0) ? fuelGal(fuelRaw) * m : -1;
}
void tankSave() { prefs.putBytes("tank", &tank, sizeof tank); prefs.putBytes("econ", &econ, sizeof econ); tankSavedMi = tank.miles; }
void tankLoad() {
  if (prefs.getBytesLength("tank") == sizeof tank) prefs.getBytes("tank", &tank, sizeof tank);
  if (prefs.getBytesLength("econ") == sizeof econ) prefs.getBytes("econ", &econ, sizeof econ);
  if (econ.ver != 2) econ = {2, 0, {0, 0}, 0, 0, 0, 0, 0};   // v41: older matching was for the estimate, start over
  if (prefs.getBytesLength("pids") == sizeof pidSup) prefs.getBytes("pids", &pidSup, sizeof pidSup);
  if (pidSup.ver != 1) pidSup = {1, 0, {0, 0}, {0, 0, 0, 0}};
  tankSavedMi = tank.miles;
}
// v39: live fuel use is counted from the engine (econTick), and the exact size of one count isn't known. The fuel gauge is
// slow but right over gallons, so the two are compared per tank: kFuel() = gauge gallons / counted gallons. Past tanks
// count with their newest ~15 gal, this tank joins in once the gauge has moved 1.5 gal, and 3 gal of "no change" keep
// the first tank from jumping around. A tank whose miles don't match the odometer (box unplugged for a while) is left out.
float econUsed() { return econ.startRaw > tank.lowRaw ? (econ.startRaw - tank.lowRaw) * FUEL_GAL_PER : 0; }
bool  econGood(float minGal) {
  float u = econUsed();
  if (u < minGal || econ.est < 0.5f * u || econ.est > 2 * u) return false;
  if (!econ.odo || odoKm < econ.odo + 16) return true;     // no odometer, or under 10 mi
  float r = econ.mi / ((odoKm - econ.odo) * 0.621371f);
  return r > 0.92f && r < 1.08f;
}
float kFuel() {
  float u = 3 + econ.used, c = 3 + econ.calc;
  if (econGood(1.5f)) { u += econUsed(); c += econ.est; }
  return constrain(u / c, 0.6f, 1.6f);
}
float econLearned() { return econ.used + (econGood(1.5f) ? econUsed() : 0); }   // gallons it's matched against
void econNewTank(uint8_t raw) {
  if (econGood(3)) {
    econ.used += econUsed(); econ.calc += econ.est;
    if (econ.used > 15) { float f = 15 / econ.used; econ.used *= f; econ.calc *= f; }
  }
  econ.startRaw = raw; econ.est = econ.mi = 0; econ.odo = odoT ? odoKm : 0;
}
void tankFill(const char* why) {                          // a new tank starts at the current level
  econNewTank(fuelRaw);
  float m = tankMpg();
  if (m > 0) tank.lastMpg = m;
  tank.startRaw = tank.lowRaw = fuelRaw; tank.miles = 0;
  tankSave();
  char ev[64];
  snprintf(ev, sizeof ev, "Fill-up (%s): fuel %u = %.1f gal", why, fuelRaw, fuelGal(fuelRaw));
  recText(0x12, ev, strlen(ev));
  Serial.println(ev);
}
void tankTick(uint32_t now) {
  if (cfg.demo) return;
  static uint32_t last = 0;
  uint32_t dt = now - last;
  if (dt < 100) return;                                   // 10 Hz
  last = now;
  if (dt > 500) dt = 500;
  if (fresh(P_RPM, 1000) && pv[P_RPM] >= ENGINE_ON_RPM && fresh(P_SPD, 1000)) tank.miles += realMph() * dt / 3600000.0f;
  if (fuelOk() && fuelRaw >= 8 && now - fuelSince >= 2000) {   // 2 s of steady readings first (key-on settling)
    if (!tank.startRaw) tankFill("first reading");
    else if (fuelRaw >= tank.lowRaw + FUEL_FILL_RISE) tankFill("level rose");
    else if (fuelRaw > tank.startRaw && tank.miles < 1.0f) { tank.startRaw = tank.lowRaw = econ.startRaw = fuelRaw; tankSave(); }   // still settling after a fill
    else if (fuelRaw < tank.lowRaw) { tank.lowRaw = fuelRaw; tankSave(); }
  }
  if (tank.startRaw && !econ.startRaw) econNewTank(tank.lowRaw);   // first run of v39, mid-tank
  if (econ.startRaw && !econ.odo && odoT && econ.mi < 0.5f) econ.odo = odoKm;
  if (tank.miles - tankSavedMi >= 1.0f) tankSave();      // flash write once a mile at most
}

// ===================== live fuel use and mpg (v39, real fuel count since v41) =====================
// Fuel is the engine computer's own count of what it injected (fuelSee). If that frame goes missing, the
// estimate below takes over until it's back (all of v39 and v40 ran on it).
// The estimate: air into the engine from manifold pressure, rpm and intake temperature (1.596 L; it has no airflow meter), then
// fuel at 14.1:1 (E10), a little richer at full throttle. Filling: 66 % of the pressure's worth at part throttle (the
// variable cams hold the valves open late), 92 % at full throttle, from the Dec 3 and Dec 11 recordings against engine torque.
// Coasting in gear the engine cuts the fuel: torque reads -14 then, against about 0 at idle.
// Before any matching it gives 32 mpg at a steady 73 mph (Dec 11) and 0.20 gal/h at idle.
bool  oatOk() { return oatT && millis() - oatT < 5000; }
float oatF()  { return (oatRaw * 0.25f - 60) * 1.8f + 32; }
float fuelGph(uint32_t now) {
  if (tqT && now - tqT < 500 && tqRaw <= -11 && pv[P_RPM] > 1000) return 0;      // fuel cut
  float t = (fresh(P_IAT, 10000) ? (pv[P_IAT] - 32) / 1.8f : 15) + 273.15f;
  float ve = 0.66f + 0.26f * constrain((mapKpa - 80) / 14, 0.0f, 1.0f);
  float air = mapKpa * 1.596f * pv[P_RPM] / 120 / (287.05f * t) * ve * 1000;     // g/s
  bool full = mapKpa > 94 && pedalT && now - pedalT < 500 && pedalRaw >= 160;
  return air / (full ? 12.8f : 14.1f) * 3600 / 2820;                             // 2,820 g per gallon
}
void fuelSee(uint8_t c, uint32_t now) {
  if (c == 255) return;
  uint32_t gap = now - fcT;
  if (fcT && gap < 400) {                                 // full throttle at the rev limit is ~340 a second: under one lap
    int d = c - fcLast;
    if (d < 0) d += 255;
    if (d <= 60 + (int)(gap * 0.4f)) fcSum += d;          // more than the engine can burn = the count was restarted
  }
  fcLast = c; fcT = now;
}
bool fuelReal(uint32_t now) { return fcT && now - fcT < 250; }   // sent every 50 ms; any later would read as fuel cut
void econTick(uint32_t now) {
  static uint32_t last = 0, taken = 0;
  static float g1 = 0, g2 = 0, m1 = 0, m2 = 0;
  uint32_t dt = now - last;
  if (dt < 100) return;                                   // 10 Hz
  last = now;
  uint32_t n = fcSum - taken;
  taken = fcSum;
  if (cfg.demo) return;
  if (dt > 500) dt = 500;
  bool real = fuelReal(now);
  bool run = fresh(P_RPM, 1000) && pv[P_RPM] >= ENGINE_ON_RPM && (real || (mapT && now - mapT < 500));
  if (!run) { gphNow = mpgNow = -1; g1 = g2 = m1 = m2 = 0; return; }
  float used = real ? n * FUEL_CNT_GAL : fuelGph(now) * dt / 3600000.0f;
  float g = used * 3600000.0f / dt, mph = fresh(P_SPD, 1000) ? pv[P_SPD] : 0;
  econ.est += used; econ.mi += mph * dt / 3600000.0f;     // as the car counts them: only compared with its odometer
  if (dActive) dGal += used;
  float a = dt / (750.0f + dt);                           // smoothed twice, 0.75 s each: the count comes in steps
  g1 += (g - g1) * a; g2 += (g1 - g2) * a;
  m1 += (mph * spdK() - m1) * a; m2 += (m1 - m2) * a;              // speed the same way, so both stay in step
  gphNow = g2 * kFuel();
  mpgNow = mph < 3 ? -1 : gphNow < 0.02f ? 99.9f : min(99.9f, m2 / gphNow);
}
float dMpgNow() { float g = dGal * kFuel(); return dActive && dDist >= 0.3f && g > 0.005f ? min(99.9f, dDist / g) : -1; }   // this drive

void handleTank() {                       // /tank?fill=1 = "I just filled up"; /tank alone = status
  if (hasA("fill")) {
    if (!fuelOk()) { reply(409, "text/plain", "No fuel reading (key on?)"); return; }
    tankFill("by hand");
  }
  char b[160];
  snprintf(b, sizeof b, "{\"raw\":%u,\"start\":%u,\"low\":%u,\"mi\":%.1f,\"used\":%.2f,\"mpg\":%.1f,\"last\":%.1f,\"range\":%.0f}",
           fuelOk() ? fuelRaw : 0, tank.startRaw, tank.lowRaw, tank.miles, tankUsed(), tankMpg(), tank.lastMpg, tankRange());
  reply(200, "application/json", b);
}

// peek = the bus is still awake (key on / accessory): wake on a timer every PEEK_MS instead of on CAN
// traffic, which would wake the box straight back up. Otherwise wake on the first CAN bit as usual.
void goSleep(bool peek) {
  Serial.println(peek ? "Engine off 2 min, bus still awake: sleeping, checking every 20 s"
                      : "Bus quiet: deep sleep until CAN traffic");
  driveEnd(millis(), "the box going to sleep");
  tankSave();
  balSave();
  closeLog();
  strip.clear(); ledShow();
  delay(2);
  if (filesMode) {
    server.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  canStop();
  deepSleepNow(peek);
}

// Pins parked, wake source set, sleep. Also used straight from a peek check, before anything has started.
void deepSleepNow(bool peek) {
  // hold the strip data line low so the dark strip can't pick up noise while we sleep
  pinMode(PIN_LED, OUTPUT); digitalWrite(PIN_LED, LOW);
  gpio_hold_en((gpio_num_t)PIN_LED);
  if (PIN_STRIP_PWR >= 0) { digitalWrite(PIN_STRIP_PWR, LOW); gpio_hold_en((gpio_num_t)PIN_STRIP_PWR); }
  pinMode(PIN_CAN_TX, OUTPUT);                 // keep the transceiver recessive while asleep:
  digitalWrite(PIN_CAN_TX, HIGH);              // a floating TX pin could hold the car's bus dominant
  gpio_hold_en((gpio_num_t)PIN_CAN_TX);
  gpio_deep_sleep_hold_en();
  pinMode(PIN_CAN_RX, INPUT);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  peekMark = peek ? PEEK_MARK : 0;
  if (peek) esp_sleep_enable_timer_wakeup((uint64_t)PEEK_MS * 1000);
  else esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_CAN_RX, ESP_GPIO_WAKEUP_GPIO_LOW);   // dominant bit = low
  Serial.flush();
  digitalWrite(PIN_STATUS_LED, HIGH);  // status LED off
  pinMode(PIN_STATUS_LED, INPUT);      // released, not held: GPIO2 must float high at the next boot
  esp_deep_sleep_start();
}

// Timer wake from a peek sleep, first thing in setup(): listen (listen-only) for up to PEEK_LISTEN_MS.
// Engine running -> return and boot normally. Bus quiet -> normal sleep, wake on CAN. Bus awake but
// engine off -> peek sleep again. Bluetooth, WiFi, SD and the strip never start for a check.
void peekBoot() {
  gpio_hold_dis((gpio_num_t)PIN_CAN_TX);
  pinMode(PIN_CAN_TX, OUTPUT);
  digitalWrite(PIN_CAN_TX, HIGH);
  int frames = 0;
  bool rpmSeen = false;
  uint16_t rpm = 0;
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, TWAI_MODE_LISTEN_ONLY);
  g.rx_queue_len = 32;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) == ESP_OK) {
    if (twai_start() == ESP_OK) {
      uint32_t t0 = millis();
      twai_message_t m;
      while (!rpmSeen && millis() - t0 < PEEK_LISTEN_MS) {
        if (twai_receive(&m, pdMS_TO_TICKS(20)) != ESP_OK) continue;
        frames++;
        if (m.identifier == 0x201 && !(m.flags & TWAI_MSG_FLAG_EXTD) && m.data_length_code >= 2) {
          rpm = (m.data[0] << 8) | m.data[1];
          rpmSeen = true;
        }
      }
      twai_stop();
    }
    twai_driver_uninstall();
  }
  if (rpmSeen && rpm >= ENGINE_ON_RPM && rpm < 10000) { peekMark = 0; return; }   // engine running: full start
  deepSleepNow(frames > 0);
}

void stateTick(uint32_t now) {
  if (cfg.demo) { if (state != S_RUN) enterRun(); return; }
  bool busAlive = lastRxFrame && now - lastRxFrame < 1000;
  bool engineOn = fresh(P_RPM, 3000) && pv[P_RPM] >= ENGINE_ON_RPM;
  switch (state) {
    case S_LISTEN: if (busAlive) state = S_IDLE; break;
    case S_IDLE:   if (engineOn) enterRun(); break;
    case S_RUN:
      if (engineOn) lastRunning = now;
      else if (now - lastRunning > RUN_EXIT_MS) exitRun();
      break;
  }

  if (state == S_RUN || otaActive || job != J_NONE) return;
  if (dlF && now - dlStartT < DL_HOLD_MS) return;                  // v38: finish a Bluetooth download first
  if (!wokeFromSleep && now - bootMs < BOOT_HOLD_MS) return;      // bench / OTA grace after power-on
  bool phone = lastStaSeen && now - lastStaSeen < 2000;              // phone on the hotspot
  uint32_t quiet = now - max(lastRxFrame, bootMs);
  uint32_t limit = (wokeFromSleep && !lastRxFrame) ? WAKE_LISTEN_MS : SLEEP_QUIET_MS;
  if (phone) limit = max(limit, PHONE_HOLD_MS);
  if (quiet > limit) { goSleep(false); return; }
  // v26: engine off 2 min (or never started since this wake), bus still awake: sleep anyway, with
  // timer check-ins (a CAN wake would just wake the box straight back up)
  if (!phone && now - max(lastRunning, bootMs) > ENGINE_OFF_SLEEP_MS)
    goSleep(lastRxFrame && now - lastRxFrame < 1000);
}

// ===================== bench demo =====================
void demoSet(int i, float v, uint32_t now) { pv[i] = v; pt[i] = now; }

void demoTick(uint32_t now) {
  static uint32_t last = 0, phaseT = 0;
  static float mph = 0;
  static int g = 0, phase = 0;               // 0 stopped, 1 accelerate, 2 cruise, 3 brake
  float dt = min(0.1f, (now - last) / 1000.0f);
  last = now;
  const float accel[5] = {6.5f, 4.0f, 2.6f, 1.8f, 1.2f};
  switch (phase) {
    case 0: mph = 0; g = 0; if (now - phaseT > 4000) { phase = 1; phaseT = now; } break;
    case 1:
      mph += accel[g] * dt;
      if (g < 4 && mph * cfg.k[g] >= cfg.shiftRpm - 150) g++;
      if (mph >= 72) { phase = 2; phaseT = now; }
      break;
    case 2: if (now - phaseT > 3000) { phase = 3; phaseT = now; } break;
    case 3:
      mph -= 9.0f * dt;
      if (g > 0 && mph * cfg.k[g] < 1900) g--;
      if (mph <= 0) { mph = 0; phase = 0; phaseT = now; }
      break;
  }
  float rpm = (mph < 1) ? 820 : max(1100.0f, mph * cfg.k[g]);
  rpm += random(-15, 16);
  float mphQ = roundf(mph / 0.621371f) * 0.621371f;    // OBD speed is whole km/h
  demoSet(P_RPM, rpm, now);
  demoSet(P_SPD, mphQ, now);
  for (int k = 0; k < 4; k++) whl[k] = mph * (1 + (k & 1 ? -0.02f : 0.02f) * sinf(now / 1500.0f));   // v45: gentle S-curves
  whlT = now;
  demoSet(P_ECT, 196, now);
  demoSet(P_IAT, 74, now);
  demoSet(P_TPS, phase == 1 ? 82 : phase == 2 ? 18 : 0, now);
  demoSet(P_LOAD, phase == 1 ? 88 : phase == 2 ? 32 : 18, now);
  demoSet(P_ADV, phase == 1 ? 8 + rpm / 400.0f : 26, now);
  demoSet(P_VOLT, 14.2f, now);
  demoSet(P_STFT, 2.0f * sinf(now / 700.0f), now);
  demoSet(P_LTFT, 1.6f, now);
  demoSet(P_MON, 0x81, now);                 // light on, one code
  milOn = true; dtcCnt = 1;
  gphNow = phase == 0 ? 0.2f : phase == 1 ? rpm / 1100 : phase == 2 ? 1.9f : 0;      // v39: made-up mpg and balance
  mpgNow = mph < 3 ? -1 : gphNow < 0.02f ? 99.9f : min(99.9f, mph / gphNow);
  balPct = phase == 2 ? (int8_t)lroundf(38 * sinf(now / 600.0f)) : -128;
  balState = balPct == -128 ? 0 : balPct >= BAL_LIMIT ? 1 : balPct <= -BAL_LIMIT ? 2 : 0;
  if (balPct != -128 && abs(balPct) >= 35) slipT[balPct > 0 ? 0 : 1] = now;          // v42: shows ESC, then ABS
}

// ===================== Bluetooth: sending =====================
// Bluetooth start-up is guarded: if NimBLE fails to start, the box carries on without it (WiFi,
// OTA and the strip still work), and if it crashes while starting, the next boot skips it.
RTC_NOINIT_ATTR uint32_t bleInitMark;          // set while starting; still set after a crash there
const uint32_t BLE_MARK = 0xB1E5AFE0;
bool bleOn = false;
char bleErr[64] = "";

bool bleSetup() {
  bleReqQ = xQueueCreate(8, sizeof(BleReq));
  Serial.printf("BLE: starting (free heap %u, largest block %u)\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  if (!NimBLEDevice::init(BLE_NAME)) {
    snprintf(bleErr, sizeof bleErr, "start failed (free heap %u)", (unsigned)ESP.getFreeHeap());
    Serial.printf("BLE: %s, running without Bluetooth\n", bleErr);
    return false;
  }
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setSecurityAuth(true, true, true);          // bond, MITM (PIN), secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);   // the box "shows" the PIN, the phone types it
  NimBLEDevice::setSecurityPasskey(BLE_PIN);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new BleSrvCb());
  srv->advertiseOnDisconnect(true);
  NimBLEService* svc = srv->createService(BLE_SVC);
  // reading TX needs pairing: the page reads it first, which brings up the PIN prompt once
  bleTxChr = svc->createCharacteristic(BLE_TX, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
                                               NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::NOTIFY);
  bleTxChr->setValue(BLE_NAME);
  bleTxChr->setCallbacks(new BleTxCb());
  NimBLECharacteristic* rx = svc->createCharacteristic(BLE_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC |
                                                               NIMBLE_PROPERTY::WRITE_AUTHEN, 512);
  rx->setCallbacks(new BleRxCb());
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SVC);
  adv->setName(BLE_NAME);
  adv->enableScanResponse(true);
  adv->start();
  Serial.printf("BLE: up (free heap now %u)\n", (unsigned)ESP.getFreeHeap());
  return true;
}

bool bleReady() { return bleConn != 0xFFFF && bleSubbed && bleSecure; }

// coalesce = replace a not-yet-started message of the same kind (live data, pixels, info)
void bleQueue(uint8_t kind, const uint8_t* d, size_t n, bool coalesce) {
  if (!bleReady()) return;
  if (coalesce)
    for (int i = 0; i < bleOutN; i++)
      if (bleOutQ[i].kind == kind && bleOutQ[i].off == 0) { bleOutQ[i].data.assign((const char*)d, n); return; }
  if (bleOutN >= BLE_QMAX && kind != 2)            // full: a reply or file chunk beats a strip preview frame
    for (int i = 0; i < bleOutN; i++)
      if (bleOutQ[i].kind == 2 && bleOutQ[i].off == 0) {
        for (int k = i + 1; k < bleOutN; k++) bleOutQ[k - 1] = bleOutQ[k];
        bleOutN--;
        break;
      }
  if (bleOutN >= BLE_QMAX) { bleDropN++; return; }
  BleOut& m = bleOutQ[bleOutN++];
  m.kind = kind; m.data.assign((const char*)d, n); m.off = 0; m.frag = 0; m.t0 = millis();
}

// Sends what the BLE stack will take right now; the rest goes next loop. Live data jumps the queue.
void bleSendSome() {
  if (!bleReady()) { bleOutN = 0; return; }
  static uint8_t buf[BLE_FRAG + 2];
  for (int sent = 0; sent < 24 && bleOutN; sent++) {
    int k = 0;
    for (int i = 0; i < bleOutN; i++) if (bleOutQ[i].kind == 1) { k = i; break; }
    BleOut& m = bleOutQ[k];
    size_t room = (bleMtu > 23 ? bleMtu : 23) - 3 - 2;
    if (room > BLE_FRAG) room = BLE_FRAG;
    size_t n = m.data.size() - m.off;
    if (n > room) n = room;
    bool last = m.off + n >= m.data.size();
    buf[0] = m.kind;
    buf[1] = (m.frag & 0x3F) | (m.off == 0 ? 0x40 : 0) | (last ? 0x80 : 0);
    memcpy(buf + 2, m.data.data() + m.off, n);
    if (!bleTxChr->notify(buf, n + 2, bleConn)) { bleBusyN++; return; }   // stack busy: carry on next loop
    m.off += n; m.frag++;
    if (last && m.data.size() > 500 && m.kind != 5) { bleBigBytes = m.data.size(); bleBigMs = millis() - m.t0; }
    if (last) {
      for (int i = k + 1; i < bleOutN; i++) bleOutQ[i - 1] = bleOutQ[i];
      bleOutN--;
    }
  }
}

// live packet, little-endian. int16 fields: 0x8000 = no value.
void blePutLive(uint32_t now) {
  uint8_t b[96];
  int n = 0;
  auto i16 = [&](float v, float scale, bool ok) {
    int32_t x = ok ? (int32_t)lroundf(v * scale) : -32768;
    if (ok) x = constrain(x, -32767, 32767);
    b[n++] = x & 255; b[n++] = (x >> 8) & 255;
  };
  static const float SC[P_LOGN] = {1, 10, 1, 1, 10, 1, 1, 100, 10, 10};   // rpm mph ect iat adv tps load volt stft ltft
  for (int i = 0; i < P_LOGN; i++) i16(i == P_SPD ? realMph() : pv[i], SC[i], fresh(i));   // v44: speed corrected for the tires
  i16(lonG, 1000, gOk());            i16(latG, 1000, gOk());
  i16(t30, 100, t30 >= 0);           i16(t60, 100, t60 >= 0);           i16(best60, 100, best60 >= 0);
  i16(t8, 100, t8 >= 0);             i16(trap8, 1, trap8 >= 0);
  i16(roll[0].val, 100, roll[0].val >= 0);  i16(roll[1].val, 100, roll[1].val >= 0);
  i16(b60ft, 1, b60ft >= 0);         i16(b60s, 100, b60s >= 0);
  bool dimOk = cfg.autoDim && timeSet;
  i16(sunEl, 10, dimOk);             i16(nightAmt, 100, dimOk);
  i16(logF ? (now - logStart) / 1000.0f : 0, 1, (bool)logF);
  i16(busFps, 1, true);              i16(busErrPs, 1, true);
  b[n++] = (uint8_t)(int8_t)(curGear + 1);
  b[n++] = state;
  b[n++] = tState;
  b[n++] = dtcCnt;
  bool milKnown = fresh(P_MON, 10000);   // bit 5 = brake/clutch switch frame seen (v38; was raw capture)
  uint16_t fl = (milOn && milKnown ? 1 : 0) | (milKnown << 1) | (canListen << 2) | (otherTool() << 3) |
                (bcRpmFresh() << 4) | (brakeKnown() << 5) | (sdOk << 6) | (imuOk << 7) | (cfg.demo << 8) |
                (cfg.night << 9) | (timeSet << 10) | ((job != J_NONE) << 11) | ((logF ? 1 : 0) << 12) |
                (clutchIn << 13) | (brakeOn() << 14) | (gCar << 15);
  b[n++] = fl & 255; b[n++] = fl >> 8;
  b[n++] = shCount & 255;              // v12: the page re-reads /shift when this changes
  i16(mapKpa, 10, mapT && now - mapT < 1000);              // v24: MAP kPa x10
  i16(brkP212, 1, brkP212T && now - brkP212T < 1000);      // v24: brake pressure? raw (page shows /100 as bar)
  // v27, byte 63: bits 0-1 TC (0 unknown, 1 off, 2 on), bits 2-3 request (1 sending, 2 confirmed, 3 not
  // accepted), bits 4-7 count of finished requests (the page shows each result once when this changes)
  int8_t ts = tcState();
  b[n++] = (ts < 0 ? 0 : ts ? 2 : 1) | ((tcrSt != TCR_IDLE ? 1 : tcrResult) << 2) | ((tcrCount & 15) << 4);
  // v32, bytes 64-66: fuel gallons x100 (int16), then fuel % of the tank (0-100) + 0x80 when low
  // (0xFF = no reading). Demo shows a fixed 7.3 gal.
  bool fo = fuelOk() || cfg.demo;
  float gal = cfg.demo ? 7.3f : fuelGal(fuelRaw);
  i16(gal, 100, fo);
  b[n++] = fo ? (uint8_t)(lroundf(gal * 100 / TANK_GAL) | (!cfg.demo && fuelRaw <= FUEL_LOW_RAW ? 0x80 : 0)) : 0xFF;
  // byte 67: bit 0 upshift reminder (v36), bits 1-2 balance (v39: 1 understeer, 2 oversteer), bits 3-4 low volts
  // (v40: 1 not charging, 2 battery low with the engine off), bits 5-6 ESC / ABS working (v42, on for at least 0.3 s),
  // bit 7 low tire (v44, which one is in the info JSON)
  b[n++] = (upRemind ? 1 : 0) | (balState << 1) | ((!cfg.demo && bcFresh(P_VOLT) ? voltLow : 0) << 3) |
           (slipT[0] && now - slipT[0] < 300 ? 0x20 : 0) | (slipT[1] && now - slipT[1] < 300 ? 0x40 : 0) |
           (cfg.tpOn && tireFit.warn ? 0x80 : 0);
  // v39, bytes 68-76: gal/h x100, mpg now x10, mpg this drive x10, outside F x10, balance %
  i16(gphNow, 100, gphNow >= 0);     i16(mpgNow, 10, mpgNow >= 0);
  float dm = cfg.demo ? 31.4f : dMpgNow();
  i16(dm, 10, dm >= 0);              i16(cfg.demo ? 41 : oatF(), 10, oatOk() || cfg.demo);
  b[n++] = (uint8_t)balPct;          // int8, -128 = not cornering
  // v45, bytes 77-84 (packet is 85 bytes): wheel speeds FL FR RL RR, mph x100, corrected for the tires like the speed above
  bool wOk = whlT && now - whlT < 1000;
  for (int k = 0; k < 4; k++) i16(whl[k] * spdK(), 100, wOk);
  bleQueue(1, b, n, true);
}

void bleTick(uint32_t now) {
  if (!bleOn) return;
  static uint32_t tLive = 0, tPix = 0, tInfo = 0;
  BleReq r;
  while (xQueueReceive(bleReqQ, &r, 0) == pdTRUE) bleHandle(r.s);
  if (bleReady()) {
    if (now - tLive >= PUSH_MS) { tLive = now; blePutLive(now); }
    if (now - tPix >= (bleMtu >= 100 ? 100u : 250u)) {
      tPix = now;
      uint8_t px[NUM_LEDS * 3];
      for (int i = 0; i < NUM_LEDS; i++) {
        uint32_t c = strip.getPixelColor(i);
        px[i * 3] = c >> 16; px[i * 3 + 1] = c >> 8; px[i * 3 + 2] = c;
      }
      bleQueue(2, px, sizeof px, true);
    }
    if (now - tInfo >= 1000) {
      tInfo = now;
      char j[760];
      int n = snprintf(j, sizeof j,
        "{\"log\":\"%s\",\"mode\":\"Bluetooth\",\"ssid\":\"%s\",\"ip\":\"192.168.4.1\",\"host\":\"%s.local\",\"cli\":0,"
        "\"fw\":\"%s\",\"mtu\":%u,\"files\":1,\"bt\":[%lu,%lu,%lu,%lu],\"tank\":[%.1f,%.2f,%.1f,%.1f,%.0f],"
        "\"econ\":[%.2f,%.1f,%d],\"bal\":[%.0f,%u,%d,%.2f,%u,%u,%u,%u,%u,%.2f,%.2f],\"bat\":[%.1f,%.1f],"
        "\"pids\":[%d,%lu,%lu,%lu,%lu],\"tp\":[%u,%u,%u,%u,%d,%.2f,%.2f]}",
        logName[0] ? logName + 1 : "", AP_SSID, HOSTNAME, FW_VERSION, (unsigned)bleMtu,
        (unsigned long)bleBusyN, (unsigned long)bleDropN, (unsigned long)bleBigBytes, (unsigned long)bleBigMs,
        tank.miles, tankUsed(), tankMpg(), tank.lastMpg, tankRange(),    // v32 tank: mi, gal used, mpg, last tank mpg, range
        kFuel(), econLearned(), fuelReal(now) ? 1 : 0,                   // v39: live mpg correction, gallons it's matched against; 1 = real fuel count (v41)
        balFit.secs, crnN, crnDir, crnG, crnMph, crnUs, crnOs,           // seconds learned; last corner: count, 1 left, g, mph, %, % (0 = not counted)
        crnPkU, crnPkO, crnEsc, crnAbs,                                  // v42: its peaks either way, %; seconds of ESC, ABS
        startRest, startMin,                                             // v40: volts before the last start, lowest cranking (-1 = not seen)
        pidSupNext() < 0 ? 1 : pidSupFail ? 2 : 0,                       // v41: 1 = lists read, 2 = no answer; lists 00 20 40 60 (0 = not known)
        (unsigned long)pidSup.m[0], (unsigned long)pidSup.m[1], (unsigned long)pidSup.m[2], (unsigned long)pidSup.m[3],
        tireFit.st, tireFit.n, TP_LEARN, cfg.tpOn ? tireFit.warn : 0, tpHave ? 1 : 0, tpDa, tpDb);   // v44 tires: 0 not learned / 1 learning / 2 watching,
                                                                         // blocks learned, needed, low (bits FL FR RL RR), 1 = compared since the start, front %, rear %
      bleQueue(4, (const uint8_t*)j, min(n, (int)sizeof j - 1), true);
    }
  }
  dlTick();
  bleSendSome();
}

// ===================== HTTP + Bluetooth requests =====================
// The same handlers answer the WiFi page (WebServer) and the Bluetooth page (bleHandle):
// hasA/argA read the request's arguments, reply() sends the answer back the right way.
bool hasA(const char* k) {
  if (!bleReq) return server.hasArg(k);
  for (int i = 0; i < bleArgN; i++) if (bleArgK[i] == k) return true;
  return false;
}

String argA(const char* k) {
  if (!bleReq) return server.arg(k);
  for (int i = 0; i < bleArgN; i++) if (bleArgK[i] == k) return bleArgV[i];
  return "";
}

void reply(int code, const char* type, const String& body) {
  if (bleReq) { bleRespCode = code; bleRespBody = body; }
  else server.send(code, type, body);
}

void handleCfg()  { reply(200, "application/json", cfgJson()); }
void handleZero() {                     // trims the car's own g signals (0x090) and levels the IMU
  if (fresh(P_SPD, 1000) && pv[P_SPD] > 0.5f) { reply(409, "text/plain", "Stop the car first, on level ground"); return; }
  bool car = carGFresh();
  if (car) { cfg.accTrim = accCarRaw; cfg.accTrimLat = accLatRaw; saveCfg(); }
  if (imuOk) startZero();
  if (imuOk || car) reply(200, "text/plain", "ok");
  else reply(503, "text/plain", "No motion sensor");
}
void handleT0()   { timersReset(); reply(200, "text/plain", "ok"); }

// the page sends its clock when it connects: /time?t=<unix seconds>&tz=<getTimezoneOffset()>
void handleTime() {
  long long ep = atoll(argA("t").c_str());
  if (ep < 1700000000LL) { reply(400, "text/plain", "Bad time"); return; }
  struct timeval tv = {(time_t)ep, 0};
  settimeofday(&tv, nullptr);
  tzOffMin = argA("tz").toInt();
  applyTz();
  if (!timeSet) Serial.println("Clock set from phone");
  timeSet = true;
  recClock();
  reply(200, "text/plain", "ok");
}

// WiFi page: one-line status
void handleStatus() {
  char b[460];
  snprintf(b, sizeof b, "{\"fw\":\"%s\",\"st\":\"%s\",\"sd\":%d,\"log\":\"%s\",\"tx\":%d,\"lo\":%d,"
           "\"ble\":%d,\"bleOn\":%d,\"blerr\":\"%s\",\"cli\":%d,\"fps\":%lu,\"demo\":%d,\"files\":%d,\"auto\":%d,\"left\":%lu,\"heap\":%u}",
           FW_VERSION, STATE_NAME[state], sdOk, logName[0] ? logName + 1 : "", cfg.canTx, canListen,
           bleConn != 0xFFFF, bleOn, bleErr, WiFi.softAPgetStationNum(), (unsigned long)busFps, cfg.demo,
           filesMode, filesAuto, (unsigned long)(FILES_IDLE_MS - min(FILES_IDLE_MS, millis() - lastWebReq)) / 1000,
           (unsigned)ESP.getFreeHeap());
  server.send(200, "application/json", b);
}

// WiFi page: firmware upload (.bin). Written to the spare app slot; a bad or cut-off upload
// leaves the running firmware alone. The image is checked (magic byte, then the full image
// including the chip type) before the box switches to it.
bool   fwOk = false;
String fwErr;

void handleFwUpload() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    fwOk = false; fwErr = "";
    driveEnd(millis(), "a firmware update");
    otaActive = true;
    closeLog();
    strip.clear(); ledShow();
    Serial.printf("Firmware upload: %s\n", u.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) fwErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (!fwErr.length() && Update.write(u.buf, u.currentSize) != u.currentSize) fwErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_END) {
    if (!fwErr.length()) { if (Update.end(true)) fwOk = true; else fwErr = Update.errorString(); }
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    fwErr = "Upload cut off";
    otaActive = false;                    // v38: handleFwDone never runs after a cut-off upload; without this the box
                                          // stayed frozen (no CAN, no strip) and never slept until a power cycle
  }
}

void handleFwDone() {
  if (!fwOk && !fwErr.length()) fwErr = "No file received";
  server.sendHeader("Connection", "close");
  server.send(fwOk ? 200 : 500, "text/plain", fwOk ? "OK: rebooting into the new firmware" : "Update failed: " + fwErr);
  if (fwOk) { Serial.println("Firmware updated, rebooting"); delay(500); ESP.restart(); }
  otaActive = false;
}

String cfgJson() {
  char b[800];
  snprintf(b, sizeof b,
    "{\"rpmLo\":%u,\"rpmHi\":%u,\"shift\":%u,\"bri\":%u,\"briNight\":%u,\"night\":%u,\"flip\":%u,\"flash\":%u,\"dots\":%u,"
    "\"k\":[%.1f,%.1f,%.1f,%.1f,%.1f],\"fwd\":%u,\"flipZ\":%u,\"logHz\":%u,\"demo\":%u,"
    "\"autoDim\":%u,\"lat\":%.3f,\"lon\":%.3f,\"canTx\":%u,"
    "\"motion\":%u,\"tachW\":%u,\"gearW\":%u,\"colors\":%u,\"tachCol\":\"#%06lx\",\"gearCol\":\"#%06lx\",\"stripOff\":%u,\"tcAuto\":%u,"
    "\"upOn\":%u,\"upRpm\":%u,\"upSec\":%u,\"upPedal\":%u,\"upMph\":%u,\"upHz\":%u,\"upPedalMin\":%u,"
    "\"tireSel\":%u,\"tireAdj0\":%.1f,\"tireAdj1\":%.1f,\"tpOn\":%u,\"tpLim\":%.2f}",
    cfg.rpmLo, cfg.rpmHi, cfg.shiftRpm, cfg.bri, cfg.briNight, cfg.night, cfg.flip, cfg.flash, cfg.dots,
    cfg.k[0], cfg.k[1], cfg.k[2], cfg.k[3], cfg.k[4], cfg.fwd, cfg.flipZ, cfg.logHz, cfg.demo,
    cfg.autoDim, cfg.lat, cfg.lon, cfg.canTx,
    cfg.motion, cfg.tachW, cfg.gearW, cfg.colors, (unsigned long)cfg.tachCol, (unsigned long)cfg.gearCol, cfg.stripOff, cfg.tcAutoOff,
    cfg.upOn, cfg.upRpm, cfg.upSec, cfg.upPedal, cfg.upMph, cfg.upHz, cfg.upPedalMin,
    cfg.tireSel, cfg.tireAdj[0] / 10.0f, cfg.tireAdj[1] / 10.0f, cfg.tpOn, cfg.tpLim / 100.0f);
  return String(b);
}

int argInt(const char* key, int lo, int hi, int cur) {
  return hasA(key) ? constrain((int)argA(key).toInt(), lo, hi) : cur;
}

void handleSave() {
  cfg.rpmLo    = argInt("rpmLo", 0, 8000, cfg.rpmLo);
  cfg.rpmHi    = argInt("rpmHi", 500, 9000, cfg.rpmHi);
  cfg.shiftRpm = argInt("shift", 500, 9000, cfg.shiftRpm);
  cfg.bri      = argInt("bri", 1, 255, cfg.bri);
  cfg.briNight = argInt("briNight", 1, 255, cfg.briNight);
  cfg.night    = argInt("night", 0, 1, cfg.night);
  cfg.flip     = argInt("flip", 0, 1, cfg.flip);
  cfg.flash    = argInt("flash", 0, 1, cfg.flash);
  cfg.dots     = argInt("dots", 0, 2, cfg.dots);
  cfg.fwd      = argInt("fwd", 0, 3, cfg.fwd);
  cfg.flipZ    = argInt("flipZ", 0, 1, cfg.flipZ);
  cfg.logHz    = argInt("logHz", 1, 50, cfg.logHz);
  cfg.autoDim  = argInt("autoDim", 0, 1, cfg.autoDim);
  cfg.motion   = argInt("motion", 0, 1, cfg.motion);
  cfg.tachW    = argInt("tachW", 1, 5, cfg.tachW);
  cfg.gearW    = argInt("gearW", 1, 5, cfg.gearW);
  cfg.colors   = argInt("colors", 0, 1, cfg.colors);
  cfg.stripOff = argInt("stripOff", 0, 1, cfg.stripOff);
  cfg.tcAutoOff = argInt("tcAuto", 0, 1, cfg.tcAutoOff);
  cfg.upOn     = argInt("upOn", 0, 1, cfg.upOn);
  cfg.upRpm    = argInt("upRpm", 800, 6000, cfg.upRpm);
  cfg.upSec    = argInt("upSec", 3, 120, cfg.upSec);
  cfg.upPedal  = argInt("upPedal", 5, 100, cfg.upPedal);
  cfg.upMph    = argInt("upMph", 1, 30, cfg.upMph);
  cfg.upHz     = argInt("upHz", 1, 5, cfg.upHz);
  cfg.upPedalMin = argInt("upPedalMin", 0, 50, cfg.upPedalMin);
  if (cfg.upPedal < cfg.upPedalMin + 5) cfg.upPedal = cfg.upPedalMin + 5;   // else it could never remind
  uint8_t wasTire = cfg.tireSel;                 // v44: tires
  cfg.tireSel  = argInt("tireSel", 0, 1, cfg.tireSel);
  if (hasA("tireAdj0")) cfg.tireAdj[0] = (int8_t)lroundf(constrain(argA("tireAdj0").toFloat(), -9.0f, 9.0f) * 10);
  if (hasA("tireAdj1")) cfg.tireAdj[1] = (int8_t)lroundf(constrain(argA("tireAdj1").toFloat(), -9.0f, 9.0f) * 10);
  cfg.tpOn     = argInt("tpOn", 0, 1, cfg.tpOn);
  if (hasA("tpLim")) cfg.tpLim = (uint8_t)lroundf(constrain(argA("tpLim").toFloat(), 0.15f, 1.0f) * 100);
  if (cfg.tireSel != wasTire) tireReset(0);      // other wheels: what it learned doesn't fit any more
  for (int n = 0; n < 2; n++) {                  // colors as "#rrggbb" (or "rrggbb")
    const char* key = n ? "gearCol" : "tachCol";
    if (!hasA(key)) continue;
    String v = argA(key);
    if (v.startsWith("#")) v.remove(0, 1);
    if (v.length() == 6) (n ? cfg.gearCol : cfg.tachCol) = strtoul(v.c_str(), nullptr, 16) & 0xFFFFFF;
  }
  uint8_t wasTx = cfg.canTx;
  cfg.canTx    = argInt("canTx", 0, 1, cfg.canTx);
  if (cfg.canTx != wasTx && !cfg.demo) {         // switch the controller's mode
    jobDone(); waitIdx = -1;
    canStop();
    canUp = canStart(!cfg.canTx);
    canMsg[0] = 0;
  }
  if (hasA("lat")) cfg.lat = constrain(argA("lat").toFloat(), -90.0f, 90.0f);
  if (hasA("lon")) cfg.lon = constrain(argA("lon").toFloat(), -180.0f, 180.0f);
  for (int g = 0; g < 5; g++) {
    char key[4] = {'k', char('1' + g), 0};
    if (hasA(key)) cfg.k[g] = constrain(argA(key).toFloat(), 10.0f, 500.0f);
  }
  if (cfg.rpmHi < cfg.rpmLo + 500) cfg.rpmHi = cfg.rpmLo + 500;

  uint8_t wasDemo = cfg.demo;
  cfg.demo = argInt("demo", 0, 1, cfg.demo);
  if (wasDemo && !cfg.demo) {                    // back to the real car
    timersReset();                               // v38: Demo's 0-60 isn't a real best
    gphNow = mpgNow = -1; balPct = -128; balState = 0;
    if (canListen != !cfg.canTx) {               // v38: Transmit was changed while Demo was on
      canStop(); canUp = canStart(!cfg.canTx); canMsg[0] = 0;
    }
    closeLog();
    memset(pt, 0, sizeof pt);
    milOn = false; dtcCnt = 0;
    loadMods();
    state = S_LISTEN;
  }
  saveCfg();
  reply(200, "application/json", cfgJson());
}

bool safeName(const String& f) {
  return f.length() > 0 && f.length() < 40 && f.indexOf('/') < 0 && f.indexOf("..") < 0;
}

void handleLogs() {
  if (!sdMount()) { reply(200, "application/json", "{\"sd\":0,\"files\":[]}"); return; }
  String j = "{\"sd\":1,\"totalMB\":" + String((uint32_t)(SD.totalBytes() / 1048576)) +
             ",\"usedMB\":" + String((uint32_t)(SD.usedBytes() / 1048576)) +
             ",\"cur\":\"" + String(logName[0] ? logName + 1 : "") +
             "\",\"files\":[";
  File root = SD.open("/");
  bool first = true;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String n = f.name();
    if (!f.isDirectory() && (n.endsWith(".csv") || n.endsWith(".log") || n.endsWith(".rec"))) {
      if (!first) j += ',';
      first = false;
      j += "{\"n\":\""; j += n; j += "\",\"s\":"; j += String((uint32_t)f.size());
      j += ",\"t\":"; j += String((uint32_t)f.getLastWrite()); j += "}";
    }
    f.close();
  }
  root.close();
  j += "]}";
  reply(200, "application/json", j);
}

void handleDownload() {
  String f = argA("f");
  if (!sdOk || !safeName(f)) { server.send(400, "text/plain", "Bad file name"); return; }
  if (logF && f == String(logName + 1)) { recWrite(); if (logF) logF.flush(); }
  File file = SD.open("/" + f, FILE_READ);
  if (!file) { server.send(404, "text/plain", "Not found"); return; }
  if (hasA("dl")) server.sendHeader("Content-Disposition", "attachment; filename=\"" + f + "\"");
  server.streamFile(file, f.endsWith(".csv") ? "text/csv" : f.endsWith(".rec") ? "application/octet-stream" : "text/plain");
  file.close();
}

void handleDelete() {
  String f = argA("f");
  if (!sdOk || !safeName(f)) { reply(400, "text/plain", "Bad file name"); return; }
  if (logF && f == String(logName + 1)) {
    reply(409, "text/plain", "That file is recording"); return;
  }
  if (dlF && !strcmp(dlF.name(), f.c_str())) dlF.close();
  SD.remove("/" + f);
  handleLogs();
}

// Bluetooth download (v28). /get?f=<name>&off=<n>: send the file from byte n as kind-5 messages
// ([u32 offset][data]); the page resumes from where it got to if the link drops. /get?stop=1 cancels.
void handleGet() {
  if (!bleReq) { reply(400, "text/plain", "Bluetooth only: use /dl on WiFi"); return; }   // nothing would send or close it
  if (hasA("stop")) { if (dlF) dlF.close(); reply(200, "text/plain", "ok"); return; }
  String f = argA("f");
  if (!sdMount() || !safeName(f)) { reply(400, "text/plain", "Bad file name"); return; }
  if (logF && f == String(logName + 1)) { recWrite(); if (logF) logF.flush(); }   // a recording in progress: up to now
  if (dlF) dlF.close();
  dlF = SD.open("/" + f, FILE_READ);
  if (!dlF) { reply(404, "text/plain", "Not found"); return; }
  dlSize = dlF.size();
  dlOff = min((uint32_t)max(0L, argA("off").toInt()), dlSize);
  dlF.seek(dlOff);
  dlStartT = millis();
  reply(200, "application/json", "{\"f\":\"" + f + "\",\"size\":" + String(dlSize) + ",\"off\":" + String(dlOff) + "}");
}

void dlTick() {                          // keep two file chunks queued while a download runs
  if (!dlF) return;
  if (!bleReady()) { dlF.close(); return; }
  static uint8_t buf[4 + DL_CHUNK];
  int queued = 0;
  for (int i = 0; i < bleOutN; i++) if (bleOutQ[i].kind == 5) queued++;
  while (dlF && queued < 2 && bleOutN < 6) {
    if (dlOff >= dlSize) { dlF.close(); break; }
    int n = dlF.read(buf + 4, min((uint32_t)DL_CHUNK, dlSize - dlOff));
    if (n <= 0) { dlF.close(); break; }
    memcpy(buf, &dlOff, 4);
    bleQueue(5, buf, n + 4, false);
    dlOff += n;
    queued++;
  }
}

void handleLogCmd() {
  if (argA("on") == "1") {
    openLog();
    if (!logF) { reply(503, "text/plain", sdOk ? "Couldn't create a log file" : "No SD card found"); return; }
  } else {
    closeLog();
  }
  reply(200, "application/json", String("{\"log\":\"") + (logName[0] ? logName + 1 : "") + "\"}");
}

void handleMark() {
  if (!logF) { reply(409, "text/plain", "Not logging"); return; }
  markN++;
  markPending = true;
  recMark(markN);
  reply(200, "application/json", "{\"mark\":" + String(markN) + "}");
}

void handleDtc() {
  if (hasA("read")) dgStart(false);
  if (hasA("clear")) dgStart(true);
  char b[960];
  const char* mil = fresh(P_MON, 10000) ? (milOn ? "1" : "0") : "null";
  snprintf(b, sizeof b, "{\"busy\":%d,\"stored\":%s,\"pending\":%s,\"perm\":%s,\"msg\":\"%s\",\"mil\":%s,\"n\":%d}",
           job == J_OBD, dgList[0], dgList[1], dgList[2], dgMsg, mil, dtcCnt);
  reply(200, "application/json", b);
}

void handleMods() {
  if (hasA("scan")) modsScan();
  if (hasA("read") || hasA("clear")) {
    if (jobBusy()) strcpy(modMsg, "Busy with another request, try again");
    else {
      mqLen = 0; modMsg[0] = 0;
      bool clear = hasA("clear");
      String a = argA(clear ? "clear" : "read");
      if (a == "all") for (int i = 0; i < modN; i++) modsQueue(i, clear);
      else modsQueue(modIndex((uint16_t)strtol(a.c_str(), nullptr, 16)), clear);
      modsRun();
    }
  }
  char prog[64] = "";
  if (job == J_SCAN) {
    if (scanPhase == 0) strcpy(prog, "Listening to the bus");
    else if (scanPhase == 1) snprintf(prog, sizeof prog, "Checking %03X, %d found", scanId, modN);
    else snprintf(prog, sizeof prog, "Reading part numbers, %d of %d", scanIdx + 1, modN);
  } else if (job == J_MODS && mqPos < mqLen) {
    Module& M = mods[mq[mqPos] & 0x7F];
    snprintf(prog, sizeof prog, "%s %s", (mq[mqPos] & 0x80) ? "Clearing" : "Reading", modName(M.req));
  }
  String j = "{\"busy\":" + String(job == J_SCAN || job == J_MODS ? 1 : 0) + ",\"prog\":\"" + prog +
             "\",\"msg\":\"" + modMsg + "\",\"mods\":[";
  for (int i = 0; i < modN; i++) {
    Module& M = mods[i];
    char a[8];
    snprintf(a, sizeof a, "%03X", M.req);
    if (i) j += ',';
    j += "{\"a\":\""; j += a; j += "\",\"n\":\""; j += modName(M.req);
    j += "\",\"pn\":\""; j += M.pn; j += "\",\"codes\":"; j += M.codes;
    j += ",\"msg\":\""; j += M.msg; j += "\"}";
  }
  j += "]}";
  reply(200, "application/json", j);
}

void handleCanIds() {
  uint32_t now = millis();
  bool sum = hasA("sum");                                  // v38: only the bus health line, no ID list (2.6 KB a second)
  if (!sum) {
    if (now - idViewAt > 3000) idN = 0;                    // page just opened: start fresh
    idViewAt = now;
  }
  twai_status_info_t st = {};
  if (canUp) twai_get_status_info(&st);
  String j = "{\"fps\":" + String(busFps) + ",\"drop\":" + String(st.rx_missed_count + st.rx_overrun_count + rxQDrop) +
             ",\"arb\":" + String(st.arb_lost_count) + ",\"rt\":" + String(txRetries) +
             ",\"gu\":" + String(txGaveUp) + ",\"fe\":" + String(txFailErr) +
             ",\"recf\":\"" + String(logName[0] ? logName + 1 : "") + "\",\"recN\":" + String(recFrames) +
             ",\"recS\":" + String(logF ? (now - logStart) / 1000 : 0) +
             ",\"lo\":" + String(canListen ? 1 : 0) + ",\"cst\":" + String(canSt) +
             ",\"berr\":" + String(busErrPs) + ",\"tec\":" + String(canTec) + ",\"rec\":" + String(canRec) +
             ",\"cmsg\":\"" + canMsg + "\",\"ids\":[";
  char b[64];
  for (int k = 0; !sum && k < idN; k++) {
    IdStat& s = ids[k];
    char hex[17];
    for (int i = 0; i < 8; i++) sprintf(hex + i * 2, "%02X", i < s.dlc ? s.d[i] : 0);
    hex[min(8, (int)s.dlc) * 2] = 0;
    snprintf(b, sizeof b, "%s{\"i\":%lu,\"d\":\"%s\",\"r\":%u,\"c\":%u}", k ? "," : "",
             (unsigned long)s.id, hex, s.rate, s.chgShow);
    j += b;
  }
  j += "]}";
  reply(200, "application/json", j);
}

// Bench-only wiring check: box unplugged from the car (refuses if it hears any traffic).
// 1) TX/RX orientation, without driving either pin.  2) Loopback through the transceiver.
void handleSelfTest() {
  auto done = [](bool ok, const char* pins, int loop, const char* msg) {
    char b[200];
    snprintf(b, sizeof b, "{\"ok\":%d,\"pins\":\"%s\",\"loop\":%d,\"msg\":\"%s\"}", ok, pins, loop, msg);
    reply(200, "application/json", b);
  };
  if (cfg.demo) { done(false, "", 0, "Turn off Demo data first."); return; }
  if (jobBusy()) { done(false, "", 0, "Wait for the code read or module scan to finish."); return; }
  if (lastRxFrame && millis() - lastRxFrame < 3000) {
    done(false, "", 0, "Heard bus traffic. Unplug from the car and power it on the bench."); return;
  }
  canStop();
  // Pull TX up and RX down, drive nothing. Correct wiring: the transceiver sees TX high (recessive)
  // and drives RX high. Swapped: the pulled-down pin is its TX input, so the bus goes dominant
  // and it drives our "TX" pin low.
  pinMode(PIN_CAN_TX, INPUT_PULLUP);
  pinMode(PIN_CAN_RX, INPUT_PULLDOWN);
  delay(5);
  int rx = digitalRead(PIN_CAN_RX), tx = digitalRead(PIN_CAN_TX);
  pinMode(PIN_CAN_RX, INPUT);
  pinMode(PIN_CAN_TX, OUTPUT);
  digitalWrite(PIN_CAN_TX, HIGH);
  const char* pins = (rx && tx) ? "ok" : (!rx && !tx) ? "swapped" : "noresp";

  int got = 0;
  if (!strcmp(pins, "ok")) {                     // loopback: self-test mode needs no other node's ACK
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, TWAI_MODE_NO_ACK);
    twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (twai_driver_install(&g, &t, &f) == ESP_OK) {
      if (twai_start() == ESP_OK) {
        for (int i = 0; i < 10; i++) {
          twai_message_t m = {};
          m.identifier = 0x555; m.flags = TWAI_MSG_FLAG_SELF; m.data_length_code = 8;
          for (int k = 0; k < 8; k++) m.data[k] = i * 16 + k;
          twai_message_t r;
          if (twai_transmit(&m, pdMS_TO_TICKS(20)) == ESP_OK &&
              twai_receive(&r, pdMS_TO_TICKS(20)) == ESP_OK &&
              r.identifier == 0x555 && !memcmp(r.data, m.data, 8)) got++;
        }
        twai_stop();
      }
      twai_driver_uninstall();
    }
  }
  canUp = canStart(!cfg.canTx);
  lastRxFrame = 0;

  if (!strcmp(pins, "swapped"))
    done(false, pins, 0, "TX and RX look swapped (D2/D3): swap PIN_CAN_TX and PIN_CAN_RX in the firmware (a two-line fix).");
  else if (!strcmp(pins, "noresp"))
    done(false, pins, 0, "Transceiver isn't answering: check its 3V3, GND and the RX wire.");
  else if (got == 10)
    done(true, pins, got, "Pass: TX/RX the right way round, and 10 of 10 frames looped back.");
  else {
    char m[96];
    snprintf(m, sizeof m, "Pins look right, but only %d of 10 frames looped back. Check the TX wire and joints.", got);
    done(false, pins, got, m);
  }
}

// Requests the Bluetooth page can make (the WiFi server answers them too). Firmware updates stay on WiFi.
const Route BLE_ROUTES[] = {
  {"/cfg", handleCfg}, {"/save", handleSave}, {"/zero", handleZero}, {"/t0", handleT0},
  {"/log", handleLogCmd}, {"/mark", handleMark}, {"/dtc", handleDtc}, {"/mods", handleMods},
  {"/canids", handleCanIds}, {"/selftest", handleSelfTest}, {"/time", handleTime},
  {"/shift", handleShift}, {"/drives", handleDrives}, {"/files", handleFiles},
  {"/tc", handleTc}, {"/logs", handleLogs}, {"/del", handleDelete}, {"/get", handleGet}, {"/tank", handleTank},
  {"/tires", handleTires},
};

String urlDecode(const char* s, size_t n) {
  String o;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (c == '+') o += ' ';
    else if (c == '%' && i + 2 < n + 0 && isxdigit((uint8_t)s[i + 1]) && isxdigit((uint8_t)s[i + 2])) {
      char h[3] = {s[i + 1], s[i + 2], 0};
      o += (char)strtol(h, nullptr, 16);
      i += 2;
    } else o += c;
  }
  return o;
}

// "<id> <path>?<query>"  ->  run the handler  ->  queue "<id> <code> <body>" back to the page
void bleHandle(char* r) {
  char* sp = strchr(r, ' ');
  if (!sp) return;
  *sp = 0;
  const char* id = r;
  char* path = sp + 1;
  char* q = strchr(path, '?');
  if (q) *q++ = 0;
  bleArgN = 0;
  while (q && *q && bleArgN < 16) {
    char* amp = strchr(q, '&');
    size_t len = amp ? (size_t)(amp - q) : strlen(q);
    const char* eq = (const char*)memchr(q, '=', len);
    size_t kl = eq ? (size_t)(eq - q) : len;
    bleArgK[bleArgN] = urlDecode(q, kl);
    bleArgV[bleArgN] = eq ? urlDecode(eq + 1, len - kl - 1) : String("");
    bleArgN++;
    q = amp ? amp + 1 : nullptr;
  }
  bleReq = true;
  bleRespCode = 404; bleRespBody = "Not found";
  for (const Route& rt : BLE_ROUTES) if (!strcmp(path, rt.path)) { rt.fn(); break; }
  bleReq = false;
  String out = String(id) + " " + bleRespCode + " " + bleRespBody;
  bleQueue(3, (const uint8_t*)out.c_str(), out.length(), false);
}

// Bluetooth page: "Files & firmware" button
void handleFiles() {
  if (filesMode) { reply(200, "text/plain", "already in Files mode"); return; }
  reply(200, "text/plain", "ok");
  modeSwitch(true, 1200, "asked from the phone page");   // time for this reply to go out over Bluetooth
}

// WiFi page: "Back to Bluetooth" button
void handleBt() {
  server.sendHeader("Connection", "close");
  server.send(200, "text/plain", "ok");
  modeSwitch(false, 800, "asked from the files page");
}

// every WiFi request counts as activity for the Files mode idle timer
void webOn(const char* path, WebServer::THandlerFunction fn) {
  server.on(path, [fn]() { lastWebReq = millis(); fn(); });
}

void setupServer() {
  webOn("/", []() { server.send_P(200, "text/html; charset=utf-8", INDEX_HTML); });
  for (const Route& rt : BLE_ROUTES) webOn(rt.path, rt.fn);   // same API over WiFi
  server.on("/status", handleStatus);   // the page's 3 s poll doesn't count as use
  webOn("/bt", handleBt);
  server.on("/fw", HTTP_POST, []() { lastWebReq = millis(); handleFwDone(); },
                              []() { lastWebReq = millis(); handleFwUpload(); });
  webOn("/dl", handleDownload);
  server.onNotFound([]() { lastWebReq = millis(); server.sendHeader("Location", "/"); server.send(302); });
  server.begin();
}

// ===================== setup / loop =====================
void setup() {
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && peekMark == PEEK_MARK) peekBoot();   // v26: returns only if the engine is running
  gpio_hold_dis((gpio_num_t)PIN_CAN_TX);
  pinMode(PIN_CAN_TX, OUTPUT);
  digitalWrite(PIN_CAN_TX, HIGH);       // transceiver recessive from the first instructions
  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);   // status LED on: awake
  Serial.begin(115200);
  bootMs = millis();
  wokeFromSleep = (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO ||
                   esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER);   // timer = a peek check found the engine running
  esp_reset_reason_t rst = esp_reset_reason();
  bool switched = (rst == ESP_RST_SW) && (bootMark == FILES_MARK || bootMark == BT_MARK);
  filesMode = switched && bootMark == FILES_MARK;
  bootMark = 0;                            // one boot only: any later reset comes up in Bluetooth mode
  if (switched) { timeSet = keepTimeMark == TIME_MARK && time(nullptr) > 1700000000; tzOffMin = keepTz; }
  else if (!wokeFromSleep) timeSet = false;     // RTC memory is junk after a power loss
  keepTimeMark = 0;
  if (timeSet) applyTz();

  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)PIN_LED);
  if (PIN_STRIP_PWR >= 0) {
    gpio_hold_dis((gpio_num_t)PIN_STRIP_PWR);
    pinMode(PIN_STRIP_PWR, OUTPUT);
    digitalWrite(PIN_STRIP_PWR, HIGH);
  }

  prefs.begin("espobd", false);
  loadCfg();
  for (int i = 0; i < 3; i++) strcpy(dgList[i], "null");
  loadMods();
  driveLoad();
  tankLoad();
  balLoad();
  tireLoad();

  // Radio first, before CAN and SD take their memory: Bluetooth normally, the hotspot in Files mode.
  // If Bluetooth can't start (or crashed starting last boot), fall back to Files mode so the box can
  // still be reached and updated; that fallback stays until its "Back to Bluetooth" button.
  if (!filesMode) {
    if (bleInitMark == BLE_MARK && (rst == ESP_RST_PANIC || rst == ESP_RST_INT_WDT ||
                                    rst == ESP_RST_TASK_WDT || rst == ESP_RST_WDT)) {
      bleInitMark = 0;
      strcpy(bleErr, "crashed while starting last boot, skipped");
      Serial.printf("BLE: %s\n", bleErr);
    } else {
      bleInitMark = BLE_MARK;
      bleOn = bleSetup();
      bleInitMark = 0;
    }
    if (!bleOn) { filesMode = true; filesAuto = false; Serial.println("Bluetooth off: starting Files mode instead"); }
  }
  if (filesMode) {
    Serial.printf("Files mode: WiFi %s, back to Bluetooth %s\n", AP_SSID,
                  filesAuto ? "when the phone leaves or after 10 idle minutes" : "only from the files page");
    startHotspot();
    lastWebReq = millis();
  }
  heapNote(filesMode ? "After hotspot" : "After Bluetooth");

  strip.begin();
  ledInit();
  strip.clear();
  ledShow();

  // Holds the frames that arrive while loop() waits for the SD card. v43: 512 = ~250 ms of a busy bus (16 KB). It was 192
  // = ~95 ms, and adding a shift to shifts.csv took up to ~120 ms while recording (Dec 24), so some frames got lost.
  // Files mode has no recording to protect and needs the memory: it keeps 192.
  rxQ = filesMode ? nullptr : xQueueCreate(512, sizeof(CapItem));
  if (!rxQ) rxQ = xQueueCreate(192, sizeof(CapItem));
  if (!rxQ) rxQ = xQueueCreate(96, sizeof(CapItem));
  xTaskCreate(canTask, "can", 4096, nullptr, 5, nullptr);   // above loop(), below WiFi
  canUp = canStart(!cfg.canTx);    // listen-only unless Transmit is on (Setup, Car connection)
  imuOk = imuInit();
  sdMount();
  heapNote("After CAN + SD");

  if (filesMode) setupServer();

  Serial.printf("\nESP-OBD " FW_VERSION " %s mode, %s | CAN %s%s | IMU %s | SD %s\n",
                filesMode ? "Files" : "Bluetooth",
                wokeFromSleep ? "woke from sleep" : switched ? "mode switch" : "power-on",
                canUp ? "ok" : "FAIL", cfg.canTx ? "" : " (listen-only)", imuOk ? "ok" : "not found", sdOk ? "ok" : "no card");
}

// Status LED (active-LOW):
//   solid           phone connected over Bluetooth (paired) and running
//   slow blink      awake, waiting for the phone (0.5 s on, 1 s off)
//   double blink    Bluetooth didn't start (see the WiFi page), box still running
//   fast flicker    firmware update in progress
//   Files mode:     short blink every second, waiting for the phone on the WiFi;
//                   on with a short off-blink every second once a phone has joined
//   off             asleep
void ledTick(uint32_t now) {
  bool on;
  if (otaActive)        on = (now / 50) & 1;
  else if (filesMode)   on = (now - lastStaSeen < 3000 && lastStaSeen) ? (now % 1000) >= 100 : (now % 1000) < 100;
  else if (!bleOn)      { uint32_t t = now % 2000; on = t < 100 || (t >= 250 && t < 350); }
  else if (bleReady())  on = true;
  else                  on = (now % 1500) < 500;
  digitalWrite(PIN_STATUS_LED, on ? LOW : HIGH);
}

void loop() {
  wifiTick();
  if (otaStarted) ArduinoOTA.handle();
  if (filesMode) server.handleClient();
  ledTick(millis());
  restartTick(millis());
  if (otaActive) return;

  if (cfg.demo) {
    demoTick(millis());
    CapItem drop;                                         // the car is ignored in Demo: empty the
    while (xQueueReceive(rxQ, &drop, 0) == pdTRUE) {}     // queue so the dropped count doesn't climb
  }
  else if (canUp) { canRx(); pollTick(millis()); }
  uint32_t now = millis();   // after CAN: a frame stamped later than 'now' would look ~49 days old

  imuTick(now);
  gTick(now);
  gearTick();
  shiftTick(now);
  driveTick(now);
  tankTick(now);
  econTick(now);
  balTick(now);
  slipTick(now);
  tireTick(now);
  upTick(now);
  timerTick(now);
  dimTick(now);
  busHealthTick(now);
  stateTick(now);
  logTick(now);
  capTick(now);
  idTick(now);
  stripTick(now);
  tcTick(now);
  bleTick(now);

  static uint32_t fpsT = 0;
  if (now - fpsT >= 1000) { busFps = frameCount; frameCount = 0; fpsT = now; }
}
