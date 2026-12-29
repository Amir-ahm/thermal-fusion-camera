// Brings the heat picture (32 x 24 dots) and the camera picture (400 x 296 dots) together, and
// builds the colour tables of FUSION, THERMAL and SCAN. For each picture prepare calls makeDetail,
// setField, findShift, findWarm, cutOut and fitToCamera, as far as the mode needs them. setup calls
// buildOut, buildGlow and buildCool once. drawing.h and scan.h read the results. Everything here
// runs in the loop task.
#pragma once

// --- Method ---
// Heat and camera meet on a grid of 100 x 74 blocks (4 x 4 camera dots each), in two steps:
// 1. Side shift (findShift). The two lenses sit 22 mm apart, so for near things the heat picture must move
// sideways. At the right shift the upright edges of warm things lie on edges of the camera picture.
// 2. Cutting out (cutOut, fitToCamera). The heat sensor sees blurred: a warm thing melts into its
// background over 2 to 3 heat dots. But the true border is half way between the two temperatures, and
// nearly always the camera has an edge there. So every block gets a number "how much on the warmer side",
// and this number is then expressed by the camera's brightness nearby (a guided filter): the border follows
// the camera's edge dot by dot. Inside and outside keep the temperatures measured a little away from the
// border. Where the camera shows no border, for example in the dark, the colours stay as measured.

const int NN = NY * NX;
// For every block: its colour number inside and outside of a warm thing.
uint8_t warmNo[NN], coldNo[NN];
// For every block: how much on the warmer side (0 to 255), and the camera's brightness on the screen.
uint8_t *side = nullptr, *guide = nullptr;
// The result of fitToCamera: side = brightness * fitA / 1024 + fitB / 8.
int16_t *fitA = nullptr, *fitB = nullptr;
// The colour number of every block as measured, without cutting out.
uint8_t* plainNo = nullptr;
// How much of side the camera's brightness explains around a block, x 8. In SCAN lookAround then uses
// the same room for the temperature of every block, x 64.
int16_t* fitC = nullptr;
// Index: side. Value: share of the inside colour, of 256. It makes the border firm.
uint16_t firm[256];
// The camera's edges count fully when they are clearly stronger than the root of this (16 brightness
// steps). With a smaller number weak patterns of a surface already show in the heat colours.
const int FIT_SOFT = 250;
// The first and last blocks that the heat sensor's field covers.
struct {
  int x0, x1, y0, y1;
} field;
// The side shift for nearness, in degrees.
float shift = 0;
// The camera picture blurred over 3 x 3 blocks, x 16. What differs from it is detail.
uint16_t* soft = nullptr;
// The heat sensor's field on the screen, in dots.
int fieldX0, fieldX1, fieldY0, fieldY1;
// FUSION and THERMAL: the heat colours end softly at the edge of that field (255 = full colour).
uint8_t fadeX[VW], fadeY[VH];
int crossX = VW / 2, crossY = VH / 2;  // the middle of the cross, where SPOT is measured
volatile uint32_t prepUs = 0;          // time that prepare took

Axis axisX, axisY;
// The lens draws straight things straight: this many of the chip's 1600 x 1200 dots per unit of
// tangent, right to 2 dots of the screen up to 45 degrees from the middle. Only SCAN needs it. The
// place of the heat sensor's field is counted in DOTS_PER_DEG.
const float LENS = 555;
// The same in blocks, and where the middle of the lens lies on the grid of blocks.
struct {
  float f, x, y;
} lens = {55.5f, 50, 37};

// Weights to read a line of n heat dots at position p, with a smooth curve through the dots (Catmull-Rom).
void heatWeights(float p, int n, float* w) {
  for (int i = 0; i < n; i++) w[i] = 0;
  auto add = [&](float q, float k) {
    q = constrain(q, 0.0f, (float)(n - 1));
    const int i = (int)q;
    const float f = q - i, c[4] = {f * (-0.5f + f * (1 - 0.5f * f)), 1 + f * f * (-2.5f + 1.5f * f),
                                   f * (0.5f + f * (2 - 1.5f * f)), f * f * (-0.5f + 0.5f * f)};
    for (int j = 0; j < 4; j++) w[constrain(i - 1 + j, 0, n - 1)] += k * c[j];
  };
  add(p, 1);
}

