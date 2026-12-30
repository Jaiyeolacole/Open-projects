// Campus guide panel, revision 2
// Arduino Uno, 4x3 keypad, five indicator outputs. Press a number to light a building on the map.
#include <Keypad.h>

const byte ROWS = 4, COLS = 3;
char keys[ROWS][COLS] = {{'1','2','3'}, {'4','5','6'}, {'7','8','9'}, {'*','0','#'}};
byte rowPins[ROWS] = {3, 4, 5, 6}, colPins[COLS] = {7, 8, 9};
Keypad pad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

struct Place { const char *name; int pin; };
const Place places[] = {{"SPS", A0}, {"SESE", A3}, {"SOC", A2}, {"SLIT", A4}, {"Library", A5}};
const int N = sizeof(places) / sizeof(places[0]);
int lit = -1; unsigned long since = 0;

void setup() {
  Serial.begin(9600);
  for (int i = 0; i < N; i++) pinMode(places[i].pin, OUTPUT);
}

void loop() {
  char k = pad.getKey();
  int i = k - '1';
  if (k && i >= 0 && i < N) {
    if (lit >= 0) digitalWrite(places[lit].pin, LOW);
    digitalWrite(places[i].pin, HIGH);
    lit = i; since = millis();
    Serial.println(places[i].name);
  }
  if (lit >= 0 && millis() - since >= 2000) { digitalWrite(places[lit].pin, LOW); lit = -1; }
}
