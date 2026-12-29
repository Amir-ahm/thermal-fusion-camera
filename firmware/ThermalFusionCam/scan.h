// SCAN: measured heat over the whole screen and beyond. The heat sensor sees only the middle fifth of
// the picture. In this mode the camera is moved over the scene, and every place that the sensor has
// passed keeps its measured temperature, exactly where it is in the scene, also while it is off the
// screen, until it is measured again or a new scan begins (the mode is left and chosen again). What is
// not measured is grey.
// prepare calls lookAround for each picture. drawing.h draws the result (cover and share), and
// sidebar.h reads scan, lostAt and fastAt. Everything here runs in the loop task.
#pragma once

// --- Method ---
// Two maps of all directions round the camera are kept: one of temperatures (places of 1.1 degrees, as
// big as a block of the screen at zoom 1.6), and one of what sticks out in the camera's pictures
// ("marks", places of 2.25 degrees).
// Where the camera looks (findTurn): every new camera picture is laid into the marks so that it fits
// best (settle). A mark is written once, and changed only where something quite different is seen. So
// errors do not add up, and what comes back into view finds its old place.
// A hand does not only turn the camera, it also moves it, and then near things shift against far ones.
// So each of the 7 x 5 fields of the screen may lie a little beside its place (Bend).
// When no picture fits any more (a jerk, a covered lens, light off, a bare wall), nothing is deleted
// and nothing is written. Only what is measured at that moment is shown, and the picture is looked for
// everywhere in the marks (look). A place is believed only when nothing else fits nearly as well.

const int TURN = 320;  // so many places are once round
// The map of temperatures: one and a half times round, straight up to straight down.
const int PW = TURN * 3 / 2, PH = TURN / 2;
// The map of marks: its places are twice as wide and high.
const int EW = PW / 2, EH = PH / 2;
const int HW = NX / 2, HH = NY / 2;  // the screen in blocks of 8 x 8 dots
// The cover: the blocks of the screen and one more all round, 3 on the right, so that 4 divides the width.
const int CW = NX + 4, CH = NY + 2;
// This place is not measured. Both bytes are 0x80, so that memset can fill the map.
const int16_t NONE = -32640;
const int8_t NEVER = -128;  // the camera has never seen this place
// 60 degrees a second, as radians in 70 ms. A faster hand smears the heat picture, which takes 0.13 s,
// over too many places.
const float FASTEST = 0.073f;
const int BX = 7, BY = 5;  // fields of the screen (see Bend)
// What sticks out at a place of the picture (x: column, counted from the direction at the start).
struct Mark {
  int16_t x;
  int8_t what;
  uint8_t y;
};
// One field of the screen, sums over its n places: of the picture's slopes (xx, xy, yy), of the slopes
// times what is left over (xr, yr), and of the marks and the picture (mm, cc, mc).
struct Part {
  float xx, xy, yy, xr, yr, mm, cc, mc;
  int n;
};
// How the whole picture fits. like: how alike it is to the marks (1 = the same). gain: how much
// stronger the marks are. firm: how firmly its place is held (see settle). n: places that have marks,
// of all that are looked at.
struct Fit {
  Part p[BX * BY];
  float like, gain, firm;
  int n, all;
} fit;
// The maps and the work space, 200 KB in the large memory.
struct Around {
  int16_t t[PW * PH];  // temperature x 64 of every place
  // What sticks out there: plus = brighter than its surroundings, minus = darker.
  int8_t marks[EW * EH];
  int8_t edges[HW * HH];  // the same in the present picture
  int x0, x1, y0, y1;     // the marks lie between these columns and rows
  // Work space of findEdges:
  uint8_t left[2][HW], right[2][HW], top[2][HH], low[2][HH], press[256];
  uint16_t rows[2][NY][HW];
  uint32_t sums[2][HW];
  Mark dots[500];  // of look
  float score[EW / 2 * 6];
  Fit was;                            // of findTurn
  int32_t spots[2][TURN / 4 + 2][2];  // of lookAround
};
Around* around = nullptr;
// The blocks of the cover: colour number, and how much of it is measured (255 = all).
uint8_t *cover = nullptr, *share = nullptr;
const Turn AHEAD = {{1, 0, 0, 0, 1, 0, 0, 0, 1}, 0};
Turn turn = AHEAD;  // how the camera is turned since the start of the scan
// How much it turns in 70 ms: up, right, tilted, in radians. turnSpeed: the same smoothed, in blocks.
float turnBy[3] = {}, turnSpeed = 0;
// How often the direction has been lost, and since when it is lost (0 = it is known). fastAt: when the
// hand has last been too fast.
uint32_t lost = 0, lostAt = 0, fastAt = 0;
// lo, room, hi: the colour range in deg C. least, most: coldest and hottest on the screen. part: how
// much of the screen is measured, in %. fresh: a new scan begins.
struct {
  float lo, room, hi, least, most;
  int part;
  bool fresh;
} scan = {20, 25, 35, 0, 0, 0, true};

// atan2(y, x) by a polynomial, at most 0.00001 off. It is needed very often, and the
// library's function is slow.
inline float angleOf(float y, float x) {
  const float a = fabsf(x), b = fabsf(y), q = a > b ? b / a : b > 0 ? a / b : 0, s = q * q;
  float w =
      q * (0.99997726f +
           s * (-0.33262347f + s * (0.19354346f + s * (-0.11643287f + s * (0.05265332f - s * 0.01172120f)))));
  if (b >= a) w = (float)(PI / 2) - w;
  if (x < 0) w = (float)PI - w;
  return y < 0 ? -w : w;
}
// An angle as the shorter way round: -pi to pi.
inline float beside(float a) {
  return a > (float)PI ? a - 2 * (float)PI : a < -(float)PI ? a + 2 * (float)PI : a;
}