// For every block 6 weights for the heat dots from firstX or firstY on. curve: at the block's
// position. mean: the same averaged over 1.25 heat dots. cellX, cellY: the heat dot to the left of the
// block and above it.
float curveX[NX][6], meanX[NX][6], curveY[NY][6], meanY[NY][6];
int8_t firstX[NX], firstY[NY], cellX[NX], cellY[NY];

// Fills these tables for one axis.
void buildAxis(const Axis& a, int blocks, int dots, float (*curve)[6], float (*mean)[6], int8_t* first,
               int8_t* cell) {
  float w[32], m[32], one[32];
  for (int b = 0; b < blocks; b++) {
    const float p = a.at + a.step * b;
    heatWeights(p, dots, w);
    for (int i = 0; i < dots; i++) m[i] = 0;
    for (int k = -2; k <= 2; k++) {
      heatWeights(p + k * 0.25f, dots, one);
      for (int i = 0; i < dots; i++) m[i] += one[i] * 0.2f;
    }
    first[b] = constrain((int)floorf(p) - 2, 0, dots - 6);
    cell[b] = constrain((int)floorf(p), 0, dots - 2);
    for (int i = 0; i < 6; i++) {
      curve[b][i] = w[first[b] + i];
      mean[b][i] = m[first[b] + i];
    }
  }
}

// 0 to 1, soft at both ends.
float ramp(float x) {
  x = x < 0 ? 0 : x > 1 ? 1 : x;
  return x * x * (3 - 2 * x);
}

// Where the heat sensor's field lies in view v, and all tables that depend on it. prepare calls it when
// the view, a setting or the side shift has changed.
void setField(const View& v) {
  // How many degrees the screen shows.
  const float wide = 1600 / (v.zoom * DOTS_PER_DEG), high = 1184 / (v.zoom * DOTS_PER_DEG);
  // From the middle of the screen to where the heat sensor looks, in degrees. The settings heatx and
  // heaty belong to the camera's own, crooked picture, so they are turned with it.
  const float c = cosf(levelAngle()), s = sinf(levelAngle()), ox = heatX() - v.cx, oy = tune.heatY - v.cy;
  const float ku = 32 / tune.heatW, kv = 24 / tune.heatH, hx = ox * c - oy * s + (tune.desk ? shift : -shift),
              hy = ox * s + oy * c;
  axisX = {(-wide / 2 + wide / NX / 2 - hx) * ku + 15.5f, wide / NX * ku};
  axisY = {(-high / 2 + high / NY / 2 - hy) * kv + 11.5f, high / NY * kv};
  const float per = v.zoom * DOTS_PER_DEG / 16;  // blocks per degree
  lens = {v.zoom * LENS / 16, NX / 2 - (v.cx * c - v.cy * s) * per, NY / 2 - (v.cx * s + v.cy * c) * per};
  buildAxis(axisX, NX, 32, curveX, meanX, firstX, cellX);
  buildAxis(axisY, NY, 24, curveY, meanY, firstY, cellY);
  const float px = VW / wide, py = VH / high;
  fieldX0 = lroundf(VW / 2 + (hx - tune.heatW / 2) * px);
  fieldX1 = lroundf(VW / 2 + (hx + tune.heatW / 2) * px);
  fieldY0 = lroundf(VH / 2 + (hy - tune.heatH / 2) * py);
  fieldY1 = lroundf(VH / 2 + (hy + tune.heatH / 2) * py);
  // The colours fade out over the outer 2.5 heat dots.
  for (int x = 0; x < VW; x++) {
    const float u = (x + 0.5f - fieldX0) * 32 / (fieldX1 - fieldX0);
    fadeX[x] = 255 * ramp(min(u, 32 - u) / 2.5f);
  }
  for (int y = 0; y < VH; y++) {
    const float v = (y + 0.5f - fieldY0) * 24 / (fieldY1 - fieldY0);
    fadeY[y] = 255 * ramp(min(v, 24 - v) / 2.5f);
  }
  crossX = constrain((fieldX0 + fieldX1) / 2, 12, VW - 13);
  crossY = constrain((fieldY0 + fieldY1) / 2, 10, VH - 11);
  field.x0 = constrain((fieldX0 - 2) >> 2, 0, NX - 1);
  field.x1 = constrain(((fieldX1 - 3) >> 2) + 1, 0, NX - 1);
  field.y0 = constrain((fieldY0 - 2) >> 2, 0, NY - 1);
  field.y1 = constrain(((fieldY1 - 3) >> 2) + 1, 0, NY - 1);
}

