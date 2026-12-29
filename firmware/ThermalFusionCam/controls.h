// Modes and trigger. A click goes to the next mode, holding the trigger freezes the picture, and
// holding it longer switches Wi-Fi on or off. setup starts a timer that calls watchTrigger; loop calls
// handleTrigger. modeAllowed and applyMode are also called by setup, loop and the command "mode".
#pragma once

// A mode can only be shown when the sensors that it draws with have been found.
bool modeAllowed(Mode m) {
  if (m == THERMAL) return thOK;
  if (m == NIGHT) return camOK;
  return thOK && camOK;
}

// The night lights are on in every mode, because every mode uses the camera. They stay off without a
// camera, and while their pin touches GND (checkLights).
void applyMode() {
  if (!lightsTested) checkLights(true);
  digitalWrite(PIN_IR_LED, lightsTested && !lightsShort);
}

void nextMode() {
  for (int i = 0; i < MODES; i++) {
    mode = Mode((mode + 1) % MODES);
    if (modeAllowed(mode)) break;
  }
  applyMode();
}

// A timer looks at the trigger every 5 ms: a picture takes up to 70 ms to draw, and a quick click fits
// in between. What has happened goes to the loop in a ring of 8: 'c' = click, 'h' = held for
// LONG_PRESS_MS, 'w' = held for RADIO_PRESS_MS.
volatile char presses[8];
volatile uint8_t pressIn = 0;
void pressed(char c) {
  presses[pressIn & 7] = c;
  pressIn = pressIn + 1;
}
void watchTrigger(void*) {
  static uint8_t same = 0;
  // wasOpen: a trigger that is jammed at switch-on does not count. It would freeze the picture for ever.
  static bool raw = false, down = false, longDone = false, radioDone = false, wasOpen = false;
  static uint32_t downAt = 0;
  const bool now = digitalRead(PIN_TRIGGER) == LOW;
  if (now != raw) {
    raw = now;
    same = 0;
    return;
  }
  // 15 ms steady is a real press, not a bouncing contact.
  if (same < 3) {
    same++;
    return;
  }
  if (!raw) wasOpen = true;
  if (raw && !down && wasOpen) {
    down = true;
    longDone = radioDone = false;
    downAt = millis();
  }
  if (down && !longDone && millis() - downAt > LONG_PRESS_MS) {
    longDone = true;
    pressed('h');
  }
  if (down && !radioDone && millis() - downAt > RADIO_PRESS_MS) {
    radioDone = true;
    pressed('w');
  }
  if (!raw && down) {
    down = false;
    if (!longDone) pressed('c');
  }
}

void radioByHand();
void handleTrigger() {
  static uint8_t pressOut = 0;
  while (pressOut != pressIn) {
    const char c = presses[pressOut++ & 7];
    // 'w', held for 3 s: Wi-Fi on or off. The picture was frozen on the way there, which is taken back.
    // 'h', held: freezes the picture or lets it run again. It latches, so the trigger can be let go.
    // 'c', a click: ends the freezing, or goes to the next mode.
    if (c == 'w') {
      freeze(false);
      radioByHand();
    } else if (c == 'h')
      freeze(!frozen);
    else if (frozen)
      freeze(false);
    else {
      clicked = true;
      nextMode();
    }
  }
}
