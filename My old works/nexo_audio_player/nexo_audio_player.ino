// Nexo AI audio player, revision 2
// ESP32: receives a WAV file over TCP, saves it to SD and plays it on DAC1 (GPIO 25)
#include <WiFi.h>
#include <SPI.h>
#include <SD.h>
#include "config.h"

WiFiServer server(8080);
const int SD_CS = 5, DAC_PIN = 25, LED = 15;

uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }

struct Wav { uint16_t channels; uint32_t rate, bytes; };

// Walk the chunks to find "fmt " and "data". Many files carry extra chunks, so a fixed 44-byte header is not safe.
bool openWav(File &f, Wav &w) {
  uint8_t h[16];
  w = {0, 0, 0};
  if (f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  while (f.read(h, 8) == 8) {
    uint32_t size = le32(h + 4), at = f.position();
    if (!memcmp(h, "data", 4)) { w.bytes = size; return w.rate != 0; }
    if (!memcmp(h, "fmt ", 4)) {
      if (f.read(h, 16) != 16 || le16(h) != 1 || le16(h + 14) != 16) return false;   // 16-bit PCM only
      w.channels = le16(h + 2); w.rate = le32(h + 4);
      if (w.channels < 1 || w.channels > 2 || w.rate < 8000 || w.rate > 48000) return false;
    }
    if (!f.seek(at + size + (size & 1))) return false;
  }
  return false;
}

bool play(const String &path) {
  File f = SD.open(path.c_str());
  Wav w;
  if (!f || !openWav(f, w)) { if (f) f.close(); return false; }
  static uint8_t buf[1024];
  const int frame = 2 * w.channels;
  uint32_t left = w.bytes, n = 0, start = micros();
  while (left >= (uint32_t)frame) {
    int got = f.read(buf, min(left, (uint32_t)sizeof(buf)));
    if (got < frame) break;
    left -= got;
    for (int i = 0; i + frame <= got; i += frame, n++) {
      // Wait for this sample's own time, so the time spent reading the card does not add up
      while ((int32_t)(micros() - start - (uint32_t)((uint64_t)n * 1000000 / w.rate)) < 0) {}
      dacWrite(DAC_PIN, ((int16_t)le16(buf + i) + 32768) >> 8);
    }
  }
  dacWrite(DAC_PIN, 128);
  f.close();
  return true;
}

bool safeName(const String &s) {                 // no folders, no odd characters
  if (s.length() < 5 || s.length() > 30 || !s.endsWith(".wav")) return false;
  for (unsigned i = 0; i < s.length(); i++) if (!isalnum(s[i]) && s[i] != '.' && s[i] != '_' && s[i] != '-') return false;
  return true;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  if (!SD.begin(SD_CS)) { Serial.println("No SD card"); while (1) delay(1000); }
  WiFi.begin(WIFI_SSID, WIFI_PASS);              // address from the router, printed below
  while (WiFi.status() != WL_CONNECTED) delay(250);
  Serial.println(WiFi.localIP());
  server.begin();
}

void loop() {
  WiFiClient c = server.available();
  if (!c) return;
  digitalWrite(LED, HIGH);
  c.setTimeout(3000);
  String name = c.readStringUntil('\n'); name.trim();
  if (safeName(name)) {
    String path = "/" + name;
    File f = SD.open(path.c_str(), FILE_WRITE);
    static uint8_t buf[1024];
    unsigned long last = millis();
    while (f && (c.connected() || c.available()) && millis() - last < 5000) {
      int n = c.available() ? c.read(buf, sizeof(buf)) : 0;
      if (n > 0) { f.write(buf, n); last = millis(); } else delay(1);
    }
    if (f) { f.close(); if (!play(path)) Serial.println("Not a 16-bit PCM WAV file"); }
  }
  c.stop();
  digitalWrite(LED, LOW);
}
