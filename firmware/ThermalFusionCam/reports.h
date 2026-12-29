// Answers to the commands "heat", "stat" and "view", and the line-up settings behind "get", "set" and
// "defaults". commands.h calls these functions in the loop task. The answers go to talk: USB, or the PC
// on the network. drawing.h draws the rows for sendView.
#pragma once

// --- Heat ---
// Stores the zero of the heat sensor (heatZero): it reads so many deg C too warm at 25 deg C. How to
// find the number with melting ice is described in docs/BUILD.md, step 17: SPOT on the ice, times 0.6.
// The correction is taken off as radiation: 1 deg C at 25 deg C is 1.3 deg C at 0 deg C, so the whole
// error would be SPOT / 1.3. About 80 % of that is enough, because a part of it may come from the bowl.
// The number lies in flash beside the copy of the sensor's calibration. Writing costs one camera
// picture, so it only happens on command. False: it counts now, but is forgotten at power off.
bool keepZero(float v) {
  heatZero = v;
  Preferences store;
  if (!store.begin("heatcal", false)) return false;
  // If the number stands there already, nothing is written.
  const bool ok = store.getFloat("zero", 0) == v || store.putFloat("zero", v) == sizeof v;
  store.end();
  return ok;
}
// The command "heat": one line for checks of the accuracy, in deg C. mid, least, most: mean, coldest
// and warmest of the 8 x 8 dots in the middle. spot, min, max: the numbers of the sidebar. usual: the
// surroundings in the picture. room: the temperature that things reflect. e: the emissivity HEAT_E.
// chip, vdd, blind0, blind1: the sensor's own temperature, its supply and its two blind dots.
void heatCommand(const char* arg) {
  if (arg) {
    char* end = nullptr;
    const float v = strncmp(arg, "zero=", 5) ? NAN : strtof(arg + 5, &end);
    if (!isfinite(v) || end == arg + 5 || *end || fabsf(v) > 5) {
      talk->println("error: heat zero=<-5 to 5>");
      return;
    }
    if (!keepZero(v)) {
      talk->println("error: set, but not saved");
      return;
    }
  }
  const HeatPic& h = *heatDraw;
  float mid = 0, lo = INFINITY, hi = -INFINITY;
  for (int y = 8; y < 16; y++)
    for (int x = 12; x < 20; x++) {
      const float t = h.t[y * 32 + x];
      mid += t / 64;
      lo = min(lo, t);
      hi = max(hi, t);
    }
  talk->printf(
      "ok up=%.2f live=%d age=%ld mid=%.2f least=%.2f most=%.2f spot=%.2f min=%.2f max=%.2f usual=%.2f "
      "room=%.2f warming=%d zero=%.3f e=%.3f ",
      millis() / 1000.0, heatLive() && !frozen, h.at ? (long)ageOf(h.at) : -1L, mid, lo, hi, h.tCenter,
      h.tMin, h.tMax, h.usual, heatRoom, h.warming, heatZero, HEAT_E);
  talk->printf("chip=%.2f chipstart=%.2f vdd=%.3f blind0=%.2f blind1=%.2f\n", (float)thChip, heatStart,
               heatVdd, heatBlind[0], heatBlind[1]);
}

// --- Line-up settings ---
void printTune() {
  talk->printf("zoom=%.2f heatx=%.2f heaty=%.2f heatw=%.2f heath=%.2f level=%.2f desk=%d", tune.zoom,
               tune.heatX, tune.heatY, tune.heatW, tune.heatH, tune.level, tune.desk);
}

// After a change of the settings: turns the screen if needed, and has the camera and the
// heat field set anew.
void applyTune() {
  if (tft.getRotation() != screenTurn()) {
    tft.setRotation(screenTurn());
    tft.fillScreen(C_BLACK);
    frameNow = C_BLACK;
    drawSidebarFrame();
  }
  camApply = true;  // The camera task does it after its next picture.
  tuneCount = tuneCount + 1;
}

// Changes one setting, limited to the range that makes sense. False: the name is not known, or v
// is not a number.
bool setTune(const char* k, float v) {
  if (!isfinite(v)) return false;  // NaN would pass the limits and stop the camera.
  if (!strcmp(k, "zoom")) tune.zoom = constrain(v, 1.0f, 3.0f);
  // The sensor sees 55 x 35 degrees, so more makes no sense.
  else if (!strcmp(k, "heatx"))
    tune.heatX = constrain(v, -15.0f, 15.0f);
  else if (!strcmp(k, "heaty"))
    tune.heatY = constrain(v, -15.0f, 15.0f);
  else if (!strcmp(k, "heatw"))
    tune.heatW = constrain(v, 45.0f, 65.0f);
  else if (!strcmp(k, "heath"))
    tune.heatH = constrain(v, 28.0f, 42.0f);
  else if (!strcmp(k, "level"))
    tune.level = constrain(v, -6.0f, 6.0f);
  else if (!strcmp(k, "desk"))
    tune.desk = v != 0;
  else
    return false;
  return true;
}

// The least working memory, in bytes, that a task has ever had left.
unsigned spareStack(const char* task) {
  TaskHandle_t t = xTaskGetHandle(task);
  return t ? uxTaskGetStackHighWaterMark(t) : 0;
}

