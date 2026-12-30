// Livestock geofence tag, revision 2
// Arduino Nano, NEO-6M GPS, SIM800L
#include <SoftwareSerial.h>
#include <TinyGPS++.h>
#include "config.h"

SoftwareSerial gpsPort(3, 2);     // RX, TX
SoftwareSerial gsm(4, 5);         // RX, TX
TinyGPSPlus gps;

const double MARGIN_M = 10;                    // stops repeated alerts on the boundary
const unsigned long REMIND_MS = 300000UL;      // five minutes
const unsigned long RETRY_MS  = 60000UL;

bool inside = true, pending = false;
const char *pendingText = "";
int farCount = 0, nearCount = 0;
unsigned long lastSms = 0, lastTry = 0;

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

// Only one SoftwareSerial port can receive at a time. Listen to the modem while
// texting, then always hand the receiver back to the GPS.
bool sendSms(const char *status) {
  gsm.listen();
  bool ok = false;
  gsm.println("AT+CMGF=1");
  if (waitFor("OK", 2000)) {
    gsm.print("AT+CMGS=\""); gsm.print(PHONE_NUMBER); gsm.println("\"");
    if (waitFor(">", 5000)) {
      gsm.print(status);
      gsm.print("\nhttps://maps.google.com/?q=");
      gsm.print(gps.location.lat(), 6); gsm.print(","); gsm.print(gps.location.lng(), 6);
      gsm.write(26);
      ok = waitFor("+CMGS", 20000);
    }
  }
  gpsPort.listen();
  return ok;
}

void queue(const char *text) { pending = true; pendingText = text; lastTry = millis() - RETRY_MS; }

void checkFence() {
  double d = TinyGPSPlus::distanceBetween(gps.location.lat(), gps.location.lng(), FENCE_LAT, FENCE_LNG);
  farCount  = d > FENCE_RADIUS_M + MARGIN_M ? farCount + 1  : 0;
  nearCount = d < FENCE_RADIUS_M            ? nearCount + 1 : 0;
  // Three fixes in a row, so one bad fix cannot raise an alarm
  if (inside && farCount >= 3)       { inside = false; queue("Animal has left the area."); }
  else if (!inside && nearCount >= 3) { inside = true;  queue("Animal is back in the area."); }
  else if (!inside && !pending && millis() - lastSms >= REMIND_MS) queue("Animal is still outside.");
}

void setup() {
  Serial.begin(9600);
  gsm.begin(9600);
  gpsPort.begin(9600);
  gpsPort.listen();
}

void loop() {
  while (gpsPort.available()) gps.encode(gpsPort.read());
  if (gps.location.isUpdated() && gps.location.isValid() && gps.location.age() < 2000) checkFence();
  if (pending && millis() - lastTry >= RETRY_MS) {
    lastTry = millis();
    if (sendSms(pendingText)) { pending = false; lastSms = millis(); }
  }
}
