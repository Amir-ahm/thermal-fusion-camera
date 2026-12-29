/*
  Thermal Fusion Camera

  A hand-held camera that lays the picture of a heat sensor over the picture of a night camera, so that warm
  things stand out in a sharp picture. It can also collect measured heat over a whole scene.

  Hardware     ESP32-S3 board with an OV2640 camera (infrared, 160 degree lens), MLX90640 heat sensor
               (32 x 24 dots), 4.0" ST7796 SPI display (480 x 320), two infrared LEDs, one trigger button,
               battery with a voltage divider. All pins and settings are in config.h.
  Arduino IDE  Board "ESP32S3 Dev Module" (ESP32 core 3.2.1), PSRAM "OPI PSRAM", Flash Size "8MB",
               Partition Scheme "8M with spiffs (3MB APP/1.5MB SPIFFS)", Upload Speed "115200"
  Libraries    LovyanGFX, Adafruit MLX90640

  Modes        FUSION    the camera picture in grey; warm things glow red, orange and yellow
               THERMAL   the surroundings in blue, warm things in heat colours with the camera's edges
               SCAN      the camera is moved over the scene, and every measured place keeps its colour
               NIGHT     the camera picture alone
  Trigger      click = next mode, hold 0.4 s = freeze the picture (click or hold again = go on),
               hold 3 s = Wi-Fi on or off

  Commands over USB, 115200 baud, one per line. Once Wi-Fi is set up they also work over the network.
    get                      mode, battery and line-up settings
    set name=value ...       change line-up settings (zoom heatx heaty heatw heath level desk) and keep them
    defaults                 back to the line-up settings in config.h
    mode fusion|thermal|scan|night
    hold                     freeze the picture or go on, like holding the trigger for 0.4 s
    view                     the picture exactly as on the screen: 400 x 296 dots of 16 bits, and their sum
    stat                     health: run time, restarts, errors, age of the pictures, spare memory
    heat [zero=x]            temperatures in the middle; zero: the sensor reads x deg C too warm at 25 deg C
    stripes [learn|forget]   the camera chip's own column lines: strength, measure in the dark, forget
    batcheck                 test the battery pin with the chip's weak internal resistors
    baud n                   faster USB (up to 2000000) until 3 seconds after the last command
    wifi [set|on|off]        state; set name, password and key (as hex, USB only); on; off
    update bytes hmac        take a new program (network only)

  Files, in the order in which they are included
    BatteryGauge.h    battery voltage to percentage, low battery warning and stop
    config.h          pins and settings
    display.h         the screen's driver and its connection
    common.h          layout, types and state that several files share, line-up settings
    heat_sensor.h     reads the heat sensor, removes noise, finds SPOT, MIN and MAX (task "thermal")
    camera_chip.h     sets the camera chip: part of the lens, exposure, amplification, column lines
    row_lines.h       finds the lines that the camera chip leaves in columns and rows; brightness curve
    motion.h          follows the camera's movement, so that pictures can be averaged in the hand
    camera.h          light meter, noise removal, exposure control (task "camera")
    palette.h         colour tables and the dot pattern that hides the screen's colour steps
    level.h           turns the picture level
    fusion.h          brings heat and camera together
    scan.h            SCAN: a map of the measured heat all round the camera
    quiet_areas.h     removes noise within one picture where nothing can be averaged over time
    prepare.h         the work that is done once for each picture before it is drawn
    drawing.h         draws the picture row by row and sends it to the screen; short notices
    sidebar.h         numbers, warnings and battery beside the picture; check of the night lights
    controls.h        modes and trigger
    reports.h         answers to "heat", "stat" and "view"; changes of the line-up settings
    wireless.h        Wi-Fi: connection to a PC, new programs over the network
    commands.h        reads and runs the commands

  Processor core 0 runs the tasks "camera" and "thermal". Core 1 runs setup and loop: trigger, commands and
  drawing. A picture is never waited for without a time limit, so a sensor that fails does not stop the rest.
*/
#pragma GCC optimize("O3")  // The drawing is all arithmetic: speed matters more than size.
#include <LovyanGFX.hpp>
#include <Wire.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Update.h>
#include <mbedtls/md.h>
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
// The library only offers whole pictures and waits without a time limit. heat_sensor.h needs its single
// steps, which are private.
#define private public
#include <Adafruit_MLX90640.h>
#undef private
#include <algorithm>
#include "BatteryGauge.h"
#include "esp_camera.h"
#include "esp_log.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esp_rom_crc.h"
#include "soc/gpio_sig_map.h"

