ESP-OBD
=======

A small box that plugs into a Ford Fiesta's OBD port and turns your phone into a gauge cluster. It also drives
an LED strip along the bottom of the windshield as a rev light with gear dots and a shift flash.

The .bin in this release is the box's firmware, for updating over WiFi.
Gauge page: https://veedeess.github.io/esp-obd/
Latest release: https://github.com/veedeess/esp-obd/releases/latest


IMPORTANT: placeholder password and PIN
---------------------------------------
Release builds have a placeholder hotspot password (your-password) and Bluetooth PIN (000000). Flashing this
.bin changes your box to those. To keep your own, build the firmware yourself with AP_PASS and BLE_PIN set
(see "Building from source" at the end). After a PIN change, forget ESP-OBD in the phone's Bluetooth settings
and pair again.


Getting started
---------------
1. Plug the box into the OBD port under the dash. It powers itself from the car and wakes up when the car does.
2. On your phone, open the gauge page in a browser with Web Bluetooth (Chrome on Android) and add it to the
   home screen.
3. Turn the key, open the page, tap Connect and pick ESP-OBD.
4. The first time, the phone asks for the box's Bluetooth PIN (000000 in release builds).


Updating the firmware
---------------------
1. On the gauge page: Setup > Files & firmware > Switch box to WiFi.
2. Join the box's WiFi (ESP-OBD), then tap "Go to 192.168.4.1".
3. Firmware update: choose the .bin, upload, and wait for the restart. The box goes back to Bluetooth by itself.


Using it
--------
Gauges    Live gauges in three looks (8-bit, Analog, Retro VFD). Swipe sideways to switch. The traction
          control on/off button and the fuel line live here too.
G-meter   Cornering and braking forces with peaks, understeer / oversteer balance, live speed of each wheel,
          0-60 and roll-on times, 60-0 stops, your last corner and last shift.
Drives    Your last drives, with mpg, outside temperature and cornering. Releasing the hand brake starts a
          drive, pulling it ends one.
Setup     Recording, Files & firmware, Car connection, Gauge look & shift light, Car setup (gears, tires,
          motion sensor, traction control, fuel), Check engine & modules, Bench & system. Tap ? next to a setting
          for an explanation.

The Strip button at the top turns the windshield LEDs on or off.


What's on the screen
--------------------
- Gauges: rpm, speed, gear, coolant, intake air, battery volts, ignition advance, throttle, manifold vacuum,
  brake pressure, fuel (% and gallons), mpg (right now and this drive), and outside temperature.
- Warnings are always words, never just a color: CHECK, BRAKE, SHIFT, UPSHIFT, TC OFF, ESC, ABS,
  LOW FUEL, LOW VOLTS, LOW TIRE.
- ESC / ABS show for a moment when the car's own stability / traction control or ABS steps in.
- LOW VOLTS means the alternator isn't charging (engine running) or the battery is low (engine off).
  Setup > Bench & system > System info shows the battery voltage at the last engine start.
- LOW TIRE (with FL, FR, RL or RR) means one wheel has started turning faster than its neighbor, as a soft
  tire does. It is not a pressure reading and can't see all four tires losing air together. Set the
  pressures, tap "Tires are set" (twice) in Setup > Car setup > Tires, and it learns your tires in about
  5 minutes of steady driving. Do that after every tire change.
- Tire size: pick 185/60R15 or 195/60R15 in the same place to correct the speed, miles and mpg shown.
- Air-fuel ratio: System info says whether your engine computer can report it. The box asks once, with
  Transmit on, the engine running and no other scan tool plugged in.
- Fuel line: gallons left, mpg for this tank (after about 20 miles) and miles of range. If you top off less
  than about a gallon, tap "I filled up" in Setup > Car setup > Fuel (twice).
- MPG comes from the engine computer's own count of the fuel it injects, corrected against the fuel gauge,
  so it gets better over the first tanks.
- Balance (G-meter tab) says whether the car turns less (understeer) or more (oversteer) than the steering
  wheel asks for. It learns the car's normal steering by itself in gentle curves.
- Windshield strip: the rev needle moves across the strip with rpm, colored dots show where each gear will
  land, and the whole strip flashes red at your shift rpm. It dims automatically at night.
- Upshift reminder: cruise too long in a gear when the next one up would still be above 2,200 rpm, and the
  needle and the next gear's dot blink together (UPSHIFT on the phone). Settings in Setup > Gauge look &
  shift light.


Troubleshooting
---------------
The page didn't change after an update.
  Close it and open it again. It updates itself on the second open.

Connect fails or keeps asking for the PIN.
  Forget ESP-OBD in the phone's Bluetooth settings and pair again. After a firmware update with a different
  PIN, you always have to do this.

Ignition advance says NO TX.
  Advance and fuel trims have to be asked for. Turn on Transmit in Setup > Car connection. The box stays
  quiet while another OBD tool is talking to the car.

Traction control button says "not accepted".
  It needs Transmit on. Right after starting the car, give it several seconds before trying.

The strip is dark.
  Check the Strip button. The box sleeps about two minutes after the engine stops and wakes up with the car.


Building from source
--------------------
See dev/README.md in the repo: https://github.com/veedeess/esp-obd/tree/main/dev
