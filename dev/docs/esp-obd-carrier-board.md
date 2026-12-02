# ESP-OBD carrier board (XIAO ESP32-C5) — pin map summary, Nov 2026

Full doc: https://claude.ai/artifact/XvTQCnLkti44dkg4SDtJXY

2-layer carrier, socketed XIAO ESP32-C5, hand-solderable parts (SOIC+), Pololu D36V28F5 plug-in buck.

## XIAO pins
- D0 GPIO1: HS-CAN TXD (10k pull-up)
- D1 GPIO0: MS-CAN RXD
- D2 GPIO25: MS-CAN TXD (10k pull-up; strapping pin)
- D3 GPIO7: SD CS (10k pull-up; strapping pin, must not float)
- D4 GPIO23 / D5 GPIO24: I2C SDA/SCL (IMU, TCA9534 @0x20)
- D6 GPIO11: LED data -> SN74AHCT125 (UART0 TX boot chatter blocked by /OE)
- D7 GPIO12: HS-CAN RXD
- D8/D9/D10 GPIO8/9/10: SD SCK/MISO/MOSI
- 5V via SS14 Schottky; 3V3 feeds IMU, SD, expander, transceiver VIO

## TCA9534
P0/P1 HS EN/nSTB, P2/P3 MS EN/nSTB, P4 AHCT125 /OE, P5 spare, P6 status LED, P7 button

## Key design
- 2x TCAN1043A-Q1 (SOIC-14): power up in standby (transmitter off); INH diode-OR -> Pololu EN (4.7k to GND, 10k from INH) so bus wake powers the board, transceiver sleep powers it off (~0.1-0.3 mA parked)
- Firmware: standby -> normal (TXD recessive) -> silent within 4 min (SWE timer); EN high to poll; nSTB low + EN high = go-to-sleep
- Open: GPS only via I2C (no pins left); no direct 12V ADC (use PID 0x42); XIAO C5 rated 0-85 C
