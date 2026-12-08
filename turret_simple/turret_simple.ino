// Wii Remote --Bluetooth--> ESP32 --pulses--> servo + laser
//
// Turn the remote = turret turns the same way (MotionPlus gyro)
// B = laser while held, A = back to the middle, BOOT = pause
// Green LED on = connected, blinking = paused
//
// Wiring: servo signal 25, red 5V, brown GND. Laser S 22, minus GND.
// Needs ESP32 Arduino core 3.x and the patched ESP32Wiimote library.
// Protocol sources: references/README.md

#include <ESP32Wiimote.h>

// ---------------- settings ----------------

#define SERVO_PIN  25
#define LASER_PIN  22
#define BUTTON_PIN 0      // BOOT button, LOW when pressed
#define LED_PIN    21

#define TICK_US    20000                    // timer interrupt every 20 ms
#define TICK_S     (TICK_US / 1000000.0)

#define SERVO_MIN_US   500    // pulse at 0 deg
#define SERVO_MAX_US   2400   // pulse at 180 deg
#define SERVO_FRAME_US 20000  // one pulse every 20 ms
#define SERVO_HZ       50     // pulses per second
#define SERVO_BITS     16     // frame split into 65536 duty steps
#define PAN_DIR        1      // -1 if the servo turns the wrong way

#define GYRO_ZERO    7901    // raw reading when not turning (measured)
#define GYRO_SCALE   13.768  // raw units per deg/s, slow range (8192 / 595)
#define FAST_RANGE   4.545   // fast range is 2000/440 times coarser
#define DEADBAND     1.5     // deg/s
#define SMOOTH       0.7     // 0 = none, closer to 1 = smoother

#define BTN_B 0x0004
#define BTN_A 0x0008

// ---------------- interrupts (ISRs) ----------------
// Both only set flags; the real work happens in loop().

volatile bool tick = false;
volatile bool paused = false;
volatile unsigned long lastPress = 0;

// timer ISR, every 20 ms
void IRAM_ATTR onTimer() {
  tick = true;
}

// BOOT button ISR (falling edge), 200 ms debounce
void IRAM_ATTR onButton() {
  unsigned long now = millis();
  if (now - lastPress > 200) {
    paused = !paused;
    lastPress = now;
  }
}

// ---------------- Wii Remote ----------------
//
// One packet (report 0x35):
//   d[0]      0xA1   input data from the remote
//   d[1]      0x35   report type
//   d[2..3]   buttons
//   d[4..6]   accelerometer (not used)
//   d[7..12]  6 gyro bytes = gyro[0..5]
//
// The gyro bytes (WiiBrew, "Wii MotionPlus"):
//   gyro[0]   yaw bits 0-7
//   gyro[3]   bits 7-2: yaw bits 8-13
//             bit 1:    1 = slow (precise) range, 0 = fast range
//   gyro[5]   bits 1-0: binary 10 = this is gyro data
//   gyro[1], [2], [4] and the rest hold roll and pitch (not used)

#define HID_INPUT        0xA1
#define REPORT_BTN_EXT   0x35
#define REPORT_MIN_LEN   13
#define POS_BUTTONS      2
#define POS_GYRO         7
#define BUTTON_BITS      0x1F9F  // the other bits in d[2..3] are accelerometer bits

#define GYRO_TYPE_MASK   0x03
#define GYRO_TYPE_DATA   0x02
#define YAW_SLOW_BIT     0x02

// registers that switch the gyro on
#define REG_EXT_INIT     0xA400F0  // 0x55 = reset the extension port
#define REG_MP_INIT      0xA600F0  // 0x55 = wake the MotionPlus
#define REG_MP_MODE      0xA600FE  // 0x04 = gyro on, gyro only

#define WII_STEP_DELAY_MS 300   // pause after each gyro switch-on step

#define GYRO_FRESH_MS    100
#define DATA_QUIET_MS    500
#define GYRO_LOST_MS     2000

struct WiiData {
  bool connected;
  unsigned int buttons;   // BTN_* bits, 1 = pressed
  bool gyroFresh;
  int gyroYaw;            // raw, 14 bits
  bool slowYaw;
};
WiiData wii;
ESP32Wiimote wiimote;

