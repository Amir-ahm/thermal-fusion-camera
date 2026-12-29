// The heat sensor MLX90640 (32 x 24 dots, connected over I2C): starting it, reading it, turning its raw
// numbers into deg C, removing the noise, and working out MIN, MAX, SPOT and the range of the colours.
//
// The sensor delivers half pictures, 16 a second: every second dot, like the black or the white fields of
// a chessboard. A task of its own (thermalTask) reads them. After each good half it puts a complete
// picture into a ring of the last 8 (heatPics). The drawing side fetches the heat that belongs to its
// camera picture with takeHeat and finds it in heatDraw.
//
// Called from outside: initThermal and thermalTask (setup), takeHeat and heatLive (drawing and reports).
#pragma once

Adafruit_MLX90640 mlx;

// Newest readings in deg C. Every half picture renews every second dot.
float thFrame[768];
portMUX_TYPE thLock = portMUX_INITIALIZER_UNLOCKED;

// The I2C controller is running. Without it the library would wait for ever.
bool heatBus = false;

// Frees the two wires. If the board restarts while the sensor is sending, the sensor can go on holding
// the data wire and is then "not found". A few clock pulses let it finish and let go.
void freeThermalBus() {
  Wire.end();
  heatBus = false;
  // High before they become outputs, so that no stray clock pulse gets out.
  gpio_set_level((gpio_num_t)PIN_SDA, 1);
  gpio_set_level((gpio_num_t)PIN_SCL, 1);
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN | INPUT_PULLUP);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN | INPUT_PULLUP);
  delayMicroseconds(5);
  // Only while the sensor holds the data wire: blind clock pulses can complete a half-sent command as
  // "write ones" and damage the sensor's own memory.
  for (int i = 0; i < 18 && !digitalRead(PIN_SDA); i++) {
    digitalWrite(PIN_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(PIN_SCL, HIGH);
    delayMicroseconds(5);
  }
  // "Start", then "stop": whatever was half-sent is dropped.
  digitalWrite(PIN_SDA, LOW);
  delayMicroseconds(5);
  digitalWrite(PIN_SDA, HIGH);
  delayMicroseconds(5);
}

// Reads one 16 bit register. Returns false if the sensor does not answer.
bool heatRead(uint16_t reg, uint16_t& value) {
  if (!heatBus) return false;
  Wire.beginTransmission(MLX90640_I2CADDR_DEFAULT);
  Wire.write(reg >> 8);
  Wire.write(reg & 255);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom((uint8_t)MLX90640_I2CADDR_DEFAULT, (uint8_t)2) != 2)
    return false;
  value = Wire.read() << 8;
  value |= Wire.read();
  return true;
}

bool heatWrite(uint16_t reg, uint16_t value) {
  if (!heatBus) return false;
  Wire.beginTransmission(MLX90640_I2CADDR_DEFAULT);
  for (uint8_t b : {reg >> 8, reg & 255, value >> 8, value & 255}) Wire.write(b);
  return Wire.endTransmission() == 0;
}

// Waits until the sensor has new data, at most so many ms. Returns false if there is none. The library
// waits for this without a time limit, so always ask here first.
bool heatReady(uint32_t ms) {
  const uint32_t t0 = millis();
  do {
    uint16_t status;
    if (!heatRead(0x8000, status)) return false;
    if (status & 0x0008) return true;  // bit 3 = new data
    vTaskDelay(1);
  } while (millis() - t0 < ms);
  return false;
}

volatile uint32_t heatMisread = 0;  // how often a calibration came out differently when read twice

// Dots without calibration: how many (-1 = not known yet) and which ones. They get the mean of their
// neighbours (fillDot).
int heatDead = -1;
bool heatCopy = false;  // the calibration came from the copy in the board's flash memory
int16_t heatDeadDot[32];

// Control register: chessboard pattern, 18 bit, THERMAL_HZ half pictures a second, both halves in turn.
const uint16_t HEAT_CONTROL = 0x1000 | 0x0800 | THERMAL_HZ << 7 | 0x0001;

// The calibration has been read. Once is enough, unless the sensor has to be restarted.
bool heatKnown = false;

// The library loops for ever on some damaged calibrations. So a separate task works the calibration out
// and is stopped after 3 seconds.
volatile bool calibrationDone = false;
// The library's answer is not used: it only complains about marked dots, and those are filled in from
// their neighbours (heatDeadDot).
void workOutCalibration(void* ee) {
  mlx.MLX90640_ExtractParameters((uint16_t*)ee, &mlx._params);
  calibrationDone = true;
  vTaskDelete(nullptr);
}
// Returns false if that did not succeed.
bool calibrationOK(uint16_t* ee) {
  TaskHandle_t helper = nullptr;
  calibrationDone = false;
  if (xTaskCreatePinnedToCore(workOutCalibration, "calibration", 8192, ee, 1, &helper, 1) != pdPASS)
    return false;
  for (int i = 0; i < 300 && !calibrationDone; i++) vTaskDelay(pdMS_TO_TICKS(10));
  if (!calibrationDone) vTaskDelete(helper);
  return calibrationDone;
}

