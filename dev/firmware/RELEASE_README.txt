ESP-OBD firmware release
========================

ESP-OBD is an OBD/CAN box for a US Ford Fiesta 1.6: XIAO ESP32-C3, SN65HVD230 on HS-CAN, LSM6DS3, SD card
and an 80-LED WS2812B windshield strip. The phone gauge page is https://veedeess.github.io/esp-obd/

The .bin in this release is the compiled firmware for updating over WiFi (OTA). It was built automatically
from dev/firmware/ESP-OBD/ in this repo.

IMPORTANT: placeholder secrets
------------------------------
The repo is public, so this build has placeholder values:
  hotspot password   your-password
  Bluetooth PIN      000000
Flashing it changes the box's hotspot password and Bluetooth PIN to these. To use your own, open
dev/firmware/ESP-OBD/ESP-OBD.ino in the Arduino IDE, set AP_PASS and BLE_PIN near the top, and build it
yourself (Sketch > Export Compiled Binary). After a PIN change, forget the box in the phone's Bluetooth
settings and pair again.

How to flash it
---------------
1. On the gauge page: Setup > Files & firmware > Switch box to WiFi.
2. Join the box's WiFi (ESP-OBD), then tap "Go to 192.168.4.1".
3. Firmware update: choose the .bin, upload, wait for the restart (the box goes back to Bluetooth mode).

Building it yourself
--------------------
Board package: esp32 by Espressif 3.3.12, board XIAO_ESP32C3, Partition Scheme "Minimal SPIFFS".
Libraries (Library Manager): NimBLE-Arduino by h2zero 2.6.0, Adafruit NeoPixel by Adafruit 1.15.5.
More in dev/HANDOFF.md.
