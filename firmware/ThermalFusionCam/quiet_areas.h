// Quiet areas: removes noise within one picture. Where a place has only one or two pictures behind it
// (the camera moves, or something new has come into view), nothing can be averaged over time. On the
// battery the dark parts are then full of noise and short lines, and the sharpening makes them stronger
// still. setup calls calmTest once, prepare calls makeCalm, and renderRows calls calmPair for every two
// rows (on the battery, in NIGHT and FUSION). Everything here runs in the loop task.
#pragma once

// --- Method ---
// Where a place of 6 x 6 dots holds nothing but noise, its dots become its mean; where there is an edge
// they stay as they are. What is an edge is judged by whether one side of the place is brighter than
// the other: that adds up along an edge and cancels out in noise. Up against down counts only 3/4,
// because what is left of the row lines looks the same. The noise is known for every brightness
// (noiseAt) and for every block (history: the more pictures behind it, the less noise), and is looked
// up once for each block of 4 x 4 dots.
// Everything else works on cells of 2 x 2 dots, 8 cells at a time in whole numbers of 16 bits, so that
// the chip's vector instructions can do it. Every routine has a plain twin that defines the result to
// the bit (names with Plain and Fast; calmTest compares them). A dot becomes dot * A / 1024 + B / 32,
// which is 4 x its brightness. A and B are the numbers a and b of the cells weighted over 3 x 3 cells
// (1 2 1 each way), so there are no hard borders.

// One side of a place must differ from the other by this many times the noise: below CALM_FROM it is
// noise, above CALM_TO it is an edge. Larger numbers remove more noise, but faint edges go soft.
const float CALM_FROM = 2.7f, CALM_TO = 5.0f;

// The picture in cells, and 8 more cells at either end of every row, so that 8 can always be taken at once.
const int QW = VW / 2, QH = VH / 2, QP = 8;
// The work space, 10 KB.
struct Quiet {
  // The last 3 rows of cells, each cell the sum of its 4 dots.
  alignas(16) int16_t sum[3][QW + 2 * QP];
  // For the same rows: how much of the dots stays in a cell (0 to 256), and what the mean
  // of the place adds.
  alignas(16) int16_t a[3][QW + 2 * QP], b[3][QW + 2 * QP];
  // Of 3 rows of cells: their sum, bottom less top, and top + 2 x middle + bottom.
  alignas(16) int16_t col[QW + 2 * QP], tilt[QW + 2 * QP], wide[QW + 2 * QP];
  // One side of the place against the other; the mean of the place x 8.
  alignas(16) int16_t edge[QW + 2 * QP], mean[QW + 2 * QP];
  // For this row of cells: 256 x 16 / what noise alone gives.
  alignas(16) int16_t inv[QW + 2 * QP];
  // a and b over 3 rows, and over 3 x 3 cells.
  alignas(16) int16_t ra[QW + 2 * QP], rb[QW + 2 * QP], A[QW + 2 * QP], B[QW + 2 * QP];
  // By brightness: 4096 / what noise alone gives, for the middle, the sides and the rim of the picture.
  uint16_t perNoise[3][256];
  // By the number of pictures behind a block: 64 x how much smaller its noise is than that
  // of a single picture.
  uint8_t root[256];
};
// This work space and tiltWork lie in the fast memory. In the large one the two processor cores keep
// pushing each other's rows out of the cache, and a picture takes about 50 ms longer to draw. Tables
// that are used less often lie in the large memory instead (see large in common.h).
Quiet quietStore, *quietRows = &quietStore;
// The limits in whole numbers: 16 x CALM_FROM, and 65536 / (16 x (CALM_TO - CALM_FROM)).
int16_t calmFrom = 43, calmSlope = 1781;
// The tables for this amplification of the camera chip.
void makeCalm(int gain) {
  static int madeFor = -1;
  if (madeFor == gain) return;
  madeFor = gain;
  // What noise alone gives when one side of 6 x 6 dots (6 high, 2 wide) is compared with the other.
  // Neighbouring dots are alike by a quarter, because the chip has averaged the picture down. So the
  // sum of a cell scatters by 2.53 x the noise of a dot, and the difference of 3 against 3 cells by 6.2
  // x. Towards the rim the noise is stronger, because the chip brightens it.
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < 256; i++)
      quietRows->perNoise[k][i] =
          min(lroundf(4096 / (6.2f * noiseAt(i, gain) * (k ? k == 1 ? 1.16f : 1.34f : 1.0f))), 4095L);
  for (int i = 0; i < 256; i++) quietRows->root[i] = min(lroundf(64 * sqrtf(max(i, 1))), 255L);
  calmFrom = lroundf(16 * CALM_FROM);
  calmSlope = lroundf(65536 / (16 * (CALM_TO - CALM_FROM)));
}
// What the chip's instruction ee.vmul.s16 does with one number.
inline int16_t mulShift(int a, int b, int by) { return (int16_t)((a * b) >> by); }

