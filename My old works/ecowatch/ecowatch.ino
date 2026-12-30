// EcoWatch room monitor, revision 2
// Arduino Uno, DHT11, MQ smoke sensor on A0, DS3231 clock, buzzer
#include <Wire.h>
#include <RTClib.h>
#include <DHT.h>
#include <math.h>

const int SMOKE = A0, DHT_PIN = 2, BUZZER = 8, REMINDER = 9;
const int SMOKE_LIMIT = 400;                 // raw ADC, set it from readings in clean air
const byte REMIND_HOUR = 14, REMIND_MIN = 13;
RTC_DS3231 rtc;
DHT dht(DHT_PIN, DHT11);
unsigned long last = 0;

// Magnus formula, deg C
float dewPoint(float t, float rh) {
  float g = log(rh / 100.0) + 17.62 * t / (243.12 + t);
  return 243.12 * g / (17.62 - g);
}

void setup() {
  Serial.begin(9600);
  pinMode(BUZZER, OUTPUT); pinMode(REMINDER, OUTPUT);
  dht.begin();
  if (!rtc.begin()) { Serial.println("Clock not found"); while (1) delay(1000); }
  if (rtc.lostPower()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));   // only when it needs it
}

void loop() {
  if (millis() - last < 2000) return;        // the DHT11 needs at least a second between reads
  last = millis();
  DateTime now = rtc.now();
  float t = dht.readTemperature(), rh = dht.readHumidity();
  int smoke = analogRead(SMOKE);
  bool alarm = smoke > SMOKE_LIMIT;
  digitalWrite(BUZZER, alarm);
  digitalWrite(REMINDER, now.hour() == REMIND_HOUR && now.minute() == REMIND_MIN);

  char s[24];
  snprintf(s, sizeof(s), "%04d-%02d-%02d %02d:%02d:%02d", now.year(), now.month(), now.day(), now.hour(), now.minute(), now.second());
  Serial.print(s);
  if (isnan(t) || isnan(rh)) Serial.print("  DHT11 not read");
  else {
    Serial.print("  T "); Serial.print(t, 1); Serial.print(" C  RH "); Serial.print(rh, 0);
    Serial.print(" %  dew point "); Serial.print(dewPoint(t, rh), 1); Serial.print(" C");
  }
  Serial.print("  smoke "); Serial.print(smoke);
  Serial.println(alarm ? "  ALARM" : "");
}
