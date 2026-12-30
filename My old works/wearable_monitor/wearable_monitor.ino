// Wearable monitor, revision 2
// ESP32, MAX30100, BMP280, NEO-6M, microphone, motion sensor
// A learning prototype. It is not a medical device.
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_BMP280.h>
#include <TinyGPS++.h>
#include "MAX30100_PulseOximeter.h"
#include "config.h"

const int MIC = 34, MOTION = 35;
const int SOUND_P2P = 600;                       // ADC counts, set for your microphone
Adafruit_BMP280 bmp;
PulseOximeter pox;
TinyGPSPlus gps;
bool haveBmp = false, havePox = false, moving = false, sound = false;
unsigned long lastBeat = 0, tMotion = 0, tMic = 0, tSend = 0;
int micMin = 4095, micMax = 0, moveCount = 0;
char deviceId[20];

struct Packet { float temp, bpm; double lat, lng; bool fix, moving, sound; };
QueueHandle_t box;

void onBeat() { lastBeat = millis(); }

// Heart rate only counts when a beat was seen in the last three seconds
float heartRate() {
  float b = pox.getHeartRate();
  return havePox && lastBeat && millis() - lastBeat < 3000 && b >= 30 && b <= 200 ? b : NAN;
}

void updateMotion(bool high) {
  moveCount = constrain(moveCount + (high ? 1 : -1), 0, 5);
  if (moveCount >= 3) moving = true;
  if (moveCount == 0) moving = false;
}

// The network lives in its own task on the other core. A slow server
// can no longer starve pox.update(), which must run all the time.
void netTask(void *) {
  Packet p;
  for (;;) {
    if (xQueueReceive(box, &p, portMAX_DELAY) != pdTRUE || WiFi.status() != WL_CONNECTED) continue;
    JsonDocument d;
    if (p.fix) { char g[32]; snprintf(g, sizeof(g), "%.6f,%.6f", p.lat, p.lng); d["gps"] = g; } else d["gps"] = nullptr;
    if (isnan(p.temp)) d["temperature"] = nullptr; else d["temperature"] = p.temp;   // air around the device, not the body
    if (isnan(p.bpm))  d["heartbeat"] = nullptr;   else d["heartbeat"] = p.bpm;
    d["bloodVolumePulse"] = nullptr;              // this library does not give the raw waveform
    d["motion"] = p.moving ? "Active" : "Inactive";
    d["voice"]  = p.sound ? "Enabled" : "Disabled";
    d["deviceId"] = deviceId;
    String body; serializeJson(d, body);
    WiFiClientSecure net; net.setCACert(ROOT_CA);
    HTTPClient http; http.setTimeout(5000);
    if (http.begin(net, API_URL)) { http.addHeader("Content-Type", "application/json"); http.POST(body); http.end(); }
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  pinMode(MOTION, INPUT);
  snprintf(deviceId, sizeof(deviceId), "ESP32_%08x", (unsigned)ESP.getEfuseMac());
  haveBmp = bmp.begin(0x76);
  havePox = pox.begin();
  if (havePox) { pox.setIRLedCurrent(MAX30100_LED_CURR_7_6MA); pox.setOnBeatDetectedCallback(onBeat); }
  Serial2.begin(9600, SERIAL_8N1, 25, 26);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  box = xQueueCreate(1, sizeof(Packet));
  xTaskCreatePinnedToCore(netTask, "net", 10000, nullptr, 1, nullptr, 0);
}

void loop() {
  if (havePox) pox.update();
  while (Serial2.available()) gps.encode(Serial2.read());
  unsigned long now = millis();
  int m = analogRead(MIC);                       // loudness is the swing of the signal, not one sample
  micMin = min(micMin, m); micMax = max(micMax, m);
  if (now - tMic >= 200)     { tMic = now; if (micMax - micMin > SOUND_P2P) sound = true; micMin = 4095; micMax = 0; }
  if (now - tMotion >= 500)  { tMotion = now; updateMotion(digitalRead(MOTION)); }
  if (now - tSend >= 10000) {
    tSend = now;
    Packet p = {haveBmp ? bmp.readTemperature() : NAN, heartRate(), gps.location.lat(), gps.location.lng(),
                gps.location.isValid() && gps.location.age() < 10000, moving, sound};
    xQueueOverwrite(box, &p);
    sound = false;                               // start a fresh ten second window
  }
}