// t turned on by small angles (radians) about the camera's own axes.
Turn turned(const Turn& t, float up, float right, float tilt) {
  float x[3], z[3];
  for (int i = 0; i < 3; i++) {
    x[i] = t.m[i * 3] + tilt * t.m[i * 3 + 1] - right * t.m[i * 3 + 2];
    z[i] = t.m[i * 3 + 2] + right * t.m[i * 3] - up * t.m[i * 3 + 1];
  }
  // The axes are put right again: length 1, square to each other.
  float n = 1 / sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
  for (float& v : z) v *= n;
  const float d = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
  for (int i = 0; i < 3; i++) x[i] -= d * z[i];
  n = 1 / sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
  for (float& v : x) v *= n;
  float side = t.side + beside(angleOf(z[0], z[2]) - angleOf(t.m[2], t.m[8]));
  // More than one round without finding the beginning again: go on in the places of the first round.
  if (fabsf(side) > 8) side += side > 0 ? -2 * (float)PI : 2 * (float)PI;
  return {{x[0], z[1] * x[2] - z[2] * x[1], z[0], x[1], z[2] * x[0] - z[0] * x[2], z[1], x[2],
           z[0] * x[1] - z[1] * x[0], z[2]},
          side};
}
Turn facing(float side, float down, float tilt) {  // looking in this direction, tilted
  const float cs = cosf(side), ss = sinf(side), cd = cosf(down), sd = sinf(down), ct = cosf(tilt),
              st = sinf(tilt);
  return {{cs * ct - ss * sd * st, -ss * sd * ct - cs * st, ss * cd, cd * st, cd * ct, sd,
           -ss * ct - cs * sd * st, -cs * sd * ct + ss * st, cs * cd},
          side};
}
// The product of column i of a and column j of b: 1 = both point the same way.
inline float along(const Turn& a, int i, const Turn& b, int j) {
  return a.m[i] * b.m[j] + a.m[i + 3] * b.m[j + 3] + a.m[i + 6] * b.m[j + 6];
}
// How far down a Turn looks, and how far it is tilted, in radians.
inline float downOf(const Turn& t) { return angleOf(t.m[5], sqrtf(t.m[2] * t.m[2] + t.m[8] * t.m[8])); }
inline float tiltOf(const Turn& t) { return angleOf(t.m[3], t.m[4]); }

// The windows for findEdges, set at the start of a scan. This lens draws the rim up to twice as large
// as the middle, so the windows are wider there, and a thing looks the same wherever it is in the
// picture. In the middle of the lens the small window is 3 blocks wide and the large one 12.
void setWide() {
  Around& a = *around;
  const auto set = [](float at, float middle, float size, int most, uint8_t& from, uint8_t& to) {
    const float u = (at - middle) / lens.f, s = size * (1 + u * u);
    from = constrain((int)(at - s + 0.5f), 0, most - 1);
    to = constrain((int)(at + s + 0.5f), from + 1, most);
  };
  for (int k = 0; k < 2; k++) {
    for (int x = 0; x < HW; x++) set(2 * x + 1, lens.x, k ? 6 : 1.5f, NX, a.left[k][x], a.right[k][x]);
    for (int y = 0; y < HH; y++) set(2 * y + 1, lens.y, k ? 6 : 1.5f, NY, a.top[k][y], a.low[k][y]);
  }
  // Strong edges count more, but not without limit: 8 brightness steps give half of the most, 120.
  for (int i = 0; i < 256; i++) a.press[i] = 120 * i / (32 + i);
}
// What sticks out in a picture: the mean of the small window less the mean of the large one, in blocks
// of 8 x 8 dots. blk: the picture in blocks of 4 x 4 dots. Result: around->edges, -120 to 120. After a
// turn of 30 degrees the same place is still alike to about 0.9, while different places are alike to
// less than 0.3. Finer blocks do worse, with four times the work.
void findEdges(const uint8_t* blk) {
  Around& a = *around;
  uint32_t per[2][HW];
  for (int k = 0; k < 2; k++)
    for (int x = 0; x < HW; x++) per[k][x] = 65536 / (a.right[k][x] - a.left[k][x]);
  for (int y = 0; y < NY; y++) {  // across first: mean x 64
    uint16_t to[NX + 1];
    to[0] = 0;
    for (int x = 0; x < NX; x++) to[x + 1] = to[x] + blk[y * NX + x];
    for (int k = 0; k < 2; k++)
      for (int x = 0; x < HW; x++)
        a.rows[k][y][x] = (uint32_t)(to[a.right[k][x]] - to[a.left[k][x]]) * per[k][x] >> 10;
  }
  memset(a.sums, 0, sizeof a.sums);
  int top[2] = {}, low[2] = {};
  for (int y = 0; y < HH; y++) {
    for (int k = 0; k < 2; k++) {
      uint32_t* const s = a.sums[k];
      for (; low[k] < a.low[k][y]; low[k]++)
        for (int x = 0; x < HW; x++) s[x] += a.rows[k][low[k]][x];
      for (; top[k] < a.top[k][y]; top[k]++)
        for (int x = 0; x < HW; x++) s[x] -= a.rows[k][top[k]][x];
    }
    const int one = 4096 / (low[0] - top[0]), two = 4096 / (low[1] - top[1]);
    for (int x = 0; x < HW; x++) {
      const int d = (int)(a.sums[0][x] * one >> 8) - (int)(a.sums[1][x] * two >> 8);
      const int e = a.press[min(abs(d) >> 8, 255)];
      a.edges[y * HW + x] = d < 0 ? -e : e;
    }
  }
}

