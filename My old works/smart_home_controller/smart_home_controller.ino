// Smart home controller, revision 2
// ESP32, four relays (channel states come from Firebase, set by the voice and phone app),
// DHT sensor, PZEM-004T, smoke sensor, PIR, 16x2 I2C LCD
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <PZEM004Tv30.h>
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <time.h>
#include "config.h"

// The veroboard prototype and the PCB were wired differently. Pick one.
#ifdef BOARD_PCB
const int RELAY[4] = {25, 26, 27, 14}, BUZZER = 5, DHT_PIN = 4;   // DHT moved from GPIO 35 by a wire link
const int SMOKE = -1, PIR = -1, LAMP = -1;                        // not on the board
const bool RELAY_ON = HIGH;                                       // transistor drivers
#define DHT_TYPE DHT11
#else
const int RELAY[4] = {25, 26, 33, 27}, BUZZER = 14, DHT_PIN = 4;
const int SMOKE = 34, PIR = 35, LAMP = 23;
const bool RELAY_ON = LOW;                                        // relay module
#define DHT_TYPE DHT22
#endif
const char *NAMES[4] = {"bulb", "fan", "socket", "cooker"};
const int SMOKE_LIMIT = 1230;                 // raw ADC, 30 % of full scale

PZEM004Tv30 pzem(Serial2, 16, 17);
DHT dht(DHT_PIN, DHT_TYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);
bool armed = false, smoke = false, intruder = false;
unsigned long tSense = 0, tNet = 0, tLcd = 0, lastMove = 0;
float temp = NAN, hum = NAN, volts = NAN, amps = NAN, watts = NAN, kwh = NAN;
int smokeRaw = 0; byte page = 0;

void setRelay(int i, bool on) { digitalWrite(RELAY[i], on ? RELAY_ON : !RELAY_ON); }

void safety() {                               // runs every pass and never waits for the network
  unsigned long now = millis();
  if (SMOKE >= 0) {
    smokeRaw = analogRead(SMOKE);
    smoke = smokeRaw > SMOKE_LIMIT;
    if (smoke) setRelay(3, false);            // cut the cooker
  }
  if (PIR >= 0 && armed && digitalRead(PIR) == HIGH) lastMove = now ? now : 1;
  intruder = armed && lastMove && now - lastMove < 10000;
  digitalWrite(BUZZER, smoke || (intruder && now % 1000 < 500));
  if (LAMP >= 0) digitalWrite(LAMP, smoke || intruder);
}

void sense() {
  temp = dht.readTemperature(); hum = dht.readHumidity();
  volts = pzem.voltage(); amps = pzem.current(); watts = pzem.power(); kwh = pzem.energy();
}

void put(JsonDocument &d, const char *k, float v) { if (isnan(v)) d[k] = nullptr; else d[k] = v; }

void applyState(const String &s) {
  JsonDocument d;
  if (deserializeJson(d, s)) return;
  for (int i = 0; i < 4; i++)
    if (d[NAMES[i]].is<bool>()) setRelay(i, d[NAMES[i]].as<bool>() && !(i == 3 && smoke));
  if (d["lockHome"].is<bool>()) { armed = d["lockHome"]; if (!armed) lastMove = 0; }
}

void sync() {
  if (WiFi.status() != WL_CONNECTED) return;
  JsonDocument d;
  put(d, "temperature", temp); put(d, "humidity", hum); put(d, "voltage", volts); put(d, "current", amps);
  put(d, "power", watts); put(d, "energy", kwh);
  d["smoke"] = smokeRaw * 100 / 4095;
  time_t now = time(nullptr);
  if (now > 1700000000) d["timestamp"] = (long)now;
  String body; serializeJson(d, body);
  WiFiClientSecure net; net.setCACert(ROOT_CA);
  HTTPClient http; http.setTimeout(3000);
  if (http.begin(net, DB_URL)) { http.PATCH(body); http.end(); }
  if (http.begin(net, DB_URL)) { if (http.GET() == HTTP_CODE_OK) applyState(http.getString()); http.end(); }
}

void show() {
  char a[17], b[17];
  if (smoke) { snprintf(a, 17, "%-16s", "Smoke alert"); snprintf(b, 17, "%-16s", "Cooker off"); }
  else if (page == 0) { snprintf(a, 17, "Temp   %5.1f C  ", temp); snprintf(b, 17, "Humid  %5.0f %%  ", hum); }
  else if (page == 1) { snprintf(a, 17, "%6.1fV %6.2fA", volts, amps); snprintf(b, 17, "%7.1f W       ", watts); }
  else { snprintf(a, 17, "%-16s", "Energy used"); snprintf(b, 17, "%9.3f kWh   ", kwh); }
  page = (page + 1) % 3;
  lcd.setCursor(0, 0); lcd.print(a); lcd.setCursor(0, 1); lcd.print(b);
}

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 4; i++) { setRelay(i, false); pinMode(RELAY[i], OUTPUT); }
  pinMode(BUZZER, OUTPUT);
  if (LAMP >= 0) pinMode(LAMP, OUTPUT);
  if (PIR >= 0) pinMode(PIR, INPUT);
  Wire.begin(21, 22); lcd.init(); lcd.backlight();
  dht.begin();
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTime(3600, 0, "pool.ntp.org");        // Nigeria is UTC+1
}

void loop() {
  safety();
  unsigned long now = millis();
  if (now - tSense >= 2000) { tSense = now; sense(); }
  if (now - tLcd >= 2500)   { tLcd = now; show(); }
  if (now - tNet >= 2000)   { tNet = now; sync(); }
}