// --- Health ---
// The command "stat": the state of the device as one long line of name=value. The names that begin
// with stack, and ram, give the least memory that has ever been left, in bytes. last is the last
// message of a library.
void printStat() {
  talk->printf(
      "ok up=%lus reset=%d crashes=%lu lowvolts=%lu rescues=%lu lights=%d liberr=%lu heatage=%ldms "
      "heatrestarts=%lu camage=%ldms camrestarts=%lu cammean=%d camgain=%d camlines=%d camwander=%.2f "
      "cambands=%.2f batvolts=%.2f batspread=%d "
      "heatcopy=%d heatdead=%d heatmisread=%lu heatcalc=%luus camcalc=%luus mixed=%lu shifted=%lu "
      "nonsense=%lu irqlines=%lu noiseraw=%.2f noiseshown=%.2f chip=%.1f usual=%.1f hot=%.1f "
      "prepus=%lu drawms=%lu calcms=%lu zoom=%.2f shift=%.2f turnright=%.1f turnup=%.1f tilt=%.1f "
      "seen=%d lost=%lu drawn=%lu blank=%lu cold=%lu heatframes=%lu camframes=%lu stack_cam=%u "
      "stack_camera=%u stack_heat=%u stack_loop=%u ram=%u button=%d presses=%u warning=\"%s\" last=\"",
      millis() / 1000, (int)esp_reset_reason(), (unsigned long)stops[0], (unsigned long)stops[1],
      (unsigned long)stops[2], lightsMv, (unsigned long)libErrors,
      thOK && heatDraw->at ? (long)ageOf(heatDraw->at) : -1L, (unsigned long)thRestarts,
      camOK && camDraw->at ? (long)ageOf(camDraw->at) : -1L, (unsigned long)camRestarts, camMean, camGain,
      camLines, camWander, camBands, battery.mv / 1000.0, batSpread, heatCopy, heatDead,
      (unsigned long)heatMisread, (unsigned long)heatCalcUs, (unsigned long)camCalcUs, (unsigned long)thMixed,
      (unsigned long)camShifted, (unsigned long)thNonsense, (unsigned long)irqLines, noiseRaw, noiseShown,
      thChip, heatDraw->usual, heatDraw->hot, (unsigned long)prepUs, (unsigned long)drawMs,
      (unsigned long)calcMs, camView.zoom, shift, atan2f(turn.m[2], turn.m[8]) * 180 / PI,
      -asinf(constrain(turn.m[5], -1.0f, 1.0f)) * 180 / PI,
      asinf(constrain(turn.m[3], -1.0f, 1.0f)) * 180 / PI, scan.part, (unsigned long)lost,
      (unsigned long)drawnFrames, (unsigned long)blankFrames, (unsigned long)coldFrames,
      (unsigned long)thFrames, (unsigned long)camFrames, camLibStack, spareStack("camera"),
      spareStack("thermal"), spareStack("loopTask"), (unsigned)ESP.getMinFreeHeap(),
      digitalRead(PIN_TRIGGER) == LOW, (unsigned)pressIn, warning);
  for (const char* c = libLastError; *c; c++)
    if (*c >= ' ' && *c != '"') talk->write(*c);
  // The heat sensor's wires: how often low in 200 looks.
  int sdaLow = 0, sclLow = 0;
  for (int i = 0; i < 200; i++) {
    sdaLow += !gpio_get_level((gpio_num_t)PIN_SDA);
    sclLow += !gpio_get_level((gpio_num_t)PIN_SCL);
    delayMicroseconds(20);
  }
  // The first letters of this program's own checksum. They tell which program is running.
  char prog[9] = "";
  esp_app_get_elf_sha256(prog, sizeof prog);
  talk->printf("\" sdalow=%d scllow=%d otheraddr=%d batstate=%s batlow=%d pin_mv=%d trial=%d prog=%s\n",
               sdaLow, sclLow, thOtherAddr, battery.state(), battery.low, batPinMv, onTrial, prog);
}

// Set by "baud": USB is faster until 3 seconds after the last command.
bool fastUsb = false;

// The command "view": the picture exactly as on the screen. A line of text, then 400 x 296 colours (2
// bytes each, the high byte first), then a line with the sum of all bytes.
void sendView() {
  if (!frozen) {
    takeNewestCam();
    takeHeat(camLive() ? camDraw : nullptr);
  }
  const CamPic* cam = camLive() ? camDraw : nullptr;
  const HeatPic* heat = heatLive() ? heatDraw : nullptr;
  prepare(cam, heat);
  noticeStep();
  talk->printf("VIEW 1 w=%d h=%d mode=%s zoom=%.2f\n", VW, VH, MODE_NAME[mode], cam ? cam->v.zoom : 0);
  uint32_t sum = 0;
  for (int y = 0; y < VH; y += STRIP_ROWS) {
    renderRows(y, STRIP_ROWS, cam, heat, strip);
    for (int i = 0; i < VW * STRIP_ROWS * 2; i++) sum += ((uint8_t*)strip)[i];
    // Too little has gone out: the PC is gone. Every further strip would wait another 10 seconds.
    if (talk->write((uint8_t*)strip, VW * STRIP_ROWS * 2) < (size_t)VW * STRIP_ROWS * 2) return;
  }
  talk->printf("END %08lx\n", (unsigned long)sum);
}
