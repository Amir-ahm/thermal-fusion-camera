// What all other files share: the layout of the screen, the types for a camera picture and a heat
// picture, the state of the program (mode, HOLD, which sensors work), the messages of the libraries, and
// the line-up settings.
//
// Functions for the other files: ageOf (how long ago something was), countInsteadOfPrint and countIrqLine
// (installed by setup), heatX, levelAngle and levelMore (settings as they appear on the screen), loadTune
// and saveTune (settings in the flash memory), large (memory for big tables).
#pragma once

// --- Layout ---
// The picture on the screen. The camera chip delivers exactly this many dots, so nothing is stretched.
const int VW = 400, VH = 296;
const int VX = 8, VY = 12;        // its top left corner on the screen
const int SB_X = 416, SB_W = 64;  // the sidebar: its left edge and its width

// The picture in blocks of 4 x 4 dots (100 x 74): the grid on which heat and camera are brought together.
const int NX = VW / 4, NY = VH / 4;

// THERMAL and SCAN: colour number (0 to 255) of the surroundings. It is always the same calm blue, so
// that warm things stand out.
const int ROOM = 80;
const int STRIP_ROWS = 8;  // the picture is calculated and sent in strips of so many rows

// Colours for text and lines, in the 16 bits of the screen (5 red, 6 green, 5 blue).
const uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF, C_YELLOW = 0xFFE0;
const uint16_t C_RED = 0xF800, C_HOT = 0xFBA0, C_COLD = 0x5DDF, C_GREY = 0x8410;

// The part of the lens that is on the screen. zoom 1 = all of it; cx, cy = its middle, in degrees right
// and down from the middle of the lens.
struct View {
  float zoom, cx, cy;
  bool operator!=(const View& o) const { return zoom != o.zoom || cx != o.cx || cy != o.cy; }
};

// One finished camera picture.
struct CamPic {
  uint8_t* px;   // VW x VH dots, noise removed
  uint8_t* blk;  // the same in blocks of 4 x 4 dots (NX x NY)
  // Pictures behind each block in the average over time, 1 = only the newest. Filled on battery power
  // only.
  uint8_t* history;
  uint8_t tone[1024];  // brightness curve: camera brightness x 4 -> screen brightness
  int gain;            // how much the chip amplified (1 = not at all)
  int lines;           // how long it collected light, in rows of 56 us
  uint32_t at;         // when it was ready (millis); 0 = never
  uint32_t taken;      // when its first row was read (millis)
  View v;              // which part of the lens it shows
};

// One finished heat picture.
struct HeatPic {
  float t[768];               // 32 x 24 dots, deg C, noise removed, turned to match the camera picture
  float tMin, tMax, tCenter;  // MIN, MAX and SPOT for the sidebar
  // The cross lies on an edge between warm and cold, so SPOT is a mixture of both.
  bool mixed;
  // The sensor is still warming up: its numbers are up to 1 deg C too low.
  bool warming;
  // THERMAL: temperatures at the cold end of the colours, of the surroundings (colour number ROOM) and at
  // the hot end.
  float lo, usual, hi;
  float least, most;  // SCAN: the two ends without smoothing over time
  float hot;          // temperature of the hottest dots
  // When the older of its two halves came in (millis); 0 = never.
  uint32_t at;
  // When it was measured: the middle of the time for both halves (millis).
  uint32_t taken;
};

// Where the heat dots lie on the grid of blocks: the dot of block 0, and how many dots further the next
// block is.
struct Axis {
  float at, step;
};

// How the camera is turned (SCAN). The columns of m are the camera's right, down and ahead, seen from the
// surroundings. side: how far it is turned to the side, in radians; it goes on counting after a full
// circle.
struct Turn {
  float m[9], side;
};
enum Mode : uint8_t { FUSION, THERMAL, SCAN, NIGHT };
const char* const MODE_NAME[] = {"FUSION", "THERMAL", "SCAN", "NIGHT"};
const int MODES = 4;
Mode mode = FUSION;             // the mode on the screen
volatile bool camOK = false;    // the camera was found, at start-up or later
volatile bool camCame = false;  // it was found after start-up had given up on it
bool frozen = false;            // HOLD: the picture stands still
volatile bool thOK = false;     // the heat sensor was found, at start-up or later
// A mode was chosen, with the trigger or by a command. A sensor that is found late does not change it
// then.
bool clicked = false;
bool justFrozen = false;  // HOLD has just begun: draw the sidebar at once
// Restarts that nobody asked for, counted by cause: crashes, low voltage, heat sensor (see countStop).
uint32_t stops[3] = {};
// This start was planned (a program update), so Wi-Fi comes on by itself.
bool callPc = false;
int lastStop = -1;  // cause of the last restart: number in stops, -1 = a normal start
// A picture older than this (ms) is not live and is never shown as if it were.
const uint32_t OLD_MS = 700;
const uint32_t START_MS = 2500;  // no warnings in the first moment after a start (ms)

