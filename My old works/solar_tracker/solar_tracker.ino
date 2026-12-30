// Single-axis solar tracker, revision 2
// Arduino Uno, hobby servo, panel voltage through a divider on A1
#include <Servo.h>

const int SERVO_PIN = 9, PANEL = A1;
const float DIVIDER = 3.0;                     // (R1 + R2) / R2, for example 20k over 10k
const int MIN_DEG = 10, MAX_DEG = 170, STEP_DEG = 10;
const unsigned long HOLD_MS = 600000UL;        // search again every ten minutes
Servo panel;
int angle = 90;
unsigned long lastSearch = 0;

float volts() {
  long s = 0;
  for (int i = 0; i < 16; i++) s += analogRead(PANEL);
  return s / 16.0 * 5.0 / 1023.0 * DIVIDER;
}

void moveTo(int target) {                      // one degree at a time, a loaded panel has inertia
  while (angle != target) { angle += target > angle ? 1 : -1; panel.write(angle); delay(20); }
}

void search() {
  int best = angle; float bestV = -1;
  for (int a = MIN_DEG; a <= MAX_DEG; a += STEP_DEG) {
    moveTo(a); delay(200);
    float v = volts();
    Serial.print(a); Serial.print(" deg, "); Serial.print(v, 2); Serial.println(" V");
    if (v > bestV) { bestV = v; best = a; }
  }
  moveTo(best);
  Serial.print("Holding at "); Serial.println(best);
}

void setup() {
  Serial.begin(9600);
  panel.attach(SERVO_PIN); panel.write(angle);
  delay(500);
  search(); lastSearch = millis();
}

void loop() {
  if (millis() - lastSearch >= HOLD_MS) { search(); lastSearch = millis(); }
}