enum WiiStep : byte {
  WII_NOT_CONNECTED = 0,
  WII_RESET_EXTENSION,
  WII_WAKE_MOTIONPLUS,
  WII_GYRO_ON,
  WII_ASK_FOR_REPORTS,
  WII_RUNNING
};
WiiStep wiiStep = WII_NOT_CONNECTED;

unsigned long wiiNext = 0;      // earliest time for the next setup step
unsigned long wiiLastData = 0;
unsigned long wiiLastGyro = 0;

void wiiWrite(uint32_t address, byte value) {
  tinyWiimoteWriteMemory(0x04, address, &value, 1);
}

// one step per call, with a pause after each, so loop() never waits
void wiiSwitchGyroOn() {
  unsigned long now = millis();
  if (now < wiiNext) return;

  switch (wiiStep) {
    case WII_RESET_EXTENSION:
      wiiWrite(REG_EXT_INIT, 0x55);
      wiiNext = now + WII_STEP_DELAY_MS;
      wiiStep = WII_WAKE_MOTIONPLUS;
      break;

    case WII_WAKE_MOTIONPLUS:
      wiiWrite(REG_MP_INIT, 0x55);
      wiiNext = now + WII_STEP_DELAY_MS;
      wiiStep = WII_GYRO_ON;
      break;

    case WII_GYRO_ON:
      wiiWrite(REG_MP_MODE, 0x04);
      wiiNext = now + WII_STEP_DELAY_MS;
      wiiStep = WII_ASK_FOR_REPORTS;
      break;

    case WII_ASK_FOR_REPORTS:
      tinyWiimoteSetReportingMode(REPORT_BTN_EXT, true);   // 100 reports per second
      wiiLastData = now;
      wiiLastGyro = now;
      wiiStep = WII_RUNNING;
      Serial.println("gyro on");
      break;

    default:
      break;
  }
}

void wiiParse(const uint8_t *d, byte len) {
  if (len < REPORT_MIN_LEN) return;
  if (d[0] != HID_INPUT) return;
  if (d[1] != REPORT_BTN_EXT) return;
  wiiLastData = millis();

  // 2 bytes -> one 16-bit number
  unsigned int buttonsHigh = d[POS_BUTTONS];
  unsigned int buttonsLow  = d[POS_BUTTONS + 1];
  wii.buttons = ((buttonsHigh << 8) | buttonsLow) & BUTTON_BITS;

  if (wiiStep != WII_RUNNING) return;

  const uint8_t *gyro = d + POS_GYRO;

  bool isGyroData = (gyro[5] & GYRO_TYPE_MASK) == GYRO_TYPE_DATA;
  if (!isGyroData) return;

  // yaw = 14 bits: low 8 in gyro[0], high 6 in the top of gyro[3]
  // (>> 2 drops the two flag bits at the bottom of gyro[3])
  int yawLow  = gyro[0];
  int yawHigh = gyro[3] >> 2;
  wii.gyroYaw = yawLow | (yawHigh << 8);

  wii.slowYaw = (gyro[3] & YAW_SLOW_BIT) != 0;
  wiiLastGyro = millis();
}

void wiiReadPackets() {
  for (byte i = 0; i < 12; i++) {              // the library handles one packet per task()
    wiimote.task();
    while (tinyWiimoteAvailable() > 0) {
      TinyWiimoteData packet = tinyWiimoteRead();
      wiiParse(packet.data, packet.len);
    }
  }
}

void wiiCheckConnection() {
  bool connected = tinyWiimoteIsConnected();
  if (connected == wii.connected) return;

  wii = {};
  wii.connected = connected;

  if (connected) {
    wiiStep = WII_RESET_EXTENSION;
    wiiNext = millis() + 300;
    Serial.println("remote connected");
  } else {
    wiiStep = WII_NOT_CONNECTED;
    Serial.println("remote disconnected");
  }
}

void wiiWatchdog() {
  unsigned long now = millis();
  unsigned long sinceGyro = now - wiiLastGyro;
  unsigned long sinceData = now - wiiLastData;

  wii.gyroFresh = (wiiStep == WII_RUNNING && sinceGyro < GYRO_FRESH_MS);

  if (wiiStep != WII_RUNNING) return;

  if (sinceData > DATA_QUIET_MS) {             // remote went quiet: ask again
    tinyWiimoteSetReportingMode(REPORT_BTN_EXT, true);
    wiiLastData = now;
  }

  if (sinceGyro > GYRO_LOST_MS) {              // gyro switched itself off: start over
    wiiStep = WII_RESET_EXTENSION;
    wiiNext = now;
    Serial.println("gyro lost, switching it on again");
  }
}