// Which side shift fits this picture? Every warm thing votes with its upright edges: for 16 shifts, how
// strong are the camera's edges where the heat edges would lie? t: temperatures, usual: that of the
// surroundings. True: shift has changed by 0.2 degrees or more, and setField must be called.
bool findShift(const float* t, float usual, float zoom) {
  // How well the shifts from -2.5 to 5 degrees fit, in steps of 0.5, smoothed over about 1 s.
  static float fits[16], slow = 0, want = 0;
  static int quiet = 0;
  const float way = (tune.desk ? 1 : -1) * zoom * DOTS_PER_DEG / 16;  // blocks per degree
  float now[16] = {}, cams[NX] = {}, all = 0;
  for (int r = 0; r < 24; r++) {
    const float y = (r - axisY.at) / axisY.step;
    const int n = (int)floorf(y);
    if (n < field.y0 || n >= field.y1) continue;
    const float *h = t + r * 32, f = y - n;
    int8_t at[30];
    float edge[30];
    int m = 0;
    for (int x = 1; x < 31; x++) {
      const float e = fabsf(h[x + 1] - h[x - 1]);
      if (e > 1 && max(max(h[x - 1], h[x]), h[x + 1]) > usual + 2) {
        at[m] = x;
        edge[m++] = min(e, 5.0f);
      }
    }
    if (!m) continue;
    const uint8_t *a = guide + n * NX, *b = a + NX;
    for (int x = 1; x < NX - 1; x++)
      cams[x] = min(abs(a[x + 1] - a[x - 1]), 60) * (1 - f) + min(abs(b[x + 1] - b[x - 1]), 60) * f;
    for (int i = 0; i < m; i++) {
      // Where this edge is at the first shift.
      const float from = (at[i] - axisX.at) / axisX.step - (shift + 2.5f) * way;
      all += edge[i];
      for (int k = 0; k < 16; k++) {
        const float x = from + k * 0.5f * way;
        const int j = (int)x;
        if (x >= 1 && j < NX - 2) now[k] += edge[i] * (cams[j] + (cams[j + 1] - cams[j]) * (x - j));
      }
    }
  }
  float top = 0;
  for (float v : now) top = max(top, v);
  if (all > 20 && top > 2 * all) {  // warm edges, and the camera has edges there, too
    float mean = 0;
    int best = 0;
    quiet = 0;
    for (int k = 0; k < 16; k++) {
      fits[k] += (now[k] / all - fits[k]) * 0.1f;
      mean += fits[k] / 16;
      if (fits[k] > fits[best]) best = k;
    }
    // Only a clear peak counts, also 10 % above the fits 2 degrees to either side. In the dark there
    // may be a mere slope, and following it would let the picture slide away.
    if (best > 0 && best < 15 && fits[best] > 1.25f * mean &&
        fits[best] > 1.1f * max(fits[max(best - 4, 0)], fits[min(best + 4, 15)])) {
      const float a = fits[best - 1], c = fits[best + 1], d = a - 2 * fits[best] + c;
      want = (best + (d < -0.001f ? 0.5f * (a - c) / d : 0)) * 0.5f - 2.5f;  // its top lies between the steps
    }
  } else if (quiet < 30)
    quiet++;
  // Nothing to go by for 2 s: back to the setting.
  else
    want = 0;
  slow += (want - slow) * 0.1f;
  if (fabsf(slow - shift) < 0.2f) return false;
  shift = slow;
  return true;
}

