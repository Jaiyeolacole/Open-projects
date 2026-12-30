// Home control over Wi-Fi, revision 2
// ESP32 as its own access point, small HTTP interface for the desktop app
#include <WiFi.h>
#include <WebServer.h>
#include "config.h"

struct Load { const char *name; int pin; bool on; };
Load loads[] = {{"light", 14, false}, {"fan", 26, false}, {"outlet", 32, false}};
const int ALARM = 25;                          // GPIO 34 can only be an input
WebServer server(80);

String stateJson() {
  String s = "{";
  for (int i = 0; i < 3; i++) {
    if (i) s += ",";
    s += "\""; s += loads[i].name; s += "\":"; s += loads[i].on ? "true" : "false";
  }
  return s + "}";
}

// POST /set?name=light&on=1 with the header X-Key. The command says what state is wanted,
// so sending it twice does no harm.
void handleSet() {
  if (server.header("X-Key") != API_KEY) { server.send(403, "text/plain", "wrong key"); return; }
  String on = server.arg("on");
  for (Load &l : loads)
    if (server.arg("name") == l.name && (on == "0" || on == "1")) {
      l.on = on == "1";
      digitalWrite(l.pin, l.on);
      server.send(200, "application/json", stateJson());
      return;
    }
  server.send(400, "text/plain", "unknown load or state");
}

void setup() {
  Serial.begin(115200);
  for (Load &l : loads) { pinMode(l.pin, OUTPUT); digitalWrite(l.pin, LOW); }
  pinMode(ALARM, OUTPUT); digitalWrite(ALARM, LOW);
  WiFi.softAP(AP_NAME, AP_PASS);
  const char *keep[] = {"X-Key"};
  server.collectHeaders(keep, 1);
  server.on("/state", HTTP_GET, []() { server.send(200, "application/json", stateJson()); });
  server.on("/set", HTTP_POST, handleSet);
  server.begin();
  Serial.println(WiFi.softAPIP());
}

void loop() { server.handleClient(); }