// Starts the sensor: finds it, gets its calibration, writes its settings. Returns true only if data
// really arrives.
extern float heatZero;
bool startThermal() {
  if (!heatBus && !(heatBus = Wire.begin(PIN_SDA, PIN_SCL, 400000))) return false;
  Wire.setClock(400000);
  Wire.beginTransmission(MLX90640_I2CADDR_DEFAULT);  // is anybody there?
  if (Wire.endTransmission() != 0) return false;
  if (!heatKnown) {
    // The sensor's own calibration, 832 numbers. The board keeps a checked copy in its flash memory and
    // asks the sensor only for its serial number, because a disturbance during the long read-out can
    // damage the memory of the sensor.
    static uint16_t ee[2][832];
    uint16_t id[3];
    for (int i = 0; i < 3; i++)
      if (!heatRead(0x2407 + i, id[i])) return false;
    heatCopy = false;
    // A Preferences object of its own: the main one may be in use by the other core.
    Preferences store;
    if (store.begin("heatcal", true)) {
      heatCopy = store.getBytesLength("ee") == sizeof ee[0] &&
                 store.getBytes("ee", ee[0], sizeof ee[0]) == sizeof ee[0] &&
                 !memcmp(ee[0] + 7, id, sizeof id);
      store.end();
    }
    // A new sensor: read everything twice, compare, keep it.
    if (!heatCopy) {
      if (!mlx.i2c_dev) {
        mlx.i2c_dev = new Adafruit_I2CDevice(MLX90640_I2CADDR_DEFAULT, &Wire);
        if (!mlx.i2c_dev->begin()) return false;
      }
      if (mlx.MLX90640_DumpEE(0, ee[0]) != 0 || mlx.MLX90640_DumpEE(0, ee[1]) != 0 ||
          memcmp(ee[0], ee[1], sizeof ee[0])) {
        heatMisread = heatMisread + 1;
        return false;
      }
    }
    if (!mlx.i2c_dev) {
      mlx.i2c_dev = new Adafruit_I2CDevice(MLX90640_I2CADDR_DEFAULT, &Wire);
      if (!mlx.i2c_dev->begin()) return false;
    }
    // Dots that the maker has marked: 0 = without calibration, lowest bit = outlier.
    heatDead = 0;
    for (int i = 0; i < 768; i++)
      if ((ee[0][64 + i] == 0 || (ee[0][64 + i] & 1)) && heatDead < 32) heatDeadDot[heatDead++] = i;
    if (!calibrationOK(ee[0])) return false;
    if (!heatCopy && store.begin("heatcal", false)) {
      store.putBytes("ee", ee[0], sizeof ee[0]);
      store.remove("zero");  // It belonged to the sensor before this one.
      heatZero = 0;
      store.end();
    }
    heatKnown = true;
  }
  // All settings are written in one go and read back. The library would change them bit by bit on top of
  // whatever is there: once wrong, they would stay wrong until the power is cut.
  uint16_t got = 0;
  if (!heatWrite(0x800D, HEAT_CONTROL) || !heatRead(0x800D, got) || got != HEAT_CONTROL) return false;
  Wire.setClock(I2C_HZ);
  // A sensor that answers but never has data does not work either.
  return heatReady(1500);
}

int thTries = 0;  // how many tries the sensor needed at start-up

// At start-up: up to 5 tries. If all fail, thermalTask goes on looking.
bool initThermal() {
  for (thTries = 1; thTries <= 5; thTries++) {
    freeThermalBus();
    if (startThermal()) return true;
    delay(200);
  }
  return false;
}

// The last heat pictures, one every 64 ms. They lie in the large memory.
const int HEATS = 8;
// heatShown is the one being drawn, made from them by takeHeat; heatDraw points to it.
HeatPic *heatPics = nullptr, heatShown = {}, *const heatDraw = &heatShown;
// How many heat pictures there have been. The next one goes to place heatCount % HEATS.
volatile uint32_t heatCount = 0;
// Mean change of a dot between two pictures, in deg C: as measured, and after the noise removal.
volatile float noiseRaw = 0, noiseShown = 0;
volatile uint32_t thBeat = 0;      // when the heat task last did anything (millis)
volatile uint32_t thRestarts = 0;  // restarts of the sensor while running
// Working time for a heat and for a camera picture in us; half pictures thrown away because they may be a
// mix.
volatile uint32_t heatCalcUs = 0, camCalcUs = 0, thMixed = 0;
volatile float thChip = 30;        // temperature of the sensor chip itself, deg C
volatile uint32_t thNonsense = 0;  // half pictures thrown away because they could not be true
volatile uint32_t thFrames = 0;    // good half pictures since the start

// Was there a camera or a heat picture on the screen, when HOLD began (held) and in the last picture
// drawn (drawn)?
bool heldCam = false, heldHeat = false, drawnCam = false, drawnHeat = false;
// May the heat be shown? Not if it is old, or if there was none when HOLD began.
bool heatLive() { return frozen ? heldHeat : thOK && heatDraw->at && ageOf(heatDraw->at) < OLD_MS; }

// If the sensor is not at its own address: the first other address that answers, 0 = none.
volatile int thOtherAddr = -1;
volatile bool heatCame = false;  // the sensor was found after start-up had given up on it

// Not found at start-up: goes on looking every 2 seconds, for example until a loose wire is pushed back
// in.
void lookForSensor() {
  while (!thOK) {
    thBeat = millis();
    freeThermalBus();
    if (startThermal()) {
      thOK = heatCame = true;
      return;
    }
    int other = 0;
    for (uint8_t a = 1; heatBus && a < 127 && !other; a++) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) other = a;
    }
    thOtherAddr = other;
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

