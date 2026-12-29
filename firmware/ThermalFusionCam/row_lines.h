// Lines in the camera picture: columns and rows of the chip that are a little too bright or too dark.
// This file measures them. It also holds the chip's brightness curve (through, steep, flat, lightOf,
// noiseAt) and makes the brightness curve for the screen (makeTone).
//
// calmCamera in camera.h uses all this for every picture. Without battery power it works with findLines,
// rowChange, largeWander and rowFollow. On battery power motion.h does that part and takes rowsAlone and
// the tables from here.
#pragma once

// --- Columns ---
// The columns of the chip are not equally bright: by up to 9 steps in the dark, and the same in every
// picture. Brightened, that gives a picture full of vertical lines. Two corrections take them off.
//
// stripes: with light and without, the pattern has the same shape, only its strength changes. So the
// shape is measured once, without light (measureStripes in camera_chip.h), and only the strength is
// looked for in every picture.
//
// columnOff: learns the small rest all the time. A column that is mostly brighter than the 8 columns on
// either side is made a little darker, and the other way round. A new line is gone after 1 to 2 seconds.
// 65536 = one step of brightness.
int32_t columnOff[VW];
// The shape, 256 = one step at full amplification: stripes, bands, and the left side, which is brighter.
int16_t stripes[VW];
// The same without what is broad. The strength is found with this one, because broad differences may
// belong to the scene.
int16_t stripesFine[VW];
float stripesNow = 0;  // how strong the pattern is now
void knowStripes() {
  for (int x = 0; x < VW; x++) {
    int v = 0;
    for (int k = -8; k <= 8; k++) v += stripes[constrain(x + k, 0, VW - 1)];
    stripesFine[x] = stripes[x] - v / 17;
  }
}

// --- Rows ---
// The rows wander: something on the power line gets into the chip in front of its amplifier. So in every
// picture every row is a little too bright or too dark, at random: by 0.1 step on clean USB power and
// 0.7 on the battery, more with Wi-Fi on and with more amplification. On the screen those are flickering
// lines across the picture. They have to be found in every single picture, whether the camera moves or
// not.
//
// A fault is measured "in light", which means in front of the chip's own brightness curve, because that
// curve makes it 5 times stronger in the dark parts of a row than in the bright ones. The tables below
// lead from one side of the curve to the other.
//
// RIM: a fault is stronger at the sides than in the middle, because the chip brightens the rim. Of 128,
// for every 40 dots of a row.
const uint8_t RIM[10] = {166, 145, 128, 117, 112, 112, 117, 128, 145, 166};

// The chip's brightness curve, as the camera library sets it: what goes in, and what comes out.
const uint8_t CURVE_IN[16] = {0, 4, 8, 16, 32, 40, 48, 56, 64, 72, 80, 96, 112, 144, 176, 208};
const uint8_t CURVE_OUT[16] = {0, 14, 26, 49, 90, 105, 117, 126, 136, 143, 150, 163, 175, 196, 215, 232};

// How steep the curve is at every brightness that comes out, x 32.
uint8_t steep[256];
// 32 / steep, x 1024: a multiplication is much quicker than a division.
uint16_t flat[256];
// How much light a brightness stands for, in front of the curve, x 8, at most 30 steps.
uint8_t lightOf[256];
// How far every row is off in this picture, in light, in 1/16 steps. Behind it lie 4 times as many
// numbers as work space for findLines.
int16_t* rowOff = nullptr;
// How strongly single rows wander lately (steps, in light), and how strong broad bands of rows are
// (steps).
volatile float camWander = 0.15f, camBands = 0;

// Follows the curve from one side to the other, in straight lines between the entries of the tables.
// last: how steep it goes on after the last entry.
float through(const uint8_t* from, const uint8_t* to, float v, float last) {
  int i = 0;
  while (i < 15 && v >= from[i + 1]) i++;
  return i == 15 ? to[15] + (v - from[15]) * last
                 : to[i] + (v - from[i]) * (to[i + 1] - to[i]) / (from[i + 1] - from[i]);
}

