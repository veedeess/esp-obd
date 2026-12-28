# Fiesta 1.6 (US) HS-CAN signal map

HS-CAN 500k on DLC 6/14. Byte numbers start at 0, multi-byte values big-endian. Status as of 2026-12-24 (ESP-OBD v22 recordings 1440/1451, v26 TC toggles 1447 + 1507 Dec 3, v28 switch tests 2057 + 2110 Dec 3, v31 fill-up 1450/1454 Dec 8, v41 drives 1440/1446 Dec 22, v42 drive 1820 Dec 24, signals found by the firmware chat in the Dec 3/8/11 recordings (marked), plus v14 parked static test 1724/1727).

## Confirmed (used by ESP-OBD)
| ID | Rate | Bytes | Signal | Scaling |
|---|---|---|---|---|
| 0x201 | 100 Hz | 0-1 | Engine RPM | plain rpm |
| 0x201 | 100 Hz | 4-5 | Vehicle speed | /100 = km/h (matches PID 0D) |
| 0x4B0 | 100 Hz | 0-1, 2-3, 4-5, 6-7 | Wheel speeds FL FR RL RR | (raw-10000)/100 = km/h. Left/right on each axle in steady driving, curves taken out: front -0.16 to -0.24 %, rear -0.03 to -0.09 % on Dec 1-10; front +0.04 to +0.11 %, rear +0.22 to +0.27 % on Dec 22-24 (looks like a wheel change in between). Used by the v44 low tire warning. |
| 0x424 | 10 Hz | 2 | Engine load | x100/255 (= PID 04) |
| 0x424 | 10 Hz | 6 | Throttle plate | x100/255 (= PID 11); also = PID 45 relative throttle via x0.391 - 9.1 |
| 0x424 | 10 Hz | 7 | Intake air temp | -40 = C |
| 0x420 | 10 Hz | 0 | Coolant temp | -40 = C |
| 0x364 | 33 Hz | 1 | MAP (manifold pressure) | /2 = kPa. Matches PID 0B within +/-2 kPa (corr 0.996, 15-100 kPa, 1440 drive). This engine is MAP-only, no MAF. (Earlier listed as "load-like".) |
| 0x231 | 100 Hz | 0 high nibble | PCM gear | 1-5 gear, F = clutch in / neutral / stopped; reports 0.05-0.6 s after ratio match. Always F at a standstill. |
| 0x0FD | 50 Hz | 3 | Accelerator pedal | 0-200, /2 = % |
| 0x090 | 100 Hz | 6-7 | Forward acceleration (car sensor) | (raw-6110)/1024 = g, + = speeding up; zero drifts with slope. Matches speed derivative x0.96-0.99 |
| 0x090 | 100 Hz | 4-5 | Lateral acceleration (car sensor) | (raw-51156)/1024 = g; raw rises in LEFT turns. Matches box IMU lat at 1/1013 per count, corr 0.993 (1516 corner drive, +/-0.45 g) |
| 0x190 | 50 Hz | 2 bit 4 | CLUTCH pedal switch | 1 = clutch pedal down. Static test: 0 at idle with foot off the gas; 1 on every clutch press in neutral (3 of 3, both captures); stays 1 through partial engagement in gear, so it flips near the top of pedal travel. (Earlier read as "accelerator released" because both coincide during shifts.) v14+ uses it for clutch-in and the shift log. |
| 0x190 | 50 Hz | 2 bit 6 | Brake switch | 1 = brake on. Confirmed on 4 stops (-0.33 to -0.49 g) and 6 parked presses. Mirrored exactly by 0x205 b2 bit 6, 0x360 b5 bit 3, 0x215 b7 bit 7 |
| 0x080 | ~70 Hz | 2-3 | Steering wheel angle (signed, centred) | b2 bit 7 = sign (1 = right), low 15 bits = magnitude x 360/8192 deg (0.044 deg/count). Locks: +448 deg left, -459 to -463 deg right (= 1.25 turns per side, counted by hand). Centre reads within 1 deg. v14+ logs it as steer_deg (+ = left). |
| 0x080 | ~70 Hz | 0-1 | Steering wheel angle (offset form) | 0.1 deg/count, centre 10,078-10,104 (drifts a few dozen counts), rises turning LEFT. Locks ~14,570 / ~5,490. |
| 0x1A1 | event only | 0-2 | Traction control request (from the radio's settings menu) | See Traction control section |
| 0x211 | 100 Hz | 5 | ABS/ESC status | 0x48 = TC on, 0x00 = TC off (bits 3 and 6). Earlier drives also showed 0x49 (bit 0 = something else) |
| 0x211 | 100 Hz | 4 bit 5 | ABS active | 1 = ABS cycling (0x48 -> 0x68). On for 2 of 2 ABS stops: 1446 Dec 22 (46 -> 3 mph into a left turn, 4.16-4.94 s) and 1506 Dec 22 (62 -> 19 mph straight, -0.8 g, 7.28-7.95 s, wheels dipping one at a time). Off for the matching stop with no wheel dips (1506b, 60 -> 21 mph, -0.78 g, same brake pressure) and for every other drive. |
| 0x211 | 100 Hz | 4 bit 2 | Stability control (ESC) active | 1 = ESC working (0x48 -> 0x4C). Confirmed by the driver Dec 22: understeer set off on purpose with TC off in the menu, and it still braked a wheel and cut the throttle (1451, 14.35-14.45 s). One event so far; details under the ABS notes below. Ignore a single frame on its own (one 0x4C showed up during the 1446 ABS stop). |
| 0x212 | 10 Hz | 4 bit 0 | TC enabled | 1 = on, 0 = off |
| 0x275 | 10 Hz + extra frame on change | 1 (byte 2 = inverse) | Steering-wheel cruise buttons | byte 1 bits: 0x40 up, 0x80 down, 0x02 left, 0x08 right, 0x01 middle (labels by position; 3 presses each, 2110 Dec 3, engine idling, parked). Byte 2 = byte 1 XOR 0xFF (check byte). Byte 0 top 3 bits = rolling counter (0x00-0xE0 step 0x20). Periodic with a counter, so READ ONLY: never transmit it (the real switch pack sends it constantly). |
| 0x433 | 10 Hz | 3 bit 0 | Parking (hand) brake | 1 = applied (assumes it was up at the start of 2057). 6 clean transitions at 3.0, 6.3, 9.7, 12.3, 15.6, 17.9 s; the wheel-pulse counters 0x213/0x217 ticked right after the first release (car settling), consistent with 0 = released. |
| 0x430 | 10 Hz | 0 | Fuel level (filtered) | ~0.5% per count: % ~ 0.48 x raw + 5 vs the fuel-level PID 2F. Steady within a recording. Fill-up test (Dec 8): 16 (0x10) nearly empty, low-fuel light on, engine off -> 197 (0xC5) brim full, PID 2F 99.6%. Matches PID 2F within a few % across 6 recordings at 35-65% (2F itself sloshes). Gallons (receipt-confirmed Dec 10): 10.58 gal pumped over 181 counts = 0.0585 gal/count; anchoring brim full (197) to the 12.4 gal spec gives gallons = 0.0585 x raw + 0.89 (~1.8 gal left at 16 with the low-fuel light on). Same thing as % of 12.4 gal: ~0.47%/count, consistent with the PID 2F fit. (Firmware v32 used the earlier 0.0581 / 0.95 estimate; difference under 1%.) One count ~ 2 miles at 35 mpg, so trip mpg from this byte needs long trips. |
| 0x430 | 10 Hz | 2-3, low 10 bits | Outside air temperature (the cluster's value) | raw / 4 - 60 = C. From the firmware chat (v39): 58 F / 57 F / 34 F against 57 / 57 / 30 F at the nearest airports (Dec 3, Dec 11). |
| 0x428 | 10 Hz | 1 | Battery / system voltage (from the PCM) | /10 = V. From the firmware chat (v40): within 0.13 V of PID 42 (14.3-14.6 V running, Dec 3 + Dec 11) and 12.2 V engine off (Dec 8). |
| 0x280 | 10 Hz | 2 | Fuel injected, running count | 0-254, wraps (255 never sent), ~1/32 ml per count, new value every 100 ms. 0x420 b2 = the same count in 8x steps. From the firmware chat (v41): 0 coasting in gear (fuel cut), ~6/s at idle, 82/s at 73 mph, 138/s at full throttle at 2,900 rpm. v41 uses it for mpg. |
| 0x433 | 10 Hz | 7 bit 0 | Front headlamps on | 1 = on. Matches the public Mk7.5 wiki (0x433 byte 7 0x01 = front headlamps) and the 2057 switch test (signal "A" below). Mirrored by 0x432 byte 7 (0x40 off, 0x80 on). |

## Switches not found on HS-CAN / leads (2057 Dec 3, parked)
- Headlight switch (user: auto -> on -> parking -> off -> back, "I think"). Three bits moved, at six moments:
  - A = 0x433 byte 7 bit 0 (= 0x432 byte 7 0x40 -> 0x80) = front headlamps on (see table). 0 at start, 1 at 19.95 s, 0 at 29.67 s, 1 at 31.47 s.
  - B = 0x433 byte 3 bit 7: 1 at 23.05 s, 0 at 28.27 s, 1 at 33.28 s. Unknown (parking lamps? dash dimming?).
  - States in order: A0B0 (start), A1B0, A1B1, A1B0, A0B0, A1B0, A1B1. Still worth a redo with known timing (one position per ~5 s from OFF, noting which lamps are lit) to name B.
- From the public Mk7.5 wiki, also worth testing on this car: 0x433 byte 0 0x02 = doors open, 0x433 byte 3 0x40 = high beam, 0x265 byte 0 0x40/0x20 = right/left turn signal and byte 4 fog lamps (listed there under MS-CAN; 0x265 never changed on HS-CAN here).
- Most body switches are probably on MS-CAN (pins 3/11) and only partly echoed here.

## Traction control (CONFIRMED: 1447 Dec 3 at ~63 mph + 1507 Dec 3 parked at idle, 6 presses total, UltraGauge on)
The TC setting lives in the radio's menu. The radio's request reaches HS-CAN as 0x1A1, and the ABS module answers in 0x211/0x212. Nothing else on the bus changes at a press (whole-bus bit scan, 1507).
- 0x1A1 = TC request. Event-only: it never appears except at a press (52 IDs normally, 53 with a press). Each press is two frames 23 ms apart, a command then all zeros, byte-for-byte identical on every press:
  - TC OFF: `0C 01 40 00 00 00 00 00`, then `00 00 00 00 00 00 00 00` 23 ms later.
  - TC ON:  `08 02 80 00 00 00 00 00`, then all zeros 23 ms later.
  - No counter or checksum (identical across all 6 presses in 2 recordings).
  - 1507 press times: off 1.927, on 7.439, off 14.383, on 20.831 s.
- 0x211 byte 5: 0x48 -> 0x00 (off) / 0x00 -> 0x48 (on), 60-70 ms after the request (1507: 1.989, 7.509, 14.439, 20.899 s).
- 0x212 byte 4 bit 0: 1 -> 0 / 0 -> 1, ~40-80 ms after 0x211 (1507: 2.079, 7.579, 14.479, 20.979 s).
- Accepted at a standstill (idle, 0 mph) and at 63 mph.
- Not yet seen: whether TC comes back on at each key cycle (record right after start-up), and whether stability control has its own menu option/bit (0x211 bits 3 and 6 always moved together so far).
- "TC off from the box": transmit 0x1A1 `0C 01 40 00 00 00 00 00`, wait 23 ms, send all zeros; confirm by 0x211 b5 = 0x00 within ~300 ms. CAN has no sender address, so the ABS module can't tell the box from the radio. Untested; first try parked with a recording running.
- Trigger idea without the radio: read the cruise buttons (0x275 byte 1) and use a combo the cruise system ignores (e.g. a long hold or a pattern while stopped) to have the box send the TC request.

## Probable (logged only)
- High beams (very likely, driver agrees Dec 24): 0x433 byte 3 bit 6 (0x88 -> 0xC8). On 30.14-37.65 s and 52.47-54.77 s in 1820 Dec 24 (night drive, headlamps on). Matches the public Mk7.5 wiki (0x433 byte 3 0x40 = high beam), and the electrical-load bytes below step up and down with it both times. The driver recalls using them about then.
- Electrical / alternator load: four bytes on three IDs move together at each high beam switch: 0x364 b2 (+4 to +5 counts), 0x2BA b2 (+10 to +15), 0x2BA b3 (+6 to +8), 0x4E3 b5 (inverse, -7 to -8). Battery volts dipped 14.6 -> 14.2 for ~0.2 s at the 52.47 s switch-on. Pairwise correlation 0.92-0.96 over the 1820 drive. Units unknown.
- Rear defrost off (very likely, driver agrees Dec 24): 0x4E3 b6 0x0D -> 0x00 at 66.44 s (1820), with the load bytes above dropping about 2-3x a high beam step. Happened 0.14 s after coolant reached 65 C (149 F). The driver had the rear defrost on and recalls it going off about then, so the coolant timing is probably a coincidence. One event; not known whether 0x0D is a defrost status or a load value that includes it. A parked on/off test would settle it.
- Turn signal (very likely, driver agrees Dec 24; left): 0x432 b7 bit 4 (0x10), blinking 0.2 s on / 0.2 s off (150 per minute, extra frames at each change) from the start of 1820 until 3.46 s, during a left turn from a stop, and it stopped as the wheel came back. The car has LED bulbs that flash fast, which explains the rate. Only the left has been seen, so whether the right uses the same bit is unknown.
- 0x405 is paged by byte 0. Page 0x01 b4-5 = running time counter, 10.0 counts/s. Page 0x02 b5-7 = copy of the 0x4F2 odometer. Pages 0x10-0x12 are printable text, likely the VIN: strip them, like 0x4FF, before sharing a raw recording.
- 0x400 is also paged by byte 0 (0x01-0x24, 36 pages). Nothing on any page changed in 110 s of hard driving (1820), so it is stored data, not live signals.
- Brake pressure: 0x212 b6-7. Exactly 0 with the brake off, rises with braking; corr 0.988 with deceleration over 406 braking samples (up to 0.80 g, 1440 drive). Peak 9,504 at 0.80 g. If 0.01 bar/count, that's ~95 bar, a believable master-cylinder pressure for 0.8 g; units not verified. Deceleration ~ 0.08 g per 1,000 counts. Logged as brkp_212.
- 0x20F b0-1: second pressure-like value, rests at ~29,996 (offset 30,000), up to 38,226 at 0.80 g; corr 0.929 with deceleration. Logged as brkp_20f.
- 0x073 = 3-channel sensor block (yaw/accel cluster), ~1/2048 g per count on the accel channels:
  - b2-3: lateral g, (raw-6003)/~2048 (corr 0.993 with box IMU lat). Duplicate of 0x090 b4-5 at half the resolution.
  - b4-5: forward g, centre ~6000.
  - b0-1: yaw rate, zero ~7203-7211, rises in left turns, flat during the parked steering sweep. Scale ~0.045 deg/s per count from lateral g / speed (1440 drive, corr 0.974); the earlier wheel-speed estimate gave ~0.055 (rear track assumed).
- ABS module "busy": the ABS module (0x768) answers the UltraGauge's functional OBD requests (7DF, Mode 01 and Mode 03) with `03 7F 01 21` / `03 7F 03 21` (negative response, "busy, repeat request") whenever it is actively controlling the brakes, and never otherwise. Seen on all 4 events: ABS (1446, 1506), traction/stability (1451), and a hard straight stop with no ABS flag (1506b, 5.90-7.22 s, while pressure was ~11,100-12,300 and decel ~0.75-0.78 g: probably brake-force distribution to the rears). Only shows while something is sending functional requests, so it's a side indicator, not a broadcast.
- Note: -0.8 g took ~12,300 counts of brake pressure on Dec 22 vs ~9,500 on Dec 1. Units still unverified; cold brakes or a different surface may explain it.
- ABS active (now confirmed, see table) first event, 1446 Dec 22, TC off: on 4.16-4.94 s while braking hard into a left turn (46 -> 3 mph, -0.57 g braking with +0.5 g lateral, the inside rear wheel briefly slower than the inside front). Off for all ~8,400 frames of the 1440 drive. In exactly the same window the ABS module (0x768 = reply ID for 0x760) answered 23 of the UltraGauge's functional OBD requests with `03 7F 01 21` (negative response, "busy, repeat request"); it never answers them otherwise. One frame also showed 0x4C (bit 2).
- Stability control (ESC) intervention (CONFIRMED Dec 22): 0x211 byte 4 bit 2 (0x48 -> 0x4C). Seen once (1451 Dec 22, TC switched off in the menu): on 14.35-14.45 s during full-throttle power understeer in 2nd, right turn at ~0.7 g, 34 mph, steering held at ~-96 deg. The inside front wheel spun up first (FR 32 -> 40 mph while FL stayed ~33). At the flag: brake pressure appeared in 0x212 b6-7 (80 -> 32 -> 24 -> 16 -> 8) with the brake pedal NOT pressed (system braking), and the throttle plate dropped 78% -> 20-30% and stayed there for ~0.5 s while the pedal was back at 84-100% (torque cut). The ABS module again answered the UltraGauge with `03 7F 01 21` "busy" in the same window (3 frames, 14.37-14.45 s). So with TC "off" stability control still acts. Bit 5 = ABS, bit 2 = stability control (both confirmed Dec 22, see table). Bit 2 rests on this one event, which the driver set off on purpose with TC off. Driver report: with TC off the car spins a wheel in a straight line all day without a cut, but a wet corner with understeer and one-wheel (open diff) spin gets a power cut anyway. That fits TC off disabling the straight-line traction control while ESC (yaw control) stays on, so bit 2 is ESC, not traction control. Still unknown: which bit, if any, shows traction control working. Straight-line half of the test, 1820 Dec 24, TC off: both front wheels ran ~4 mph faster than the rears on the 1-2 shift (32 vs 28 mph, 6.18 s, wheel straight) and 0x211 b4 stayed 0x48, as expected. Still to do: the same with TC on (see which bit fires). The box's balance_pct peaked at +25% (understeer) here, right at BAL_LIMIT (25%, needs 0.3 s), so the corner event reported 0%.
- 0x091 b4-5 (= 0x215 b4-5): second yaw rate (ESC). Flat during the parked lock-to-lock sweep, so NOT steering. Zero ~32,509-32,550, ~0.0104 deg/s per count (corr 0.974, same reference). Logged as yaw2_raw.
- 0x217 and 0x213: wheel-pulse counters (low bits ticked when the parked car settled after the hand brake was released, 2057).
- 0x240 b0 and b2: move only while steering (parked); likely EPAS assist/torque/current.
- 0x420 b4 bit 0: roughly inverse of the clutch bit but lags; not used.
- 0x200 b0-1 / 2-3 / 4-5: torque values, offset 10000. Firmware chat (v39): b4-5 - 10000 = engine torque, probably lb-ft; -14 = fuel cut while coasting.
- 0x4F2 b0-2: odometer, km (firmware chat, v39: counts up at the right pace in three recordings). Probable.
- 0x433 b1-2: raw outside-air sensor, same scale as 0x430 b2-3; climbs while parked with a hot engine (62 F at a 57 F stop), the cluster's value doesn't (firmware chat, v39).
- 0x231 byte 1 changes with gear (~203/128/95/75 in 2nd-5th); not decoded.

## Copies of known signals (other modules echoing)
- Speed: 0x20E b0-1, 0x20F b2-3, 0x215 b0-1, 0x216 b0-1 and b2-3.
- Pedal-like: 0x201 b6-7, 0x205 b6-7, 0x268 b2-5 (maybe driver-demand torque).
- Load-like: 0x205 b0-1.

## Not in the broadcast (checked against UltraGauge PID replies, 1440 drive)
- Ignition advance (PID 0E): best broadcast match only corr 0.74. Poll only.
- Battery voltage: now found in the broadcast (0x428 b1 / 10, see table). PID 42 notes: with the UltraGauge on, PID 42 only arrives every ~5.1 s (it polls volts least often), so a 2 s stale limit makes volts blink (seen in v24, 1447 Dec 2).
- Fuel trims (06/07): no reference available yet (UltraGauge doesn't poll them).

## Not attributed yet (leads)
- 0x430 b1: also fuel-related, probably the raw (unfiltered) sender: 23 near empty, 251 full, and it moves a lot while driving (230 -> 195 in the 4.5-min 1440 drive, far faster than fuel is used). Not linear with b0 (b1 110-115 at b0 ~89-98).
- Low-fuel warning light: was on at the end of the "empty" recording (1450, engine off), but no bit on HS-CAN changed with it. The cluster probably decides it from 0x430 b0 itself (~16 counts), or it's on MS-CAN.
- 0x433 b6 rose 5 -> 78 during the 1440 drive (and resets?). Trip/fuel-used counter candidate.
- 0x205 b2-3 moves with braking but doesn't track deceleration (corr 0.10).
- 0x201 b2-3, 0x420 b1, 0x090 b0-3, 0x428 b0, 0x4E3 b5: vary, no match yet (0x4E3 b5: see electrical load; the earlier "bit 5 tracks rpm above ~1,050" was probably that).
- 0x4FF (1 Hz): multiplexed ASCII text pages (bytes are printable characters such as digits and capital letters). Likely VIN, calibration or part-number strings. Strip it from any raw recording before sharing publicly.
- Counters/checksums, not data: 0x080 b6, 0x090 b0 high nibble, 0x190 b5, 0x211 b7, 0x20E b2, 0x275 b0 top 3 bits.
- Never changed in any capture: 0x023, 04A, 04B, 265, 2C1, 2C3, 340, 453, 454, 455, 4F1, 5E2 (0x460 nearly static; 0x4F2 changes slowly = odometer). Likely event/status frames for things not exercised. (0x432 does change: headlamps.)

## Not this
- 0x0FD is pedal, not throttle plate.
- 0x190 b2 bit 4 is the clutch, not "accelerator released".
- 0x091 b4-5 is not steering.
- 0x364 b1 is MAP, not load.

## Gear constants (rpm per mph)
1st 240, 2nd 122, 3rd 76, 4th 56, 5th 45.

## Only via OBD polling (needs Transmit)
Ignition advance (PID 0E), module voltage (42), STFT/LTFT (06/07), MIL status, DTCs, module scan.

## Public sources checked (web search, Dec 3 2026)
- Already public and matching: 0x201 bytes 0-1 RPM and 0x420 byte 0 coolant -40 (Fiesta Mk7.5 wiki, github.com/fereste/tablero/wiki/Ford-Fiesta-CAN-bus-description; its speed formula is a rougher split-byte version of our 0x201 bytes 4-5 /100); 0x4B0 wheel speeds (raw-10000)/100 km/h (widely known across Fords/Mazdas); 0x433 byte 7 0x01 headlamps (same wiki). A Fiesta Mk7 sheet (linked from github.com/iDoka/awesome-automotive-can-id) has raw frames only, no decoding. The 2011-14 Mustang has steering angle on 0x080 too (different scaling).
- Not found in any free public source checked: TC request/status (0x1A1, 0x211 b5, 0x212 b4), cruise buttons (0x275), hand brake (0x433 b3 bit 0), clutch/brake switches (0x190), PCM gear (0x231), pedal (0x0FD), MAP (0x364), load/throttle/IAT (0x424), car accelerometer (0x090), yaw block (0x073), brake pressure (0x212 b6-7), and the rev-hang behaviour. Paid databases (Racelogic, AiM) not checked.
- Likely audience if published (GitHub repo + DBC, PR to the awesome-automotive-can-id list, FiestaST.net post): Fiesta ST track-day loggers (RaceChrono, RaceCapture, AiM), people wanting TC off without the radio menu, possibly Focus Mk3 owners. ST compatibility unverified.

## UltraGauge coexistence (v22, 1440/1451)
- The box yields completely while the UltraGauge is active: 7,091 UltraGauge requests, 7,090 answered (and 416/416). The UltraGauge polls 00, 03, 05, 0B, 0C, 0D, 0E, 0F, 2F, 42, 45 at ~26 requests/s.
- Consequence: STFT/LTFT are blank in v22 logs whenever the UltraGauge is plugged in (it never asks for 06/07); advance and volts come for free from its replies.
- Timing: the UltraGauge waits 17.2 ms minimum (median 19.5) after each PCM reply before its next request. PCM reply time median 10.9 ms, p95 22 ms, p99 30 ms. So a box request sent right after an UltraGauge reply is usually answered before the UltraGauge asks again; a collision costs the UltraGauge one retry (it tries each PID 3x ~30 ms apart). A low-rate "slot-in" (~1 request/s for 06/07) would be nearly invisible, but not zero-impact.

## Box IMU vs car sensors
- Old firmware (1459 + 1516): IMU lon = -0.91 x car forward accel (sign reversed, ~10% low); IMU lat matched the car within ~1%. The box is pitched ~25 deg on a rear-sloping lower-dash panel above the OBD port, facing backwards.
- v13+: G-meter, launch trigger and CSV lon_g/lat_g use 0x090; the box IMU is the fallback (0x090 stale > 500 ms) and auto-levels from a 2 s standstill average.
- v22 check (1440): imu_lon = 1.09 x car forward (sign now right, corr 0.97). imu_lat = -1.02 x acc_car_lat: the leveled IMU's lateral sign is OPPOSITE to the car-sensor lateral column, so a fallback to the IMU would flip lateral g. Fixed in firmware v24 (config migration flips flipZ, which only affects lateral).

## Shutdown order (key run -> accessory, 1724/1727)
- Within ~0.5 s: ABS/chassis (0x4B0, 0x20E/20F/211/212/213/215/216/217), EPAS (0x080, 0x240), RCM sensor (0x073, 0x090), 0x2C3, 0x265, 0x453/455, 0x5E2.
- ~1.5 s: 0x091, 0x023, 0x04A/04B, 0x340, 0x454, 0x460.
- ~2.5-3 s: 0x190, 0x4E3, 0x275, 0x2C1, 0x400/405, 0x430/432/433, 0x4F2.
- PCM frames (0x201, 0x231, 0x0FD, 0x200, 0x205, 0x268, 0x360, 0x420, 0x424) still running 10+ s later in accessory, at the end of both captures. How long they last after full key-off is not yet captured.

## Capture quality
- 1724 and 1727 captures are complete: every 100 Hz ID at 99-100 frames every second, longest gap between frames 13 ms. Average ~1,800-1,900 frames/s.
- v22 .rec recordings (1440: 271 s, 545k frames; 1451: 15.6 s): every 100 Hz ID at 100.0 Hz, longest gap 16 ms, ~2,010 frames/s; decoded rows every 200 ms (max 266 ms). No loss while writing SD.

- v42 .rec (1820 Dec 24: 110 s, 221k frames): first recording with lost frames, ~4 per 100 Hz ID (~0.04 %) in five short gaps (20-40 ms) at 7.12, 13.17, 53.24, 59.81 and 67.32 s. Each came 0.8-1.0 s after the PCM reported a new gear, which is when the firmware appends the finished shift to shifts.csv. Likely cause: that SD write stalls the loop longer than the CAN queue (~95 ms) can hold.

## v22 .rec format (as parsed)
- "ESPOBDR1", uint32 LE header length, text header (fw, start_unix, can_mode, log_hz, time_unit_us=10, columns, settings JSON).
- Records: 0x01 CAN = int32 LE time (10 us units) + uint16 LE ID + uint8 DLC + data; 0x10 decoded row = int32 time + uint16 length + CSV text; 0x12 event = int32 time + uint16 length + text ("start"/"stop"); 0x13 sync = int32 time + 8 bytes. Frames before "start" have negative times (pre-roll).

## Behaviour notes
- Rev hang (first seen in the 11-30 launch): during clutch-in the ECU holds the throttle at ~16-18% (idle ~12%) with pedal at 0; 1-2 shift fell ~1,500 rpm/s (6,520 to 4,577 in 1.3 s).
- Rev hang, measured shift by shift (v22 1440 drive, 16 clutch-ins while moving):
  - Foot off, clutch in: throttle plate median 14.9-16.9% vs 11.8% at idle and 14.1% coasting in gear; MAP 19-28 kPa.
  - RPM falls 500-1,500 rpm/s (faster from high rpm), then STOPS FALLING and holds, sometimes rising slightly with the pedal at 0, at ~5-10% (~150-250 rpm) above the NEXT-HIGHER gear's rpm for the road speed. Examples: 3->4 at 53 mph held 3,217-3,242 (4th = 2,973); 2->3 at 30 mph held ~2,515-2,532 (3rd = 2,293); 3->4 at 45 mph dipped to 2,632 then rose to 2,710 (4th = 2,515); 4->5 at 59-60 mph held ~2,820-2,870 (5th = 2,673-2,686). A clutch press in 4th that went back into 4th still settled near 5th's rpm (~2,530 vs 2,414), so the hold assumes an upshift.
  - Shifts where the driver waited (0.9-1.5 s clutch-in) engaged within ~50-150 rpm of target. The quick 0.86 s 1->2 at 19 mph engaged at 3,138 rpm vs 2,392 target (~750 high) because the drop wasn't finished.
  - Clutch held while braking to a stop: no hold; rpm decayed normally to ~805 idle at 11.8% throttle.
- Pedal vs throttle (1451, 4th/5th at 70-85 mph): MAP reaches atmospheric (97 kPa) ~0.3 s after the pedal starts moving; the plate reads only 52% when MAP is already atmospheric, then creeps to 85% as rpm rises with no MAP change. Tip-out closes in ~0.2 s. No DBW lag at highway speed.
- Rev hang, cold engine (1820 Dec 24, coolant 129-147 F, 26 F outside), pedal at 0 with the clutch in:
  - Skip shift 3->5 at 57 mph, clutch in 2.1 s: rpm fell 4,314 -> 3,425 in 0.75 s, then only drifted 3,433 -> 3,237 over the next 1.2 s with the throttle held at 16-17 %. 4th at that speed is ~3,130 and 5th is ~2,500. So the hold aims at the next gear up even when the driver skips it, and 5th had to be pulled down ~740 rpm by the clutch.
  - Fast 1->2 (0.74 s, 27 mph) and 2->3 (0.86 s, 54 mph) let the clutch out at ~4,800 and ~5,060 rpm against targets of ~3,300 and ~4,065: the drop (~1,400-1,800 rpm/s) wasn't finished. The 1->2 broke the front tyres loose.
  - Downshifts with a blip (5->4, 4->3, 5->4, 4->3) came out within ~100 rpm of target.
