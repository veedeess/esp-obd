# ESP-OBD — developer handoff (read this first in a new chat)

Everything a new chat needs to keep building ESP-OBD exactly like the previous one. Kept current
with every revision. Last updated: 2026-12-28, firmware v45, page v34.

## Current versions
| Piece | Version | Where |
|---|---|---|
| Firmware | v45, `FW_VERSION "2026-12-28 v45"`, `CFG_VER 12` | project doc `ESP-OBD_v45.ino` |
| WiFi files page | webpage.h v12 | project doc `webpage.h` |
| Phone gauge page | v34, `PAGE_VER '2026-12-28 v34'`, sw.js `CACHE 'esp-obd-v20'` | GitHub `veedeess/esp-obd` (GitHub Pages) |
| Dev kit | this doc + the repo's `dev/devkit/` | repo only since Dec 4 (the project's old `devkit/*` copies are no longer updated) |
| Preview artifact | page + fake box | the user's published artifact titled "ESP-OBD" (find it with list_artifacts; republish to it, only when the user asks) |

**Backup in the GitHub repo** (`veedeess/esp-obd`, public): `dev/` holds the latest firmware as
`dev/firmware/ESP-OBD/ESP-OBD.ino` + `webpage.h` (overwritten each version, version in `FW_VERSION`; hotspot
password and BLE PIN replaced with placeholders because the repo is public — the project copy has the real
values), this handoff, the dev kit (`dev/devkit/`) and the docs (`dev/docs/`). A top-level `.nojekyll` makes
GitHub Pages serve files as they are. The live page (index.html, sw.js, manifest, icons) never uses `dev/`.