// Fills the three tables, once.
void makeSteep() {
  for (int i = 0; i < 256; i++) {
    const float at = through(CURVE_OUT, CURVE_IN, i, 2), lo = max(at - 3, 0.0f), hi = min(at + 3, 256.0f);
    steep[i] = lroundf(
        32 * (through(CURVE_IN, CURVE_OUT, hi, 0.5f) - through(CURVE_IN, CURVE_OUT, lo, 0.5f)) / (hi - lo));
    flat[i] = 32 * 1024 / steep[i];
    lightOf[i] = lroundf(8 * min(at, 30.0f));
  }
}

// How much a dot trembles at this brightness, in steps. In light, the square of that is
// 0.4 + 0.02 x amplification x light. It is never less than the one number for the whole picture, which
// is right in room light.
float noiseAt(int brightness, float gain) {
  return max(0.9f + 0.22f * gain,
             steep[brightness] / 32.0f * sqrtf(0.4f + 0.02f * (gain + 0.5f) * lightOf[brightness] / 8));
}

// The battery gauge has a reading, so the power comes from the battery (set by sampleBattery).
volatile bool onBattery = false;

// Finds the fault of every row and puts it into rowOff. Used without battery power only. in: the picture
// as it came. T: a change of a dot, x 16, that is more than noise. fresh: there is no picture before.
//
// The idea: every row is compared with the 4 rows above and the 4 below it, in 50 pieces of 8 dots. What
// most pieces agree on may be a fault; the others hold things in the picture. But a real line in the
// scene, a blind or the edge of a table, looks the same. The difference is that faults are new in every
// picture, and real things stay or move with the scene. So what the last pictures have in common (stays)
// is laid over this one, shifted up or down to where it fits best, and only what is new counts as a
// fault.
void findLines(const uint8_t* in, int T, bool fresh) {
  const int N = VW / 8;  // 4 dots are added at once
  typedef uint32_t __attribute__((may_alias)) Four;
  auto eight = [](const Four* p) {
    const uint32_t even = 0x00FF00FF, a = p[0], b = p[1],
                   v = (a & even) + (b & even) + (a >> 8 & even) + (b >> 8 & even);
    return (int)((v + (v >> 16)) & 2047);
  };
  auto row = [&](int y) { return (const Four*)(in + constrain(y, 0, VH - 1) * VW); };
  // Rows in which too few pieces agree, because there are things in the picture. They are left alone.
  static bool alone[VH];
  static int seen = 0;  // pictures since the start or a change of the view, up to 8
  uint8_t rim[N];
  for (int i = 0; i < N; i++) rim[i] = RIM[i / 5];
  // ring: the last 9 rows, col: their sum. d: this row against its 8 neighbours, in 1/16 steps. far:
  // every second d, in light.
  int16_t ring[9][N], col[N] = {}, d[N], far[N / 2];
  uint8_t s[N];
  // stick: the first result. stays: what the last pictures have in common, x 16. there: the same, moved
  // to its place in this picture. help: work space.
  int16_t *stick = rowOff + VH, *there = stick + VH, *stays = there + VH, *help = stays + VH;
  for (int k = 0; k < 9; k++) {
    const Four* p = row(k - 4);
    for (int i = 0; i < N; i++) col[i] += ring[k][i] = eight(p + 2 * i);
  }
  T = T * 37 >> 5;
  for (int y = 0; y < VH; y++) {
    const Four* comes = row(y + 5);
    int16_t *goes = ring[y % 9], *here = ring[(y + 4) % 9];
    for (int i = 0; i < N; i++) {
      d[i] = (here[i] * 9 - col[i] + 2) >> 2;
      s[i] = steep[(here[i] + 4) >> 3] * rim[i] >> 7;
    }
    for (int i = 0; i < N / 2; i++) far[i] = d[2 * i + 1] * flat[(here[2 * i + 1] + 4) >> 3] >> 10;
    for (int i = 0; i < N; i++, comes += 2) {
      const int next = eight(comes);
      col[i] += next - goes[i];
      goes[i] = next;
    }
    // The middle one to begin with, then the mean of those that agree.
    std::nth_element(far, far + N / 4, far + N / 2);
    int c = far[N / 4], agree = 0;
    for (int k = 0; k < 2; k++) {
      int sum = 0, den = 0;
      agree = 0;
      for (int i = 0; i < N; i++) {
        const int q = d[i] - (s[i] * c >> 5);
        if (abs(q) < T) {
          agree++;
          sum += q * s[i];
          den += s[i] * s[i];
        }
      }
      const int more = den ? sum * 32 / den : 0;
      c += more;
      if (abs(more) < 3) break;  // it does not move any more
    }
    alone[y] = agree * 2 < N;
    stick[y] = alone[y] ? 0 : c;
  }
  // So far that is the row less the mean of its 8 neighbours. They have faults of their own, which are
  // put back, twice over.
  for (int n = 0; n < 2; n++) {
    memcpy(help, n ? rowOff : stick, VH * 2);
    for (int y = 0; y < VH; y++) {
      int m = 0;
      for (int k = 1; k <= 4; k++) m += help[max(y - k, 0)] + help[min(y + k, VH - 1)];
      rowOff[y] = stick[y] + m / 8;
    }
  }
  float now = 0;
  if (fresh) seen = 0;
  // Where does the common part of the last pictures fit best?
  if (seen) {
    const int cap = max(32, (int)(camWander * 64));
    int cost[19], at = 9;
    // -9 to 9 rows. It counts as standing still, unless a move fits clearly better.
    for (int i = 0; i < 19; i++) {
      cost[i] = 0;
      for (int y = 10; y < VH - 10; y++)
        if (!alone[y]) cost[i] += min(abs(rowOff[y] - (stays[y + i - 9] >> 4)), cap);
    }
    for (int i = 1; i < 18; i++)
      if (cost[i] < cost[at] && cost[i] < cost[9] * 0.85f) at = i;
    const int bend = cost[at - 1] - 2 * cost[at] + cost[at + 1],
              part = bend > 0 ? constrain((cost[at - 1] - cost[at + 1]) * 32 / bend, -32, 32) : 0;
    const int by = (at - 9) * 64 + part;  // in 1/64 rows
    auto was = [&](int y) { return (int)stays[constrain(y, 0, VH - 1)]; };
    for (int y = 0; y < VH; y++) {
      const int a = was(y + (by >> 6)), b = was(y + (by >> 6) + 1);
      help[y] = a + ((b - a) * (by & 63) >> 6);
    }
    for (int y = 0; y < VH; y++) {
      there[y] = help[y] >> 4;
      if (alone[y]) rowOff[y] = there[y];
    }
  } else
    for (int y = 0; y < VH; y++) {
      help[y] = 0;
      there[y] = rowOff[y];
    }
  if (seen < 8) seen++;
  for (int y = 0; y < VH; y++) stays[y] = help[y] + (constrain(rowOff[y], -2000, 2000) * 16 - help[y]) / seen;
  // How strongly do the rows wander? The middle one of all sizes tells it.
  if (!fresh) {
    int n = 0;
    for (int y = 0; y < VH; y++)
      if (!alone[y]) help[n++] = abs(rowOff[y] - there[y]);
    std::nth_element(help, help + n / 2, help + n);
    if (n > 20) now = help[n / 2] * 1.43f / 16;
    camWander = camWander + (now - camWander) * 0.2f;
  }
  // Clean power gives 0.1 to 0.2 steps, a blind in the picture up to 0.46. So lines are taken off only if
  // they stay above 0.5 for a while, and never by more than 4 times the usual.
  const float usual = max((float)camWander, now), real = max(usual * usual - 0.06f, 0.0f);
  const float part = constrain((camWander - 0.5f) * 8, 0.0f, 1.0f) * real / (real + 0.03f);
  // What stays only by chance is smaller than this.
  const float most = usual * 64, chance = usual * (seen < 8 ? 46 / sqrtf(max(seen - 1, 1)) : 12);
  for (int y = 0; y < VH; y++) {
    const float t = there[y], keep = t * t * t / (t * t + chance * chance + 1);
    rowOff[y] = alone[y] ? 0 : lroundf(constrain(rowOff[y] - keep, -most, most) * part);
  }
}