// The heat picture at the blocks of its field, as colour numbers: lo gives 0, mid gives "at", hi gives
// 255, with straight lines between. t: 768 temperatures, or in FUSION how much warmer than the
// surroundings each dot is. Writes side, plainNo, warmNo and coldNo.
void cutOut(const float* t, float lo, float mid, float hi, int at) {
  // The warmest and the coldest of the 5 x 5 heat dots around every dot.
  static float *const most = (float*)large(3 * 768 * sizeof(float)), *const least = most + 768,
                      *const tmp = least + 768;
  for (int up = 0; up < 2; up++) {
    auto pick = [&](float a, float b) { return up == (a > b) ? a : b; };
    for (int y = 0; y < 24; y++)
      for (int x = 0; x < 32; x++) {
        float v = t[y * 32 + x];
        for (int k = -2; k <= 2; k++) v = pick(v, t[y * 32 + constrain(x + k, 0, 31)]);
        tmp[y * 32 + x] = v;
      }
    for (int y = 0; y < 24; y++)
      for (int x = 0; x < 32; x++) {
        float v = tmp[y * 32 + x];
        for (int k = -2; k <= 2; k++) v = pick(v, tmp[constrain(y + k, 0, 23) * 32 + x]);
        (up ? most : least)[y * 32 + x] = v;
      }
  }
  const float kLow = at / (mid - lo), kHigh = (255 - at) / (hi - mid);
  auto number = [&](float h) {
    const float n = h < mid ? (h - lo) * kLow : at + (h - mid) * kHigh;
    return (uint8_t)(n < 0 ? 0 : n > 255 ? 255 : n);
  };
  for (int y = field.y0; y <= field.y1; y++) {
    float cv[32], mv[32], hv[32], lv[32];  // across the heat rows first
    const float *a = curveY[y], *b = meanY[y], *r = t + firstY[y] * 32,
                py = constrain(axisY.at + axisY.step * y, 0.0f, 22.999f);
    const int j = (int)py;
    const float g = py - j;
    for (int i = 0; i < 32; i++) {
      cv[i] = a[0] * r[i] + a[1] * r[i + 32] + a[2] * r[i + 64] + a[3] * r[i + 96] + a[4] * r[i + 128] +
              a[5] * r[i + 160];
      mv[i] = b[0] * r[i] + b[1] * r[i + 32] + b[2] * r[i + 64] + b[3] * r[i + 96] + b[4] * r[i + 128] +
              b[5] * r[i + 160];
      hv[i] = most[j * 32 + i] * (1 - g) + most[j * 32 + 32 + i] * g;
      lv[i] = least[j * 32 + i] * (1 - g) + least[j * 32 + 32 + i] * g;
    }
    for (int x = field.x0; x <= field.x1; x++) {
      const float *c = curveX[x], *m = meanX[x], *p = cv + firstX[x], *q = mv + firstX[x],
                  *d = t + cellY[y] * 32 + cellX[x];
      // 1.5 x the curve less 0.5 x its mean: the same curve with steeper edges.
      float h = 1.5f * (c[0] * p[0] + c[1] * p[1] + c[2] * p[2] + c[3] * p[3] + c[4] * p[4] + c[5] * p[5]) -
                0.5f * (m[0] * q[0] + m[1] * q[1] + m[2] * q[2] + m[3] * q[3] + m[4] * q[4] + m[5] * q[5]);
      const float low = min(min(d[0], d[1]), min(d[32], d[33])),
                  high = max(max(d[0], d[1]), max(d[32], d[33]));
      h = h < low ? low : h > high ? high : h;  // nothing beyond the 4 measured dots around it
      const float px = constrain(axisX.at + axisX.step * x, 0.0f, 30.999f);
      const int i = (int)px;
      const float f = px - i, H = hv[i] * (1 - f) + hv[i + 1] * f, L = lv[i] * (1 - f) + lv[i + 1] * f,
                  s = H - L;
      float in = h, out = h, share = 0.5f;
      // H and L: warmest and coldest nearby. The border lies half way between them, and side rises from
      // 0 to 255 over the middle quarter. The inside is at least 3/4 of the way up from L to H, the
      // outside at most 1/4. This fades in while H and L are 1 to 2 deg C apart.
      if (s > 1) {  // less than 1 deg C apart: no border here
        const float k = ramp(s - 1);
        share += k * constrain(((h - L) / s - 0.5f) * 4, -0.5f, 0.5f);
        in += k * (max(h, L + 0.75f * s) - h);
        out += k * (min(h, L + 0.25f * s) - h);
      }
      const int n = y * NX + x;
      side[n] = share * 255;
      plainNo[n] = number(h);
      warmNo[n] = number(in);
      coldNo[n] = number(out);
    }
  }
}