// Temperature of the room in deg C, NAN = not known yet. It is what the camera mostly sees, averaged over
// 2 minutes (see thermalTask). heatDegrees needs it, because what a surface reflects is the heat of the
// room.
float heatRoom = NAN;
// For the command "heat": supply voltage of the sensor, its two blind dots (see heatDegrees), its
// temperature at the start.
float heatVdd = 0, heatBlind[2] = {}, heatStart = NAN;

// Correction from a test with ice water (command "heat zero=1.2", see keepZero): this camera reads so
// many deg C too warm at 25 deg C. It is taken off as radiation, because that is what an unevenly warm
// housing or an aged sensor adds: 1.0 at 25 deg C is 1.3 at 0, 0.9 at 34 and 0.7 at 70 deg C.
float heatZero = 0;

// Raw numbers -> deg C, for the dots of one half picture. raw: the sensor's 832 numbers, then the control
// register and which half it is. vdd: supply in V, ta: temperature of the chip. out: 768 dots, those of
// the other half stay as they are.
//
// This is the formula of the library (MLX90640_CalculateTo) with two changes. It uses single instead of
// double precision: the same result to 0.001 deg C in a fraction of the 9.5 ms, which the camera task on
// the same core needs more. And the reflected temperature is that of the room (heatRoom). The library
// takes the chip's less 8 deg C; in a warm case (chip 43, room 25 deg C) that makes everything 0.5 deg C
// too cold, and it drifts while the case warms up.
void heatDegrees(const uint16_t* raw, float vdd, float ta, float emissivity, float* out) {
  const paramsMLX90640& k = mlx._params;
  const auto toFourth = [](float t) {
    t += 273.15f;
    t *= t;
    return t * t;
  };
  const float ta4 = toFourth(ta), tr4 = toFourth(isfinite(heatRoom) ? heatRoom : ta - 8),
              around = tr4 - (tr4 - ta4) / emissivity - heatZero * 1.06e8f, warm = ta - 25, over = vdd - 3.3f;
  const float ktaUnit = ldexpf(1, -k.ktaScale) * warm, kvUnit = ldexpf(1, -k.kvScale) * over,
              alphaUnit = 0.000001f * ldexpf(1, k.alphaScale) * (1 + k.KsTa * warm);
  const float range[4] = {1 / (1 + k.ksTo[0] * 40), 1, 1 + k.ksTo[1] * k.ct[2],
                          (1 + k.ksTo[1] * k.ct[2]) * (1 + k.ksTo[2] * (k.ct[3] - k.ct[2]))};
  const float gain = (float)k.gainEE / (int16_t)raw[778], cold = 1 - k.ksTo[1] * 273.15f;
  const int half = raw[833], mode = (raw[832] & 0x1000) >> 5;
  const bool own = mode == k.calibrationModeEE;
  // The two blind dots of the sensor: what it measures without any heat. The 55 degree type does not use
  // them for the result (k.tgc is 0), but they show how unevenly warm its housing is.
  const float blind =
      (int16_t)raw[half ? 808 : 776] * gain -
      (k.cpOffset[half] + (half && !own ? k.ilChessC[0] : 0)) * (1 + k.cpKta * warm) * (1 + k.cpKv * over);
  heatBlind[half] += (blind - heatBlind[half]) * 0.03f;
  heatVdd = vdd;
  for (int i = 0; i < 768; i++) {
    const int line = i >> 5 & 1;
    if ((mode ? line ^ (i & 1) : line) != half) continue;
    float ir = (int16_t)raw[i] * gain - k.offset[i] * (1 + k.kta[i] * ktaUnit) * (1 + k.kv[i] * kvUnit);
    if (!own)
      ir += k.ilChessC[2] * (2 * line - 1) -
            k.ilChessC[1] * (((i + 2) / 4 - (i + 3) / 4 + (i + 1) / 4 - i / 4) * (1 - 2 * line));
    ir = (ir - k.tgc * blind) / emissivity;
    const float a = alphaUnit / k.alpha[i];
    // A first estimate, then the exact value with the sensitivity for that temperature range.
    float to =
        sqrtf(sqrtf(ir / (a * cold + sqrtf(sqrtf(a * a * a * (ir + a * around))) * k.ksTo[1]) + around)) -
        273.15f;
    const int r = to < k.ct[1] ? 0 : to < k.ct[2] ? 1 : to < k.ct[3] ? 2 : 3;
    out[i] = sqrtf(sqrtf(ir / (a * range[r] * (1 + k.ksTo[r] * (to - k.ct[r]))) + around)) - 273.15f;
  }
}

uint32_t readyAt = 0;  // when the newest half was finished (millis)

// Reads one half picture into thFrame. Returns 0 or 1 = which half; -1 = failed; -2 = the next half
// arrived while reading, so this one may be a mix and does not count.
//
// The sensor measures without a break, about 64 ms for each half, and every question on its wires
// disturbs it: with a question every ms all dots jump up and down together. So it is left alone until the
// next half is nearly due.
int readHalf() {
  static uint16_t raw[834];
  uint16_t status;
  const uint32_t since = millis() - readyAt;
  if (since < 60) vTaskDelay(pdMS_TO_TICKS(60 - since));
  if (!heatReady(1000)) return -1;
  readyAt = millis();
  if (!heatWrite(0x8000, 0x0030)) return -1;  // mark it as taken
  if (mlx.MLX90640_I2CRead(0, 0x0400, 832, raw) != 0 || !heatRead(0x8000, status)) return -1;
  if (status & 0x0008) return -2;
  const uint32_t t0 = micros();
  raw[832] = HEAT_CONTROL;
  raw[833] = status & 1;
  const float ta = mlx.MLX90640_GetTa(raw, &mlx._params);
  // The chip's temperature cannot jump. If it does, this half was damaged on the way, unless it stays
  // like that for 8 halves.
  static int odd = 0;
  if (!(ta > -45 && ta < 100) || (thFrames && fabsf(ta - thChip) > 5 && ++odd < 8)) return -1;
  if (odd >= 8) thChip = ta;
  odd = 0;
  if (!isfinite(heatStart)) heatStart = ta;
  thChip = thChip + (ta - thChip) * (thFrames ? 0.02f : 1);
  heatDegrees(raw, mlx.MLX90640_GetVdd(raw, &mlx._params), ta, HEAT_E, thFrame);
  heatCalcUs = micros() - t0;
  return raw[833];
}