// --- The average over time, without battery power ---
// What findLines leaves over, and what neighbouring rows have in common, shows against the average of the
// last pictures (x 16) and against the rows above (base). A change of more than T is real and counts only
// as T, so that it does not pull the whole row along.
//
// Two dots side by side: their change, the lines of their columns (+ 2048), and the change of the pairs
// on either side one row up.
struct Two {
  int16_t d0, d1, off0, off1, above;
};

// The common change of a row when the first guess (e) is large: found step by step.
int IRAM_ATTR largeWander(const Two* q, int base, int T, int e) {
  for (int k = 0; k < 3; k++) {
    const int mid = base + e, lo = mid - T, hi = mid + T;
    int sum = 0;
    for (int x = 0; x < VW / 2; x++) sum += min(max((int)q[x].d0, lo), hi) + min(max((int)q[x].d1, lo), hi);
    const int step = (sum - VW * mid) / VW;
    e += step;
    if (abs(step) <= T / 3) break;
  }
  return e;
}

// 0 to 4095 -> 0 to 255, for a number less 2048. The processor has one instruction for it; the compiler
// would make branches.
inline __attribute__((always_inline)) uint8_t shown(int v) {
#ifdef __XTENSA__
  asm("clamps %0, %1, 11" : "=a"(v) : "a"(v));
#else
  v = min(max(v, -2048), 2047);
#endif
  return (v >> 4) - 128;
}

