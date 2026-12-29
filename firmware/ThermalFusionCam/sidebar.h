// The sidebar beside the picture (mode, warnings, temperatures, colour bar, battery) and the frame
// round the picture. Also the reading of the battery, the check of the night lights, and the last
// screen of an empty battery. loop calls drawSidebar, sampleBattery, batteryEmpty, checkLights and
// remindScreen; "batcheck" calls checkBatteryPin. Everything here runs in the loop task.
#pragma once

// Which way round the screen is. With the setting desk it is turned by 180 degrees.
uint8_t screenTurn() { return tune.desk ? TFT_ROTATION ^ 2 : TFT_ROTATION; }

// Drawing all words and numbers at once would hold up the next picture. So only what has changed is
// drawn, only one thing between two pictures, and every place at most once a round (half a second).
// Otherwise a number that keeps changing would leave no turn for the others. sbHas: what stands where,
// y = 0 is a free entry.
struct SbText {
  int y;
  uint32_t round;
  uint16_t colour;
  char s[14];
} sbHas[14] = {};
uint32_t sbRound = 1;
// sbDrew: something has been drawn since the last picture. sbMore: something is still waiting.
bool sbDrew = false, sbMore = false;
// May the caller draw now?
bool sbTurn() {
  if (sbDrew)
    sbMore = true;
  else {
    sbDrew = true;
    return true;
  }
  return false;
}
// Shows s at height y, in the middle of the sidebar, if something else stands there and it is its turn.
void sbText(const char* s, int y, uint16_t colour, const lgfx::IFont* font) {
  SbText* t = sbHas;
  while (t < sbHas + 13 && t->y && t->y != y) t++;
  if (t->y == y && ((t->colour == colour && !strncmp(t->s, s, sizeof t->s - 1)) || t->round == sbRound))
    return;
  if (!sbTurn()) return;
  t->y = y;
  t->round = sbRound;
  t->colour = colour;
  snprintf(t->s, sizeof t->s, "%s", s);
  tft.setFont(font);
  tft.setTextColor(colour, C_BLACK);
  tft.drawString(s, SB_X + SB_W / 2, y);
}

// A number stays as it stands there (shown) until the measurement is more than "by" away from it. So
// the last digit does not flicker between two values.
float stay(float now, float& shown, float by) {
  if (!(fabsf(now - shown) <= by)) shown = roundf(now * 10) / 10;
  return shown;
}
void sbTemp(float c, int y, uint16_t colour, const lgfx::IFont* font) {
  char s[12];
  if (!isfinite(c))
    strcpy(s, "--");
  else
    snprintf(s, sizeof s, "%.1f", USE_FAHRENHEIT ? c * 1.8f + 32 : c);
  sbText(s, y, colour, font);
}

BatteryGauge battery(BAT_LOSS);

int batSpread = 0;  // highest less lowest of the last 16 readings, in mV at the pin
// The middle one of these readings, in mV at the pin. It is also there when no battery voltage can
// be told from it.
int batPinMv = 0;

// The percentage that stood there when the camera was last switched off.
void loadBattery() {
  if (prefs.begin("battery", true)) {
    battery.saved = prefs.getChar("percent", -1);
    prefs.end();
  }
}

// The command "batcheck": reads the pin as it is, with the weak pull-up, with the weak pull-down, and
// as it is again. A pin without a wire follows both pulls to the ends of the range, while a connected
// divider holds against them, even with the power button off. The pin is never driven, and these
// readings do not go into the gauge.
void checkBatteryPin() {
  const gpio_num_t pin = (gpio_num_t)PIN_BATTERY;
  int lo[4], hi[4];
  auto readPin = [&](int i) {
    delayMicroseconds(1000);
    uint16_t mv[17];
    for (auto& x : mv) {
      delayMicroseconds(1 + (esp_random() & 31));
      x = analogReadMilliVolts(PIN_BATTERY);
    }
    std::sort(mv, mv + 17);
    lo[i] = mv[0];
    hi[i] = mv[16];
    return mv[8];
  };
  const int before = readPin(0);  // This also starts the converter.
  bool ok = rtc_gpio_pullup_en(pin) == ESP_OK;
  const int up = readPin(1);
  if (rtc_gpio_pullup_dis(pin) != ESP_OK) ok = false;
  if (rtc_gpio_pulldown_en(pin) != ESP_OK) ok = false;
  const int down = readPin(2);
  if (rtc_gpio_pulldown_dis(pin) != ESP_OK) ok = false;
  const int after = readPin(3);
  if (ok)
    talk->printf("ok pin_mv=%d up_mv=%d down_mv=%d after_mv=%d ranges_mv=%d-%d,%d-%d,%d-%d,%d-%d\n", before,
                 up, down, after, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], lo[3], hi[3]);
  else
    talk->println("error: battery pin test failed");
}

