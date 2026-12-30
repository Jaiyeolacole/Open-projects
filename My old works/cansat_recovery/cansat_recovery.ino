// CanSat recovery trainer, revision 2
// Arduino Uno, potentiometer standing in for the pressure sensor, DHT11, parachute servo, beacon, HC-05
#include <SoftwareSerial.h>
#include <Servo.h>
#include <DHT.h>

const int HEIGHT_IN = A0, DHT_PIN = 2, BEACON = 4, SERVO_PIN = 9;
const int DEPLOY_H = 725;       // open the parachute here, on the way down only
const int ARM_H    = 750;       // the flight must pass this first
const int DROP     = 10;        // fall below the peak that proves descent
const int BEACON_H = 5;

SoftwareSerial radio(10, 11);
Servo latch;
DHT dht(DHT_PIN, DHT11);
enum Phase { WAITING, ARMED, DESCENDING, DEPLOYED };
const char *NAMES[] = {"waiting", "armed", "descending", "deployed"};
Phase phase = WAITING;
float height = 0;
int peak = 0, below = 0;
unsigned long tSample = 0, tReport = 0;

void step(int raw) {
  height += 0.3 * (raw - height);               // light smoothing against ADC noise
  int h = height;
  if (h > peak) peak = h;
  switch (phase) {
    case WAITING:    if (h > ARM_H) phase = ARMED; break;
    case ARMED:      if (h < peak - DROP) phase = DESCENDING; break;
    case DESCENDING:
      below = h <= DEPLOY_H ? below + 1 : 0;
      if (below >= 3) { latch.write(100); phase = DEPLOYED; }
      break;
    case DEPLOYED:   break;                     // the latch never closes again in flight
  }
  digitalWrite(BEACON, phase == DEPLOYED && h < BEACON_H);
}

void setup() {
  Serial.begin(9600); radio.begin(9600);
  pinMode(BEACON, OUTPUT);
  latch.attach(SERVO_PIN); latch.write(5);
  dht.begin();
  height = map(analogRead(HEIGHT_IN), 0, 1023, 0, 1000);
}

void loop() {
  if (millis() - tSample >= 50) {
    tSample = millis();
    step(map(analogRead(HEIGHT_IN), 0, 1023, 0, 1000));
  }
  if (millis() - tReport >= 2000) {             // the slow DHT read no longer holds up the flight logic
    tReport = millis();
    char s[64], t[8], r[8];
    dtostrf(dht.readTemperature(), 4, 1, t); dtostrf(dht.readHumidity(), 3, 0, r);
    snprintf(s, sizeof(s), "%lu,%d,%d,%s,%s,%s", millis() / 1000, (int)height, peak, NAMES[phase], t, r);
    Serial.println(s); radio.println(s);
  }
}