#include "config.h"
#include "display.h"
#include "common.h"
#include "heat_sensor.h"
#include "camera_chip.h"
#include "row_lines.h"
#include "motion.h"
#include "camera.h"
#include "palette.h"
#include "level.h"
#include "fusion.h"
#include "scan.h"
#include "quiet_areas.h"
#include "prepare.h"
#include "drawing.h"
#include "sidebar.h"
#include "controls.h"
#include "reports.h"
#include "wireless.h"
#include "commands.h"

// --- Setup and loop ---
// Restarts that nobody asked for are counted by cause: 0 = crash or watchdog, 1 = low voltage, 2 = the
// program itself, because the heat sensor hangs (see loop). The counts survive power off. lastStop: the
// cause of this start, -1 = none of these. callPc: a planned start (a new program, or back to the old
// one). It is not counted, and the radio comes on.
const char* const STOP_NAME[] = {"a crash", "low voltage", "the heat sensor"};
void countStop() {
  const esp_reset_reason_t r = esp_reset_reason();
  lastStop = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT ? 0
             : r == ESP_RST_BROWNOUT                                                                 ? 1
             : r == ESP_RST_SW                                                                       ? 2
                                                                                                     : -1;
  if (!prefs.begin("health", false)) return;
  const char* const key[] = {"crashes", "lowvolt", "rescue"};
  for (int i = 0; i < 3; i++) stops[i] = prefs.getUInt(key[i], 0);
  callPc = prefs.getBool("planned", false);
  if (callPc) {
    prefs.remove("planned");
    if (lastStop == 2) lastStop = -1;
  }
  if (lastStop >= 0) prefs.putUInt(key[lastStop], ++stops[lastStop]);
  prefs.end();
}