// The column of the map for a place that lies k places to the right of the start, in row y. size: 1 =
// the map of temperatures, 2 = the marks. The map goes on beyond once round, because a hand that swings
// the camera on its arm needs more than 360 degrees to see the same thing again. But more than 45
// degrees up or down it closes after exactly once round: near the poles one look covers all sides.
inline __attribute__((always_inline)) int columnOf(int k, int y, int size) {
  const int W = PW / size, H = PH / size, round = TURN / size;
  if ((unsigned)(y - H / 4) <= (unsigned)(H / 2)) {
    k += W / 2;
    return k < 0 ? k + W : k >= W ? k - W : k;
  }
  k += round / 2;
  while (k < 0) k += round;
  while (k >= round) k -= round;
  return k + (W - round) / 2;
}
// The places that a part of the screen shows when the camera is turned by t: columns x0 to x1 (counted
// on beyond once round; x1 is not in it), rows y0 to y1. l, r, o, b: the part's left, right, upper and
// lower rim, in blocks from the middle of the lens. size: see columnOf.
struct Window {
  int x0, x1, y0, y1;
};
Window windowOf(const Turn& t, float l, float r, float o, float b, int size) {
  const int H = PH / size, round = TURN / size;
  const float per = round / (2 * (float)PI), pole = (float)PI / 2, one = 1 / lens.f;  // places per radian
  float left = 0, right = 0, top = pole, low = -pole;
  for (int k = 0; k < 8; k++) {  // the corners, and the middles of the sides
    const float u = one * (k < 3   ? l
                           : k > 4 ? r
                                   : (l + r) / 2),
                v = one * (k % 5 == 0 || k == 3   ? o
                           : k % 5 == 2 || k == 4 ? b
                                                  : (o + b) / 2);
    const float X = t.m[0] * u + t.m[1] * v + t.m[2], Y = t.m[3] * u + t.m[4] * v + t.m[5],
                Z = t.m[6] * u + t.m[7] * v + t.m[8];
    const float w = beside(angleOf(X, Z) - angleOf(t.m[2], t.m[8])), e = angleOf(Y, sqrtf(X * X + Z * Z));
    left = min(left, w);
    right = max(right, w);
    top = min(top, e);
    low = max(low, e);
  }
  const float wide = max(fabsf(l), fabsf(r)) * one, high = max(fabsf(o), fabsf(b)) * one;
  // Steeply up or down the pole may lie inside: then the part covers all sides.
  if (fabsf(downOf(t)) + angleOf(sqrtf(wide * wide + high * high), 1) > pole) {
    left = -2 * pole;
    right = 2 * pole;
    if (t.m[5] < 0)
      top = -pole;
    else
      low = pole;
  }
  const int x0 = (int)floorf((t.side + left) * per) - 1;
  return {x0, min(x0 + round, (int)floorf((t.side + right) * per) + 2), max(0, (int)(top * per) + H / 2 - 2),
          min(H - 1, (int)(low * per) + H / 2 + 2)};
}
// Calls fn(column, row, u, v) for each of these places. u, v: how far right and down of the middle of
// the lens it is seen, in units of tangent. step 2: only every second place, like the black fields of a
// chessboard. There is no division, root or rounding inside the loop, because on this chip each of them
// is a call that empties the registers. 1 / z comes from its neighbour's value and is improved twice.
template <class F>
inline __attribute__((always_inline)) void places(const Turn& t, float l, float r, float o, float b, int size,
                                                  int step, F fn) {
  const Window w = windowOf(t, l, r, o, b, size);
  const int H = PH / size;
  // Radians per place, and units of tangent per block.
  const float per = size * 2 * (float)PI / TURN, one = 1 / lens.f;
  l *= one;
  r *= one;
  o *= one;
  b *= one;
  const float ds = sinf(step * per), dc = cosf(step * per),
              start[2][2] = {{sinf((w.x0 + 0.5f) * per), cosf((w.x0 + 0.5f) * per)},
                             {sinf((w.x0 + 1.5f) * per), cosf((w.x0 + 1.5f) * per)}};
  for (int y = w.y0; y <= w.y1; y++) {
    const float e = (y + 0.5f - H / 2) * per, ce = cosf(e), se = sinf(e);
    const float xs = ce * t.m[0], xc = ce * t.m[6], xe = se * t.m[3], ys = ce * t.m[1], yc = ce * t.m[7],
                ye = se * t.m[4], zs = ce * t.m[2], zc = ce * t.m[8], ze = se * t.m[5];
    const int odd = step == 2 && (w.x0 + y) & 1;
    int k = w.x0 + odd;
    float side = start[odd][0], front = start[odd][1], z;  // sine and cosine of the side angle
    const auto on = [&]() __attribute__((always_inline)) {
      const float s = side * dc + front * ds;
      front = front * dc - side * ds;
      side = s;
      k += step;
    };
    while (k < w.x1 && (z = zs * side + zc * front + ze) < 0.3f) on();
    if (k >= w.x1) continue;
    float q = 1 / z;
    for (; k < w.x1; on()) {
      z = zs * side + zc * front + ze;
      if (z < 0.3f) break;
      q *= 2 - z * q;
      q *= 2 - z * q;
      const float u = (xs * side + xc * front + xe) * q, v = (ys * side + yc * front + ye) * q;
      if (u >= l && u <= r && v >= o && v <= b) fn(columnOf(k, y, size), y, u, v);
    }
  }
}
// The whole picture without its rim, where the surroundings of a place are cut off. On the left and
// right 6 blocks are left out, because there the lens draws widest. With only 2, a thing that is just
// leaving the picture holds it back, and in front of bare walls the map shifts.
#define WHOLE 6.1f - lens.x, NX - 6.1f - lens.x, 2.1f - lens.y, NY - 2.1f - lens.y

// Seen from another spot, near things lie elsewhere against far ones. So every field of the screen has
// a small shift of its own: how far what is seen there lies beside its place, in blocks of 8 x 8 dots.
struct Bend {
  float x[BX * BY], y[BX * BY];
} bend = {};
// From units of tangent to blocks of 8 x 8 dots: times f, plus x or y.
struct Grid {
  float f, x, y;
  Grid() : f(lens.f / 2), x((lens.x - 1) / 2), y((lens.y - 1) / 2) {}
};
// Where a point lies among the middles of the fields. at: the field above it and to its left; f, g: how
// far it is on the way to the next ones (0 to 1).
struct Spot {
  int at;
  float f, g;
};
inline __attribute__((always_inline)) Spot spotOf(float px, float py) {
  float x = px * ((float)BX / HW) + (0.5f * BX / HW - 0.5f),
        y = py * ((float)BY / HH) + (0.5f * BY / HH - 0.5f);
  x = x < 0 ? 0 : x > BX - 1.001f ? BX - 1.001f : x;
  y = y < 0 ? 0 : y > BY - 1.001f ? BY - 1.001f : y;
  const int i = x, j = y;
  return {j * BX + i, x - i, y - j};
}
// The value of a table of the fields at such a point, straight lines between the fields.
inline __attribute__((always_inline)) float give(const float* b, const Spot& a) {
  const float *p = b + a.at, *q = p + BX, top = p[0] + (p[1] - p[0]) * a.f, low = q[0] + (q[1] - q[0]) * a.f;
  return top + (low - top) * a.g;
}
// What sticks out at a point of the picture, and its slope to the right (gx) and down (gy).
inline __attribute__((always_inline)) float edgeAt(float px, float py, float& gx, float& gy) {
  const int ix = px, iy = py;
  const float fx = px - ix, fy = py - iy;
  const int8_t* p = around->edges + iy * HW + ix;
  const int a = p[0], c = p[HW], da = p[1] - a, dc = p[HW + 1] - c;
  const float top = a + da * fx, low = c + dc * fx;
  gy = low - top;
  gx = da + (dc - da) * fy;
  return top + gy * fy;
}
inline __attribute__((always_inline)) bool inside(float px, float py) {
  return px >= 0 && py >= 0 && px < HW - 1 && py < HH - 1;
}