// Noise removal for the picture. One reading of a dot scatters by 0.54 deg C. A dot that hardly changes
// is averaged over many readings, one that really changes is followed at once. "Really" means: the dot
// and its 4 corner neighbours together by 0.4 to 0.9 deg C (a moving hand), or the dot alone by 1.3 to
// 2.3 deg C (something small). See calmHeat.
//
// thCalm: the result, deg C. thStep: how much each dot has just moved.
float thCalm[768], thStep[768];
bool thSilent[768];  // no usable number from this dot at the moment
// SCAN, and the camera is being turned: the whole picture changes, so it is averaged less.
volatile bool sweeping = false;

// The numbers in the sidebar have an average of their own, a longer one. thCalm follows a dot at once
// when chance looks like movement, so the smallest and the largest of all dots would be 0.7 deg C beside
// the truth on an even wall, and would jump.
//
// The noise of the sensor is purely random, and its size is known for every dot from the sensitivity:
// 0.43 deg C for one reading in the middle, 0.60 in the corners, more for cold things (1.3 times at
// 0 deg C). So a dot in which nothing changes is averaged over 24 readings = 3 s. It starts anew when
// chance cannot be the reason: its own readings prove it (one far beyond the noise, or two in a row that
// agree), or it changes together with its neighbours.
struct Steady {
  // In deg C: the average; the newest difference to it; the one before; the last few together. noise: how
  // much one reading of a dot scatters, in units of 0.5 deg C.
  float t[768], d[768], was[768], lately[768], noise[768];
  uint8_t n[768];  // how many readings are in t
  bool sure[768];  // it began with a proof of its own
};
Steady* steady = nullptr;  // 17 KB, in the large memory

// d: how much each dot of this half differs from thCalm, without what all dots have in common.
void steadyHeat(int half, const float* d) {
  Steady& q = *steady;
  const float unit = 0.057f * ldexpf(1, -mlx._params.alphaScale);
  for (int i = 0; i < 768; i++)
    if ((((i >> 5) ^ i) & 1) == half) {
      const float k = max(298 / (q.t[i] + 273), 1.0f),
                  r = q.noise[i] = unit * mlx._params.alpha[i] * k * k * k;
      q.d[i] = thCalm[i] + d[i] - q.t[i];
      q.lately[i] += (constrain(q.d[i], -2 * r, 2 * r) - q.lately[i]) * 0.35f;
    }
  for (int y = 0; y < 24; y++)
    for (int x = (y ^ half) & 1; x < 32; x += 2) {
      const int i = y * 32 + x;
      float all = q.d[i], late = q.lately[i];
      int m = 1, n = q.n[i];
      // Its 4 corner neighbours belong to the same half.
      auto add = [&](int j) {
        all += q.d[j];
        late += q.lately[j];
        m++;
      };
      if (y > 0 && x > 0) add(i - 33);
      if (y > 0 && x < 31) add(i - 31);
      if (y < 23 && x > 0) add(i + 31);
      if (y < 23 && x < 31) add(i + 33);
      // m dots together scatter by the root of m times as much as one. twice: two readings in a row that
      // agree. once: a single one far beyond the noise.
      const float r = q.noise[i], root = sqrtf(m) * r, own = q.d[i], both = own + q.was[i];
      const bool twice = n && fabsf(both) > 4.3f * r && fabsf(own - q.was[i]) < 2.1f * r,
                 once = n && !twice && fabsf(own) > 3.1f * r;
      if (!n || twice || once || fabsf(all) > 2.4f * root || fabsf(q.lately[i]) > 1.1f * r) {
        n = 0;
        q.sure[i] = twice || once;
        q.lately[i] = 0;
      }
      // It drifts a little, together with its neighbours: the old average keeps the weight of 2 readings
      // only.
      else if (fabsf(late) > root)
        n = min(n, 2);
      n = twice ? 2 : min(n + 1, 24);
      const float step = twice ? both / 2 : own / n;
      q.t[i] += step;
      q.was[i] = own - step;
      q.n[i] = n;
    }
}

