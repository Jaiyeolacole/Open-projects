// Touchless latch, revision 2
// Arduino Uno, HC-SR04, servo. Opens when a hand comes within 10 cm.
#include <Servo.h>

const int TRIG = 13, ECHO = 12, SERVO_PIN = 9, LED = 8;
Servo latch;
bool isOpen = false; int near = 0; unsigned long last = 0, lastNear = 0;

long readCm() {
  digitalWrite(TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(TRIG, LOW);
  unsigned long us = pulseIn(ECHO, HIGH, 25000);
  return us ? (long)(us / 58) : -1;             // -1 is no echo. Zero would look like a hand at the sensor
}

void setup() {
  Serial.begin(9600);
  pinMode(TRIG, OUTPUT); pinMode(ECHO, INPUT); pinMode(LED, OUTPUT);
  latch.attach(SERVO_PIN); latch.write(0);
}

void loop() {
  if (millis() - last < 60) return;             // let the previous echo die away
  last = millis();
  long d = readCm();
  bool hand = d > 0 && d < 10;
  near = hand ? near + 1 : 0;
  if (hand) lastNear = millis();
  if (!isOpen && near >= 3) { isOpen = true; latch.write(180); }
  if (isOpen && millis() - lastNear > 3000) { isOpen = false; latch.write(0); }
  digitalWrite(LED, isOpen);
}