// Every 50 ms a burst of 16 readings goes to the gauge. starting: the start screen is still up.
void sampleBattery(bool starting = false) {
  static uint32_t last = 0;
  if (millis() - last < 50) return;
  last = millis();
  uint16_t one[16];
  // Readings that follow each other directly can all fall on the same part of an interference cycle of
  // about 33 us. So the times are spread at random. The first reading after the test of the night
  // lights (pin 2) is thrown away.
  (void)analogReadMilliVolts(PIN_BATTERY);
  for (auto& r : one) {
    delayMicroseconds(1 + (esp_random() & 31));
    r = analogReadMilliVolts(PIN_BATTERY);
  }
  const int mv = lroundf(BatteryGauge::burst(one) * BAT_TRUE);
  batPinMv = (one[7] + one[8]) / 2;
  batSpread = one[15] - one[0];
  battery.sample(last, mv);
  // The gauge needs a whole second. While the start screen is up, one good burst is enough to choose
  // the camera's noise filter.
  onBattery = starting && !battery.seen ? mv >= 2000 && mv <= 4400 : battery.valid;
  // The percentage survives power off, so that the same number stands there next time. It is written at
  // most every 20 s.
  static int kept = -1;
  static uint32_t keptAt = 0;
  if (battery.percent >= 0 && battery.percent != kept && (kept < 0 || ageOf(keptAt) > 20000) &&
      prefs.begin("battery", false)) {
    kept = battery.percent;
    keptAt = millis();
    prefs.putChar("percent", kept);
    prefs.end();
  }
}

void wifiOff();
// An empty battery must end in a clear message, not in a chain of restarts (the booster gives up, the
// battery recovers, the board starts again, and so on). The screen and the booster still draw current:
// only the power button ends that. This function does not return.
void batteryEmpty() {
  if (net != NET_OFF) wifiOff();
  for (const char* task : {"camera", "thermal"})
    if (TaskHandle_t h = xTaskGetHandle(task)) vTaskSuspend(h);
  digitalWrite(PIN_IR_LED, LOW);
  stopCameraClock();
  tft.fillScreen(C_BLACK);
  tft.setTextDatum(lgfx::textdatum_t::middle_center);
  tft.setTextPadding(0);
  tft.setTextColor(C_RED, C_BLACK);
  tft.drawString("BATTERY EMPTY", 240, 135, &fonts::Font4);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("Switch off, then charge", 240, 180, &fonts::Font4);
  for (;;) delay(1000);
}