// 2 rows of dots become n x 8 cells, each the sum of its 4 dots.
void calmSumsPlain(const uint8_t* px, int16_t* to, int n) {
  for (int i = 0; i < n * 8; i++) to[i] = px[2 * i] + px[2 * i + 1] + px[VW + 2 * i] + px[VW + 2 * i + 1];
}
// 3 rows of cells become their sum, bottom less top, and top + 2 x middle + bottom.
void calmRowsPlain(const int16_t* p, const int16_t* q, const int16_t* r, int16_t* col, int16_t* tilt,
                   int16_t* wide, int n) {
  for (int i = 0; i < n * 8; i++) {
    col[i] = p[i] + q[i] + r[i];
    tilt[i] = r[i] - p[i];
    wide[i] = col[i] + q[i];
  }
}
// One side of the place against the other: left against right, plus 3/4 of top against
// bottom, at most 2047.
void calmEdgePlain(const int16_t* col, const int16_t* tilt, int16_t* edge, int n) {
  for (int i = 0; i < n * 8; i++) {
    const int ax = abs(col[i + 1] - col[i - 1]), ay = abs(tilt[i - 1] + tilt[i] + tilt[i + 1]);
    edge[i] = min(ax + mulShift(ay, 192, 8), 2047);
  }
}
// left + 2 x middle + right, times by / 256. by = 32 gives the mean of the place x 8, by = 256 is
// for a and b.
void calmAcrossPlain(const int16_t* from, int16_t* to, int n, int by) {
  for (int i = 0; i < n * 8; i++) to[i] = mulShift(from[i - 1] + 2 * from[i] + from[i + 1], by, 8);
}
// How much of the dots stays (a, 0 to 256): nothing below CALM_FROM x the noise, all above CALM_TO, a
// soft step between. b: what the mean adds.
void calmKeepPlain(const int16_t* edge, const int16_t* inv, const int16_t* mean, int16_t* a, int16_t* b,
                   int n) {
  for (int i = 0; i < n * 8; i++) {
    const int x = min((int)mulShift(edge[i], inv[i], 8), 127),
              t = min(max((int)mulShift(x - calmFrom, calmSlope, 8), 0), 256);
    const int keep = mulShift(768 - 2 * t, mulShift(t, t, 8), 8);
    a[i] = keep;
    b[i] = mulShift(256 - keep, mean[i], 8);
  }
}
// 3 rows: top + 2 x middle + bottom.
void calmDownPlain(const int16_t* p, const int16_t* q, const int16_t* r, int16_t* to, int n) {
  for (int i = 0; i < n * 8; i++) to[i] = p[i] + 2 * q[i] + r[i];
}
// One row of n x 16 dots, x 4, with A and B of their cells.
void calmDotsPlain(const uint8_t* px, const int16_t* A, const int16_t* B, int16_t* out, int n) {
  for (int i = 0; i < n * 8; i++) {
    const int add = mulShift(B[i], 32, 10);
    out[2 * i] = mulShift(px[2 * i], A[i], 10) + add;
    out[2 * i + 1] = mulShift(px[2 * i + 1], A[i], 10) + add;
  }
}
bool calmFast = false;  // the vector versions have passed calmTest
#ifdef __XTENSA__
// The same with the chip's vector instructions, 8 numbers of 16 bits at once. All rows lie at addresses
// that 16 divides, except the picture's own (px) and the neighbours to the left and right (one number off).
// Those are read in two halves (ee.ld.128.usar.ip twice, then ee.src.q), up to 15 bytes beyond the end.
#define CALM_OFF(q, r, p)                                                                                \
  "ee.ld.128.usar.ip " q ", " p ", 16\n\tee.ld.128.usar.ip " r ", " p ", 0\n\tee.src.q " q ", " q ", " r \
  "\n\t"