// 1 = alike, 0 = nothing in common.
inline float like(float mm, float cc, float mc) { return mc / sqrtf(mm * cc + 1); }
// Lays the picture into the marks for a camera that is turned by t. fit then says how alike they
// are and, field by field, which way the picture is off. gain: how much stronger the marks are
// than the picture's edges.
void compare(const Turn& t, float gain) {
  memset(&fit, 0, sizeof fit);
  const Grid h;
  const int8_t* const marks = around->marks;
  int all = 0;
  // Every second place is just as exact as all of them.
  places(
      t, WHOLE, 2, 2, [&](int x, int y, float u, float v) __attribute__((always_inline)) {
        all++;
        const int m = marks[y * EW + x];
        if (m == NEVER) return;
        const float px = h.x + h.f * u, py = h.y + h.f * v;
        const Spot a = spotOf(px, py);
        const float bx = px + give(bend.x, a), by = py + give(bend.y, a);
        if (!inside(bx, by)) return;
        float gx, gy;
        const float c = edgeAt(bx, by, gx, gy), was = m;
        Part& p = fit.p[a.at + (a.f > 0.5f) + (a.g > 0.5f ? BX : 0)];
        p.n++;
        p.mm += was * was;
        p.cc += c * c;
        p.mc += was * c;
        float r = was - gain * c;
        // What does not fit at all counts less.
        const float far = fabsf(r), w = far < 24 ? 1.0f : far < 48 ? 0.5f : 0.25f;
        r *= w;
        const float wx = w * gx, wy = w * gy;
        p.xx += wx * gx;
        p.xy += wx * gy;
        p.yy += wy * gy;
        p.xr += gx * r;
        p.yr += gy * r;
      });
  float mm = 0, cc = 0, mc = 0;
  for (const Part& p : fit.p) {
    fit.n += p.n;
    mm += p.mm;
    cc += p.cc;
    mc += p.mc;
  }
  fit.all = all;
  fit.like = like(mm, cc, mc);
  fit.gain = sqrtf((mm + 2500) / (cc + 2500));
}
// A found place is believed only if many fields bear it out, not one strong edge (one bare corner of a
// room looks like the next), and if most of the picture is known there.
bool convincing() {
  int yes = 0, no = 0;
  for (const Part& p : fit.p)
    if (p.n >= 5 && min(p.mm, p.cc) > p.n * 60) {
      const float l = like(p.mm, p.cc, p.mc);
      yes += l > 0.6f;
      no += l < 0.3f;
    }
  return fit.like > 0.65f && fit.n * 4 > fit.all * 3 && yes >= 8 && yes >= 3 * no;
}
// The middle of field k, in units of tangent.
inline float midU(int k, const Grid& h) { return ((k % BX + 0.5f) * HW / BX - 0.5f - h.x) / h.f; }
inline float midV(int k, const Grid& h) { return ((k / BX + 0.5f) * HH / BY - 0.5f - h.y) / h.f; }
// Turns t in small steps until it suits all fields best (least squares for up, right and tilt
// together), in at most "rounds" steps, and adjusts gain. fit then belongs to the result. fit.firm: how
// much the place resists on average when the picture is moved the way it moves most easily. One single
// line, where a wall meets the ceiling, says nothing about how far along it the camera looks: it gives
// 3 to 5, and the picture could slide along it unnoticed. Bare walls give 6 and more, a room 40 to 400.
void settle(Turn& t, float& gain, int rounds) {
  const Grid h;
  float firm = 0;
  for (int n = 1;; n++) {
    compare(t, gain);
    fit.firm = firm;
    if (fit.n < 30) return;
    gain = constrain(fit.gain, 0.4f, 2.5f);
    if (n >= rounds) return;
    float a00 = 100, a01 = 0, a02 = 0, a11 = 100, a12 = 0, a22 = 100, b0 = 0, b1 = 0, b2 = 0;
    for (int k = 0; k < BX * BY; k++) {
      const Part& p = fit.p[k];
      if (!p.n) continue;
      // A field with something that moves on its own counts little.
      const float u = midU(k, h), v = midV(k, h),
                  w = constrain((like(p.mm, p.cc, p.mc) - 0.2f) * 2.5f, 0.05f, 1.0f);
      // How the picture moves there when the camera turns up, turns right, and tilts.
      const float x0 = u * v, y0 = 1 + v * v, x1 = -(1 + u * u), y1 = -u * v, x2 = v, y2 = -u;
      const float X0 = p.xx * x0 + p.xy * y0, Y0 = p.xy * x0 + p.yy * y0, X1 = p.xx * x1 + p.xy * y1,
                  Y1 = p.xy * x1 + p.yy * y1, X2 = p.xx * x2 + p.xy * y2, Y2 = p.xy * x2 + p.yy * y2;
      a00 += w * (X0 * x0 + Y0 * y0);
      a01 += w * (X0 * x1 + Y0 * y1);
      a02 += w * (X0 * x2 + Y0 * y2);
      a11 += w * (X1 * x1 + Y1 * y1);
      a12 += w * (X1 * x2 + Y1 * y2);
      a22 += w * (X2 * x2 + Y2 * y2);
      b0 += w * (p.xr * x0 + p.yr * y0);
      b1 += w * (p.xr * x1 + p.yr * y1);
      b2 += w * (p.xr * x2 + p.yr * y2);
    }
    const float c00 = a11 * a22 - a12 * a12, c01 = a02 * a12 - a01 * a22, c02 = a01 * a12 - a02 * a11,
                c11 = a00 * a22 - a02 * a02, c12 = a01 * a02 - a00 * a12, c22 = a00 * a11 - a01 * a01;
    const float all = a00 * c00 + a01 * c01 + a02 * c02, d = 1 / (all * h.f * gain);
    const float up = d * (c00 * b0 + c01 * b1 + c02 * b2), right = d * (c01 * b0 + c11 * b1 + c12 * b2),
                tilt = d * (c02 * b0 + c12 * b1 + c22 * b2);
    firm = all / ((c00 + c11 + c22) * fit.n);
    t = turned(t, constrain(up, -0.08f, 0.08f), constrain(right, -0.08f, 0.08f),
               constrain(tilt, -0.08f, 0.08f));
    // It hardly moves any more: less than 1 dot.
    if (fabsf(up) + fabsf(right) + fabsf(tilt) < 0.004f) {
      fit.firm = firm;
      return;
    }
  }
}
// What one turn for the whole picture leaves over: every field gives way by itself, held by its
// neighbours (HOLD) and drawn back to its place (BACK). Fields that show nothing, or something
// else, follow their neighbours.
void giveWay(float gain) {
  const float HOLD = 400, BACK = 25;
  Bend b = bend;
  for (int n = 0; n < 4; n++)
    for (int k = 0; k < BX * BY; k++) {
      const Part& p = fit.p[k];
      const float w = p.n < 4 ? 0 : constrain((like(p.mm, p.cc, p.mc) - 0.3f) * 2.5f, 0.0f, 1.0f) * gain;
      float sx = 0, sy = 0, own = BACK;
      const auto held = [&](int j) {
        sx += HOLD * b.x[j];
        sy += HOLD * b.y[j];
        own += HOLD;
      };
      if (k % BX) held(k - 1);
      if (k % BX < BX - 1) held(k + 1);
      if (k >= BX) held(k - BX);
      if (k < BX * BY - BX) held(k + BX);
      const float xx = w * gain * p.xx, xy = w * gain * p.xy, yy = w * gain * p.yy, x = bend.x[k],
                  y = bend.y[k], A = xx + own, C = yy + own, X = xx * x + xy * y + w * p.xr + sx,
                  Y = xy * x + yy * y + w * p.yr + sy, d = 1 / (A * C - xy * xy);
      b.x[k] = constrain(d * (C * X - xy * Y), x - 0.7f, x + 0.7f);
      b.y[k] = constrain(d * (A * Y - xy * X), y - 0.7f, y + 0.7f);
    }
  bend = b;
}
// Only when the direction is sure: writes down what sticks out where the camera has never looked. Where
// a field shows something else than the marks although the rest fits (near things seen from another
// spot, something that has been moved), the new is taken over within a second.
void writeMarks(const Turn& t, float gain) {
  Around& w = *around;
  const Grid h;
  bool other[BX * BY];
  for (int k = 0; k < BX * BY; k++) {
    const Part& p = fit.p[k];
    other[k] = fit.like > 0.5f && p.n >= 4 && like(p.mm, p.cc, p.mc) < 0.3f;
  }
  places(
      t, WHOLE, 2, 1, [&](int x, int y, float u, float v) __attribute__((always_inline)) {
        int8_t& mark = w.marks[y * EW + x];
        const float px = h.x + h.f * u, py = h.y + h.f * v;
        const Spot a = spotOf(px, py);
        if (mark != NEVER && !other[a.at + (a.f > 0.5f) + (a.g > 0.5f ? BX : 0)]) return;
        const float bx = px + give(bend.x, a), by = py + give(bend.y, a);
        if (!inside(bx, by)) return;
        float gx, gy;
        int m = (int)(gain * edgeAt(bx, by, gx, gy) + 512.5f) - 512;
        m = m < -120 ? -120 : m > 120 ? 120 : m;
        if (mark != NEVER) {
          mark += (m - mark) / 8;
          return;
        }
        mark = m;
        w.x0 = min(w.x0, x);
        w.x1 = max(w.x1, x);
        w.y0 = min(w.y0, y);
        w.y1 = max(w.y1, y);
      });
}