// Takes the newest half of thFrame into thCalm, and through steadyHeat into steady.
void calmHeat(int half) {
  static float *const d = (float*)large(2 * 768 * sizeof(float)), *const last = d + 768;
  // One bit per half: the first picture is taken as it is.
  static uint8_t seen = 0;
  const bool first = !(seen & 1 << half);
  float raw = 0, shown = 0;
  for (int i = 0; i < 768; i++) {
    if ((((i >> 5) ^ i) & 1) != half) continue;
    thSilent[i] = !isfinite(thFrame[i]);
    if (thSilent[i]) thFrame[i] = first ? 25 : thCalm[i];  // an unusable dot keeps its last value
    // A dot without calibration is filled in later and must not count here.
    for (int n = 0; n < heatDead; n++)
      if (heatDeadDot[n] == i) {
        thFrame[i] = thCalm[i];
        thSilent[i] = true;
      }
    if (first) thCalm[i] = last[i] = thFrame[i];
    d[i] = thFrame[i] - thCalm[i];
    raw += fabsf(thFrame[i] - last[i]);
    last[i] = thFrame[i];
  }
  if (!first) {
    // Each half comes in a little too warm or too cold as a whole, at random and by up to 0.8 deg C,
    // which looks like a shimmering chessboard. The middle one of all changes shows it. What the last
    // pictures have in common is real (another wall, a warmer room) and is followed: half a degree in
    // 1.5 s.
    static float* const mid = (float*)large(384 * sizeof(float));
    int n = 0;
    for (int i = 0; i < 768; i++)
      if ((((i >> 5) ^ i) & 1) == half) mid[n++] = d[i];
    std::nth_element(mid, mid + 192, mid + 384);
    static float lately = 0;
    const float off = mid[192];
    // A large change of the whole picture is taken over at once further down. It must not count here as
    // well, or it would be added twice.
    if (fabsf(off) >= 2.3f)
      lately = 0;
    else
      lately += (off - lately) * 0.2f;
    const float real = lately - constrain(lately, -0.07f, 0.07f),
                drop = fabsf(off) < (sweeping ? 0.4f : 1.2f) ? (off - real) * 0.85f : 0;
    for (int i = 0; i < 768; i++)
      if ((((i >> 5) ^ i) & 1) == half) d[i] -= drop;
    for (int n = 0; n < heatDead; n++)
      if ((((heatDeadDot[n] >> 5) ^ heatDeadDot[n]) & 1) == half) d[heatDeadDot[n]] = 0;
  }
  seen |= 1 << half;
  steadyHeat(half, d);
  const float calm = sweeping ? 0.4f : 0.08f;
  for (int y = 0; y < 24; y++)
    for (int x = (y ^ half) & 1; x < 32; x += 2) {
      float m = d[y * 32 + x];  // itself and its 4 corner neighbours (same half)
      int n = 1;
      if (y > 0 && x > 0) {
        m += d[(y - 1) * 32 + x - 1];
        n++;
      }
      if (y > 0 && x < 31) {
        m += d[(y - 1) * 32 + x + 1];
        n++;
      }
      if (y < 23 && x > 0) {
        m += d[(y + 1) * 32 + x - 1];
        n++;
      }
      if (y < 23 && x < 31) {
        m += d[(y + 1) * 32 + x + 1];
        n++;
      }
      // all: the group has moved. At the rim, with fewer neighbours, chance looks more like movement, so
      // it counts for less there. one: this dot alone has moved.
      const float own = d[y * 32 + x],
                  all = constrain((fabsf(m / n) * (n < 5 ? 0.8f : 1.0f) - 0.4f) * 2, 0.0f, 1.0f),
                  one = constrain(fabsf(own) - 1.3f, 0.0f, 1.0f);
      const float step = (calm + (1 - calm) * max(all * sqrtf(all), one)) * own;  // 0.08 = calm, 1 = at once
      thCalm[y * 32 + x] += step;
      thStep[y * 32 + x] = step;
      shown += fabsf(step);
    }
  noiseRaw = noiseRaw + (raw / 384 - noiseRaw) * 0.05f;
  noiseShown = noiseShown + (shown / 384 - noiseShown) * 0.05f;
}

// A dot without calibration gets the mean of its neighbours, which belong to the other half.
void fillDot(float* p, int i) {
  const int x = i & 31, y = i >> 5;
  float t = 0;
  int k = 0;
  if (x > 0) {
    t += p[i - 1];
    k++;
  }
  if (x < 31) {
    t += p[i + 1];
    k++;
  }
  if (y > 0) {
    t += p[i - 32];
    k++;
  }
  if (y < 23) {
    t += p[i + 32];
    k++;
  }
  p[i] = t / k;
}

// The copy for the screen. MIN, MAX and SPOT don't use it.
float thShow[768];
// Makes it from thCalm in three steps, which bring the error of a dot from 0.43 down to 0.27 deg C.
// newest: the half that has just come in.
void cleanHeat(int newest) {
  static float* const s = (float*)large(768 * sizeof(float));
  float* p = thShow;
  memcpy(p, thCalm, sizeof thShow);
  auto near = [](int i, int* nb) {
    const int x = i & 31;
    int n = 0;
    if (x) nb[n++] = i - 1;
    if (x < 31) nb[n++] = i + 1;
    if (i >= 32) nb[n++] = i - 32;
    if (i < 736) nb[n++] = i + 32;
    return n;
  };
  int nb[4];
  // 1. Dots whose turn it was not, but whose neighbours have all moved, are taken along.
  for (int i = 0; i < 768; i++) {
    if ((((i >> 5) ^ i) & 1) == newest || !(i & 31) || (i & 31) == 31 || i < 32 || i >= 736) continue;
    near(i, nb);
    const float m = thStep[nb[0]] + thStep[nb[1]] + thStep[nb[2]] + thStep[nb[3]];
    if (m > 3.2f) p[i] = max(p[i], min(min(p[nb[0]], p[nb[1]]), min(p[nb[2]], p[nb[3]])));
    if (m < -3.2f) p[i] = min(p[i], max(max(p[nb[0]], p[nb[1]]), max(p[nb[2]], p[nb[3]])));
  }
  // 2. The two halves of the chessboard are balanced against each other.
  for (int i = 0; i < 768; i++) {
    const int n = near(i, nb);
    float sum = 0;
    for (int j = 0; j < n; j++) sum += p[nb[j]];
    s[i] = (((i >> 5) ^ i) & 1 ? -0.5f : 0.5f) * (p[i] - sum / n);
  }
  std::nth_element(s, s + 384, s + 768);
  const float bias = constrain(s[384], -0.65f, 0.65f);
  for (int i = 0; i < 768; i++) p[i] += ((i >> 5) ^ i) & 1 ? bias : -bias;
  // 3. Small differences between neighbours are smoothed, real edges stay.
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 32; x++) {
      const float v = p[y * 32 + x];
      float acc = 0;
      for (int dy = -1; dy <= 1; dy++) {
        const float* r = p + constrain(y + dy, 0, 23) * 32;
        for (int dx = -1; dx <= 1; dx++) {
          if (!dx && !dy) continue;
          const float d = r[constrain(x + dx, 0, 31)] - v, k = 1.92f - fabsf(d);
          if (k > 0) acc += (dx && dy ? 1 : 2) * d * (k > 1.28f ? 1.28f : k);
        }
      }
      s[y * 32 + x] = v + acc * (1 / 20.48f);
    }
  memcpy(p, s, sizeof thShow);
}