// Expresses side by the camera's brightness in the 7 x 7 blocks around each block: the straight line
// that fits best (least squares), then smoothed over 7 x 7 blocks. Running sums keep the work small.
void fitToCamera() {
  const int w = field.x1 - field.x0 + 1, h = field.y1 - field.y0 + 1, at0 = field.y0 * NX + field.x0;
  // For each column, over 7 rows: brightness, side, both multiplied, brightness squared.
  static int32_t sums[NX][4];
  memset(sums, 0, sizeof sums);
  auto row = [&](int y, int sign) {
    const int at = at0 + constrain(y, 0, h - 1) * NX;
    for (int x = 0; x < w; x++) {
      const int g = guide[at + x], v = side[at + x];
      int32_t* c = sums[x];
      c[0] += sign * g;
      c[1] += sign * v;
      c[2] += sign * g * v;
      c[3] += sign * g * g;
    }
  };
  for (int y = -3; y <= 3; y++) row(y, 1);
  for (int y = 0; y < h; y++) {
    int32_t a[4] = {};
    for (int x = -3; x <= 3; x++)
      for (int k = 0; k < 4; k++) a[k] += sums[constrain(x, 0, w - 1)][k];
    for (int x = 0; x < w; x++) {
      const float slope =
          (float)(49 * a[2] - a[0] * a[1]) / (float)(49 * a[3] - a[0] * a[0] + 49 * 49 * FIT_SOFT);
      fitA[at0 + y * NX + x] = lroundf(slope * 1024);
      fitB[at0 + y * NX + x] = lroundf((a[1] - slope * a[0]) * (8 / 49.0f));
      fitC[at0 + y * NX + x] =
          lroundf(fabsf(slope) * sqrtf((float)max(49 * a[3] - a[0] * a[0], (int32_t)0)) * (8 / 49.0f));
      const int32_t *in = sums[min(x + 4, w - 1)], *out = sums[max(x - 3, 0)];
      for (int k = 0; k < 4; k++) a[k] += in[k] - out[k];
    }
    row(y + 4, 1);
    row(y - 3, -1);
  }
  auto smooth = [](int16_t* p, int n, int step) {  // mean of 7 along a line of n values that lie step apart
    int16_t was[NX];
    int sum = 0;
    if (n < 1) return;
    for (int i = 0; i < n; i++) was[i] = p[i * step];
    for (int i = -3; i <= 3; i++) sum += was[constrain(i, 0, n - 1)];
    for (int i = 0; i < n; i++) {
      p[i * step] = sum / 7;
      sum += was[min(i + 4, n - 1)] - was[max(i - 3, 0)];
    }
  };
  for (int16_t* p : {fitA, fitB, fitC}) {
    for (int y = 0; y < h; y++) smooth(p + at0 + y * NX, w, 1);
    for (int x = 0; x < w; x++) smooth(p + at0 + x, h, NX);
  }
  // The camera is believed only where it explains the border: from 12 numbers of side on a little, from
  // 30 on fully. Otherwise a small warm thing that the camera does not show would lose its colour.
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const int n = at0 + y * NX + x, c = constrain((fitC[n] - 96) * 256 / 144, 0, 256);
      warmNo[n] = plainNo[n] + ((warmNo[n] - plainNo[n]) * c >> 8);
      coldNo[n] = plainNo[n] + ((coldNo[n] - plainNo[n]) * c >> 8);
    }
}

// --- FUSION ---
// Only what is warmer than its surroundings glows: red, orange, yellow, with the camera's detail still
// inside. It works like coloured light: the camera's grey is multiplied, then lifted. Colour that is
// only added would hardly show on bright skin. Colour number 0 = not warm = plain grey.