void IRAM_ATTR __attribute__((noinline)) calmSumsFast(const uint8_t* px, int16_t* to, int n) {
  const uint8_t* next = px + VW;
  asm volatile("1: " CALM_OFF("q0", "q1", "%0") CALM_OFF("q2", "q3", "%1")
               // Even dots, odd dots.
               "ee.zero.q q1\n\tee.vunzip.8 q0, q1\n\tee.zero.q q3\n\tee.vunzip.8 q2, q3\n\t"
               // Both as numbers of 16 bits.
               "ee.zero.q q4\n\tee.vzip.8 q0, q4\n\tee.zero.q q4\n\tee.vzip.8 q1, q4\n\t"
               "ee.zero.q q4\n\tee.vzip.8 q2, q4\n\tee.zero.q q4\n\tee.vzip.8 q3, q4\n\t"
               "ee.vadds.s16 q0, q0, q1\n\tee.vadds.s16 q2, q2, q3\n\tee.vadds.s16 q0, q0, q2\n\t"
               "addi %3, %3, -1\n\tee.vst.128.ip q0, %2, 16\n\tbnez %3, 1b"
               : "+&a"(px), "+&a"(next), "+&a"(to), "+&a"(n)
               :
               : "memory");
}
void IRAM_ATTR __attribute__((noinline)) calmRowsFast(const int16_t* p, const int16_t* q, const int16_t* r,
                                                      int16_t* col, int16_t* tilt, int16_t* wide, int n) {
  asm volatile(
      "1: ee.vld.128.ip q0, %0, 16\n\tee.vld.128.ip q1, %1, 16\n\tee.vld.128.ip q2, %2, 16\n\t"
      "ee.vadds.s16 q3, q0, q1\n\tee.vadds.s16 q3, q3, q2\n\tee.vsubs.s16 q4, q2, q0\n\tee.vadds.s16 q5, q3, q1\n\t"
      "ee.vst.128.ip q3, %3, 16\n\tee.vst.128.ip q4, %4, 16\n\taddi %6, %6, -1\n\tee.vst.128.ip q5, %5, 16\n\tbnez %6, 1b"
      : "+&a"(p), "+&a"(q), "+&a"(r), "+&a"(col), "+&a"(tilt), "+&a"(wide), "+&a"(n)
      :
      : "memory");
}
void IRAM_ATTR __attribute__((noinline))
calmEdgeFast(const int16_t* col, const int16_t* tilt, int16_t* edge, int n) {
  alignas(16) static const int16_t numbers[2] = {192, 2047};
  const int16_t *left = col - 1, *right = col + 1, *before = tilt - 1, *after = tilt + 1, *k = numbers;
  asm volatile(
    "wsr.sar %8\n\tee.zero.q q5\n\tee.vldbc.16.ip q6, %7, 2\n\tee.vldbc.16.ip q7, %7, 2\n\t"
    "1: " CALM_OFF("q0", "q1", "%0") CALM_OFF("q1", "q2", "%1")
    // Left against right, its size.
    "ee.vsubs.s16 q0, q1, q0\n\tee.vsubs.s16 q1, q5, q0\n\tee.vmax.s16 q0, q0, q1\n\t"
    CALM_OFF("q1", "q2", "%2") CALM_OFF("q2", "q3", "%4")
    "ee.vld.128.ip q3, %3, 16\n\tee.vadds.s16 q1, q1, q2\n\tee.vadds.s16 q1, q1, q3\n\t"
    // Top against bottom, 3/4 of its size.
    "ee.vsubs.s16 q2, q5, q1\n\tee.vmax.s16 q1, q1, q2\n\tee.vmul.s16 q1, q1, q6\n\t"
    "ee.vadds.s16 q0, q0, q1\n\tee.vmin.s16 q0, q0, q7\n\t"
    "addi %6, %6, -1\n\tee.vst.128.ip q0, %5, 16\n\tbnez %6, 1b"
    : "+&a"(left), "+&a"(right), "+&a"(before), "+&a"(tilt), "+&a"(after), "+&a"(edge), "+&a"(n), "+&a"(k) : "a"(8) : "memory");
}
void IRAM_ATTR __attribute__((noinline)) calmAcrossFast(const int16_t* from, int16_t* to, int n, int by) {
  alignas(16) int16_t number[8] = {(int16_t)by};
  const int16_t *left = from - 1, *right = from + 1, *k = number;
  asm volatile(
    "wsr.sar %6\n\tee.vldbc.16.ip q7, %5, 2\n\t"
    "1: " CALM_OFF("q0", "q1", "%0") CALM_OFF("q1", "q2", "%2")
    "ee.vld.128.ip q2, %1, 16\n\tee.vadds.s16 q0, q0, q1\n\tee.vadds.s16 q0, q0, q2\n\tee.vadds.s16 q0, q0, q2\n\t"
    "ee.vmul.s16 q0, q0, q7\n\taddi %4, %4, -1\n\tee.vst.128.ip q0, %3, 16\n\tbnez %4, 1b"
    : "+&a"(left), "+&a"(from), "+&a"(right), "+&a"(to), "+&a"(n), "+&a"(k) : "a"(8) : "memory");
}
void IRAM_ATTR __attribute__((noinline))
calmKeepFast(const int16_t* edge, const int16_t* inv, const int16_t* mean, int16_t* a, int16_t* b, int n) {
  alignas(16) int16_t numbers[8] = {256, 768, 127, calmFrom, calmSlope};
  const int16_t* k = numbers;
  asm volatile(
      "wsr.sar %7\n\tee.zero.q q7\n\tee.vldbc.16.ip q6, %6, 2\n\tee.vldbc.16.ip q5, %6, 2\n\t"
      // How many times the noise, x 16.
      "1: ee.vld.128.ip q0, %0, 16\n\tee.vld.128.ip q1, %1, 16\n\tee.vmul.s16 q0, q0, q1\n\t"
      "ee.vldbc.16.ip q1, %6, 2\n\tee.vmin.s16 q0, q0, q1\n\t"
      "ee.vldbc.16.ip q1, %6, 2\n\tee.vsubs.s16 q0, q0, q1\n\t"
      "ee.vldbc.16.ip q1, %6, 2\n\taddi %6, %6, -6\n\tee.vmul.s16 q0, q0, q1\n\t"
      // t, 0 to 256.
      "ee.vmax.s16 q0, q0, q7\n\tee.vmin.s16 q0, q0, q6\n\t"
      // The soft step.
      "ee.vmul.s16 q1, q0, q0\n\tee.vadds.s16 q2, q0, q0\n\tee.vsubs.s16 q2, q5, q2\n\tee.vmul.s16 q1, q2, q1\n\t"
      "ee.vst.128.ip q1, %3, 16\n\tee.vsubs.s16 q2, q6, q1\n\tee.vld.128.ip q3, %2, 16\n\tee.vmul.s16 q2, q2, q3\n\t"
      "addi %5, %5, -1\n\tee.vst.128.ip q2, %4, 16\n\tbnez %5, 1b"
      : "+&a"(edge), "+&a"(inv), "+&a"(mean), "+&a"(a), "+&a"(b), "+&a"(n), "+&a"(k)
      : "a"(8)
      : "memory");
}
void IRAM_ATTR __attribute__((noinline))
calmDownFast(const int16_t* p, const int16_t* q, const int16_t* r, int16_t* to, int n) {
  asm volatile(
      "1: ee.vld.128.ip q0, %0, 16\n\tee.vld.128.ip q1, %1, 16\n\tee.vld.128.ip q2, %2, 16\n\t"
      "ee.vadds.s16 q0, q0, q1\n\tee.vadds.s16 q0, q0, q1\n\tee.vadds.s16 q0, q0, q2\n\t"
      "addi %4, %4, -1\n\tee.vst.128.ip q0, %3, 16\n\tbnez %4, 1b"
      : "+&a"(p), "+&a"(q), "+&a"(r), "+&a"(to), "+&a"(n)
      :
      : "memory");
}
void IRAM_ATTR __attribute__((noinline))
calmDotsFast(const uint8_t* px, const int16_t* A, const int16_t* B, int16_t* out, int n) {
  alignas(16) static const int16_t numbers[2] = {32, 0};
  const int16_t* k = numbers;
  asm volatile(
      "wsr.sar %6\n\tee.vldbc.16.ip q7, %5, 2\n\t"
      "1: " CALM_OFF("q0", "q1", "%0")
      // 16 dots as numbers of 16 bits.
      "ee.zero.q q1\n\tee.vzip.8 q0, q1\n\t"
      // a of 8 cells, each for its 2 dots.
      "ee.vld.128.ip q2, %1, 0\n\tee.vld.128.ip q3, %1, 16\n\tee.vzip.16 q2, q3\n\t"
      "ee.vmul.s16 q0, q0, q2\n\tee.vmul.s16 q1, q1, q3\n\t"
      "ee.vld.128.ip q2, %2, 0\n\tee.vld.128.ip q3, %2, 16\n\tee.vmul.s16 q2, q2, q7\n\tee.vmul.s16 q3, q3, q7\n\tee.vzip.16 q2, q3\n\t"
      "ee.vadds.s16 q0, q0, q2\n\tee.vadds.s16 q1, q1, q3\n\t"
      "ee.vst.128.ip q0, %3, 16\n\taddi %4, %4, -1\n\tee.vst.128.ip q1, %3, 16\n\tbnez %4, 1b"
      : "+&a"(px), "+&a"(A), "+&a"(B), "+&a"(out), "+&a"(n), "+&a"(k)
      : "a"(10)
      : "memory");
}
#undef CALM_OFF
#else
#define calmSumsFast   calmSumsPlain
#define calmRowsFast   calmRowsPlain
#define calmEdgeFast   calmEdgePlain
#define calmAcrossFast calmAcrossPlain
#define calmKeepFast   calmKeepPlain
#define calmDownFast   calmDownPlain
#define calmDotsFast   calmDotsPlain
#endif
// Runs once before the first picture: do the vector versions give the same bits as the plain ones, for
// the largest and smallest numbers that can come and for chance numbers? Only then are they used.
// calmError: the first routine that failed (1 sums, 2 rows, 3 edge, 4 across, 5 keep, 6 down, 7 dots) x
// 1000 + the round.
int calmError = 0;
bool calmTest() {
  alignas(16) int16_t in[5][64], want[3][64], got[3][64];
  alignas(16) uint8_t dots[2 * VW + 64];
  uint32_t seed = 90211;
  auto next = [&]() {
    seed = 1664525 * seed + 1013904223;
    return (int)(seed >> 16);
  };
  auto same = [&](int rows, int from, int n) {
    for (int k = 0; k < rows; k++)
      if (memcmp(want[k] + from, got[k] + from, n * 2)) return false;
    return true;
  };
  calmError = 0;
  for (int j = 0; j < 160 && !calmError; j++) {
    const bool most = j < 8, least = j >= 8 && j < 16;  // the extremes first
    auto fill = [&](int16_t* p, int lo, int hi) {
      for (int x = 0; x < 64; x++)
        p[x] = most ? ((x + j) & 1 ? hi : lo) : least ? ((x + j) & 2 ? lo : hi) : lo + next() % (hi - lo + 1);
    };
    for (int i = 0; i < 2 * VW + 64; i++) dots[i] = most ? ((i + j) & 1 ? 255 : 0) : least ? 255 : next();
    const uint8_t* px = dots + (j & 15);  // the picture may lie at any address
    memset(want, 0, sizeof want);
    memset(got, 0, sizeof got);
    calmSumsPlain(px, want[0], 4);
    calmSumsFast(px, got[0], 4);
    if (!same(1, 0, 32)) {
      calmError = 1000 + j;
      break;
    }
    for (int k = 0; k < 3; k++) fill(in[k], 0, 1020);
    calmRowsPlain(in[0], in[1], in[2], want[0], want[1], want[2], 4);
    calmRowsFast(in[0], in[1], in[2], got[0], got[1], got[2], 4);
    if (!same(3, 0, 32)) {
      calmError = 2000 + j;
      break;
    }
    fill(in[0], 0, 3060);
    fill(in[1], -1020, 1020);
    calmEdgePlain(in[0] + 16, in[1] + 16, want[0] + 16, 4);
    calmEdgeFast(in[0] + 16, in[1] + 16, got[0] + 16, 4);
    if (!same(1, 16, 32)) {
      calmError = 3000 + j;
      break;
    }
    fill(in[0], 0, j & 1 ? 4080 : 8160);
    calmAcrossPlain(in[0] + 16, want[0] + 16, 4, j & 1 ? 32 : 256);
    calmAcrossFast(in[0] + 16, got[0] + 16, 4, j & 1 ? 32 : 256);
    if (!same(1, 16, 32)) {
      calmError = 4000 + j;
      break;
    }
    fill(in[0], 0, 2047);
    fill(in[1], 1, 4095);
    fill(in[2], 0, 2040);
    // Near the limits, where the step lies.
    if (j >= 16 && (j & 3) == 1)
      for (int x = 0; x < 64; x++) in[0][x] = next() % 200;
    calmKeepPlain(in[0], in[1], in[2], want[0], want[1], 4);
    calmKeepFast(in[0], in[1], in[2], got[0], got[1], 4);
    if (!same(2, 0, 32)) {
      calmError = 5000 + j;
      break;
    }
    for (int k = 0; k < 3; k++) fill(in[k], 0, 2040);
    calmDownPlain(in[0], in[1], in[2], want[0], 4);
    calmDownFast(in[0], in[1], in[2], got[0], 4);
    if (!same(1, 0, 32)) {
      calmError = 6000 + j;
      break;
    }
    fill(in[0], 0, 4096);
    fill(in[1], 0, 32640);
    calmDotsPlain(px, in[0], in[1], want[0], 2);
    calmDotsFast(px, in[0], in[1], got[0], 2);
    if (!same(1, 0, 32)) {
      calmError = 7000 + j;
      break;
    }
  }
  calmFast = !calmError;
#ifndef __XTENSA__
  calmFast = false;
#endif
  return !calmError;
}
#define CALM_DO(name, ...) (calmFast ? name##Fast(__VA_ARGS__) : name##Plain(__VA_ARGS__))

