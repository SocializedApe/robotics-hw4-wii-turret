Problema:
Norime valdyti bokštelį (servo + lazeris) Wii pulteliu: sukame pultelį ranka į kairę ar dešinę, ir bokštelis sukasi kartu. B mygtukas įjungia lazerį, A grąžina bokštelį į vidurį.

Video: [`video/turret_demo.mp4`](video/turret_demo.mp4) (49 s).

Dizainas:
- Wii pultelis per Bluetooth siunčia ESP32 apie 100 paketų per sekundę: mygtukus ir giroskopo (MotionPlus) duomenis.
- Biblioteka `ESP32Wiimote` daro tik ryšį; giroskopą patys įjungiame ir patys išskaitome jo greitį.
- Giroskopas duoda sukimosi greitį, ne kampą: kas 20 ms kampas += greitis × 0,02 s.
- Servo impulsą (50 Hz, 500–2400 µs) daro ESP32 aparatinis PWM (LEDC).
- 2 interrupt: timeris kas 20 ms (`tick`) ir BOOT mygtukas (pauzė). Jie tik nustato žymes, darbas vyksta `loop()`.

Dalys:
## Components

| Name | Quantity | Component |
| ---- | -------- | --------- |
| U1 | 1 | ESP32 (LilyGO TTGO T8 V1.7) |
| SERVO1 | 1 | Servo SG90, 180° (pan) |
| LASER1 | 1 | Lazerio modulis KY-008 |
| – | 1 | Wii Remote su MotionPlus |
| S1 | 1 | BOOT mygtukas (yra ant plokštės) |
| LED1 | 1 | Žalias LED (yra ant plokštės) |

Schema:

```
GPIO25 ── servo signalas (oranžinis)
5V ── servo raudonas laidas
GND ── servo rudas laidas
GPIO22 ── lazerio S
GND (kitas GND pinas) ── lazerio minusas (vidurinis pinas nenaudojamas)
GPIO0 ── BOOT mygtukas ── GND (ant plokštės)
GPIO21 ── žalias LED (ant plokštės)
Wii Remote ── Bluetooth ── ESP32
```

Laidai jungiami tiesiai prie ESP32 pinų, be maketinės plokštės (breadboard): per ją GND kontaktas buvo blogas.

Valdymas:
- Sukti pultelį į kairę / dešinę: bokštelis sukasi kartu
- B (gaidukas): lazeris, kol laikai
- A: grįžti į vidurį (90°)
- BOOT: pauzė (žalias LED greitai mirksi)
- Žalias LED šviečia: pultelis prisijungęs
- Prisijungti: SYNC arba 1+2 ant pultelio

Kas veikia/neveikia.
Veikia: Bluetooth ryšys, giroskopo įjungimas ir skaitymas, bokštelis seka pultelio sukimą, B lazeris, A vidurys, BOOT pauzė (žr. video).
Servo atskirai patikrintas žingsniais (vidurys, ±20°, ±40°, ±60°), lazeris atskirai patikrintas mirksėjimu.
Rasta ir sutvarkyta: servo nejudėjo, o lazeris kartais neįsijungdavo, nes ESP32 GND pinas blogai lietė maketinę plokštę. Dabar GND imamas tiesiai nuo pino.
Neveikia / nėra: tilt (antra ašis). Nupirktas JOY-IT COM-Motor05 (FS90R) yra nuolatinio sukimosi servo, o ne kampo, todėl tilt nedarėme.

Pagerinimas.
Antra ašis (tilt) su antru 180° servo.
Laidai lengvai atsijungia judant; reikia juos prilituoti ar priklijuoti.
EEPROM nenaudojamas: nėra ką saugoti, nes giroskopo nulis išmatuotas vieną kartą ir įrašytas į kodą, o kampas po įjungimo visada pradedamas nuo vidurio.