// By colour number: screen = grey * mul / 256 + add.
int16_t mulR[256], mulG[256], mulB[256], addR[256], addG[256], addB[256];
// Brightness -384 to 639, limited to 0 to 255, in the screen's format. Index: brightness + 384.
uint16_t outR[1024], outG[1024], outB[1024];

void buildOut() {
  for (int i = 0; i < 1024; i++) {
    const int v = constrain(i - 384, 0, 255);
    outR[i] = pack(v, 0, 0);
    outG[i] = pack(0, max(v - 2, 0), 0);  // 2 less: see buildPalette
    outB[i] = pack(0, 0, v);
  }
}

void buildGlow() {
  // Colour number, factor for red, green and blue (of 256), and what is added to red, green and blue.
  static const int16_t stops[][7] = {{0, 256, 256, 256, 0, 0, 0},        {13, 256, 246, 244, 4, -1, -2},
                                     {26, 256, 222, 214, 16, -5, -7},    {51, 252, 178, 158, 46, -14, -20},
                                     {77, 244, 170, 140, 90, -30, -45},  {140, 224, 224, 224, 117, -3, -96},
                                     {204, 208, 208, 208, 133, 78, -80}, {255, 192, 192, 192, 144, 139, -51}};
  int16_t* const table[6] = {mulR, mulG, mulB, addR, addG, addB};
  int s = 0;
  for (int i = 0; i < 256; i++) {
    while (i > stops[s + 1][0]) s++;
    const int a = stops[s][0], span = stops[s + 1][0] - a;
    for (int c = 0; c < 6; c++)
      table[c][i] = stops[s][c + 1] + (stops[s + 1][c + 1] - stops[s][c + 1]) * (i - a) / span;
  }
}

// --- THERMAL and SCAN ---
// The same view as in the other modes, but the whole screen is coloured. The surroundings are always
// the same blue, in the camera's light and dark. Between the white corners heat is measured, and warm
// things get their colours. Outside, where nothing is measured, THERMAL gives everything the colour of
// the surroundings; SCAN fills the screen from its map.

// The brightness at which that blue is exactly the palette's. It is used when there is no camera picture.
const int PLAIN = 144;
int16_t light[256];                          // by camera brightness: how bright, of 256
uint8_t coolR[256], coolG[256], coolB[256];  // by camera brightness: the blue of the surroundings
// The same in the screen's format, for the 8 steps of the dot pattern.
uint16_t cool565[8][256];
// SCAN: colours in the screen's format, for 4 dot patterns, 33 steps of the colour number (32 = not
// measured) and 64 steps of the camera's brightness. Warm things have the camera's edges there
// instead of its brightness.
uint16_t* table565 = nullptr;
// Warm: from this step of the colour number (number / 8) on.
const int EDGES_FROM = 17;
// By colour number: how much of the camera's light it takes, of 256. Warm things take none,
// but show its edges.
uint16_t asCool[256];

void buildCool() {
  for (int g = 0; g < 256; g++) {
    light[g] = 90 + (g * 296 >> 8);
    coolR[g] = min(255, palR[ROOM] * light[g] >> 8);
    coolG[g] = min(255, palG[ROOM] * light[g] >> 8);
    coolB[g] = min(255, palB[ROOM] * light[g] >> 8);
    for (int p = 0; p < 8; p++)
      cool565[p][g] = outR[384 + p + coolR[g]] | outG[384 + p + coolG[g]] | outB[384 + p + coolB[g]];
    asCool[g] = constrain((ROOM + 60 - g) * 256 / 40, 0, 256);
  }
  // Not measured: grey at 0.4 of the camera's brightness.
  for (int p = 0; p < 4; p++)
    for (int n = 0; n <= 32; n++)
      for (int g = 0; g < 64; g++) {
        const int i = min(n * 8 + 4, 255), k = asCool[i], l = 256 + ((light[g * 4 + 2] - 256) * k >> 8),
                  o = 384 + p * 2 + (n >= EDGES_FROM && n < 32 ? g - 32 : 0);
        table565[(p * 33 + n) * 64 + g] =
            n == 32
                ? outR[o + (g * 100 >> 6)] | outG[o + (g * 100 >> 6)] | outB[o + (g * 100 >> 6)]
                : outR[o + (palR[i] * l >> 8)] | outG[o + (palG[i] * l >> 8)] | outB[o + (palB[i] * l >> 8)];
      }
}