// Milliseconds since a time stamp. The stamp must be read before the clock: the tasks run on two
// processor cores, and a stamp that is renewed in between would give a negative age, which reads as 49
// days.
uint32_t ageOf(const volatile uint32_t& stamp) {
  const uint32_t then = stamp;
  return millis() - then;
}

// --- Messages of the libraries ---
// The messages of all libraries are counted and never printed, because of the camera library: its own
// task has only 2 KB of stack and printing needs more, so a single damaged picture (for example while the
// board writes to its flash memory) would crash the board. Its interrupt code prints as well, straight to
// the USB line and 2 ms each time: those lines are swallowed and counted, too.
volatile uint32_t libErrors = 0, irqLines = 0;
// When the camera library last threw away a damaged picture (millis). It says so just before it starts
// the next one, see fixShifted.
volatile uint32_t brokenAt = 0;
// Gets every character that the interrupt code prints.
void countIrqLine(char c) {
  if (c == '\n') irqLines = irqLines + 1;
}
const char* volatile libLastError = "";              // the last message, for the report "stat"
int countInsteadOfPrint(const char* fmt, va_list) {  // takes the place of vprintf
  libErrors = libErrors + 1;
  libLastError = fmt;
  if (strstr(fmt, "FB-SIZE")) brokenAt = millis();
  return 0;
}

// --- Line-up settings ---
// The settings ZOOM to LEVEL of config.h. They can be changed with the command "set" while the camera
// runs, and are then kept in the flash memory.
struct Tune {
  float zoom, heatX, heatY, heatW, heatH, level;
  uint8_t desk, spare[3];
};

// It is stored byte by byte and tuneSig adds up its bytes, so it must not contain gaps.
static_assert(sizeof(Tune) == 28, "Tune must have no padding");
const Tune TUNE_DEFAULT = {ZOOM, HEAT_X, HEAT_Y, HEAT_W, HEAT_H, LEVEL, DESK, {}};
// Goes up with every change; prepare() then works out the field of the heat sensor anew.
volatile uint32_t tuneCount = 0;
Tune tune = TUNE_DEFAULT;
float heatX() { return tune.desk ? -tune.heatX : tune.heatX; }  // as it appears on the screen

// How far the finished picture is turned, clockwise, in radians.
float levelAngle() { return (tune.desk ? -tune.level : tune.level) * (float)PI / 180; }

// A turned picture needs more than the screen shows, or its corners would stay empty: how many times as
// much the chip must deliver.
float levelMore() {
  const float a = fabsf(levelAngle());
  return cosf(a) + sinf(a) * VW / VH;
}
Preferences prefs;      // flash memory for settings; the other tasks open one of their own
Print* talk = &Serial;  // where answers go: USB, or the PC on the network
// State of Wi-Fi: off, looking for the network, connected (wireless.h)
enum { NET_OFF, NET_SEEK, NET_READY } net = NET_OFF;
bool pcKnown = false;  // a PC is connected and has proved that it knows the key
// This program came over the network and still has to prove itself (see keepProgram).
bool onTrial = false;

// Checksum of the values in config.h, stored with the settings. If a value there is changed and uploaded,
// the sums differ, and the new values win over settings made with "set".
uint32_t tuneSig() {
  uint32_t h = 2166136261u;
  const uint8_t* p = (const uint8_t*)&TUNE_DEFAULT;
  for (size_t i = 0; i < sizeof(Tune); i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

// Reads the stored settings into tune. Without valid ones the values of config.h stay.
void loadTune() {
  if (!prefs.begin("lineup", true)) return;
  if (prefs.getUInt("sig", 0) == tuneSig() && prefs.getBytesLength("tune") == sizeof(Tune))
    prefs.getBytes("tune", &tune, sizeof(Tune));
  prefs.end();
}

// Stores tune. Returns false if that failed: the settings then count only until the power is off. The
// settings are written first and their checksum last, so a power cut in between does no harm.
bool saveTune() {
  if (!prefs.begin("lineup", false)) return false;
  const bool ok =
      prefs.putBytes("tune", &tune, sizeof(Tune)) == sizeof(Tune) && prefs.putUInt("sig", tuneSig()) == 4;
  prefs.end();
  return ok;
}

// Memory for big tables that are not needed all the time, filled with zeros. It comes from the large
// external memory (PSRAM), because the fast internal memory is short while Wi-Fi is on: with these tables
// in it only 8 KB stay free, and the connection to the PC stumbles.
void* large(size_t bytes) {
  if (void* p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM)) return p;
  return calloc(1, bytes);
}
