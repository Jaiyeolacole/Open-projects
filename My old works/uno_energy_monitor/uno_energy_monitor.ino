// Two-load energy monitor, revision 2
// Arduino Uno, ACS712 current sensor, two relays (active low), two buttons, 16x2 I2C LCD
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);
const int RELAY[2]  = {4, 3};      // light, fan
const int BUTTON[2] = {8, 9};
const float MAINS_V  = 220.0;      // assumed, not measured, so the result is apparent power
const float MV_PER_A = 100.0;      // ACS712-20A. Use 185 for the 5 A part, 66 for the 30 A part
const float NOISE_A  = 0.10;

bool on[2] = {false, false};
int stable[2] = {HIGH, HIGH}, last[2] = {HIGH, HIGH};
unsigned long changed[2] = {0, 0}, lastMeter = 0;
double vah = 0;

// True RMS over ten 50 Hz cycles, with the resting offset removed
float readAmps() {
  double sum = 0, sq = 0; long n = 0;
  unsigned long t = millis();
  while (millis() - t < 200) { double x = analogRead(A0); sum += x; sq += x * x; n++; }
  double var = sq / n - (sum / n) * (sum / n);
  float a = sqrt(var > 0 ? var : 0) * 5000.0 / 1024.0 / MV_PER_A;
  return a < NOISE_A ? 0 : a;
}

void buttons() {
  for (int i = 0; i < 2; i++) {
    int r = digitalRead(BUTTON[i]);
    if (r != last[i]) { changed[i] = millis(); last[i] = r; }
    if (millis() - changed[i] > 50 && r != stable[i]) {
      stable[i] = r;
      if (r == LOW) { on[i] = !on[i]; digitalWrite(RELAY[i], on[i] ? LOW : HIGH); }
    }
  }
}

void setup() {
  for (int i = 0; i < 2; i++) {
    digitalWrite(RELAY[i], HIGH);      // off, before the pin becomes an output
    pinMode(RELAY[i], OUTPUT);
    pinMode(BUTTON[i], INPUT_PULLUP);
  }
  lcd.init(); lcd.backlight();
  lastMeter = millis();
}

void loop() {
  buttons();
  if (millis() - lastMeter >= 1000) {
    unsigned long now = millis();
    float va = MAINS_V * readAmps();
    vah += va * (now - lastMeter) / 3600000.0;
    lastMeter = now;                   // always moves on, so standby time adds nothing
    lcd.setCursor(0, 0);
    lcd.print(on[0] ? "L:ON  " : "L:OFF "); lcd.print(on[1] ? "F:ON      " : "F:OFF     ");
    lcd.setCursor(0, 1);
    char a[8], b[10], line[24];
    dtostrf(va, 4, 0, a); dtostrf(vah, 7, 1, b);
    snprintf(line, 17, "%sVA%sVAh", a, b);
    lcd.print(line);
  }
}