// Returns the temperature of the surroundings. s: all 768 dots in ascending order. before: the last
// result, so that it does not jump to and fro. warm: from here on an area counts less and less.
//
// Surroundings are large even areas, so they appear as bands of 1.5 deg C that hold many dots. The search
// begins with the fullest band, or a colder one that is nearly as full. A warmer area belongs to the
// surroundings, too, if it fills more than 22 to 30 % of the picture: a ceiling can be 2 deg C warmer
// than the walls. But skin is an even area as well, and can be as cool as 30 deg C after cold water. So
// at skin temperature such an area may only be 2 to 3 deg C warmer than the rest. The temperature of the
// sensor chip says nothing about the room and is not used: after a cold start nearly the whole picture
// would glow.
float surroundings(const float* s, float before, float warm) {
  // For every dot: how full the band is that ends there, and where that band begins.
  static float* const full = (float*)large(768 * sizeof(float));
  static int16_t* const from = (int16_t*)large(768 * sizeof(int16_t));
  auto middle = [&](int i) { return s[(i + from[i]) / 2]; };
  for (int i = 0, j = 0; i < 768; i++) {
    while (s[i] - s[j] > 1.5f) j++;
    from[i] = j;
    full[i] = (i - j + 1) / 768.0f * (1 - 0.3f * constrain(middle(i) - warm, 0.0f, 2.5f)) +
              (s[j] <= before && before <= s[i] ? 0.05f : 0);
  }
  int k = std::max_element(full, full + 768) - full;
  const float enough = 0.6f * full[k];
  for (int m = 0; m >= 0;) {  // a colder area that is nearly as full?
    m = -1;
    for (int i = 0; i < 768 && s[i] < s[from[k]]; i++)
      if (full[i] >= enough && (m < 0 || full[i] > full[m])) m = i;
    if (m >= 0) k = m;
  }
  float room = middle(k);
  for (float part = 1; part >= 1;) {  // a warmer area that belongs to it?
    int m = -1;
    part = 0;
    for (int i = k; i < 768; i++) {
      if (s[from[i]] <= s[k]) continue;
      const float wall =
          max(constrain(3 - (middle(i) - middle(k)), 0.0f, 1.0f), constrain(29 - middle(i), 0.0f, 1.0f));
      const float v = constrain((full[i] - 0.22f) / 0.08f, 0.0f, 1.0f) * wall;
      if (v > 0 && (m < 0 || v * 10 + full[i] > part * 10 + full[m])) {
        part = v;
        m = i;
      }
    }
    if (part <= 0) break;
    room += part * (middle(m) - room);
    k = m;
  }
  return room;
}

// SPOT, the number of the cross. The cross covers 4 x 4 dots. Where they are alike, the 4 in the middle
// count. Where they are not (a small thing, an edge, aimed a little beside it) it is the group of 2 x 2
// that differs most from the room: the warmest of a warm thing, the coldest of a cold one, and not a
// mixture with the wall behind it.
//
// mixed: even that group is uneven, so the thing is smaller than 2 or 3 dots, or only its edge is in the
// cross. Without a usable dot spot is NAN.
void findSpot(float room, float* spot, bool* mixed) {
  static bool warm = true, was = false;
  // The coldest and the warmest group.
  float mid = NAN, best[2] = {INFINITY, -INFINITY}, span[2] = {0, 0};
  for (int y = 10; y < 13; y++)
    for (int x = 14; x < 17; x++) {
      float sum = 0, lo = INFINITY, hi = -INFINITY;
      int n = 0;
      // Dots that are only filled in do not count.
      for (int i : {y * 32 + x, y * 32 + x + 1, y * 32 + x + 32, y * 32 + x + 33})
        if (!thSilent[i]) {
          const float t = steady->t[i];
          sum += t;
          lo = min(lo, t);
          hi = max(hi, t);
          n++;
        }
      if (n < 3) continue;
      sum /= n;
      if (y == 11 && x == 15) mid = sum;
      for (int k = 0; k < 2; k++)
        if (k ? sum > best[1] : sum < best[0]) {
          best[k] = sum;
          span[k] = hi - lo;
        }
    }
  if (!isfinite(mid)) mid = best[1];
  *spot = isfinite(mid) ? mid : NAN;
  *mixed = !isfinite(mid);
  if (*mixed) return;
  // With a margin, so that it does not jump to and fro.
  warm = fabsf(best[1] - room) > fabsf(best[0] - room) + (warm ? -0.5f : 0.5f);
  const float end = best[warm], uneven = constrain(best[1] - best[0] - 0.8f, 0.0f, 1.0f);
  *spot = mid + uneven * (end - mid);
  *mixed = was = uneven > 0 && span[warm] > max(1.5f, 0.15f * fabsf(end - room)) * (was ? 0.8f : 1.2f);
}

