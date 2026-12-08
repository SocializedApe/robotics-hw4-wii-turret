# References: Wii Remote + MotionPlus protocol

Downloaded 6 December 2026. **Nintendo never published an official datasheet for the Wii Remote.**
Everything below is community reverse-engineering from the WiiBrew wiki: people recorded the
Bluetooth traffic between a Wii and its remotes. These files are the raw wiki text (MediaWiki
markup), saved so we have them offline.

| File | Source | What we use from it |
|---|---|---|
| `wiibrew_Wiimote.wiki.txt` | https://wiibrew.org/wiki/Wiimote | Bluetooth, HID, reports, memory writes, buttons |
| `wiibrew_Wiimote_Extension_Controllers_Wii_Motion_Plus.wiki.txt` | https://wiibrew.org/wiki/Wiimote/Extension_Controllers/Wii_Motion_Plus | waking the gyro, 6-byte data layout, scale |
| `wiibrew_Wiimote_Extension_Controllers.wiki.txt` | https://wiibrew.org/wiki/Wiimote/Extension_Controllers | extension port, the 0xA400F0 = 0x55 init |

## Where each fact in our code comes from

| In our code | Meaning | Where (file : line) |
|---|---|---|
| Bluetooth Classic, inquiry, pairing (PIN) not required for older remotes | how the remote connects | `wiibrew_Wiimote` : 59 (Bluetooth Communication), 66 (Pairing) |
| L2CAP PSM 0x11 / 0x13, `A1` / `A2` prefixes | control + data channels, HID | `wiibrew_Wiimote` : 118 (HID Interface), 219, 229 |
| `tinyWiimoteWriteMemory(0x04, …)` = report 0x16 | write into the remote's registers | `wiibrew_Wiimote` : 412 (Memory and Registers) |
| `tinyWiimoteSetReportingMode(0x35, true)` = report 0x12 | ask for data, continuously | `wiibrew_Wiimote` : 322 (Data Reporting) |
| report 0x35 layout (buttons, accel, 16 ext. bytes) | the packet we decode | `wiibrew_Wiimote` : 376 |
| `BTN_B 0x0004`, `BTN_A 0x0008` | button bits | `wiibrew_Wiimote` : 694 (Buttons) |
| `0xA400F0 = 0x55` | reset / init the extension port | `wiibrew_Wiimote_Extension_Controllers` : 34 |
| `0xA600F0 = 0x55`, `0xA600FE = 0x04` | wake the MotionPlus, gyro-only mode; it then moves from 0xA6 to 0xA4 | `wiibrew_…Wii_Motion_Plus` : 2 |
| `yaw = E0 \| (E3 & 0xFC) << 6`, slow flags, `E5 & 0x03 == 2` | 6-byte gyro data format | `wiibrew_…Wii_Motion_Plus` : 121 (Data Format) |
| `GYRO_SCALE 13.768` | 8192 units = 595 °/s → 8192 / 595 | `wiibrew_…Wii_Motion_Plus` : 167 |
| `FAST_RANGE 4.545` | fast mode is 2000/440 times coarser | `wiibrew_…Wii_Motion_Plus` : 169 |
| `ZERO_YAW 7901`, `ZERO_PITCH 7975` | gyro reading when still | **measured on our own remote**, not from any source |

## Other sources (online only)

- ESP32Wiimote library (the Bluetooth part we use): https://github.com/andremmfaria/ESP32Wiimote
- Gyro chips in the MotionPlus are reported as an InvenSense IDG-600 (pitch/roll) and an Epson Toyocom X3500W (yaw).
  InvenSense's own link to the IDG-650 sheet (https://www.cdiweb.com/datasheets/invensense/eb_idg650_00_02.pdf) is dead.
  The IDG-600 is only available as a 2-page 2008 product brief on datasheet aggregator sites,
  e.g. https://datasheetspdf.com/pdf/685825/InvenSense/IDG-600/1. It has no protocol information, so it isn't saved here.

WiiBrew content is user-contributed; it's well established and matches what our code measures
(our gyro zero ≈ 7900–8000, close to the 8192 midpoint the page describes).