// Where else could the picture lie? It is laid into the marks once, turned by t, and then shifted by
// whole places: to the side by x0 to x1, down by y0 to y1; every second shift first, then those around
// the best one. Found: how alike it is at the best place, how alike at the best other one that does not
// lie beside it, and the turn there.
struct Found {
  float like, second;
  Turn t;
};
Found look(const Turn& t, int x0, int x1, int y0, int y1) {
  Around& a = *around;
  const Grid h;
  int n = 0;
  // At most 500 places, well mixed: the first ones already tell most.
  for (int part = 0; part < 4; part++)
    places(t, WHOLE, 2, 2, [&](int x, int y, float u, float v) {
      if (((x >> 1) + y) % 4 != part || n >= 500 || (part > 1 && y & 1)) return;
      float gx, gy;
      a.dots[n++] = {(int16_t)(x - EW / 2), (int8_t)edgeAt(h.x + h.f * u, h.y + h.f * v, gx, gy), (uint8_t)y};
    });
  const auto likeAt = [&](int sx, int sy) {
    int mm = 0, cc = 0, mc = 0, k = 0;
    for (int i = 0, to = n / 4;; to = n) {
      for (; i < to; i++) {
        const Mark& d = a.dots[i];
        const unsigned y = d.y + sy;
        if (y >= (unsigned)EH) continue;
        const int m = a.marks[y * EW + columnOf(d.x + sx, y, 2)], c = d.what;
        if (m == NEVER) continue;
        mm += m * m;
        cc += c * c;
        mc += m * c;
        k++;
      }
      const float now = k * 5 < to * 2 ? 0 : like(mm, cc, mc);
      // A quarter of them says no: on to the next shift.
      if (to == n || now < 0.15f) return now;
    }
  };
  const int W = (x1 - x0) / 2 + 1, H = (y1 - y0) / 2 + 1;
  const auto closer = [&](int& x, int& y, float now) {  // the 8 shifts around
    const int fx = x, fy = y;
    for (int k = 0; k < 9; k++)
      if (const float l = k == 4 ? 0 : likeAt(fx + k % 3 - 1, fy + k / 3 - 1); l > now) {
        now = l;
        x = fx + k % 3 - 1;
        y = fy + k / 3 - 1;
      }
    return now;
  };
  Found f = {0, 0, t};
  int bx = 0, by = 0, sx = 0, sy = 0;
  for (int j = 0; j < H; j++)
    for (int i = 0; i < W; i++)
      if (const float l = a.score[j * W + i] = likeAt(x0 + 2 * i, y0 + 2 * j); l > f.like) {
        f.like = l;
        bx = x0 + 2 * i;
        by = y0 + 2 * j;
      }
  if (f.like < 0.2f) return f;
  f.like = closer(bx, by, f.like);
  for (int j = 0; j < H; j++)
    for (int i = 0; i < W; i++)
      if (const int x = x0 + 2 * i, y = y0 + 2 * j;
          (abs(x - bx) > 4 || abs(y - by) > 4) && a.score[j * W + i] > f.second) {
        f.second = a.score[j * W + i];
        sx = x;
        sy = y;
      }
  if (f.second > 0) f.second = closer(sx, sy, f.second);
  const float per = 4 * (float)PI / TURN;
  f.t = facing(t.side + bx * per, downOf(t) + by * per, tiltOf(t));
  return f;
}