void wiiPoll() {
  wiiReadPackets();
  wiiCheckConnection();

  bool settingUp = (wiiStep >= WII_RESET_EXTENSION && wiiStep <= WII_ASK_FOR_REPORTS);
  if (settingUp) wiiSwitchGyroOn();

  wiiWatchdog();
}

// ---------------- servo pulse (LEDC hardware PWM) ----------------

void servoBegin() {
  ledcAttach(SERVO_PIN, SERVO_HZ, SERVO_BITS);
}

// 0..180 deg -> 500..2400 us -> duty steps (90 deg = 1450 us = 4751)
void servoWrite(float angle) {
  float us = SERVO_MIN_US + angle / 180.0 * (SERVO_MAX_US - SERVO_MIN_US);
  float fractionOfFrame = us / SERVO_FRAME_US;
  uint32_t duty = fractionOfFrame * (1 << SERVO_BITS) + 0.5;
  ledcWrite(SERVO_PIN, duty);
}

// ---------------- turret ----------------

float pan = 90;          // servo angle, 90 = middle
float smoothYaw = 0;     // deg/s
unsigned int lastButtons = 0;
unsigned long lastStatus = 0;
hw_timer_t *timer;

// raw gyro -> deg/s
float gyroSpeed(int raw, bool slow) {
  int offset = raw - GYRO_ZERO;
  float degPerSec = offset / GYRO_SCALE;
  if (!slow) degPerSec = degPerSec * FAST_RANGE;
  if (fabsf(degPerSec) < DEADBAND) degPerSec = 0;
  return degPerSec;
}

// every 20 ms: speed * time = degrees turned, add to the angle
void aimWithGyro() {
  if (!wii.gyroFresh) {
    smoothYaw = 0;
    return;
  }

  float yawNow = gyroSpeed(wii.gyroYaw, wii.slowYaw);
  smoothYaw = SMOOTH * smoothYaw + (1 - SMOOTH) * yawNow;

  float turnedDeg = smoothYaw * TICK_S;
  pan = pan + PAN_DIR * turnedDeg;
  pan = constrain(pan, 0, 180);
}

void readButtons() {
  unsigned int pressed = wii.buttons & ~lastButtons;     // newly pressed only
  lastButtons = wii.buttons;
  if (pressed & BTN_A) {
    pan = 90;
    Serial.println("A: back to the middle");
  }
}

// one line on the serial monitor, e.g.  "gyro ok  laser off  pan 90"
void printStatus() {
  if (paused) {
    Serial.print("PAUSED  ");
  }

  if (wii.gyroFresh) {
    Serial.print("gyro ok");
  } else {
    Serial.print("no gyro data");
  }

  if (wii.buttons & BTN_B) {
    Serial.print("  laser ON");
  } else {
    Serial.print("  laser off");
  }

  Serial.print("  pan ");
  Serial.println(pan, 0);   // 0 = no decimals
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  pinMode(LASER_PIN, OUTPUT);
  digitalWrite(LASER_PIN, LOW);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  wiimote.init();
  tinyWiimoteSetExtensionAutoInit(false);      // library patch: we switch the gyro on ourselves

  servoBegin();
  servoWrite(pan);

  timer = timerBegin(1000000);                 // counts microseconds
  timerAttachInterrupt(timer, &onTimer);
  timerAlarm(timer, TICK_US, true, 0);

  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButton, FALLING);

  Serial.println("press SYNC or 1+2 on the Wii Remote");
}

void loop() {
  wiiPoll();

  digitalWrite(LED_PIN, paused ? (millis() / 150 % 2) : wii.connected);
  digitalWrite(LASER_PIN, wii.connected && !paused && (wii.buttons & BTN_B));

  if (wii.connected && millis() - lastStatus > 1000) {
    lastStatus = millis();
    printStatus();
  }

  if (!wii.connected || paused) return;

  readButtons();

  if (tick) {
    tick = false;
    aimWithGyro();
    servoWrite(pan);
  }
}