Other project docs: `fiesta-hs-can-signals.md` (confirmed CAN signals), `esp-obd-carrier-board.md`
and `esp-obd-production-pcb.md` (future C5 hardware; the user will not change this C3 box's hardware).

## The user's rules for this project
- Every firmware revision: copy the last `.ino` to `ESP-OBD_vN.ino`, make targeted edits only, compile, and send
  **plain `ESP-OBD_vN.ino` + `webpage.h` + `ESP-OBD_vN.bin`** (OTA .bin). All three every time, even if the page did not
  change (user, Dec 27). The page file is always named `webpage.h`. Never `.txt`.
- Phone page changes: commit and **push to GitHub directly**, no manual steps for the user.
- Project docs: per version, write only the new `ESP-OBD_vN.ino` and this handoff (each project write shows as a
  card in the user's chat; they asked to keep it to these two). Replace `webpage.h` only when it changes. The
  dev kit lives in the repo's `dev/devkit/` only. The user deletes old `.ino` docs (this tool can't delete).
- In chat, send only the `.ino`, `webpage.h` and `.bin`; everything else is pushed, but the reply still gives a
  full change log of everything, pushed parts included.
- Repo backup: every revision, run `devkit/sync_dev.sh` and push `dev/` (with the page changes, same commit).
  Never commit real secrets, `.bin` files or `.rec` recordings to the repo.
- Short replies when iterating (what changed + what to do); full answers to questions.
- Ask before big design changes (AskUserQuestion; the user likes a yes/no box to approve a plan).
- The user is colorblind: never color-only encoding (labels, line styles, inversion, text). Page is black
  background, grey buttons, white text, buttons right-aligned. Strip preview keeps real colors.
- Libraries listed at the top of the `.ino`, with the exact Library Manager name and author. Every struct, class, enum and
  typedef goes in the "types" block right after the #includes (user, Dec 27; all moved there in v43). Class bodies stay in
  their own section, only the class itself is up there.
- The user is an automotive tech: hardware/diagnostic talk is fine. Not a numbers person: explain math in words.
- Commits: author `veedeess <ndvadasz@gmail.com>` (set `git config user.name/user.email` in a new workspace), and no
  trailer lines at all: no co-author, no session link (user, Dec 12: the repo should show only them, nothing about
  the assistant, like their other repo). The whole history was rewritten that way on Dec 12 (old notes scrubbed too).

## Per-revision workflow
1. Firmware: `mkdir R/ESP-OBD_vN`, copy previous `.ino` (renamed) + `webpage.h`, bump `FW_VERSION`, edit.
2. Build: `devkit/build.sh R/ESP-OBD_vN outN`, run from the build folder (first run `devkit/setup_build.sh` there in a
   fresh workspace; both default to the current folder, or set `BASE`). It prints compiler warnings that point at the
   sketch: read them (the full output is in `outN.log`). They were hidden before v38, and one was a real overflow.
3. Page (if needed): edit `index.html` in the repo clone (single file, all JS inline), bump `PAGE_VER` and the
   sw.js `CACHE` name, update `fakebox.js` (`FW` string, `/cfg` keys, packets, strip drawing) and test expectations.
   When the page needs a newer box firmware, bump `FW_WANT`: Setup then shows one note on an older box.
4. Test: `devkit/run_tests.sh <repo dir> <path to webpage.h>` (needs "ALL TESTS PASSED"); look at screenshots
   in `$OUT` (default /tmp/espobd-shots) for layout.
5. Before syncing, `git pull` the repo and refresh the kit's `docs/fiesta-hs-can-signals.md` from the project doc
   `fiesta-hs-can-signals.md` (the log-analysis chat keeps that one current and pushes it to `dev/docs/`).
   Never sync an older copy over it; `sync_dev.sh` skips that file if the repo copy differs (`FORCE_DOCS=1` only
   after checking the project doc is the newer one).
   Sync the backup: `devkit/sync_dev.sh <repo> R/ESP-OBD_vN devkit` (redacts the password/PIN and refuses
   to sync if that fails). Then push page + `dev/` together: `git add -A && git commit`
   `&& git -c push.negotiate=true push`.
6. Preview (only when the user asks): `devkit/build_preview.py <repo> devkit/fakebox.js esp-obd-preview.html`, publish
   to the user's "ESP-OBD" artifact (see the table above).
7. GitHub Release: pushing the sync (step 5) with a new `dev/firmware/version.txt` (sync_dev.sh writes it from
   `FW_VERSION`) makes `.github/workflows/release.yml` build the repo copy (placeholder password/PIN) and publish
   release `vN` with the `.bin` + README.txt. Nothing to do by hand; see "How to publish" in `dev/README.md`. From
   this workspace: releases/tags can't be created directly (403); pushing to main and
   `POST /repos/veedeess/esp-obd/actions/workflows/release.yml/dispatches` work. The `.bin` sent in chat (real
   secrets) is still the one the user flashes.
   The top-level `README.md` is the user-facing front page (no build details); `dev/firmware/RELEASE_README.txt` is
   its plain-text copy attached to every release. When a feature users see changes, update both.
8. Send the `.ino` + `webpage.h` + `.bin`; write project docs `ESP-OBD_vN.ino` + this handoff (webpage.h only if changed).
9. The user flashes over OTA: Setup → Files & firmware → "Switch box to WiFi" → join ESP-OBD → "Go to 192.168.4.1"
   → Firmware update.
   Tell them to open the gauge page twice after a page update (service worker).

## Build environment (cloud workspace)
- Only GitHub is reachable (downloads.arduino.cc is not), so `setup_build.sh` gets arduino-cli 1.1.1, the
  ESP32 core 3.3.12 (local trimmed index `esp32_index_3.3.12.json`), NimBLE-Arduino 2.6.0, Adafruit NeoPixel
  1.15.5 from GitHub, and builds Arduino's ctags from source (autoheader/autoconf/make). Verified from scratch.
- FQBN `esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs` (Minimal SPIFFS, 1.9 MB app, OTA).
- The core's sdkconfig is fixed: `build_opt.h` -D flags can't change NimBLE/IDF config.
- Playwright + Chromium are preinstalled for page tests (`NODE_PATH=$(npm root -g)`).
- A new chat can also start from the repo alone: `git clone https://github.com/veedeess/esp-obd`, then use
  `dev/devkit/` (put the real password/PIN back in the `.ino` before building a .bin for the user; ask the user
  if the project copy isn't available).
- Recording analysis: `devkit/recparse.py` (`parse(file) -> header, columns, csv_rows, frames[(t_s, id, bytes)]`).
  `devkit/stripflicker.py <rec> [brightness...]` replays a recording's rpm through the glide needle (v33 vs v34 logic)
  and counts LED changes/reversals per second.

## Hardware (this box, will not change)
XIAO ESP32-C3; SN65HVD230 on HS-CAN 500k (DLC 6/14), CAN RX GPIO4 (deep-sleep wake), TX GPIO5; LSM6DS3 0x6B on
I2C GPIO6/7 (mounted on a sloped panel, auto-leveled); SD SPI CS3 MOSI20 SCK8 MISO9; 80 x WS2812B strip on GPIO10 (v31: BTF-LIGHTING FCOB, 5 V, 160 LEDs/m, ~0.5 m; was 60 on 1 m);
status LED GPIO2 active-LOW. 12 V from DLC pin 16 via buck feeds board + strip (strip is always powered:
parasitic draw is a known limit; the user's answer is the future C5 board). UltraGauge shares the bus on a splitter.

## Firmware architecture (v45)
- **Two boot modes** (BLE + WiFi don't fit in the C3's RAM together): Bluetooth mode (normal, ~80 KB free) and
  Files mode (hotspot ESP-OBD + web server + ArduinoOTA, BLE off, ~77 KB free). Switch via BLE route `/files`
  (RTC_NOINIT `bootMark`, software restart, phone clock kept). Back to BT when the phone leaves the WiFi (20 s),
  after 10 min with no requests (`/status` polling doesn't count), `/bt`, power loss, crash, sleep, or after a
  firmware update. BLE start failure → Files mode fallback that stays until `/bt`.
- **CAN**: listen-only by default (`cfg.canTx`). A CAN task stamps frames (esp_timer us) into `rxQ` (512 frames, ~250 ms, since v43; 192 in
  Files mode). Frames that still don't fit leave a note in the recording: "CAN frames lost: N" (v43). Broadcast
  decoding gives rpm/speed/load/tps/iat/ect etc.; polling (Transmit on) only for advance, trims, MIL (volts are broadcast since v40), and
  always yields to another tool (`otherTool()`). Bus errors while transmitting → drops to listen-only.
- **Strip**: Adafruit NeoPixel holds pixels; `ledShow()` sends them with an own RMT channel (192-symbol buffer,
  priority 3) because Adafruit's 48-symbol RMT buffer underran under BLE interrupts (yellow/green flicker after
  lit LEDs, fixed in v23). `cfg.stripOff` blanks it (page header Strip button). Snap/glide bands, gear dots;
  glide has a dead zone and brightness-aware steps (v34, see decision log).
- **G-meter**: car sensor 0x090 primary, IMU fallback. IMU lateral sign fixed in v24 by migrating `flipZ` (the
  "Mounted upside down" checkbox now just sets the lateral sign; unchecked is correct for this box).
- **Bluetooth files (v28)**: `/logs` (list), `/del?f=` (returns the list), `/get?f=&off=` (stream from offset) work
  over BLE and WiFi (handlers use `reply()`). `dlTick()` keeps two kind-5 messages `[u32 offset][<=2048 bytes]`
  queued from `dlF` (closed at EOF, on BLE drop, `/get?stop=1`, or when that file is deleted). A recording in
  progress is flushed first. The page resumes with `off=` after 3 s without data. Firmware updates stay on WiFi.
- **Drives by hand brake (v30)**: 0x433 b3 bit 0 (1 = applied, `hbRaw`/`hbT`). Signal seen in the last 3 s: a drive
  starts when the hand brake is released (or the engine starts with it already down) and ends when it's pulled
  ("Ended by the hand brake"); time counts with the engine off too. No signal: old rule (engine start to 2 min off).
  Sleep / mode switch / firmware update still end it. `/drives` adds `mode` ("hb"/"engine") and `hb` (1/0/null).
- **Drive outcome (v28)**: `driveEnd(now, why)` saves a sentence in NVS `dlast` (kept / not kept: under 30 s /
  flash save failed, plus what ended it); `/drives` returns it as `last`. Added because the user's Drives list
  was always empty; next drive should say why.
- **Recording**: one `.rec` per Record (see format below). Drive summaries (NVS last 10 + drives.csv), shift
  log (shifts.csv, `/shift`), performance timers, sunset auto-dim.
- **Traction control (v27)**: status from 0x212 b4 bit 0 (backed by 0x211 b5 & 0x48), works listen-only. `/tc?set=0|1`
  sends the radio's request (0x1A1 cmd, zeros 23 ms later) if Transmit is on, the bus is awake, no diag job, and no
  radio 0x1A1 in the last 1 s; allowed with the UltraGauge active (not a PCM request). Polling pauses while the pair
  goes out. Confirm = 0x211 or 0x212 shows the wanted state within 500 ms; one retry, then "not accepted". Events
  "TC off sent" / "TC confirmed off" / "TC request not accepted" go in the recording. `cfg.tcAutoOff` (Setup
  "Turn TC off at every start", default 0): decided once per key cycle, 8 s (`TC_AUTO_DELAY_MS`, v29) after RUN
  with TC status known; key
  cycle = 0x212 stale 3 s. If a code read is running at that moment it waits for it (v38). Works in the car (see the v29 delay note below).
- **Engine off / sleep (v26)**: engine on = rpm >= 500 (`ENGINE_ON_RPM`). Under it for 10 s (`RUN_EXIT_MS`) = engine
  off: ALL polling stops (no idle RPM/MIL polling any more; code read/clear jobs still run). Sleep: 30 s of bus
  silence -> deep sleep, wake on CAN (as before). Also engine off 2 min (`ENGINE_OFF_SLEEP_MS`, counted from the
  last rpm >= 500 or from boot) -> deep sleep even if the bus is awake: then a "peek" sleep, timer wake every
  20 s (`PEEK_MS`, RTC `peekMark`). `peekBoot()` runs first in setup(): listen-only up to 600 ms for 0x201;
  rpm >= 500 -> normal boot; bus quiet -> normal CAN-wake sleep; bus awake, engine off -> peek again. BLE/WiFi/SD/strip
  never start for a peek. Holds: 5 min after power-on, phone on the hotspot, a diag job running, a Bluetooth
  download in progress (v38, 30 min at most).
- **Fuel (v32)**: 0x430 b0 (`fuelRaw`, fresh 3 s; 0 = no reading, and tank tracking ignores readings under 8). Gallons = 0.0585 x raw + 0.89, capped at
  12.4 (`FUEL_GAL_PER/OFS`, `TANK_GAL`; receipt-confirmed in v33: 10.58 gal over 181 counts), % = gal / 12.4. Low at
  raw <= 18 (`FUEL_LOW_RAW`, ~2 gal; the car's light was on at 16). Tank (`struct Tank`, NVS "tank"): `startRaw`,
  `lowRaw` (lowest since), `miles` (speed integrated with the engine on), `lastMpg`. Fill-up = level 15+ counts
  (`FUEL_FILL_RISE`) above `lowRaw` after 2 s of steady readings, or `/tank?fill=1`; within the first mile a higher
  level raises `startRaw` (cluster still settling). mpg = miles / ((start - low) x 0.0585), shown after 20 mi and 1
  gal; range = gallons left x (this tank's mpg, else last tank's). Saved every mile, on fill/new low and at sleep.
- **Upshift reminder (v36)**: `upTick()` 10 Hz. Gear 1-4 known, clutch out, engine running, light pedal (`upLight()`),
  and speed x `cfg.k[gear+1]` >= `cfg.upRpm` (next gear's rpm). Light pedal = 0x0FD (fresh 500 ms) between
  `cfg.upPedalMin` and `cfg.upPedal` %, or pedal under the floor with MAP 35-85 kPa = cruise control holding the
  speed (v38; engine braking reads 19-29 kPa, cruise control at 73 mph 66-79, full throttle ~97). A pedal change
  under 2 s (`UP_GRACE_MS`) doesn't restart the time, but the reminder only starts while the pedal is light right then (v43). Window restarts on a gear change or when speed leaves
  +/- `cfg.upMph` of its start; after `cfg.upSec` s `upRemind` = true (recording note on each start). stripTick: tach
  band and the next gear's dot skip drawing on the off half of each blink (`cfg.upHz` flashes/s, shared clock); that
  dot shows even with dots off. Live byte 67 bit 0, CSV `upshift`. Defaults on, 2200 rpm, 20 s, 5-30 %, 5 mph, 2 Hz.
  `/save` keeps `upPedal` at least 5 above `upPedalMin`. Not in Demo.
- **Live mpg (v39, real fuel count since v41)**: `econTick()` 10 Hz. Fuel = 0x280 b2, the engine computer's running count of
  injected fuel (`fuelSee()` -> `fcSum`, `FUEL_CNT_GAL` = 1/32 ml). It counts 0-254 and wraps at 255 (0xFF is never sent).
  Frame every 50 ms, new value every 100 ms; missing for 250 ms (`fuelReal()`) = the estimate takes over. The estimate,
  `fuelGph()`: air from MAP x rpm / IAT (1.596 L), filling 66 % at part throttle
  rising to 92 % from 80 to 94 kPa, fuel at 14.1:1 (12.8 at full throttle), 2,820 g/gal; 0 when torque (0x200) reads
  <= -11 over 1,000 rpm (fuel cut while coasting). Replay: 32 mpg at 73 mph (Dec 11), 38 at 64 mph (Dec 3), idle
  0.20 gal/h. The count gives 29.7, 38.6 and 0.18-0.19 gal/h on the same recordings. `kFuel()` corrects it against the fuel gauge (`struct Econ`, NVS "econ"): gauge gallons / worked-out
  gallons over past tanks (newest ~15 gal; `econ.ver` 2 since v41, older matching is dropped) plus this tank once 1.5 gal are used, with 3 gal of "no change" as a start.
  A tank is skipped when its miles don't match the odometer within 8 % (box unplugged) or the ratio is outside 0.5-2.
  `mpgNow` smoothed twice at 0.75 s (the count comes in steps), 99.9 max, none under 3 mph. Per drive: `dGal` x `kFuel()`, shown from 0.3 mi.
- **Outside temperature (v39)**: `oatF()` from 0x430 b2-3, low 10 bits, raw / 4 - 60 C. Same number the cluster has.
- **Understeer / oversteer (v39)**: `balTick()` 20 Hz. Yaw the wheel asks for = wheel deg / (a / v + b x v), against the
  yaw sensor (0x091 b4-5, 0.01 deg/s, zeroed at each standstill). a = 35 (14:1 x 2.489 m), b = 0.080 (both highway
  recordings gave the same b) are the starting values; `balLearn()` fits both in gentle curves (< 0.3 g, steady wheel, no
  brakes, within 20-40 % of what it knows) and saves them (`struct BalFit`, NVS "balfit"). The yaw is compared with the
  range asked for in the last 0.3 s, so the car's normal delay never counts. `balPct` + = understeer, - = oversteer,
  -128 = under 10 mph or 0.15 g. `balState` after `BAL_LIMIT` 15 % for `BAL_HOLD_MS` 0.2 s (v42; was 25 % for 0.3 / 0.25 s).
  Speed = rear wheels. Each corner over 0.2 g goes in the drive totals and as a note in the recording, always with both peaks
  (v42): "Corner right: 0.70 g, 34 mph in, understeer 25% peak (counted), oversteer 0% peak, ESC 0.1 s". "(counted)" = it
  was past the limit, or ESC / ABS stepped in during the corner: then the bigger peak decides which (a tie counts as neither).
- **ESC / ABS (v42)**: 0x211 b4 (normally 0x48), bit 2 = stability control (confirmed by the user Dec 22: one event, set off
  on purpose with TC off), bit 5 = ABS (confirmed, two stops Dec 22). `slipSee()` counts frames (10 ms each, `slipN[0]` ESC, `[1]` ABS), only while moving and from the second frame in
  a row. Every intervention gets its own note, in a corner or not ("ABS 0.8 s at 46 mph", `slipTick()`). CSV `esc`, `abs` = 1 if
  it was on at any time since the last row.
- **DriveSum** grew from 68 to 80 bytes in v39 (fuel, outside temperature, corners); `driveLoad()` converts older saves.
  drives.csv got 8 more columns; `driveCsvUpgrade()` rewrites an older file's first line once and keeps its rows.
- **Battery volts (v40)**: 0x428 b1 / 10 at 10 Hz (`voltSee()`), ~1 s average that moves in 0.1 V steps with a dead zone
  (the raw byte flips several times a second). PID 42 is only polled, or read from the UltraGauge, if the frame is gone.
  LOW VOLTS (`voltLow`): 1 = engine running under 12.8 V for 20 s, 2 = engine off under 11.8 V for 10 s, off again 0.3 V
  higher. Last engine start: `startRest` = volts just before, `startMin` = lowest in the 5 s before it runs (a dip of 0.7 V
  or more); -1 = not seen (the box needs a few frames with the key on first). RAM only. Notes go in a recording.
- **Freshness**: `fresh(i)` with no age = 2 s (`FRESH_MS`), except volts = 8 s (`FRESH_VOLT_MS`, v25) while the 0x428 frame is missing. Used by
  the live packet and the CSV rows, so both follow it. Explicit ages (`fresh(i, 500)` etc.) are unchanged.
- **Tire size (v44)**: `cfg.tireSel` 0 = 185/60R15, 1 = 195/60R15 (named by size, user's wish), each with a speed correction `cfg.tireAdj[]`
  in 0.1 % (0 and +2.0: 615 mm against 603). `spdK()` / `realMph()` = corrected. `pv[P_SPD]` and `whl[]` stay as the car has
  them. Corrected: live packet mph, timers, drive miles / speeds, tank miles, live mpg, shift chart + shifts.csv mph, notes.
  NOT corrected: everything with `cfg.k` (gear, dots, upshift reminder), balance, `econ.mi` (compared with the car's own odometer),
  recording columns `mph` and `fl_mph...`; new last column `real_mph` is corrected. The page's gear Learn divides by its own `spdK()`.
  The v44 update sets 195/60R15 by itself (that size is on the car as of Dec 28).
- **Low tire warning (v44)**: `tireTick()` / `tireSee()` / `tireBlock()`, no pressure sensors. 0x4B0, left against right per axle in %
  (ln ratio), curve taken out with the yaw sensor (track 1.6 / 1.95 m fitted). Only while steady: over 25 mph, no brakes, under
  0.12 g forward and 0.08 g sideways, no ESC / ABS in the last 3 s. 100 frames = a second, 20 s = a block (middle value; thrown out if
  scattered over 0.2 %), middle of the last 5 blocks against what was learned. Warns at `cfg.tpLim` (0.25 %), clears under 60 % of that.
  `/tires?learn=1` (page: "Tires are set") learns 15 blocks = 5 min; starts over if they move more than 0.2 % meanwhile. `struct TireFit`,
  NVS "tires", keeps the warning over a restart. Changing `tireSel` forgets it. Off until learned once. Every block is a note in
  the recording ("Tires: front L/R ..., rear L/R ..., front/rear ..."). Blind to all four, or both on one axle, going down together.
- **Settings**: `struct Config` saved as bytes in NVS. Append new fields at the end, and **for every new field bump
  `CFG_VER` and set its default in the `loadCfg()` step for the older version**. The struct's padding bytes are saved
  too, so a new field can land on a byte an older save already filled with 0 (v36/v37: `upOn` and `upPedalMin` came
  up as 0 after an update; v38 migrates them). A `static_assert` on the size is the reminder.

## Bluetooth protocol
Each notification carries at most 240 bytes after the header (`BLE_FRAG`, v30; full-MTU 514-byte pieces seemed
to stall big replies on this core's NimBLE buffers). Queue 12 (`BLE_QMAX`); a reply/file chunk evicts a pending
strip frame when full; counters `bleBusyN` (notify refused, retried), `bleDropN` (dropped), last big reply
bytes/ms go to the page in the info JSON as `bt:[busy,dropped,bigBytes,bigMs]` (Setup > Bench & system).
Notifications on BLE_TX: `[kind][flags][payload]`, flags 0x40 first / 0x80 last fragment, low 6 bits = seq.
Kinds: 1 live (binary, 20 Hz), 2 strip pixels (RGB x NUM_LEDS = 240 bytes at 80; the page counts LEDs from the length), 3 reply `"<id> <code> <body>"`, 4 info JSON (1 Hz),
5 file data for a download (v28): `[u32 offset][data]`.
Requests written to BLE_RX: `"<id> <path>?<query>"`. Routes (also served over WiFi): `/cfg /save /zero /t0 /log
/mark /dtc /mods /canids /selftest /time /shift /drives /files /tc /logs /del /get /tank /tires`. The page's `BLE_API` set must list them.
`/canids?sum=1` (v38) leaves the ID list out (0.2 KB instead of ~2.6 KB): only the bus health.
WiFi-only: `/ /status /bt /fw /dl`.

Live packet (little-endian, int16 0x8000 = no value), 85 bytes (77 before v45):
- bytes 0-51, 26 int16 (value x scale): rpm 1, mph 10, ect 1, iat 1, adv 10, tps 1, load 1, volt 100, stft 10,
  ltft 10, lon_g 1000, lat_g 1000, t30 100, t60 100, best60 100, t8 100, trap8 1, r35 100, r57 100, b60ft 1,
  b60s 100, sun 10, dim 100, log_s 1, fps 1, bus_err 1
- 52 gear i8 (0 unknown), 53 state, 54 timer state, 55 DTC count, 56-57 flags u16
  (bit 0 MIL, 1 MIL known, 2 listen-only, 3 other tool, 4 rpm broadcast fresh, 5 brake/clutch switch signal seen (v38), 6 SD, 7 IMU, 8 demo,
  9 night, 10 clock set, 11 diag job, 12 recording, 13 clutch in, 14 brake, 15 G from car sensor)
- 58 shift count u8, 59-60 MAP kPa x10 (v24), 61-62 brake pressure raw (v24; page shows /100 as "bar", unverified)
- 63 traction control (v27): bits 0-1 TC (0 unknown, 1 off, 2 on), bits 2-3 request (1 sending, 2 confirmed,
  3 not accepted), bits 4-7 finished-request count (page toasts each result once)
- 64-65 fuel gallons x100 (v32, int16), 66 fuel % (0-100) + 0x80 when low, 0xFF = no reading
- 67 bit 0 upshift reminder (v36), bits 1-2 balance state (v39: 1 understeer, 2 oversteer), bits 3-4
  low volts (v40: 1 not charging, 2 battery low), bits 5-6 ESC / ABS (v42, held at least 0.3 s), bit 7 low tire (v44)
- v39: 68-69 gal/h x100, 70-71 mpg now x10, 72-73 mpg this drive x10, 74-75 outside F x10, 76 balance % (int8, -128 = none)
- v45: 77-84 wheel speeds FL FR RL RR, int16 mph x100, times `spdK()` like mph (the recording's fl_mph... stay as the car has them)
Info JSON (kind 4) also has `tank:[miles, gal used, mpg (0 = not yet), last tank mpg, range mi (-1 = unknown)]` (v32),
`econ:[mpg correction, gallons it's matched against, 1 = real fuel count (v41)]` and `bal:[seconds learned, corner count, 1 left / -1 right, g, mph
going in, understeer %, oversteer % (0 = not counted), peak understeer %, peak oversteer %, ESC s, ABS s]` (v39, last four v42), `bat:[volts before the last start, lowest cranking]` (v40, -1 = not seen),
`tp:[0 not learned / 1 learning / 2 watching, blocks learned, needed, low tires (bits FL FR RL RR), 1 = compared since the start,
front %, rear % (left against right, minus learned, + = left faster)]` (v44),
`pids:[1 read / 2 no answer / 0 not yet, list 00, 20, 40, 60]` (v41, 0 = list not known).

## .rec recording format
`"ESPOBDR1"`, u32 header length, header text (key=value: format, fw, start_unix, tz_offset_min, can_mode, log_hz,
time_unit_us=10, columns=..., settings=<cfg JSON>), then records `[type u8][t u32, 10 us since start]`:
0x01 std rx `[id u16][dlc][data]`, 0x02 ext rx `[id u32][dlc][data]`, 0x03/0x04 same sent by the box,
0x10 decoded CSV row `[len u16][text]`, 0x11 mark `[n u16]`, 0x12 note `[len u16][text]`, 0x13 clock `[unix u32][us u32]`.
CSV columns (v24): `ms,rpm,mph,coolant_F,iat_F,adv_deg,tps_pct,load_pct,volts,stft_pct,ltft_pct,gear,lon_g,lat_g,
mark,fl_mph,fr_mph,rl_mph,rr_mph,pedal_pct,gear_pcm,acc_car_lon,acc_car_lat,imu_lon,imu_lat,brake,clutch,
steer_deg,steer_raw,yaw_raw,yaw2_raw,brkp_20f,brkp_212,map_kpa,tc_on,hand_brake,fuel_raw,fuel_pct,fuel_gal,upshift,
gal_per_h,mpg,drive_mpg,outside_f,balance_pct,torque_raw,esc,abs,real_mph` (tc_on v27, hand_brake v30, fuel v32, upshift v36, six v39, esc/abs v42, real_mph v44). New columns go at the end.
Before v38 a few frames queued just before Record have a time that wrapped to ~42,949 s: `recparse.py` turns those
into small negative times. v38 leaves them out. Volts have two decimals since v38.

## Phone page notes
- Gauges canvas: 320 x 420 virtual px, uppercase 5x7 font only (digits, A-Z, `- . % / °`). Row 4: MAP (kPa +
  vacuum inHg vs outside pressure learned at key-on engine-off, stored in localStorage) and BRAKE pressure tile.
- Gauge looks (v19, page only, localStorage `espobd.theme`): `lcd` = the 8-bit panel above (#lcd, 20 Hz
  interval); `analog` and `vfd` draw on #tcv (360 x 580 virtual px) from a requestAnimationFrame loop (`tFrame`).
  Each look = static layer (faces/scales/labels, rebuilt when size or `C.shift` changes) + moving parts + glass
  layer. Needles use a spring (`needle(key, f, dt, w, z)`, f = 0..1 of the scale) and sweep full scale for
  650 ms when data starts (like a cluster at key-on). Analog: tach 0-8k (hatched redline from 6500, white
  marker at the shift point), speedo 0-140 with km/h ring, VAC inHg + VOLTS dials, COOLANT/INTAKE/IGN ADV half
  dials, THR/BRK edgewise bars, CHECK/BRAKE/SHIFT lamps; gear window inverts white at the shift point.
  Retro VFD: 40-segment swoosh tach (200 rpm each, amber from 6500, 1.2 s peak hold, afterglow, flashes amber
  at the shift point), big MPH, gear box (lit amber at shift), CHECK/BRAKE/SHIFT/LISTEN words, 8 bar graphs
  (COOL IAT VOLT ADV THR VAC BRK FUEL). Polled values with Transmit off show NO TX, never stale numbers. The picker is at the top of
  Setup > Gauge look & shift light, or swipe sideways on the gauges. Colorblind rule: every state has a word or shape too.
- TC (v20): Gauges tab bar "Traction control ON/OFF" + Turn TC off/on button (v27 firmware only); TC OFF tag on the
  8-bit panel (RPM box), lamp on Analog, telltale on Retro VFD. The auto-off checkbox is at the top of Setup > Car setup.
- Fuel (v24): 8-bit panel has a 5th row (FUEL, full width: 16-cell E-F bar, %, gallons top right, amber LOW FUEL tag;
  panel is now 320 x 360). Analog: FUEL edgewise bar between speedo and VAC/VOLTS (amber when low) + LOW FUEL lamp
  under BRAKE. Retro VFD: 8th bar FUEL (bars pitch 43, all slabs amber when low) + LOW FUEL telltale (`VTT` entries
  take an optional text scale). Line under the gauges (`#fuelBar`): gallons, mpg (or last tank's), range.
  Setup > Car setup > Fuel: tank text (`fillTank()`) and a two-tap "I filled up" (`/tank?fill=1`).
- Upshift reminder (v26): UPSHIFT blinks (same rate as the strip, `upBlinkOn()`) as an amber tag in the 8-bit RPM
  box (takes turns with TC OFF), in the Analog tach's SHIFT lamp, and as a Retro VFD telltale (16, 90). Settings in
  Setup > Gauge look & shift light > Upshift reminder. Test: `devkit/upshift.js`.
- MPG / outside / balance (v29): 8-bit row 6 (MPG with DRIVE or IDLE GAL/H top right, OUTSIDE); Analog and Retro VFD have
  a trip strip along the bottom (`TRIP`, `tripVals()`; both canvases are 360 x 622 now). G-meter tab: BALANCE box
  (`drawBal`, word stays 3 s via `balHold`) and "Last corner" text (`cornerShow()`). Live fields `balp`/`balSt`; the info
  array is `D.bal`. Test: `devkit/trip.js`; hooks `FAKEBOX.bal/.oat/.dmpg/.gph/.balI/.econ`.
- LOW VOLTS (v30): amber LOW tag in the 8-bit VOLTS box, "LOW 12.1" lamp over the Analog VOLTS window, LOW VOLT telltale
  above the Retro VFD volt bar (bar turns amber), one toast when it starts. System info: Battery, Last engine start.
  Test: `devkit/volts.js`; hooks `FAKEBOX.volt/.vlow/.bat`.
- PID lists (v41): `pidRows()` in System info: Air-fuel ratio (24-2B / 34-3B measured, 44 target), other useful PIDs, raw
  lists. Not read yet = says what's missing (Transmit, other scan tool, engine). Test: `devkit/pids.js`; hook `FAKEBOX.pids`.
- ESC / ABS (v32): `slipWord()` keeps the word 2.5 s: status line, the TC OFF spot on 8-bit and Analog, two small boxes under the
  tach on Retro VFD, top right on the G-meter tab. Test: `devkit/slip.js`; hooks `FAKEBOX.esc/.abs`.
- Tires (v33): Setup > Car setup > Tires (`fillTires()`, two-tap `#tpBtn`). LOW TIRE + wheel (FL FR RL RR) in the status line on every tab,
  one toast with the name, 8-bit tag in the RPM box (takes turns with TC OFF), Analog lamp between tach and speedo, Retro VFD telltale
  left of LOW VOLT. Test: `devkit/tires.js`; hook `FAKEBOX.tp`.
- Wheel speeds (v34): WHEEL SPEED box on the G-meter tab under BALANCE (`drawWhl`, `D.whl`), dashes and NEEDS FIRMWARE V45 with an
  older box. Test: `devkit/wheels.js`; hooks `FAKEBOX.whl/.fwOld`.
- Demo data checkbox removed from Setup (v34, user's request). The firmware still has `cfg.demo` (`/save?demo=1`), off at every start.
- Strip button in the header shows only while connected (no room next to Connect).
- Layout (v21, user's design): status line on its own full-width row under the header buttons (never clipped).
  Tabs: Gauges | G-meter | Drives | Setup. Setup groups, in the user's order: Recording, Files & firmware,
  Car connection, Gauge look & shift light, Car setup, Check engine & modules, Bench & system.
- Setup page (v28, user: "feels cluttered"): each group (`details.sec`, `data-sec`) shows its most used setting as a
  plain row; the rest sits in closed sub-groups (`details.grp`, `data-grp`): files > fw; car > bus, ids; look >
  range, dots, bright, up; carsetup > gears, tires, imu, fuel; codes > mods; bench > sys. A tap opens one and closes its
  neighbours, and the tapped heading stays put (scroll anchoring is off on this tab for that). `.sv` on the right of a
  heading = what's set now (`fillSv()`, 2 Hz; `setSv(key, text)`). `data-if="key=value"` hides rows that don't apply
  (`showRows()`), which also hides settings missing from `/cfg` (older box). `.row.pair` = two related values on one
  line. Live parts (ID poll, file list, codes) run only while their group is open (`secOn()`, `grpOn()`,
  `setupSecs()`). Explainers are `.help` elements hidden behind `.qbtn` "?" buttons (`data-q` = the explainer's id).
  No "needs firmware vNN" notes: one note at the top when the box is older than `FW_WANT`. New setting = put it in the
  right sub-group, and only at the top of a group if it's used all the time.
- Files & firmware: Bluetooth file list with Save (download to the phone) / Delete, progress + Cancel; the
  newest 5 first, then Show all. WiFi button
  reads "Switch box to WiFi" while connected, then "Go to 192.168.4.1" after the switch (or whenever the page is
  not connected); a page can't join the hotspot, so no automatic redirect.
- Fake box (`devkit/fakebox.js`): replaces Web Bluetooth; hooks `FAKEBOX.log` (requests seen), `.filesMs`,
  `.powerOff()/.powerOn()`, `.fw` (pretend to be an older box), `.logs`, `?mtu=` URL param. Keep it in step with the
  firmware: live packet, `/cfg` keys, strip drawing.

## Decision log (why things are the way they are)
- Low tire warning (v44, user's request): limits from 10 recordings. Front L/R -0.16 to -0.24 % and rear -0.03 to -0.09 % on Dec 1-10;
  +0.04 to +0.11 and +0.22 to +0.27 on Dec 22-24 (looks like a wheel change in between: that alone would trip it, so it has to be
  learned again after one). Learned on Dec 22, checked on Dec 24: off by 0.03 at most. `devkit/tirereplay.py` runs the sketch's code with
  a made-up soft tire: 0.15 % on any corner = quiet, 0.30 % on any corner = the right corner named. NOT known: how much a real soft tire
  on this car adds (expected a few tenths of a % at 25 % low). Front against rear is only written down: engine pull moves it
  0.25-0.8 %, so it can't tell if both tires on an axle are low.
- Lost CAN frames (v43): the Dec 24 recording lost 52 frames of the 100 Hz IDs in six short holes, all 0.8-1.0 s after a new
  gear. That's when the shift is added to shifts.csv; one of those writes held up loop() for ~120 ms and `rxQ` was full after
  ~95 ms. The queue is 512 now (+10 KB of memory, Bluetooth mode only). Holding the shift rows until the recording stops
  was not used: a long recording has more shifts than fit in memory. Not checked in the car yet.
- Upshift reminder while coasting (v43): the pedal was let go at 87.5 s, the 2 s allowance kept the time going and the
  reminder came on at 89.54 s. Replayed with the firmware code on that recording: v42 does it, v43 doesn't. A reminder that is
  already blinking still takes up to 2 s to stop after the pedal is let go, and it can still start in the ~0.06 s after
  that before the manifold pressure drops.
- Real fuel count (v41): 0x280 b2, found Dec 22. Steps of 0 or 1 at idle go 254 -> 0, so 255 isn't used. 0x420 b2 is the
  same count / 8. The size of one count (1/32 ml) is a round number that fits: 4.3 ml/s at full throttle at 2,900 rpm is
  what 97 kPa of air needs at 12.8:1. The fuel gauge settles the last few percent through `kFuel()`.
- PID lists (v41): asked once per box and kept in NVS "pids". Polite: Transmit on, engine running, no other scan tool (the
  user wants the box silent while the UltraGauge talks), one request a second, 8 tries per start. Replies to another
  tool's requests count too. Only the check is built; showing air-fuel ratio waits for the answer.
- Volts from the broadcast (v40): 0x428 b1 / 10. All 12 PID 42 replies in the Dec 3 and Dec 11 recordings agree within
  0.13 V (14.3-14.6 V running), the engine computer sends both, and the user's Dec 8 recording (engine off) reads a
  steady 12.2 V. Same ID, byte and scale published for the Fiesta Mk5 (github.com/roncapat/Ford-Fiesta-MK5-MS-CAN-bus).
  b0 (74-124) and b3 (51-60) unknown. 12.8 V for "not charging" leaves room for smart charging. Not seen yet: a real start.
- Outside temperature held up on a third day: 45.5 F from the Dec 8 recording, 45 F at the nearest airport.
- Live mpg, outside temperature, understeer/oversteer (v39, user's pick from the Dec 22 list). No setting for any of them.
  The first outside-temperature guess (0x433 b1-2 / 128 - 50) was wrong: it gave 33 F on Dec 3, when airports had 54-57 F.
  raw / 4 - 60 C gives 58.1 / 56.8 / 34.2 F for the three recordings (airports 54-57, 54-57, 30). 0x430 b2-3 is used, not
  the raw sensor in 0x433, because that one climbs while parked with a hot engine (62 F at the 57 F stop).
  Balance was tested with the firmware code in a simulated car (no recording has real cornering in it): 0 false calls in
  1,000 random dry corners up to 0.55 g, snow push and rear slide caught.
- Balance limit 25 -> 15 % and 0.3 -> 0.2 s, peaks in every corner, ESC / ABS count (v42, user's request after the Dec 22 drives):
  real power understeer peaked at 25 % for 0.2 s and was reported as 0. Ordinary driving that day: -8 to +12 %. Simulated:
  0 of 2,437 dry corners called below 0.6 g, 37 of 563 between 0.6 and 0.7 g. An emergency swerve at 80 mph can read as
  oversteer for a moment when the wheel snaps back straight.
- Audit (v38 / page v28, Dec 22, user asked for a full one). Found and fixed: settings padding (above); a cut-off
  firmware upload left `otaActive` on, so the box froze (no CAN, no strip) and never slept until a power cycle
  (`handleFwDone` isn't called after an abort in core 3.3.12); a 68-byte message copied into 64 bytes on "Read codes"
  with Transmit off; the reminder's pedal floor blocked cruise control (pedal reads 0); fuel display blank under
  ~1.4 gal; sleep in the middle of a Bluetooth download; Transmit changed in Demo not applied afterwards; Demo's
  times kept; Zero allowed while moving; clutch in and back into the same gear counted as a shift; CAN driver start
  failure never retried; `/canids` list polled when only the health line was wanted; e2e.js never failed the test
  run. Left alone: shifts.csv numbering restarts each boot; `/dl` text export of recordings from before v38 has the
  wrapped times on a few frames.
- Listen-only default: transmitting made the UltraGauge error out; broadcasts cover nearly everything.
- BLE gauge page on GitHub Pages so the phone keeps internet; WiFi only for files/firmware.
- Files mode on demand (v21): v20 ran out of heap (2 KB) with BLE + AP + SD; SD max open files cut 5 -> 3.
- RMT LED sender (v23): flicker fix, see Strip.
- flipZ migration (v24): IMU lateral fit -1.02 vs the car sensor in the Dec 1 recordings. (The signals doc's "needs a sign fix" note is done.)
- MAP from 0x364 b1/2 (v24): matched PID 0B within 2 kPa (mean diff 0.2).
- Drives "No answer" (user, Dec 4, packet 517, broken since the Bluetooth switch): every reply over ~510 bytes
  went out as 514-byte notifications. v30 caps pieces at 240 bytes, stops silent drops, and the page waits 15 s for
  big replies. Unconfirmed fix; the Bench counters show busy/dropped and the last big reply's time.
- Drives defined by the hand brake (v30, user's request): release = start, pull = end.
- Pedal floor for the reminder (v37, user's idea): 0 % pedal (coasting, engine braking downhill) no longer counts
  as cruising. Uses the pedal (0x0FD), not the throttle blade (0x424, ~12 % at idle, moves on its own).
- Upshift reminder (v36, user's request): "next gear" threshold is the rpm after the upshift (>= 2200), cruising =
  light pedal + steady speed, blink until upshift or cruising stops, UPSHIFT word on the page; all configurable.
- v35 (Dec 12): wording only, the CAN pin self-test message no longer names the assistant. Repo history rewritten
  (authors, no trailer lines, old file versions scrubbed) and all notes made neutral at the user's request (see Commits under the user's rules).
- Glide needle flicker at night (v34, user's Dec 11 recording: steady 3,270 rpm, glide, tach width 1, night
  brightness 5): the needle split across 2 LEDs re-split ~11 times/s (rpm noise +/-10 rpm vs 72 rpm per LED) and
  cut-off levels dimmed it 5 -> 4. band() glide now has a 0.25-LED dead zone (`GLIDE_HOLD`, ~18 rpm, backlash: it
  trails by that much while moving), moves in 1/n-LED steps (n = levels of the brightest channel), and gives each
  LED whole levels that add up. px()/pxPut() round instead of truncate. Replay: 0 changes in 24 s at 5 and 10.
- Fuel features (v32, user picked "everything under fuel"): gauge %, gallons, LOW FUEL, CSV columns, tank mpg and
  range. Single-drive mpg isn't possible (one count is ~2 miles), so mpg is per tank. Gallons scale
  confirmed from the Dec 8 receipt in v33 (0.0585 / 0.89, was 0.0581 / 0.95).
- 80-LED strip (v31, user's new strip): everything scales from NUM_LEDS (rpm range, gear dots, bands, snap/glide).
  The kind-2 preview is 240 bytes, exactly one BLE_FRAG piece at MTU >= 245, fragmented below that. Page needed no
  change (it already used length / 6); fakebox N and the e2e length check (480) follow it. Comments cite dates,
  not recording times (user: "2057" read like a year).
- TC auto-off delay 8 s (v29): user's car test, 2 s after start was accepted only ~50% of the time; the ABS
  module seems to need ~6-7 s after start (about when the radio boots).
- Downloads over Bluetooth (v28, user picked downloads only; firmware updates stay on WiFi).
- TC from the box (v27): copies the radio's 0x1A1 request exactly (no counter/checksum, identical across 6 presses
  in the Dec 3 recordings). Auto-off decided once per key cycle so a mid-drive manual TC-on is respected.
- Engine-off sleep (v26, user's choice): 10 s under 500 rpm stops polling, 2 min sleeps even with the bus awake,
  using timer peeks (a CAN wake would wake straight back up). Trade-off accepted: starting the engine from
  key-on/accessory can take up to 20 s before gauges and strip come up; codes with key on/engine off get 2 min.
- Volts max age 8 s (v25): with the UltraGauge on, PID 42 replies come every ~5.1 s (Dec 2 recording:
  3.2, 8.3, 13.4, 18.6 s), so the 2 s age blanked volts 3 s of every 5. Box still never polls while another
  tool is talking; this only holds the UltraGauge's last answer longer. Listen-only with no reply = NO TX as before.
- Slot-in STFT/LTFT polling with the UltraGauge: NOT built (user picked only the brake bar). Note for later: the
  UltraGauge sends PID 00 every cycle (~0.4 s), so "PID 00 seen" is not a struggle signal; use its request
  cycle slowing/stalling past ~1 s instead.

## Feature ideas from data the box already sees (planned Dec 22, not built: the user picks)
Numbers are from the Dec 3 and Dec 11 recordings.
- Distance counter: 0x420 b1, running count 0-254, 0.200 m per count. 0 change while parked.
- Night brightness from the headlamp switch: 0x433 b7 bit 0 (confirmed). No phone clock or location needed.
- Engine torque / power gauge: 0x200 b4-5, offset 10000. -14 coasting, ~0 idle, 43 at 73 mph, 111 at full throttle in 5th.
  More likely lb-ft than Nm (corrected Dec 22): 43 lb-ft is the ~20 kW the car needs at 73 mph, and 111 is right at the
  engine's rated 112 lb-ft. Logged as torque_raw since v39. Confirm with a full pull in 2nd or 3rd.
- Odometer: 0x4F2 b0-2, km (used by v39 to check a tank's miles). Compare with the dash once.
- Clutch slip watch: rpm / mph vs `cfg.k[gear]` under load; 5th reads 44.77 +/- 0.1, so a 2 % slip is visible.
- Steering-wheel buttons as a remote: 0x275 b1 (read only, never transmit). Use presses the cruise ignores.
- Rev-match cue on the strip while the clutch is in: how far rpm is from the next gear's dot. The ECU's rev hang holds
  5-10 % above it, so the cue would say "wait".
- Launch wheelspin %, brake lock-up: 0x4B0 fronts vs rears. (Slow tire leak: built in v44.)
- Brake trend: brake pressure per g of deceleration (0x212 b6-7), per drive.
- Option to leave 0x4FF (text that looks like VIN / part numbers) out of recordings.

## Open / possible next items
- Brake pressure scale unverified (0x212 b6-7 raw/100 assumed bar); 0x20F b0-1 also logged.
- To confirm in the car (v44): speed against GPS at a steady 60; let ~8 psi out of one tire after learning and see what the
  "Tires:" notes move by, then set `tpLim` from that.
- To confirm in the car (v43): a recording with several shifts and no "CAN frames lost" note; free heap in Bluetooth mode
  (serial monitor, 8 s after boot), about 10 KB lower than before.
- To confirm in the car (v42): ESC / ABS words and corner notes on a real event.
- To confirm in the car (v41): the PID lists (System info > Air-fuel ratio), then build a gauge if it's measured. mpg
  against the pump after a full tank.
- To confirm in the car (v40): an engine start (key on a few seconds first), then System info > Last engine start.
- To confirm in the car (v39): mpg after the first tank.
- Not in the signals doc yet: 0x420 b1 distance (0.2 m per count), 0x201 b2-3 = how fast rpm is changing (16384 = steady,
  ~1.25 rpm/s per count), 0x360 b0 = copy of intake air (-40 = C).
- Engine data only seen by polling: ignition advance (0E), fuel trims (06/07). The engine computer lists PIDs 01, 03-07,
  0B-0F, 11, 13, 15, 1C, 1F, 20 in its first list, and also answers 2F, 42, 45. Its second and third lists (PIDs 20 and
  40) were never requested in these recordings: read them once to see if air-fuel ratio (34 / 44) is there.
- Parasitic draw of this box (strip always powered) — user will not fix on this hardware.
- Future: XIAO ESP32-C5 carrier board with 2 CAN (HS + MS), see carrier/production docs.