// A test of the wire that switches the night lights. Every 10 seconds, for about a millisecond, the
// transistor is fed only by the weak pull-up of the pin (0.06 mA), and the voltage on that pin is
// measured. It is about 0.79 V with everything in place. The test finds a wire that is open or touches
// GND between the pin and the transistor. An LED without contact changes the voltage only a little and
// may go unnoticed. Three bad tests in a row give the warning NO LIGHTS.
int lightsMv = 0;
bool lightsBad = false;
// The pin touches GND. The lights then stay off until a test finds it free.
bool lightsShort = false;
// The first test is done before the lights are switched on for the first time (applyMode).
bool lightsTested = false;
// now: test at once.
void checkLights(bool now = false) {
  static uint32_t at = 0;
  static int bad = 0;
  if (!camOK || (!now && ageOf(at) < 10000)) return;
  lightsTested = true;
  at = millis();
  // A reading that says GND only counts when it comes three times.
  for (int k = 0; k < 3 && (!k || lightsMv < LIGHTS_LOW); k++) {
    analogReadMilliVolts(PIN_IR_LED);  // This makes it a measuring pin.
    rtc_gpio_pullup_en((gpio_num_t)PIN_IR_LED);
    delayMicroseconds(200);
    int mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_IR_LED);
    rtc_gpio_pullup_dis((gpio_num_t)PIN_IR_LED);
    lightsMv = mv / 8;
  }
  bad = lightsMv < LIGHTS_LOW || lightsMv > LIGHTS_HIGH ? bad + 1 : 0;
  lightsBad = bad >= 3;
  lightsShort = lightsMv < LIGHTS_LOW;
  pinMode(PIN_IR_LED, OUTPUT);
  digitalWrite(PIN_IR_LED, !lightsShort);
}

int barFor = -1;        // the mode the colour bar is drawn for, -1 = none
bool frameOld = false;  // the frame round the picture is to be drawn again
void sidebarLabels() {
  if (!thOK) return;
  sbText("MAX", 34, C_GREY, &fonts::Font0);
  sbText("SPOT", 74, C_GREY, &fonts::Font0);
  sbText("MIN", 126, C_GREY, &fonts::Font0);
  sbText(USE_FAHRENHEIT ? "deg F" : "deg C", 164, C_GREY, &fonts::Font0);
}
// Clears the sidebar. Everything in it is then drawn again, one thing after the other.
void drawSidebarFrame() {
  barFor = -1;
  for (SbText& t : sbHas) t.y = 0;
  tft.fillRect(SB_X, 0, SB_W, 320, C_BLACK);
  tft.setTextDatum(lgfx::textdatum_t::top_center);
  tft.setTextPadding(SB_W - 2);
}

// The colours of this mode, hot at the top. In NIGHT it is the brightness.
void drawColourBar() {
  for (int i = 0; i < 100; i++) {
    const int p = 255 - i * 255 / 99, g = 110;
    auto lim = [](int v) { return v < 0 ? 0 : v > 255 ? 255 : v; };
    tft.drawFastHLine(SB_X + 24, 184 + i, 16,
                      mode == THERMAL || mode == SCAN ? tft.color565(palR[p], palG[p], palB[p])
                      : mode == NIGHT
                          ? tft.color565(p, p, p)
                          : tft.color565(lim((g * mulR[p] >> 8) + addR[p]), lim((g * mulG[p] >> 8) + addG[p]),
                                         lim((g * mulB[p] >> 8) + addB[p])));
  }
}

// Within START_MS after this moment there are no warnings.
uint32_t startedAt = 0;
const char* warning = "";  // the red line under the mode's name

// A frame round the picture says at arm's length what the small red line says close up. Red: something
// has failed, or the battery is nearly empty. Yellow: the picture stands still (HOLD).
uint16_t frameNow = C_BLACK;
void drawFrameLine(uint16_t colour) {
  frameNow = colour;
  for (int i = 2; i <= 6; i++) tft.drawRect(VX - i, VY - i, VW + 2 * i, VH + 2 * i, colour);
}

// The screen gets its settings only once, at the start, and it cannot answer. After a loose contact it
// would stay white until the power is switched off. So every 5 seconds it gets the harmless part again:
// orientation, colour format, inversion, on, awake.
void remindScreen() {
  static uint32_t at = 0;
  if (ageOf(at) < 5000) return;
  at = millis();
  tft.setRotation(screenTurn());
  tft.invertDisplay(false);  // the driver adds TFT_INVERT itself
  tft.writecommand(0x29);    // display on
  tft.writecommand(0x11);    // sleep mode off
  // No text begins like this, so all of them are drawn again, one by one.
  for (SbText& t : sbHas)
    if (t.y) t.s[0] = 1;
  barFor = -1;
  frameOld = true;
  if (frozen) drawFrame();  // HOLD is not drawn all the time.
}