void setup() {
  Serial.begin(115200);
  // From here on the messages of the libraries are counted and not printed (see common.h). This must
  // come before the camera starts. A crash report is still printed, because it takes another way.
  esp_log_set_vprintf(countInsteadOfPrint);
  esp_rom_install_channel_putc(1, countIrqLine);
  pinMode(PIN_TRIGGER, INPUT_PULLUP);
  pinMode(PIN_IR_LED, OUTPUT);
  digitalWrite(PIN_IR_LED, LOW);

  loadTune();
  tft.init();
  tft.initDMA();
  tft.setRotation(screenTurn());
  tft.fillScreen(C_BLACK);
  tft.setFont(&fonts::Font4);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("Thermal Fusion Cam", 20, 20);

  buildPalette();
  buildOut();
  buildGlow();
  table565 = (uint16_t*)heap_caps_malloc(4 * 33 * 64 * 2, MALLOC_CAP_SPIRAM);
  if (table565) buildCool();
  countStop();
  if (lastStop >= 0) {
    char s[60];
    snprintf(s, sizeof s, "Restarted by itself: %s (%lu x so far)", STOP_NAME[lastStop],
             (unsigned long)stops[lastStop]);
    tft.setTextColor(C_RED, C_BLACK);
    tft.drawString(s, 20, 125, &fonts::Font2);
    tft.setTextColor(C_WHITE, C_BLACK);
  }
#if BATTERY_SENSE
  loadBattery();
#endif
  if (prefs.begin("heatcal", true)) {
    heatZero = prefs.getFloat("zero", 0);
    prefs.end();
  }
  if (!(fabsf(heatZero) <= 5)) heatZero = 0;  // This form is also true for NaN.
  plainNo = (uint8_t*)heap_caps_calloc(NN, 1, MALLOC_CAP_SPIRAM);
  side = (uint8_t*)heap_caps_calloc(NN, 1, MALLOC_CAP_SPIRAM);
  guide = (uint8_t*)heap_caps_calloc(NN, 1, MALLOC_CAP_SPIRAM);
  soft = (uint16_t*)heap_caps_calloc(NN, 2, MALLOC_CAP_SPIRAM);
  fitA = (int16_t*)heap_caps_calloc(NN, 2, MALLOC_CAP_SPIRAM);
  fitB = (int16_t*)heap_caps_calloc(NN, 2, MALLOC_CAP_SPIRAM);
  fitC = (int16_t*)heap_caps_calloc(NN, 2, MALLOC_CAP_SPIRAM);
  around = (Around*)heap_caps_calloc(1, sizeof(Around), MALLOC_CAP_SPIRAM);
  cover = (uint8_t*)heap_caps_calloc(CW * CH, 1, MALLOC_CAP_SPIRAM);
  calmTest();  // May the vector routines be used?
  steady = (Steady*)heap_caps_calloc(1, sizeof(Steady), MALLOC_CAP_SPIRAM);
  share = (uint8_t*)heap_caps_calloc(CW * CH, 1, MALLOC_CAP_SPIRAM);
  // The camera comes before anything else that takes fast memory: its driver needs 32 KB in one piece.
  camOK = initCamera();
  strip = (uint16_t*)heap_caps_malloc(VW * STRIP_ROWS * 2, MALLOC_CAP_DMA);
  strip2 = (uint16_t*)heap_caps_malloc(VW * STRIP_ROWS * 2, MALLOC_CAP_DMA);
  thOK = initThermal();
  Serial.printf("camera: %s, thermal: %s\n", camOK ? "ok" : "FAIL", thOK ? "ok" : "FAIL");
  if (thOK && thTries > 1) Serial.printf("heat sensor needed %d tries\n", thTries);

  tft.setFont(&fonts::Font2);
  tft.drawString(camOK ? "Camera   OK" : "Camera   NOT FOUND", 20, 70);
  tft.drawString(thOK ? "Thermal  OK" : "Thermal  NOT FOUND (check SDA/SCL)", 20, 95);
  // Without these buffers nothing can be drawn.
  if (!strip || !strip2 || !plainNo || !side || !guide || !soft || !fitA || !fitB || !fitC || !table565 ||
      !around || !cover || !share || !steady) {
    tft.drawString("Not enough memory. Set PSRAM to OPI PSRAM and upload again.", 20, 150);
    while (true) delay(1000);
  }
  // The start screen stays for 1.2 s, or 3 s when it shows an unwanted restart. Behind it, with the
  // night lights already on, the tasks learn the camera chip's lines and average the first pictures.
  if (!startCameraTask()) camOK = false;
  thBeat = millis();
  if (xTaskCreatePinnedToCore(thermalTask, "thermal", 6144, nullptr, 2, nullptr, 0) != pdPASS) thOK = false;
  applyMode();
  const uint32_t began = millis();
  do {
#if BATTERY_SENSE
    sampleBattery(true);
#endif
    delay(50);
  } while (ageOf(began) < (lastStop >= 0 ? 3000 : 1200));

  // Every 5 ms, see watchTrigger.
  const esp_timer_create_args_t look = {.callback = watchTrigger,
                                        .arg = nullptr,
                                        .dispatch_method = ESP_TIMER_TASK,
                                        .name = "trigger",
                                        .skip_unhandled_events = true};
  esp_timer_handle_t timer;
  if (esp_timer_create(&look, &timer) == ESP_OK) esp_timer_start_periodic(timer, 5000);
  startedAt = millis();
  startTrial();
  // The radio comes on after a planned start, or when the trigger is held at switch-on.
  if (callPc || digitalRead(PIN_TRIGGER) == LOW) { wifiOn(); }
  if (!modeAllowed(mode))
    nextMode();
  else
    applyMode();
  tft.fillScreen(C_BLACK);
  drawSidebarFrame();
}

// One round: trigger, commands, checks, one picture, and at most one item of the sidebar.
void loop() {
  static uint32_t lastSidebar = 0;
  // The heat sensor's library can wait for ever. If its task is silent for 15 s, only a restart helps.
  if (thOK && ageOf(thBeat) > 15000) esp_restart();
  // The heat sensor has been found after the start: show its numbers and, unless a mode has been
  // chosen, the mode that needs it.
  if (heatCame) {
    heatCame = false;
    startedAt = millis();
    drawSidebarFrame();
    if (!clicked && !frozen) {
      mode = camOK ? FUSION : THERMAL;
      applyMode();
    }
  }
  // The same for the camera. applyMode also switches the night lights on.
  if (camCame) {
    camCame = false;
    startedAt = millis();
    if (!clicked && !frozen) mode = thOK ? FUSION : NIGHT;
    applyMode();
  }
  handleTrigger();
  handleSerial();
  wireless();
  keepProgram();
#if BATTERY_SENSE
  sampleBattery();
  if (battery.stop) batteryEmpty();
#endif
  checkLights();
  remindScreen();
  // HOLD: the picture is only drawn again while a notice comes and goes.
  if (frozen && !noticeNow && !noticeFrom)
    delay(10);
  else
    drawFrame();
  // The sidebar begins a new round every half second, or at once after a change of mode or HOLD.
  static Mode sbMode = mode;
  if (sbMore || millis() - lastSidebar > 500 || justFrozen || mode != sbMode) {
    if (!sbMore || justFrozen || mode != sbMode) {
      sbRound++;
      lastSidebar = millis();
      sbMode = mode;
    }
    drawSidebar();
  }
}
