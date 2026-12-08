# HW4: Wii Remote gyro turret

Turn a Wii Remote in your hand and a servo turret with a laser turns the same way. The remote talks to an ESP32 over Bluetooth; its MotionPlus gyro gives the turning speed.

- Code: [`turret_simple/turret_simple.ino`](turret_simple/turret_simple.ino)
- Video: [`video/turret_demo.mp4`](video/turret_demo.mp4) (49 s)
- Brief note (design, timing budget, tests, known issues): [`NOTE.md`](NOTE.md)
- Description (LT): [`description.md`](description.md)
- Protocol sources (WiiBrew): [`references/`](references/README.md)

## Parts list

| Name | Qty | Part |
|---|---|---|
| U1 | 1 | ESP32 board, LilyGO TTGO T8 V1.7 |
| SERVO1 | 1 | Servo SG90, 180° (pan) |
| LASER1 | 1 | Laser module KY-008 |
| – | 1 | Wii Remote with MotionPlus |
| S1 | 1 | BOOT button (on the board) |
| LED1 | 1 | Green LED (on the board) |
| – | 5 | Jumper wires |
| – | 1 | USB cable (power + serial) |

## Wiring / schematic

```
                 ESP32 (TTGO T8)
               ┌─────────────────┐
  servo orange ┤ GPIO25          │
  servo red    ┤ 5V              │
  servo brown  ┤ GND             │
  laser S      ┤ GPIO22          │
  laser −      ┤ GND (2nd pin)   │
               │ GPIO0  ── BOOT button ── GND   (on board)
               │ GPIO21 ── green LED            (on board)
               └─────────────────┘
  Wii Remote ))) Bluetooth ))) ESP32
```

| Part | Pin | Wiring |
|---|---|---|
| Servo | GPIO25 | signal (orange); red → 5V, brown → GND |
| Laser | GPIO22 | S → GPIO22, − → another GND pin; middle pin not used |
| Button | GPIO0 | BOOT button on the board, pressed = LOW |
| LED | GPIO21 | green LED on the board |

All wires go straight onto the ESP32 pins, no breadboard (its GND contact was unreliable).

## Build steps

1. Board package: **esp32 by Espressif**, core 3.x (tested 3.3.7). Board **ESP32 Dev Module**. Not the Bluepad32 core: it lacks `esp_bt.h`.
2. Library: install **ESP32Wiimote 2.0.0** (andremmfaria) from the Library Manager, then apply our patch inside its folder:
   ```
   cd ~/Arduino/libraries/ESP32Wiimote
   git apply <repo>/lib_patches/ESP32Wiimote-2.0.0.patch
   ```
   The patch adds `tinyWiimoteSetExtensionAutoInit(false)` (the library would otherwise switch the gyro off) and accepts newer "-TR" remotes.
3. Compile and upload:
   ```
   arduino-cli compile --fqbn esp32:esp32:esp32 turret_simple
   arduino-cli upload  --fqbn esp32:esp32:esp32 -p COM4 turret_simple
   ```
4. Serial monitor at 115200 baud. Press SYNC (or 1+2) on the remote; green LED on = connected.

| Control | Does |
|---|---|
| Turn the remote left / right | turret turns the same way |
| B (trigger) | laser on while held |
| A | back to the middle (90°) |
| BOOT (board) | pause / unpause (green LED blinks) |

## Timer config

| Timer | Set up | Job |
|---|---|---|
| Hardware timer | `timerBegin(1000000)` = counts µs; `timerAlarm(timer, 20000, true, 0)` = interrupt every 20 ms, auto-reload | sets `tick` for the 20 ms control step |
| LEDC PWM | `ledcAttach(25, 50, 16)` = 50 Hz, 16-bit: 20 ms split into 65536 steps; duty = pulse µs / 20000 × 65536 (90° = 1450 µs = 4751) | servo pulse, made in hardware |

## ISR roles

| ISR | Trigger | Does |
|---|---|---|
| `onTimer` | hardware timer, every 20 ms | `tick = true` |
| `onButton` | BOOT button, falling edge | flips `paused`; ignores presses within 200 ms (bounce) |

ISRs only set `volatile` flags (`tick`, `paused`, `lastPress`) and live in IRAM (`IRAM_ATTR`). Bluetooth, decoding, the maths and the servo update run in `loop()`.

## EEPROM layout

Not used. There is nothing worth keeping across a power cycle: the gyro zero was measured once and is a constant in the code, and the turret always starts in the middle.