// Brings the sidebar up to date, at most one thing for each call; sbMore then says whether something is
// still waiting. Only a new colour of the frame comes at once.
void drawSidebar() {
  sbDrew = sbMore = false;
  sbText(frozen ? "HOLD" : MODE_NAME[mode], 6, frozen ? C_YELLOW : C_WHITE, &fonts::Font2);
  if (thOK && barFor != mode && sbTurn()) {
    barFor = mode;
    drawColourBar();
  }
  const bool noHeat = !frozen && (!thOK || (mode != NIGHT && !heatLive() && ageOf(startedAt) > START_MS));
  const bool noCam = !frozen && (!camOK || (!camLive() && ageOf(startedAt) > START_MS));
  warning = noHeat && noCam        ? "NO SENSORS"
            : noHeat               ? "NO HEAT"
            : noCam                ? "NO CAMERA"
            : lightsBad && !frozen ? "NO LIGHTS"
                                   : "";
  char s[16];
  // SCAN shows how much of the screen is measured. LOST, then GO BACK: it does not know where the
  // camera looks. Nothing is deleted, and as soon as a known place comes into view everything is there
  // again. SLOWER: the hand is too fast for the heat sensor, and nothing is written down.
  const bool tell = !*warning && mode == SCAN, off = !frozen && (lostAt || (fastAt && ageOf(fastAt) < 700));
  if (off)
    strcpy(s, !lostAt ? "SLOWER" : ageOf(lostAt) < 2000 ? "LOST" : "GO BACK");
  else
    snprintf(s, sizeof s, "%d%% seen", scan.part);
  sbText(tell ? s : warning, 25, !tell ? C_RED : off ? C_YELLOW : C_GREY, &fonts::Font0);
  // In HOLD heatDraw stands still, so the numbers belong to the picture.
  justFrozen = false;
  if (thOK && !heatLive()) {  // Old temperatures are never left standing.
    sbText("--", 46, C_GREY, &fonts::Font2);
    sbText("--", 88, C_GREY, &fonts::Font4);
    sbText("--", 138, C_GREY, &fonts::Font2);
  } else if (thOK) {
    static float most = NAN, spot = NAN, least = NAN;  // as they stand on the screen
    stay(heatDraw->tCenter, spot, 0.08f);
    stay(mode == SCAN ? scan.most : heatDraw->tMax, most, 0.15f);
    stay(mode == SCAN ? scan.least : heatDraw->tMin, least, 0.15f);
    sbTemp(max(most, spot), 46, C_HOT, &fonts::Font2);
    sbTemp(spot, 88, heatDraw->mixed ? C_YELLOW : C_WHITE, &fonts::Font4);
    sbTemp(min(least, spot), 138, C_COLD, &fonts::Font2);
  }
  // Yellow: the thing in the cross is too small, or only its edge is there, so the number is a mixture
  // with what is behind it. The same line says WARMING UP while the sensor's numbers are still too low.
  const bool closer = thOK && heatLive() && heatDraw->mixed;
  sbText(closer                                    ? "GO CLOSER"
         : thOK && heatLive() && heatDraw->warming ? "WARMING UP"
                                                   : "",
         115, closer ? C_YELLOW : C_GREY, &fonts::Font0);
#if BATTERY_SENSE
  // The percentage is not known in the first 8 seconds.
  if (!battery.valid)
    strcpy(s, "BAT?");
  else if (battery.percent < 0)
    strcpy(s, "--%");
  else
    snprintf(s, sizeof s, "%d%%", battery.percent);
  sbText(s, 298, battery.low || battery.lost() ? C_RED : battery.noisy ? C_YELLOW : C_GREY, &fonts::Font2);
#endif
  const uint16_t colour = frozen ? C_YELLOW : *warning || battery.low || battery.lost() ? C_RED : C_BLACK;
  if (colour != frameNow || (frameOld && sbTurn())) {
    frameOld = false;
    drawFrameLine(colour);
  }
  sidebarLabels();
}
