// Smart dustbin, revision 2
// Arduino Nano, two HC-SR04, linear actuator on an H-bridge, buzzer, SIM800L
#include <SoftwareSerial.h>
#include "config.h"

const int TRIG_USER = 2, ECHO_USER = 3;
const int TRIG_FILL = 4, ECHO_FILL = 5;
const int IN1 = 6, IN2 = 7, EN = 8;
const int BUZZER = 9;
SoftwareSerial gsm(10, 11);

const long OPEN_CM  = 30;   // open when a hand is this close
const long FULL_CM  = 10;   // full at or below this
const long EMPTY_CM = 15;   // counts as emptied only above this
const unsigned long TRAVEL_MS = 4000;    // full stroke of the actuator, measure yours
const unsigned long HOLD_MS   = 4000;    // keep the lid open after the hand leaves
const unsigned long FILL_MS   = 10000;

enum Lid { CLOSED, OPENING, OPEN, CLOSING };
Lid lid = CLOSING;          // position is unknown at power up, so drive it shut
unsigned long lidSince = 0, lastSeen = 0, lastFill = 0, lastUser = 0;
int fullCount = 0, emptyCount = 0;
bool full = false, smsPending = false;

// Distance in cm, or -1 when no echo came back
long readCm(int trig, int echo) {
  digitalWrite(trig, LOW);  delayMicroseconds(2);
  digitalWrite(trig, HIGH); delayMicroseconds(10);
  digitalWrite(trig, LOW);
  unsigned long us = pulseIn(echo, HIGH, 25000);
  return us == 0 ? -1 : (long)(us / 58);
}

void drive(Lid next) {
  digitalWrite(IN1, next == OPENING);
  digitalWrite(IN2, next == CLOSING);
  lid = next;
  lidSince = millis();
}

bool waitFor(const char *want, unsigned long ms) {
  char buf[48]; byte n = 0; buf[0] = 0;
  unsigned long t = millis();
  while (millis() - t < ms) {
    while (gsm.available()) {
      if (n == sizeof(buf) - 1) { memmove(buf, buf + 1, n); n--; }
      buf[n++] = gsm.read(); buf[n] = 0;
      if (strstr(buf, want)) return true;
    }
    delay(1);
  }
  return false;
}

bool sendSms(const char *text) {
  gsm.println("AT+CMGF=1");
  if (!waitFor("OK", 2000)) return false;
  gsm.print("AT+CMGS=\""); gsm.print(PHONE_NUMBER); gsm.println("\"");
  if (!waitFor(">", 5000)) return false;
  gsm.print(text);
  gsm.write(26);
  return waitFor("+CMGS", 20000);
}

void updateLid() {
  unsigned long now = millis();
  if (now - lastUser >= 100) {
    lastUser = now;
    long d = readCm(TRIG_USER, ECHO_USER);
    if (d > 0 && d <= OPEN_CM) {
      lastSeen = now;
      if (lid == CLOSED || lid == CLOSING) drive(OPENING);   // also reopens on a hand under a closing lid
    }
  }
  now = millis();      // drive() may just have restarted the travel clock
  if (lid == OPENING && now - lidSince >= TRAVEL_MS) drive(OPEN);
  if (lid == CLOSING && now - lidSince >= TRAVEL_MS) drive(CLOSED);
  if (lid == OPEN && now - lastSeen >= HOLD_MS) drive(CLOSING);
}

void updateFill() {
  // The level sensor sits under the lid, so its reading only means something when the lid is shut
  if (lid != CLOSED || millis() - lastFill < FILL_MS) return;
  lastFill = millis();
  long d = readCm(TRIG_FILL, ECHO_FILL);
  Serial.print("Level sensor: "); Serial.println(d);
  if (d < 0) return;                       // no echo is not the same as empty
  fullCount  = d <= FULL_CM  ? fullCount + 1  : 0;
  emptyCount = d >  EMPTY_CM ? emptyCount + 1 : 0;
  if (!full && fullCount >= 3)  { full = true;  smsPending = true; }
  if (full  && emptyCount >= 3) { full = false; smsPending = false; }
  if (smsPending && sendSms("Smart bin is full. Please empty it.")) smsPending = false;
}

void setup() {
  Serial.begin(9600);
  pinMode(TRIG_USER, OUTPUT); pinMode(ECHO_USER, INPUT);
  pinMode(TRIG_FILL, OUTPUT); pinMode(ECHO_FILL, INPUT);
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(EN, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(EN, HIGH);
  gsm.begin(9600);
  drive(CLOSING);
}

void loop() {
  updateLid();
  updateFill();
  // One short beep every two seconds while full
  if (full && millis() % 2000 < 150) tone(BUZZER, 1000); else noTone(BUZZER);
}