// How is the camera turned in this picture? Returns 2 = sure, 1 = a guess (on as before), 0 = lost.
// fresh: a new scan begins. away: the camera has not been followed for a while.
int findTurn(const CamPic* cam, bool fresh, bool away) {
  Around& w = *around;
  static Turn lastAt;  // the camera's turn in the last picture that fitted
  // proof: 2 = the direction is known, 1 = a place that may be the right one, 0 = lost. poor: pictures
  // in a row that did not fit. how: the last answer.
  static int proof = 2, poor = 0, how = 2;
  static uint32_t taken = 0, lastTaken = 0;  // the times of this picture and of the last one that fitted
  // gain: see compare. calm: how alike the pictures and the marks have lately been. own: how well the
  // place on trial fits, rival: the best other one.
  static float gain = 1, calm = 1, own = 0, rival = 0;
  // next: where the search is. seen: for how many pictures the direction has been known
  // since the scan began.
  static int next = 0, seen = 0;
  if (!fresh && !away && cam->taken == taken) return how;  // the same picture once more
  taken = cam->taken;
  if (fresh) setWide();
  findEdges(cam->blk);
  if (fresh) {
    memset(w.marks, NEVER, sizeof w.marks);
    w.x0 = EW;
    w.x1 = 0;
    w.y0 = EH;
    w.y1 = 0;
    turn = lastAt = AHEAD;
    gain = calm = 1;
    poor = 0;
    proof = 2;
    lastTaken = taken;
    turnSpeed = turnBy[0] = turnBy[1] = turnBy[2] = 0;
    bend = {};
    lostAt = 0;
    seen = 0;
    writeMarks(turn, 1);
    return how = 2;
  }
  const auto lose = [&] {
    // The scan has hardly begun, perhaps with the lens covered. There is nothing to go back to,
    // so it begins anew.
    if (seen < 20) {
      scan.fresh = true;
      return;
    }
    if (proof == 2) {
      lost = lost + !away;
      lostAt = max(1UL, (unsigned long)millis());
    }
    proof = poor = next = 0;
    bend = {};
    turnBy[0] = turnBy[1] = turnBy[2] = 0;
    turnSpeed = 1;
  };
  // Does it fit? Enough places, a third of the picture known, alike enough, and held
  // firmly enough (see settle).
  const auto good = [&](float least) {
    return fit.n > 100 && fit.n * 3 > fit.all && fit.like > least && fit.firm > 5;
  };
  if (away) lose();
  if (proof) {  // It must be near where it has been.
    // The last movement goes on, but it dies away: the longer no picture fits, the less it tells.
    const float steps = constrain((int32_t)(taken - lastTaken) / 70.0f, 0.5f, 10.0f),
                on = steps * 0.9f * powf(0.8f, poor);
    const Turn guess = turned(lastAt, turnBy[0] * on, turnBy[1] * on, turnBy[2] * on);
    Turn t = guess;
    float g = gain;
    settle(t, g, 5);
    if (!good(0.6f)) {  // A jerk: does it fit better a little further away?
      const int r = min(4 + poor, 8);
      const Found b = look(guess, -r, r, -min(r, 5), min(r, 5));
      if (b.like > 0.3f && b.second < b.like * 0.85f) {
        w.was = fit;
        Turn t2 = b.t;
        float g2 = gain;
        settle(t2, g2, 6);
        if (fit.like > w.was.like + 0.05f) {
          t = t2;
          g = g2;
        } else
          fit = w.was;
      }
    }
    // Going on from the last picture, little is enough: a plain wall shows hardly more than noise. By
    // chance two pictures are alike to 0.15, seldom to 0.25.
    if (good(poor ? 0.5f : max(0.35f, 0.55f * calm))) {
      calm += (fit.like - calm) * 0.2f;
      turnBy[0] = (along(lastAt, 2, t, 1) - along(lastAt, 1, t, 2)) / 2 / steps;
      turnBy[1] = (along(lastAt, 0, t, 2) - along(lastAt, 2, t, 0)) / 2 / steps;
      turnBy[2] = (along(lastAt, 1, t, 0) - along(lastAt, 0, t, 1)) / 2 / steps;
      turnSpeed = turnSpeed * 0.7f + 0.3f * lens.f * (fabsf(turnBy[0]) + fabsf(turnBy[1]));
      gain = g;
      lastTaken = taken;
      poor = 0;
      giveWay(g);
      turn = lastAt = t;
      if (proof == 2) {
        lostAt = 0;
        seen++;
        writeMarks(t, g);
        // Once round, the beginning comes into view again. The swing of the arm makes the way round up
        // to a third longer than 360 degrees, so the beginning is looked for 360 to 480 degrees back.
        if (fabsf(t.side) > 2.6f && !(seen & 3)) {
          const int way = t.side > 0 ? -1 : 1, from = EW * 2 / 3, to = EW * 8 / 9;
          const Found b = look(t, way > 0 ? from - 3 : -to, way > 0 ? to : 3 - from, -2, 2);
          if (b.like > 0.6f && b.second < 0.7f * b.like && fabsf(b.t.side) < fabsf(t.side)) {
            const Bend keep = bend;
            Turn t2 = b.t;
            float g2 = 1;
            bend = {};
            settle(t2, g2, 6);
            if (good(0.7f) && convincing()) {
              turn = lastAt = t2;
              gain = g2;
              calm = fit.like;
            } else
              bend = keep;
          }
        }
        return how = 2;
      }
    } else {
      turn = guess;
      if (++poor <= 4 && proof == 2) return how = 1;
      if (poor > 4) lose();
      if (scan.fresh) return how = 0;
    }
  }
  // The direction is not known: the search goes everywhere, a part with every picture. The first place
  // that fits is followed, but it is believed only when nothing else fits nearly as well.
  const float per = 4 * (float)PI / TURN;
  static float tilt = 0;
  if (!proof && !next) tilt = tiltOf(lastAt);
  const int r0 = w.y0 + 10, r1 = max(w.y1 - 10, r0), rows = (r1 - r0) / 5 + 1;
  for (int n = 0; n < 4; n++, next++) {
    // Tilted as it has been, then more and more; every other time from upright.
    const int k = next / rows % 5;
    const Turn from =
        facing(0, (r0 + next % rows * 5 + min(2, (r1 - r0) / 2) + 0.5f - EH / 2) * per,
               proof ? tiltOf(lastAt)
                     : (next / (5 * rows) & 1 ? 0 : tilt) + (k & 1 ? -0.18f : 0.18f) * ((k + 1) / 2));
    const Found b = look(from, max(w.x0 - EW / 2 + 6, -EW / 2), min(w.x1 - EW / 2 - 6, EW / 2 - 1), -2, 2);
    // A place is on trial: does anything else in the whole map fit nearly as well?
    if (proof) {
      const bool same = along(lastAt, 2, b.t, 2) > 0.97f && fabsf(lastAt.side - b.t.side) < 1;
      rival = max(rival, same ? b.second : b.like);
      if (same) own = max(own, b.like);
      if (next + 1 < rows) continue;
      // The next picture is followed as usual.
      if (rival < 0.65f * own && convincing()) {
        proof = 2;
        break;
      }
      lose();
      break;
    }
    if (b.like < 0.4f) continue;
    Turn t = b.t;
    float g = 1;
    settle(t, g, 6);
    if (!good(0.6f)) continue;
    lastAt = t;
    gain = g;
    calm = fit.like;
    lastTaken = taken;
    poor = 0;
    proof = 1;
    next = 0;
    rival = own = 0;
    break;
  }
  return how = 0;
}

