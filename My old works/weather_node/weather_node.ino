// Solar weather node, revision 2
// ESP32, BME280, DHT22, DS3231, NEO-6M, MQ-2, MQ-7, soil, rain and light sensors, SD card
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_BME280.h>
#include <RTClib.h>
#include <DHT.h>
#include <TinyGPS++.h>
#include "config.h"

// Every analogue input is on ADC1 (GPIO 32 to 39). ADC2 cannot be read while Wi-Fi is on.
const int PIN_MQ2 = 34, PIN_MQ7 = 35, PIN_SUN = 33, PIN_BATT = 36, PIN_SOIL = 39;
const int PIN_RAIN = 32, PIN_DHT = 4, SD_CS = 5, LED_NET = 14, LED_SENT = 27;

const float BATT_DIV = 2.0, SUN_DIV = 2.0;
const float MQ_DIV = 1.5;        // 10k over 20k on each MQ output, which can reach 5 V
const float SUN_FULL_V = 7.0;    // panel voltage taken as 100 %
const int   SOIL_DRY = 2800, SOIL_WET = 1200;   // ADC counts in dry air and in water, measure yours
const float MQ2_AIR = 9.83, MQ7_AIR = 27.0;     // Rs/Ro in clean air
const unsigned long PERIOD = 10000;

Adafruit_BME280 bme;
RTC_DS3231 rtc;
DHT dht(PIN_DHT, DHT22);
HardwareSerial gpsPort(1);
TinyGPSPlus gps;
bool haveBme = false, haveRtc = false, haveSd = false;
float ro2 = NAN, ro7 = NAN;
unsigned long last = 0;

float millivolts(int pin) {
  long s = 0;
  for (int i = 0; i < 16; i++) s += analogReadMilliVolts(pin);   // factory-calibrated reading
  return s / 16.0;
}

// Sensor resistance as a multiple of the 10k load resistor
float mqRs(int pin) {
  float v = millivolts(pin) / 1000.0 * MQ_DIV;
  return v < 0.02 ? NAN : (5.0 - v) / v;
}
// Straight-line fits to the datasheet curves. Good for a trend, not a calibrated figure.
float mq2Lpg(float rs) { return 574.25 * pow(rs / ro2, -2.222); }
float mq7Co(float rs)  { return 99.042 * pow(rs / ro7, -1.518); }

float mean2(float a, float b) { return isnan(a) ? b : isnan(b) ? a : (a + b) / 2; }

// All pressures in hPa
float vapour(float t, float rh) { return rh / 100.0 * 6.1094 * exp(17.625 * t / (t + 243.04)); }
float mixingRatio(float t, float rh, float p)      { float e = vapour(t, rh); return 0.622 * e / (p - e); }
float specificHumidity(float t, float rh, float p) { float e = vapour(t, rh); return 0.622 * e / (p - 0.378 * e); }
float enthalpy(float t, float w) { return 1.006 * t + w * (2501.0 + 1.86 * t); }      // kJ per kg of dry air
float dewPoint(float t, float rh) { float g = 17.625 * t / (243.04 + t) + log(rh / 100.0); return 243.04 * g / (17.625 - g); }

// Resting voltage of a single Li-ion cell. The curve is not a straight line.
float battPercent(float v) {
  const float V[] = {3.00, 3.45, 3.68, 3.74, 3.77, 3.79, 3.82, 3.87, 3.92, 4.00, 4.10, 4.20};
  const float P[] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  if (v <= V[0]) return 0;
  for (int i = 1; i < 12; i++) if (v < V[i]) return P[i-1] + (P[i] - P[i-1]) * (v - V[i-1]) / (V[i] - V[i-1]);
  return 100;
}

void put(JsonDocument &d, const char *k, float v, int dp) {
  if (isnan(v)) { d[k] = nullptr; return; }          // a missing reading is sent as null, never as zero
  float m = pow(10, dp); d[k] = round(v * m) / m;
}

