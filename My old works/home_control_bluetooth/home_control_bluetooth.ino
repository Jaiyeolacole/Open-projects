// Home control over Bluetooth, revision 2
// Arduino Uno, HC-05, four relay channels, buzzer
#include <SoftwareSerial.h>

SoftwareSerial bt(10, 11);
const int LOADS[4] = {6, 3, 12, 7};            // light 1, light 2, fan, wall outlet
const int BUZZER = 2;
bool on[4] = {false, false, false, false};     // each load remembers its own state

void apply(int i, bool state) { on[i] = state; digitalWrite(LOADS[i], state); }

void setup() {
  bt.begin(9600);
  pinMode(BUZZER, OUTPUT);
  for (int i = 0; i < 4; i++) { pinMode(LOADS[i], OUTPUT); apply(i, false); }
}

void loop() {
  if (!bt.available()) return;                 // act once per character received
  char c = bt.read();
  if (c >= '1' && c <= '4') apply(c - '1', !on[c - '1']);
  else if (c == '0') {                         // all off if anything is on, otherwise all on
    bool any = on[0] || on[1] || on[2] || on[3];
    for (int i = 0; i < 4; i++) apply(i, !any);
  } else return;
  tone(BUZZER, 1000, 200);
  bt.print("STATE ");
  for (int i = 0; i < 4; i++) bt.print(on[i] ? '1' : '0');
  bt.println();
}