// The change of a row against the average, x 16, after its fault (off) has been taken off. Returns the
// sum of all changes, each limited to lo and hi.
//
// This loop and the next one run over every dot of the picture. They are small and without branches, so
// that every variable has a register and the processor's own loop counter can be used.
int IRAM_ATTR __attribute__((noinline))
rowChange(const uint8_t* in, const int16_t* st, Two* q, int off, int lo, int hi) {
  int all = 0;
  for (int j = 0; j < 10; j++) {
    const int line = off * RIM[j] >> 7;
    for (int k = 0; k < 20; k++, q++, in += 2, st += 2) {
      const int a = (in[0] << 4) - (line * steep[in[0]] >> 5) - st[0],
                b = (in[1] << 4) - (line * steep[in[1]] >> 5) - st[1];
      q->d0 = a;
      q->d1 = b;
      all += min(max(a, lo), hi) + min(max(b, lo), hi);
    }
  }
  return all;
}

// Takes a row into the average (st) and writes its finished dots (out). Two dots are judged together, by
// the change of the pairs on either side, here and one row up: a dot that jumps alone is noise. e: what
// the whole row has in common, cut: how much of that is taken out. worth: what a change counts at this
// brightness. follow: change -> how much of it is taken over, of 256. Returns how many pairs follow by
// more than half. q needs one more pair at its end.
int IRAM_ATTR __attribute__((noinline))
rowFollow(const uint8_t* in, int16_t* st, uint8_t* out, Two* q, const uint16_t* worth, const uint16_t* follow,
          int e, int cut) {
  q[VW / 2].d0 = q[VW / 2].d1 = e;
  // Changes of the pair to the left, and of this one.
  int before = 0, here = abs(q->d0 - e) + abs(q->d1 - e), moved = 0;
  for (int k = 0; k < VW / 2; k++, q++, in += 2, st += 2, out += 2) {
    const int next = abs(q[1].d0 - e) + abs(q[1].d1 - e), n = before + next,
              f = follow[min((n + q->above) * worth[in[0]] >> 15, 255)];
    q->above = n;
    moved += f > 144;
    const int a = st[0] + ((q->d0 - cut) * f >> 8), b = st[1] + ((q->d1 - cut) * f >> 8);
    st[0] = a;
    st[1] = b;
    out[0] = shown(a - q->off0);
    out[1] = shown(b - q->off1);
    before = here;
    here = next;
  }
  return moved;
}

