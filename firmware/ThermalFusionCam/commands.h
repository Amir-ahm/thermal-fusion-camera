// Reads command lines and runs them. All commands are listed at the top of ThermalFusionCam.ino. loop
// calls handleSerial for USB, wireless.h calls runCommand for lines from the network, and controls.h
// calls radioByHand. An answer is one line that begins with "ok" or "error"; only "view" sends a
// picture. Everything here runs in the loop task.
#pragma once

// The trigger has been held for 3 seconds: Wi-Fi off, or on for at least 10 minutes.
void radioByHand() {
  if (net != NET_OFF) {
    wifiOff();
    return;
  }
  netWait = 600000;
  wifiOn();
  if (net == NET_OFF) notice("WIFI IS NOT SET UP");
}

// The command "stripes": the camera chip's own column lines (see measureStripes). "learn" measures
// them, "forget" forgets them, and no word only shows how strong they are. The camera task does the
// work; this waits up to 5 s for it.
void stripesCommand(const char* a) {
  const bool learn = a && !strcmp(a, "learn");
  if (a && !learn && strcmp(a, "forget")) {
    talk->println("error: stripes learn or stripes forget");
    return;
  }
  if (a) {
    stripesAsk = learn ? 1 : 2;
    for (int i = 0; i < 500 && stripesAsk > 0; i++) delay(10);
  }
  float d = 0;
  for (int v : stripes) d += (float)v * v;
  if (stripesAsk)
    talk->printf("error: stripes %d (-1 no pictures, -2 too bright)\n", stripesAsk);
  else
    talk->printf("ok stripes size=%.2f now=%.2f\n", sqrtf(d / VW) / 256, stripesNow);
  stripesAsk = 0;
}

// Runs one command line, which is cut into words on the way. The answer goes to talk.
void runCommand(char* line) {
  char* cmd = strtok(line, " ");
  if (!cmd) return;
  if (!strcmp(cmd, "stripes")) {
    stripesCommand(strtok(nullptr, " "));
    return;
  }
  if (!strcmp(cmd, "heat")) {
    heatCommand(strtok(nullptr, " "));
    return;
  }
  if (!strcmp(cmd, "stat")) {
    printStat();
    return;
  }
  if (!strcmp(cmd, "view")) {
    sendView();
    return;
  }
  if (!strcmp(cmd, "hold")) {
    freeze(!frozen);
    talk->printf("ok hold=%d\n", frozen);
    return;
  }
  if (!strcmp(cmd, "baud")) {
    const char* b = strtok(nullptr, " ");
    talk->println("ok");
    if (talk != &Serial) return;  // Only USB has a speed to set.
    Serial.flush();
    delay(20);
    Serial.updateBaudRate(constrain(b ? atoi(b) : 115200, 115200, 2000000));
    fastUsb = true;
    return;
  }
  if (!strcmp(cmd, "wifi")) {
    wifiCommand(strtok(nullptr, " "));
    return;
  }
  if (!strcmp(cmd, "update")) {
    const char *n = strtok(nullptr, " "), *h = strtok(nullptr, " ");
    takeUpdate(n ? atoi(n) : 0, h ? h : "");
    return;
  }
#if BATTERY_SENSE
  if (!strcmp(cmd, "batcheck")) {
    checkBatteryPin();
    return;
  }
#endif
  if (!strcmp(cmd, "set")) {
    bool ok = true;
    for (char* kv = strtok(nullptr, " "); kv; kv = strtok(nullptr, " ")) {
      char* eq = strchr(kv, '=');
      if (eq) *eq = 0;
      char* end = eq ? eq + 1 : nullptr;
      const float v = eq ? strtof(eq + 1, &end) : 0;
      // "zoom=abc" must not count as 0.
      if (!eq || end == eq + 1 || *end || !setTune(kv, v)) ok = false;
    }
    applyTune();
    const bool saved = saveTune();
    talk->print(!ok     ? "error: unknown name or no number, the rest was set. Now "
                : saved ? "ok "
                        : "error: set, but not saved. Now ");
  } else if (!strcmp(cmd, "defaults")) {
    if (prefs.begin("lineup", false)) {
      prefs.clear();
      prefs.end();
    }
    tune = TUNE_DEFAULT;
    applyTune();
    talk->print("ok ");
  } else if (!strcmp(cmd, "mode")) {
    const char* want = strtok(nullptr, " ");
    bool done = !want;
    for (int i = 0; i < MODES; i++)
      if (want && !strcasecmp(want, MODE_NAME[i]) && modeAllowed(Mode(i))) {
        mode = Mode(i);
        clicked = true;  // chosen, just as with the trigger
        freeze(false);
        applyMode();
        done = true;
      }
    talk->printf("%s mode=%s ", done ? "ok" : "error: unknown mode, or its sensor is missing. Now",
                 MODE_NAME[mode]);
  } else if (!strcmp(cmd, "get")) {
    talk->printf("ok mode=%s bat=%.3f batpct=%d batstate=%s batlow=%d ", MODE_NAME[mode], battery.mv / 1000.0,
                 battery.percent, battery.state(), battery.low);
  } else {
    talk->println(
        "error: commands are get, set, defaults, mode, hold, view, stat, heat, stripes, batcheck, baud, wifi, update");
    return;
  }
  printTune();
  talk->print('\n');
}

// Collects characters from USB and runs every complete line.
void handleSerial() {
  static char buf[300];  // "wifi set" is the longest line.
  static int n = 0;
  static uint32_t lastAt = 0;
  if (Serial.available()) lastAt = millis();
  // No command for 3 seconds: the program on the PC is gone, so the speed goes back.
  else if (fastUsb && ageOf(lastAt) > 3000) {
    fastUsb = false;
    Serial.flush();
    Serial.updateBaudRate(115200);
  }
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      buf[n] = 0;
      if (n) runCommand(buf);
      n = 0;
    } else if (n < (int)sizeof buf - 1)
      buf[n++] = c;
  }
}