// The task of the heat sensor, on core 0 with priority 2: above the camera task on the same core, because
// the sensor does not wait. For every good half picture it works out a new HeatPic. If the sensor fails
// for too long, it is restarted.
void thermalTask(void*) {
  float lo = 20, hi = 35, usual = 22, hot = 30;
  // memory: the surroundings of the last seconds. believed: how far a rise to skin temperature is
  // believed, 100 = no limit. doubt: since when it is not believed.
  float memory = 22, believed = 100;
  uint32_t doubt = 0;
  bool ready = true;  // its settings were written and read back
  heatPics = (HeatPic*)large(HEATS * sizeof(HeatPic));
  lookForSensor();
  uint32_t failedSince = 0;
  for (;;) {
    thBeat = millis();
    // A sensor that did not take its settings must not feed the screen.
    if (!ready) {
      vTaskDelay(pdMS_TO_TICKS(300));
      freeThermalBus();
      ready = startThermal();
      continue;
    }
    const int half = readHalf();
    int good = 0;  // usable dots of the 384 in this half
    if (half >= 0)
      for (int i = 0; i < 768; i++) {
        if ((((i >> 5) ^ i) & 1) != half) continue;
        if (!isfinite(thFrame[i])) {
          thFrame[i] = NAN;
          continue;
        }
        // A flame or a hob: more than 400 deg C cannot be trusted.
        if (thFrame[i] >= 400) thFrame[i] = 400;
        if (thFrame[i] > -60)
          good++;
        else
          thFrame[i] = NAN;
      }
    // When each half last came in good. Both must keep coming.
    static uint32_t halfAt[2] = {0, 0};
    if (half == -2) thMixed = thMixed + 1;
    // Many dead dots, or temperatures that cannot be true.
    if (half >= 0 && good < 350) thNonsense = thNonsense + 1;
    if (half >= 0 && good >= 350) {
      calmHeat(half);
      halfAt[half] = millis();
    }
    // Nothing complete to show.
    if (!halfAt[0] || !halfAt[1] || ageOf(halfAt[0]) > 1000 || ageOf(halfAt[1]) > 1000) {
      if (!failedSince) failedSince = millis();
      // For too long: restart the sensor and get its calibration again.
      if (ageOf(failedSince) > 1500) {
        failedSince = halfAt[0] = halfAt[1] = 0;
        heatKnown = false;
        heatRoom = NAN;
        freeThermalBus();
        ready = startThermal();
        thRestarts = thRestarts + 1;
      }
      if (half < 0) vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    failedSince = 0;
    if (half == -1) vTaskDelay(pdMS_TO_TICKS(10));  // never spin: the camera task shares this core
    if (half < 0 || good < 350) continue;           // a single miss: the last picture stays
    portENTER_CRITICAL(&thLock);
    for (int n = 0; n < heatDead; n++)
      for (float* p : {thCalm, steady->t}) fillDot(p, heatDeadDot[n]);
    portEXIT_CRITICAL(&thLock);
    // MIN and MAX. The largest of 768 dots is always one with much noise. So a dot is pulled towards its
    // 4 neighbours, the less the more it differs from them and the more readings say so. After 3 s,
    // 0.35 deg C beside them counts for nothing. After only 2 readings, 3 deg C count for 2.8 if they are
    // a proof (steady->sure), for 2 if not.
    float newMin = INFINITY, newMax = -INFINITY;
    for (int i = 0; i < 768; i++) {
      if (thSilent[i]) continue;
      const float* const t = steady->t;
      const int x = i & 31;
      float around = 0;
      int k = 0;
      if (x && !thSilent[i - 1]) {
        around += t[i - 1];
        k++;
      }
      if (x < 31 && !thSilent[i + 1]) {
        around += t[i + 1];
        k++;
      }
      if (i >= 32 && !thSilent[i - 32]) {
        around += t[i - 32];
        k++;
      }
      if (i < 736 && !thSilent[i + 32]) {
        around += t[i + 32];
        k++;
      }
      const float n = steady->n[i], r = steady->noise[i] * steady->noise[i], off = k ? t[i] - around / k : 0;
      const float v =
          t[i] - off * min(1.0f, (steady->sure[i] ? 1.2f * r / n + 0.07f : 12 * r / (n * n) + 0.11f) /
                                     max(off * off, 0.01f));
      newMin = min(newMin, v);
      newMax = max(newMax, v);
    }
    cleanHeat(half);
    static float* const order = (float*)large(768 * sizeof(float));
    memcpy(order, thShow, sizeof thShow);
    std::sort(order, order + 768);
    const float now = surroundings(order, thFrames ? usual : -100,
                                   thFrames ? constrain(memory + 2.2f, 29.0f, 31.5f) : 31.5f);
    if (!thFrames) {
      usual = memory = now;
      lo = usual - 2.5f;
      hi = usual + 6;
      hot = order[763];
    }
    // Somebody who fills the whole picture is not a warmer room. A rise of more than 2.2 deg C to skin
    // temperature is believed only slowly: 0.05 deg C a second up to 29.5, then hardly at all, for
    // 3 minutes at most. So a face glows even 20 cm away; a room that really is so much hotter glows for
    // about half a minute.
    if (believed > 99 && now > 29 && now > memory + 2.2f) {
      believed = memory;
      doubt = millis();
    }
    if (believed < 99) {
      believed += believed < 29.5f ? 0.0032f : 0.0003f;
      if (now < 29 || now < believed) believed = 100;
      // After 3 minutes it is the room.
      if (ageOf(doubt) > 180000) {
        believed = 100;
        memory = now;
      }
    }
    const float goal = min(now, believed);
    memory += (goal - memory) * (goal < memory ? 0.15f : 0.01f);
    usual += 0.15f * (goal - usual);
    const float nowLo = min(order[7], usual - 2.5f), nowHi = max(order[760], usual + 6);
    // The range of the colours follows within a second or two. If it opened at once, everything would
    // change its colour in one picture as soon as something hot or cold comes into view.
    hot += 0.07f * (order[763] - hot);
    // usual follows faster. So that it never passes the ends of the range, for example on the way from a
    // warm room into a fridge, they keep at least this distance: otherwise cold would look hot.
    lo = min(lo + 0.07f * (nowLo - lo), usual - 1.5f);
    hi = max(hi + 0.07f * (nowHi - hi), usual + 3);
    // The temperature of the room for heatDegrees, averaged over 2 minutes. Only what can be a room
    // counts: at most 25 deg C colder than the chip, which is always the warmer one, so no ice, freezer
    // or radiator that fills the picture. 7 deg C more or less is another room, or outdoors, if it lasts
    // 20 s. After 3 minutes without anything that can be a room, for example in a hot car, it is not
    // known. odd: for how many half pictures it did not fit.
    static int odd = 0;
    const bool can = now >= thChip - 25 && now <= max(28.0f, (float)thChip);
    if (can && !isfinite(heatRoom)) heatRoom = now;
    if (can && fabsf(now - heatRoom) < 7) {
      heatRoom += (now - heatRoom) * 0.0005f;
      odd = 0;
    } else if (++odd > (can ? 312 : 2800)) {
      heatRoom = can ? now : NAN;
      odd = 0;
    }
    // The chip's temperature half a minute ago.
    static float chipWas = 0;
    chipWas = thFrames ? chipWas + (thChip - chipWas) * 0.0021f : thChip;
    const bool flipX = THERMAL_FLIP_X != tune.desk, flipY = THERMAL_FLIP_Y;
    HeatPic* const heatFill = &heatPics[heatCount % HEATS];
    for (int y = 0; y < 24; y++)
      for (int x = 0; x < 32; x++)
        heatFill->t[y * 32 + x] = thShow[(flipY ? 23 - y : y) * 32 + (flipX ? 31 - x : x)];
    heatFill->lo = lo;
    heatFill->hi = hi;
    heatFill->usual = usual;
    heatFill->hot = hot;
    heatFill->least = nowLo;
    heatFill->most = nowHi;
    // More than 0.7 deg C a minute: about the first 5 minutes after a cold start in the case.
    heatFill->warming = thChip - chipWas > 0.35f;
    findSpot(isfinite(heatRoom) ? heatRoom : usual, &heatFill->tCenter, &heatFill->mixed);
    heatFill->tMin = min(newMin, heatFill->tCenter);  // SPOT never lies outside MIN and MAX
    heatFill->tMax = max(newMax, heatFill->tCenter);
    heatFill->at = ageOf(halfAt[0]) > ageOf(halfAt[1]) ? halfAt[0] : halfAt[1];
    heatFill->taken = readyAt - 64;
    portENTER_CRITICAL(&thLock);
    heatCount = heatCount + 1;
    thFrames = thFrames + 1;
    portEXIT_CRITICAL(&thLock);
  }
}

// For the drawing side: puts the heat of the moment in which the camera picture was taken into heatShown.
// The newest heat is 100 to 170 ms younger than the camera picture on the screen, because that one has
// been read out, cleaned and has waited. A moving hand would have its heat 12 to 20 dots beside itself.
// The two heat pictures around that moment are mixed. cam = nullptr: the newest one.
void takeHeat(const CamPic* cam) {
  const uint32_t n = heatCount;
  if (!n) return;
  const HeatPic *h = &heatPics[(n - 1) % HEATS], *after = h;
  const uint32_t newest = h->at;
  float part = 0;
  if (cam) {
    // The middle of the exposure for the picture's middle row: it is read 35 ms after the first one and
    // has collected light until then.
    const uint32_t want = cam->taken + 35 - cam->lines * 28 / 1000;
    for (uint32_t k = 2; (int32_t)(h->taken - want) > 0 && k <= min(n, (uint32_t)HEATS - 2); k++) {
      after = h;
      h = &heatPics[(n - k) % HEATS];
    }
    if (after != h)
      part = constrain((int32_t)(want - h->taken) / (float)(after->taken - h->taken), 0.0f, 1.0f);
  }
  heatShown = *h;
  if (part > 0) {
    for (int i = 0; i < 768; i++) heatShown.t[i] += (after->t[i] - h->t[i]) * part;
    heatShown.taken += lroundf((after->taken - h->taken) * part);
  }
  heatShown.at = newest;  // whether the sensor is alive shows in the newest one
}