// --- Brightness on the screen ---
// Noise that is left in the average, in steps: how much a mean of 8 dots differs from those 4 rows above
// and below it (measured by finishHand).
float grain = 0;

// Makes the brightness curve for the screen. hist: how often each brightness occurs in the picture. tone:
// camera brightness x 4 -> screen brightness. fresh: at once; otherwise it follows slowly.
//
// The more of the picture a brightness fills, the more room it gets on the screen, but in the light
// always between 0.45 and 3 screen steps per camera step. So the dark is lifted, and a face close to the
// night lights is still not burnt to white.
void makeTone(const uint16_t* hist, uint8_t* tone, bool fresh) {
  static float share[256], wide[256];
  float rate = 1.0f;
  if (!fresh) {
    // How much of the distribution is where it was? A lamp moves most of it, a thing in front of the lens
    // only its own part.
    float kept = 0, was = 0;
    for (int i = 0; i < 256; i++) {
      float v = 0;
      for (int k = -4; k <= 4; k++) v += hist[constrain(i + k, 0, 255)];
      kept += min(v, wide[i]);
      was += wide[i];
    }
    const float same = was > 0 ? kept / was : 1.0f;
    // 0.03 on the same scene, 0.3 when the whole scene has changed, a straight line between.
    rate = constrain(0.03f + (0.8f - same) * (0.27f / 0.35f), 0.03f, 0.3f);
  }
  float all = 0, sum = 0, most = 0;
  for (int i = 0; i < 256; i++) share[i] += (hist[i] - share[i]) * rate;
  for (int i = 0; i < 256; i++) {
    float v = 0;
    for (int k = -4; k <= 4; k++) v += share[constrain(i + k, 0, 255)];
    wide[i] = v;
    all += v;
    most = max(most, v);
  }
  int lo = 0, hi = 255;
  float under = 0;
  // In the dark, noise lifts everything that is black, like fog over the picture. So there the darkest
  // 8th of the picture is made black, in the light only a 200th.
  const float black = 0.005f + 0.12f * constrain((camGain - 4) / 8.0f, 0.0f, 1.0f);
  for (; lo < 200 && (under += wide[lo]) < all * black; lo++) {}
  if (camGain > 6) lo = min(lo + (int)lroundf(2.0f * grain), 200);
  // The darkest step counts only for its part above the cut. All or nothing would make a dark picture
  // jump by up to 3 steps.
  const float part = lo < 200 && wide[lo] > 0 ? min(1.0f, (under - all * black) / wide[lo]) : 1.0f;
  for (float n = 0; hi > lo + 40 && (n += wide[hi]) < all * 0.0005f; hi--) {}
  // In the light 3 screen steps per camera step at most. In the dark that would leave everything faint
  // grey on grey: a chair in a dark room is only 10 to 20 camera steps brighter than the wall. So there
  // it is 8, and up to 13 if there is nothing brighter in the picture.
  int top = 255;
  for (float n = 0; top > lo + 10 && (n += wide[top]) < all * 0.0005f; top--) {}
  const float room = 247 - 8, bold = 3 + (constrain(200.0f / (top - lo), 8.0f, 13.0f) - 3) *
                                             constrain((camGain - 4) / 8.0f, 0.0f, 1.0f);
  // What is only noise must stay invisible: the more of it is left, for example while the camera moves,
  // the flatter the curve.
  const float steepest = camGain > 6 ? min(bold, max(5.0f / max(grain, 0.1f), 2.5f)) : bold;
  float a = 0, b = 1000 / max(most, 1.0f);  // look for the factor that just fills the range of the screen
  auto slope = [&](int i, float k) {
    return i < lo || i > hi ? 0.0f : constrain(wide[i] * k, 0.45f, steepest) * (i == lo ? part : 1.0f);
  };
  for (int n = 0; n < 16; n++) {
    const float k = (a + b) / 2;
    sum = 0;
    for (int i = lo; i <= hi; i++) sum += slope(i, k);
    if (sum > room)
      b = k;
    else
      a = k;
  }
  float v = 8;
  for (int i = 0; i < 256; i++) {
    const float st = slope(i, a);
    for (int q = 0; q < 4; q++) tone[i * 4 + q] = (uint8_t)min(v + st * q / 4, 247.0f);
    v += st;
  }
}