bool post(const String &body) {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure net; net.setCACert(ROOT_CA);
  HTTPClient http; http.setTimeout(5000);
  if (!http.begin(net, API_URL)) return false;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  http.end();
  return code >= 200 && code < 300;
}

void sample() {
  float t  = mean2(haveBme ? bme.readTemperature() : NAN, dht.readTemperature());
  float rh = mean2(haveBme ? bme.readHumidity() : NAN, dht.readHumidity());
  float p  = haveBme ? bme.readPressure() / 100.0 : NAN;
  float w  = mixingRatio(t, rh, p);
  bool  fix = gps.location.isValid() && gps.location.age() < 60000;
  char when[24] = "";
  if (haveRtc) { DateTime n = rtc.now(); snprintf(when, sizeof(when), "%04d-%02d-%02dT%02d:%02d:%02d", n.year(), n.month(), n.day(), n.hour(), n.minute(), n.second()); }

  JsonDocument d;
  d["Time"] = when;
  put(d, "temperature", t, 2);
  put(d, "humidity", rh, 2);
  put(d, "atm_pressure", p, 2);
  put(d, "specific_humidity", specificHumidity(t, rh, p), 6);
  put(d, "heat_index", isnan(t) || isnan(rh) ? NAN : dht.computeHeatIndex(t, rh, false), 2);
  put(d, "enthalpy", enthalpy(t, w), 2);
  put(d, "dew_point", dewPoint(t, rh), 2);
  put(d, "soil_moisture", constrain((SOIL_DRY - analogRead(PIN_SOIL)) * 100.0 / (SOIL_DRY - SOIL_WET), 0.0, 100.0), 1);
  put(d, "sunlight_intensity", constrain(millivolts(PIN_SUN) / 1000.0 * SUN_DIV / SUN_FULL_V * 100.0, 0.0, 100.0), 1);
  put(d, "battery_percentage", battPercent(millivolts(PIN_BATT) / 1000.0 * BATT_DIV), 0);
  put(d, "pollution_level", mq2Lpg(mqRs(PIN_MQ2)), 1);
  put(d, "co_level", mq7Co(mqRs(PIN_MQ7)), 1);
  d["raining"] = digitalRead(PIN_RAIN) == LOW;
  put(d, "latitude", fix ? (float)gps.location.lat() : NAN, 6);
  put(d, "longitude", fix ? (float)gps.location.lng() : NAN, 6);
  d["wind_speed"] = nullptr;                          // no anemometer fitted, so no value
  d["wind_direction"] = nullptr;

  String line; serializeJson(d, line);
  Serial.println(line);
  if (haveSd) { File f = SD.open("/data.jsonl", FILE_APPEND); if (f) { f.println(line); f.close(); } }
  digitalWrite(LED_SENT, post(line));
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  pinMode(LED_NET, OUTPUT); pinMode(LED_SENT, OUTPUT); pinMode(PIN_RAIN, INPUT);
  haveBme = bme.begin(0x76);
  haveRtc = rtc.begin();
  haveSd  = SD.begin(SD_CS);
  dht.begin();
  gpsPort.setRxBufferSize(1024);
  gpsPort.begin(9600, SERIAL_8N1, 16, 17);
  WiFi.begin(WIFI_SSID, WIFI_PASS);                  // logging to SD goes on with or without a network
  // Ro is found in clean air after the heaters have warmed. Do this outdoors.
  delay(MQ_WARMUP_MS);
  ro2 = mqRs(PIN_MQ2) / MQ2_AIR;
  ro7 = mqRs(PIN_MQ7) / MQ7_AIR;
}

void loop() {
  while (gpsPort.available()) gps.encode(gpsPort.read());
  digitalWrite(LED_NET, WiFi.status() == WL_CONNECTED);
  if (millis() - last >= PERIOD) { last = millis(); sample(); }
}