// FUSION: how much warmer than the surroundings every heat dot is (warmth, in deg C), thing by thing:
// dots that hang together are one thing. A thing that is both small and hardly warm fades away, because
// such loose patches only distract.
float warmth[768];
void findWarm(const HeatPic* h) {
  static uint8_t seen[768];
  static int16_t* const part = (int16_t*)large(768 * sizeof(int16_t));
  memset(seen, 0, sizeof seen);
  for (int i = 0; i < 768; i++) warmth[i] = h->t[i] - h->usual;
  for (int i = 0; i < 768; i++) {
    if (seen[i] || warmth[i] <= WARM_FROM) continue;
    int n = 0;
    float top = 0;
    part[n++] = i;
    seen[i] = 1;
    for (int k = 0; k < n; k++) {
      const int q = part[k], x = q & 31;
      if (warmth[q] > top) top = warmth[q];
      auto look = [&](int j) {
        if (!seen[j] && warmth[j] > WARM_FROM) {
          seen[j] = 1;
          part[n++] = j;
        }
      };
      if (x) look(q - 1);
      if (x < 31) look(q + 1);
      if (q >= 32) look(q - 32);
      if (q < 736) look(q + 32);
    }
    const float stay = constrain((top - WARM_FROM) / 1.5f + n * 0.1f - 0.5f, 0.0f, 1.0f);
    if (stay < 1)
      for (int k = 0; k < n; k++) warmth[part[k]] = WARM_FROM + (warmth[part[k]] - WARM_FROM) * stay;
  }
}

// Tables for the detail of the camera picture. Index: how much a dot differs from its blurred
// surroundings, times 4, 11 bits. They are made anew when the chip's amplification (gain) changes,
// because the more it amplifies, the more of a small difference is only noise.
// The part that is noise (x 4); what sharpens the grey picture; the lines over the heat.
int8_t noiseMap[2048], edgeMap[2048], lineMap[2048];
// By brightness: how much room is left to black and white. Less room = weaker sharpening, so no white rims.
uint8_t room[256];
void makeDetail(int gain) {
  // The amplification that the tables are made for. It follows a change by 0.5 for each picture.
  static float madeFor = -1;
  // Much more amplification counts at once, or noise would be sharpened for many pictures after a lamp
  // goes out. With much less (a lamp comes on) the last 2.5 steps are taken slowly: the average needs a
  // few pictures to settle.
  if (madeFor < 0 || gain - madeFor > 2) madeFor = gain;
  madeFor = min(madeFor, gain + 2.5f);
  const float glide = 0.5f;
  if (fabsf(gain - madeFor) <= glide)
    madeFor = gain;
  else
    madeFor += gain > madeFor ? glide : -glide;
  static float did = -1;
  if (did == madeFor) return;
  did = madeFor;
  const float noise = max(0.0f, madeFor - 3) / 3.0f, core = 1 + max(0.0f, (madeFor - 6) / 3);
  for (int i = -1024; i < 1024; i++) {
    const float d = i / 4.0f, big = d > core ? d - core : d < -core ? d + core : 0;
    noiseMap[i & 2047] = lroundf(constrain(d, -noise, noise) * 0.8f * 4);
    // Limited, and brighter only half as much as darker: no white rims.
    edgeMap[i & 2047] = lroundf(constrain(big * 1.1f, -24.0f, 12.0f));
    lineMap[i & 2047] = lroundf(constrain(big * EDGE_LINES / 256, -32.0f, 32.0f));
  }
  for (int i = 0; i < 256; i++) {
    room[i] = min(32, min(i, 255 - i));
    firm[i] = lroundf(256 * ramp((i / 255.0f - 0.3f) / 0.4f));
  }
}