// Two rows of the picture, x 4 (y is even). They must be asked for one after the other, from the top.
// history: how many pictures are behind each block (see CamPic), null = one everywhere. out: room
// for 2 rows at an address that 16 divides.
void IRAM_ATTR calmPair(const uint8_t* px, const uint8_t* history, int y, int16_t* out) {
  Quiet& q = *quietRows;
  const int V = QW / 8;  // 25 times 8 cells in a row
  // The cell beyond either end is the last one once more.
  auto ends = [](int16_t* s) {
    s[QP - 1] = s[QP];
    s[QP + QW] = s[QP + QW - 1];
  };
  auto sums = [&](int n) {
    CALM_DO(calmSums, px + n * 2 * VW, q.sum[n % 3] + QP, V);
    ends(q.sum[n % 3]);
  };
  auto cells = [&](int n) {
    // The noise of this row's blocks (a block is 2 cells high and wide).
    if (!(n & 1) || !n) {
      const uint8_t *l = history ? history + (n >> 1) * NX : nullptr, *p = px + (n >> 1) * 4 * VW + VW + 1;
      for (int i = 0; i < NX; i++, p += 4) {
        // The rim is noisier. The brightness comes from the middle of the block.
        const int k = i < 10 || i >= 90   ? 2
                      : i < 20 || i >= 80 ? 1
                                          : 0,
                  light = (p[0] + p[1] + p[VW] + p[VW + 1] + 2) >> 2;
        q.inv[QP + 2 * i] = q.inv[QP + 2 * i + 1] =
            min((int)(q.perNoise[k][light] * (l ? q.root[l[i]] : 64) >> 6), 4095);
      }
    }
    CALM_DO(calmRows, q.sum[max(n - 1, 0) % 3], q.sum[n % 3], q.sum[min(n + 1, QH - 1) % 3], q.col, q.tilt,
            q.wide, V + 2);
    CALM_DO(calmEdge, q.col + QP, q.tilt + QP, q.edge + QP, V);
    CALM_DO(calmAcross, q.wide + QP, q.mean + QP, V, 32);
    CALM_DO(calmKeep, q.edge + QP, q.inv + QP, q.mean + QP, q.a[n % 3] + QP, q.b[n % 3] + QP, V);
    ends(q.a[n % 3]);
    ends(q.b[n % 3]);
  };
  const int n = y / 2, up = max(n - 1, 0) % 3, down = min(n + 1, QH - 1) % 3;
  if (!n) {
    sums(0);
    sums(1);
    cells(0);
  }
  if (n + 2 < QH) sums(n + 2);
  if (n + 1 < QH) cells(n + 1);
  CALM_DO(calmDown, q.a[up], q.a[n % 3], q.a[down], q.ra, V + 2);
  CALM_DO(calmDown, q.b[up], q.b[n % 3], q.b[down], q.rb, V + 2);
  CALM_DO(calmAcross, q.ra + QP, q.A + QP, V, 256);
  CALM_DO(calmAcross, q.rb + QP, q.B + QP, V, 256);
  CALM_DO(calmDots, px + y * VW, q.A + QP, q.B + QP, out, V);
  CALM_DO(calmDots, px + y * VW + VW, q.A + QP, q.B + QP, out + VW, V);
}