// --- The rows of a single picture ---
// Finds the faults of the rows within one picture and puts them into rowOff. It is used on battery power
// when no earlier picture fits: for the first one, or when the camera is swung. column: the lines of the
// columns, x 16.
//
// Every row is compared with the one above it, in 50 pieces: what most pieces agree on is the step
// between the two rows. Added up, the steps give a line from the top of the picture to the bottom. Its
// broad swings belong to the scene, the rest are the faults. For this case that is better than the
// comparison with 8 neighbours in findLines.
void rowsAlone(const uint8_t* in, const int16_t* column) {
  const int N = VW / 8;
  typedef uint32_t __attribute__((may_alias)) Four;
  static int16_t row[2][N], own[N];
  static int32_t at[VH + 18];
  int32_t sum = 0;
  // 2 steps + 4.5 times what the rows wander now.
  const int most = 32 + (int)(max((float)camWander, 0.4f) * 72);
  for (int g = 0; g < N; g++) {
    int c = 0;
    for (int x = 0; x < 8; x++) c += column[8 * g + x];
    own[g] = c >> 3;
  }
  for (int y = 0; y < VH; y++) {
    const Four* p = (const Four*)(in + y * VW);
    int16_t *now = row[y & 1], *last = row[~y & 1], q[N];
    int n = 0;
    for (int g = 0; g < N; g++, p += 2) {
      const uint32_t even = 0x00FF00FF,
                     v = (p[0] & even) + (p[0] >> 8 & even) + (p[1] & even) + (p[1] >> 8 & even);
      now[g] = 2 * ((v + (v >> 16)) & 2047) - own[g];  // x 16
      if (!y) continue;
      const int l = (now[g] + last[g]) >> 5;
      // Pieces that are nearly black or white say nothing.
      if (l > 5 && l < 225) q[n++] = (now[g] - last[g]) * (int)flat[l] / (8 * RIM[g / 5]);
    }
    if (n >= 10) {
      std::nth_element(q, q + n / 2, q + n);
      int c = q[n / 2];
      // The mean of those near the middle one.
      for (int cut : {48, 32, 24}) {
        int a = 0, k = 0;
        for (int i = 0; i < n; i++)
          if (abs(q[i] - c) < cut) {
            a += q[i];
            k++;
          }
        if (k) c = a / k;
      }
      if (abs(c) < most) sum += c;  // more than that is an edge in the scene, not a fault
    }
    at[y + 9] = sum;
  }
  for (int k = 0; k < 9; k++) {
    at[8 - k] = at[9 + k];
    at[VH + 9 + k] = at[VH + 8 - k];
  }
  // Weights of a soft mean over the rows around, together 256.
  static const uint8_t bell[10] = {34, 32, 27, 21, 14, 8, 5, 2, 1, 1};
  for (int y = 0; y < VH; y++) {
    int a = at[y + 9] * bell[0];
    for (int k = 1; k < 10; k++) a += (at[y + 9 - k] + at[y + 9 + k]) * bell[k];
    rowOff[y] = constrain(at[y + 9] - a / 256, -4000, 4000);
  }
}

// One row of the average over time, x 16 (for motion.h).
typedef int16_t Row[VW];
