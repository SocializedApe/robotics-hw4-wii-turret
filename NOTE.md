# HW4 brief note: Wii Remote gyro turret

## Design
A Wii Remote with MotionPlus connects to an ESP32 over Bluetooth Classic (HID over L2CAP). The ESP32Wiimote library only makes the link; we switch the gyro on ourselves (writes `0xA400F0 = 0x55`, `0xA600F0 = 0x55`, `0xA600FE = 0x04`, then report `0x35`: buttons + 6 gyro bytes, 100 per second) and decode the 14-bit yaw speed from each packet.
The gyro gives turning speed, not angle. Every 20 ms (timer interrupt): speed = (raw − 7901) / 13.768 °/s (× 4.545 in the fast range), under 1.5 °/s counts as 0, smoothed 0.7 old / 0.3 new, then angle += speed × 0.02 s, kept within 0–180°. The angle becomes a 500–2400 µs pulse from the LEDC hardware PWM, so Bluetooth load can't disturb it. B drives the laser, A re-centres, the BOOT interrupt pauses. If packets stop for 0.5 s the code asks again; if the gyro stops for 2 s it switches it on again.

## Timing budget

| Thing | Time |
|---|---|
| Control step (timer interrupt) | 20 ms |
| Remote packet | ≈ 10 ms (100 per second) |
| Servo frame / pulse 0° · 90° · 180° | 20 ms / 0.5 · 1.45 · 2.4 ms |
| Servo duty step | ≈ 0.3 µs ≈ 0.03° |
| Gyro switch-on after connect | 4 steps × 300 ms ≈ 1 s |
| Gyro data counted as stale after | 100 ms |
| Button debounce | 200 ms |

## Test / accuracy results

| Test | Result |
|---|---|
| Servo step test (middle, ±20°, ±40°, ±60°) | OK, clean steps both ways |
| Laser blink test on GPIO22 | OK |
| Turret follows the remote, B laser, A middle, BOOT pause | OK (video) |
| Gyro zero, remote lying still | 7901 raw (WiiBrew nominal 8192) |
| Accuracy | One duty step ≈ 0.03°; in practice limited by the SG90 (datasheet dead band 10 µs ≈ 1°) |

## Known issues
- When the turret moves, the wire contacts sometimes slip off.
- The construction is weak: the laser is taped onto the servo arm.