// Finds out where the camera looks, writes down what is measured now, and makes the colours for the
// whole screen. To be called after cutOut and fitToCamera.
void lookAround(const CamPic* cam, const HeatPic* heat) {
  if (frozen) return;  // HOLD
  Around& w = *around;
  static uint32_t before = 0;
  // away: there has been nothing for half a second (HOLD, a failed sensor), so the
  // camera may look elsewhere.
  const bool start = scan.fresh, away = ageOf(before) > 500, plain = sweeping;
  before = millis();
  // Until the first camera picture arrives there is nothing to lay into the marks.
  scan.fresh = start && !cam;
  if (start) memset(w.t, 0x80, sizeof w.t);
  // Without a camera only what is measured now is shown.
  const int how = cam ? findTurn(cam, start, away) : 0;
  // While the camera sweeps, the heat task averages less and prepare leaves out fitToCamera.
  sweeping = turnSpeed > (sweeping ? 0.3f : 0.6f);

  const float down = (scan.room - scan.lo) / ROOM * 64, up = (scan.hi - scan.room) / (255 - ROOM) * 64;
  // The temperatures as they are shown, x 64: with cut-out borders, or as measured while the camera sweeps.
  for (int y = field.y0; y <= field.y1; y++)
    for (int x = field.x0; x <= field.x1; x++) {
      const int m = y * NX + x, s = constrain(((fitA[m] * guide[m] >> 7) + fitB[m]) >> 3, 0, 255),
                k = plain ? plainNo[m] : coldNo[m] + ((warmNo[m] - coldNo[m]) * firm[s] >> 8);
      fitC[m] = k < ROOM ? scan.lo * 64 + k * down : scan.room * 64 + (k - ROOM) * up;
    }
  // Writes the heat sensor's field into the map. late: how much later than the camera picture the heat
  // has been measured, in units of 70 ms. Nothing is written at guessed places, and nothing from a hand
  // that is too fast, because its heat is smeared.
  const auto put = [&](float late) {
    const Turn t = turned(turn, turnBy[0] * late, turnBy[1] * late, turnBy[2] * late);
    const Grid h;
    float far = 0;
    for (int k = 0; k < BX * BY; k++) far = max(far, max(fabsf(bend.x[k]), fabsf(bend.y[k])));
    const float more = 2 * far + 1, per = 2 * (float)PI / TURN;
    const Window n = windowOf(t, field.x0 - more - lens.x, field.x1 + 1 + more - lens.x,
                              field.y0 - more - lens.y, field.y1 + 1 + more - lens.y, 1);
    // Where on the screen is every 4th place? In 1/256 blocks; between them straight lines.
    const auto spotsOf = [&](int y, int32_t(*o)[2]) {
      const float e = (y + 0.5f - PH / 2) * per, ce = cosf(e), se = sinf(e);
      for (int x = n.x0, k = 0; x <= n.x1 + 3; x += 4, k++) {
        const float a = (x + 0.5f) * per, X = ce * sinf(a), Z = ce * cosf(a),
                    z = t.m[2] * X + t.m[5] * se + t.m[8] * Z, q = z > 0.2f ? 1 / z : 0;
        const float u = (t.m[0] * X + t.m[3] * se + t.m[6] * Z) * q,
                    v = (t.m[1] * X + t.m[4] * se + t.m[7] * Z) * q;
        const Spot s = spotOf(h.x + h.f * u, h.y + h.f * v);
        // A place behind the camera gets a number far outside.
        o[k][0] = q ? (int32_t)((lens.x - 0.5f + lens.f * u + 2 * give(bend.x, s)) * 256) : -1000000;
        o[k][1] = (int32_t)((lens.y - 0.5f + lens.f * v + 2 * give(bend.y, s)) * 256);
      }
    };
    spotsOf(n.y0, w.spots[0]);
    const int fx0 = field.x0 * 256, fx1 = field.x1 * 256, fy0 = field.y0 * 256, fy1 = field.y1 * 256;
    for (int y4 = n.y0, r = 0; y4 <= n.y1; y4 += 4, r ^= 1) {
      const int32_t(*a)[2] = w.spots[r], (*b)[2] = w.spots[r ^ 1];
      spotsOf(y4 + 4, w.spots[r ^ 1]);
      for (int x4 = n.x0, k = 0; x4 < n.x1; x4 += 4, k++) {
        const int32_t *p = a[k], *q = a[k + 1], *c = b[k], *d = b[k + 1];
        if (min(min(p[0], q[0]), min(c[0], d[0])) < -500000 || max(max(p[0], q[0]), max(c[0], d[0])) < fx0 ||
            min(min(p[0], q[0]), min(c[0], d[0])) >= fx1 || max(max(p[1], q[1]), max(c[1], d[1])) < fy0 ||
            min(min(p[1], q[1]), min(c[1], d[1])) >= fy1)
          continue;
        for (int j = 0; j < 4 && y4 + j <= n.y1; j++) {
          int px = (p[0] * (4 - j) + c[0] * j) * 4, py = (p[1] * (4 - j) + c[1] * j) * 4;  // x 16
          const int sx = q[0] * (4 - j) + d[0] * j - px / 4, sy = q[1] * (4 - j) + d[1] * j - py / 4;
          int16_t* const to = w.t + (y4 + j) * PW;
          for (int i = 0; i < 4; i++, px += sx, py += sy) {
            const int x = px >> 4, y = py >> 4;
            if (x < fx0 || x >= fx1 || y < fy0 || y >= fy1) continue;
            const int16_t* s = fitC + (y >> 8) * NX + (x >> 8);
            const int fx = x & 255, fy = y & 255, top = s[0] * 256 + (s[1] - s[0]) * fx,
                      low = s[NX] * 256 + (s[NX + 1] - s[NX]) * fx;
            to[columnOf(x4 + i, y4 + j, 1)] = (top * 256 + (low - top) * fy) >> 16;
          }
        }
      }
    }
  };
  const bool slow = fabsf(turnBy[0]) + fabsf(turnBy[1]) < FASTEST;
  if (how == 2 && !slow) fastAt = millis();
  // How much later than the middle of the camera picture has the heat been measured (see takeHeat)? Two
  // and more: the sensor has paused.
  if (how == 2 && slow) {
    const float late = start ? 0 : (int32_t)(heat->taken - cam->taken - 35 + cam->lines * 28 / 1000) / 70.0f;
    if (fabsf(late) < 2) put(late);
  }

  // How many blocks there are for each half degree, from -20 deg C on.
  static uint16_t count[256];
  memset(count, 0, sizeof count);
  int measured = 0, least = 32767, most = -32768;
  const int room = scan.room * 64, lo = scan.lo * 64, below = ROOM * 4096 / ((scan.room - scan.lo) * 64),
            above = (255 - ROOM) * 4096 / ((scan.hi - scan.room) * 64);
  // Gives a block the colour number of temperature c (x 64) and counts it. The most is 247: with the
  // dot pattern added (coverRow), a higher number could become the step "not measured" of table565.
  const auto show = [&](uint8_t * to, int c) __attribute__((always_inline)) {
    count[constrain((c >> 5) + 40, 0, 255)]++;
    if (c < least) least = c;
    if (c > most) most = c;
    const int k = c < room ? (c - lo) * below >> 12 : ROOM + ((c - room) * above >> 12);
    *to = k < 0 ? 0 : k > 247 ? 247 : k;
  };
  if (!how) {  // Lost: only what is measured at this moment.
    memset(share, 0, CW * CH);
    for (int y = field.y0; y <= field.y1; y++)
      for (int x = field.x0; x <= field.x1; x++) {
        const int i = (y + 1) * CW + x + 1;
        share[i] = 255;
        measured++;
        show(cover + i, fitC[y * NX + x]);
      }
  }
  // Which place does every block of the screen show? Worked out for every 4th block, in 1/256 places;
  // between them straight lines.
  static int32_t nodes[2][CW / 4 + 1][2];
  const Grid h;
  const float ahead = angleOf(turn.m[2], turn.m[8]);
  auto nodesOf = [&](int y, int32_t(*o)[2]) {
    for (int n = 0; n <= CW / 4; n++) {
      const float sx = (n * 4 - 1.5f) / 2, sy = (y - 1.5f) / 2;  // block -1 is the first one of the cover
      const Spot at = spotOf(sx, sy);
      const float u = (sx - give(bend.x, at) - h.x) / h.f, v = (sy - give(bend.y, at) - h.y) / h.f;
      const float X = turn.m[0] * u + turn.m[1] * v + turn.m[2],
                  Y = turn.m[3] * u + turn.m[4] * v + turn.m[5],
                  Z = turn.m[6] * u + turn.m[7] * v + turn.m[8];
      o[n][0] = (turn.side + beside(angleOf(X, Z) - ahead)) * (float)(TURN * 128 / PI) - 128;
      o[n][1] = angleOf(Y, sqrtf(X * X + Z * Z)) * (float)(TURN * 128 / PI) + PH * 128 - 128;
    }
  };
  if (how) nodesOf(0, nodes[0]);
  for (int y4 = 0; how && y4 < CH; y4 += 4) {
    int32_t(*a)[2] = nodes[y4 >> 2 & 1], (*b)[2] = nodes[~y4 >> 2 & 1];
    nodesOf(y4 + 4, b);
    for (int n = 0; n < CW / 4; n++) {
      const int x0 = a[n][0];
      // Once round makes no difference.
      auto near = [&](int v) {
        v -= x0;
        return v > TURN * 128 ? v - TURN * 256 : v < -TURN * 128 ? v + TURN * 256 : v;
      };
      const int xr = near(a[n + 1][0]), xd = near(b[n][0]), xb = near(b[n + 1][0]), yr = a[n + 1][1],
                yd = b[n][1], yb = b[n + 1][1];
      uint8_t *to = cover + y4 * CW + n * 4, *is = share + y4 * CW + n * 4;
      for (int j = 0; j < 4; j++, to += CW, is += CW) {
        const int xl = xd * j, yl = a[n][1] * (4 - j) + yd * j, xs = xr * (4 - j) + xb * j - xl,
                  ys = yr * (4 - j) + yb * j - yl;
        for (int i = 0, x16 = x0 * 16 + xl * 4, y16 = yl * 4; i < 4; i++, x16 += xs, y16 += ys) {
          const int px = x16 >> 4, py = constrain(y16 >> 4, 0, (PH - 1) * 256 - 1), row = py >> 8,
                    col = columnOf(px >> 8, row, 1);
          const int16_t* p = w.t + row * PW + col;
          // To the right of the last place comes the first one.
          const int right = columnOf((px >> 8) + 1, row, 1) - col;
          const int fx = px & 255, fy = py & 255, v0 = p[0], v1 = p[right], v2 = p[PW], v3 = p[PW + right];
          if (v0 != NONE && v1 != NONE && v2 != NONE && v3 != NONE) {
            const int top = v0 * 256 + (v1 - v0) * fx, low = v2 * 256 + (v3 - v2) * fx;
            is[i] = 255;
            measured++;
            show(to + i, (top * 256 + (low - top) * fy) >> 16);
          } else {  // at the rim of what is measured: from those that are
            is[i] = 0;
            if (v0 == NONE && v1 == NONE && v2 == NONE && v3 == NONE) continue;
            const int w0 = (256 - fx) * (256 - fy), w1 = fx * (256 - fy), w2 = (256 - fx) * fy, w3 = fx * fy;
            const int part =
                (v0 == NONE ? 0 : w0) + (v1 == NONE ? 0 : w1) + (v2 == NONE ? 0 : w2) + (v3 == NONE ? 0 : w3);
            if (part < 512) continue;
            is[i] = min(part >> 8, 254);
            measured += part >= 32768;
            show(to + i, ((v0 == NONE ? 0.0f : (float)v0 * w0) + (v1 == NONE ? 0.0f : (float)v1 * w1) +
                          (v2 == NONE ? 0.0f : (float)v2 * w2) + (v3 == NONE ? 0.0f : (float)v3 * w3)) /
                             part);
          }
        }
      }
    }
  }
  scan.part = measured * 100 / (CW * CH);
  scan.least = min(least / 64.0f, heat->tMin);
  scan.most = max(most / 64.0f, heat->tMax);
  // The colour range: from what is on the whole screen, without the extreme 1 %. It opens at
  // once and closes slowly.
  int a = 0, b = 255;
  for (int n = 0; a < 255 && (n += count[a]) <= measured / 100; a++) {}
  for (int n = 0; b > 0 && (n += count[b]) <= measured / 100; b--) {}
  scan.room += 0.03f * (heat->usual - scan.room);
  const float wantLo = min(min(a * 0.5f - 20, heat->least), scan.room - 2.5f),
              wantHi = max(max(b * 0.5f - 19.5f, heat->most), scan.room + 6);
  scan.lo = min(wantLo, scan.lo + 0.05f * (wantLo - scan.lo));
  scan.hi = max(wantHi, scan.hi + 0.05f * (wantHi - scan.hi));
}
