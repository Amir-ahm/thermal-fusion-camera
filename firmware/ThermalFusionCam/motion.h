// Noise removal on battery power. The battery's supply puts noise and lines across the picture into the
// camera chip, too much to be cleaned within a single picture. So every picture is added to an average
// over time, and this average moves along with the camera. "hand" in the names stands for the camera
// being held in the hand.
//
// calmCamera (camera.h) calls this file for every picture: startHand (where has the camera been moved
// to?), then handStripe for each of the 37 stripes of 8 rows (compare, correct, add), then finishHand
// (measure what is left). The camera task calls handMemory between two pictures. wireless.h sets
// radioWants and looks at handFast. Everything here runs in the camera task.
#pragma once

// --- The idea ---
//   1. Movement (followHand). The new picture is compared with the average in 130 fields of 32 x 32 dots.
//      Each field tells how well a movement of the whole picture explains what has changed in it. Then
//      the movement is looked for that most fields agree on. What moves on its own, a person or a hand,
//      has fields of its own and is outvoted.
//   2. Moving (moveAcross, moveDown). The average is moved to where the new picture is, by parts of a
//      dot, with a filter over six dots that keeps it sharp.
//   3. Faults of the rows (readChanges). What most of the 50 pieces of a row have in common against the
//      average is no change in the scene but a fault of this row (see row_lines.h). It is taken off.
//   4. Changes (handStripe). Patches that differ by more than noise forget their past and begin anew with
//      this picture. All others add it to their average: the n-th picture counts 1/n, but never less than
//      1/15.
//
// Brightness is counted in 1/16 steps in the average and in the changes ("x 16"). "In light" means in
// front of the chip's own brightness curve.

// This picture fits nowhere (it is broken, or the camera was jerked) and is left out: neither averaged in
// nor shown.
bool camAside = false;

// Everything about the picture in work.
struct Motion {
  // The movement in dots: a dot of the new picture lies x further right and y further down in the
  // average. turn: the rotation, as the additional way down at the right rim.
  float x, y, turn;
  // top: first row of the stripe in work. dark: the chip amplifies more than 6 times.
  int top;
  bool dark;
  // dx, dy: the movement in whole dots. age: pictures in the average, up to 64. wander, common: the
  // faults of all rows added up, without and with their sign; rough: the same as wander for one stripe.
  // moved: blocks that have begun anew. most: at most so many pictures count.
  int dx, dy, age, wander, moved, rough, common, most;
  // How large a part of the picture agrees with this movement; how much there is to hold on to; how much
  // a good field is still beside it, 1 = as much as the noise.
  float fits, seen, usual;
  bool lampOn, age0;  // all rows have changed alike, so it was a lamp; the last picture was averaged in
  // How much a patch differs by noise alone, and how often each difference came in this picture.
  float noise;
  uint16_t often[256];
  bool aside;  // fits nowhere: is not averaged in, and shown only in good light
  bool loose;  // fits nowhere: the faults of its rows are looked for within it (rowsAlone)
  // off: the lines of the columns, x 16. rim: one row with room at either end.
  alignas(16) int16_t off[VW], rim[VW + 48];
  // 8 rows each: of the average, moved sideways (past), then also up or down (was); what is different in
  // the new picture (changes).
  Row *past, *was, *changes;
  alignas(16) int16_t sums[VW];         // the changes of 8 rows added up, for every column
  alignas(16) int16_t vertical[10][8];  // weights of the six rows, for every 40 dots
  int row[10];                          // whole rows to go down there
  // A row's fault counts up to limit for the level of the average; share makes up for what is lost by
  // that.
  float limit, share;
  uint8_t rowAge[VH], rowWas[VH];  // pictures behind the level of every row, now and in the last picture
  uint8_t* before;                 // pictures behind every block, in the last picture
  uint8_t* now;                    // the same in this picture
  uint8_t use[NX + 2];             // 1 = this patch has changed; with one more at either end
  int drift[NX];                   // changes of the patches above, added up and fading
  alignas(16) int16_t weight[VW];  // how much of its change every dot takes over, of 256
};

// hand: the one in use. handLarge: its place in the large memory.
Motion *hand = nullptr, *handLarge = nullptr;
// Wi-Fi is on or about to start and needs the fast memory (set by wireless.h).
volatile bool radioWants = false;
volatile int handFast = 0;  // how many of the 4 pieces below lie in the fast memory

// Moves the work space between the two memories: the rows in work (3 x 6 KB) and Motion (5 KB). In the
// fast memory everything is 1.7 times as quick (14 instead of 10 pictures a second), but Wi-Fi needs that
// memory for itself. There are 4 separate pieces, because the free memory is in pieces, too, after Wi-Fi
// was on. Only for the camera task, between two pictures: the rows are made anew for every picture and
// are not copied.
void handMemory() {
  static Row* large[3] = {};
  static uint32_t triedAt = 0;
  if (!large[0]) {
    large[0] = hand->past;
    large[1] = hand->changes;
    large[2] = hand->was;
  }
  if (radioWants) {
    if (!handFast) return;
    Row** const at[3] = {&hand->past, &hand->changes, &hand->was};
    for (int k = 0; k < 3; k++)
      if (*at[k] != large[k]) {
        heap_caps_free(*at[k]);
        *at[k] = large[k];
      }
    if (hand != handLarge) {
      Motion* const fast = hand;
      memcpy(handLarge, fast, sizeof(Motion));
      hand = handLarge;
      heap_caps_free(fast);
    }
    handFast = 0;
    triedAt = 0;
  } else if (handFast < 4 && (!triedAt || ageOf(triedAt) > 3000)) {
    triedAt = millis();
    // SPARE: so many bytes stay free for everything else.
    const int KIND = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT, SPARE = 10000;
    const auto take = [&](size_t n) {
      return heap_caps_get_free_size(KIND) > n + SPARE ? heap_caps_aligned_alloc(16, n, KIND) : nullptr;
    };
    if (hand == handLarge)
      if (Motion* const fast = (Motion*)take(sizeof(Motion))) {
        memcpy(fast, handLarge, sizeof(Motion));
        hand = fast;
        handFast = handFast + 1;
      }
    Row** const at[3] = {&hand->past, &hand->changes, &hand->was};
    for (int k = 0; k < 3; k++)
      if (*at[k] == large[k])
        if (Row* const fast = (Row*)take(8 * sizeof(Row))) {
          *at[k] = fast;
          handFast = handFast + 1;
        }
  }
}

// Six neighbouring dots and their weights for a place between b and c (f = 0 to 1), x 4096. Just mixing b
// and c would make the average softer with every picture.
struct SixDots {
  int l, a, b, c, d, r;
};
SixDots taps(float f) {
  const float SHARP = 0.077f, SH2 = 0.49f;
  const float w = f * (1 - f) * 4096;
  const float k = (f - 0.5f), n = SHARP - 0.05f * k * k;
  const int l = (int)(w * (n - 0.027f * k) + 0.5f), r = (int)(w * (n + 0.027f * k) + 0.5f);
  const int a = -(int)(w * (2 - f) * (SH2 / 3) + 0.5f) - 4 * l + r;
  const int d = -(int)(w * (1 + f) * (SH2 / 3) + 0.5f) - 4 * r + l;
  const int c = (int)(4096 * f + 0.5f) + 2 * l + a - 2 * d - 3 * r;
  return {l, a, 4096 - a - c - d - r - l, c, d, r};
}

// What one field of 32 x 32 dots tells: sums, over its dots, of the slopes of the picture (x: to the
// right, y: down, t: for a turn) and of the change (e), multiplied by each other. With them the change
// that is left after any movement can be worked out without looking at the dots again. n: how many dots.
struct Field {
  float xx, xy, yy, xt, yt, tt, ex, ey, et, ee;
  int n;
};
const int FIELDS = 13 * 10;

// Work space, in the large memory. Blocks are 4 x 4 dots.
struct Hand {
  // The new picture in blocks, steps x 4, without what a whole row of blocks has too much.
  int16_t now[NX * NY];
  int16_t was[NX * NY];       // the average in blocks, x 4
  uint8_t ages[NX * NY];      // pictures behind each of them
  int16_t soft[2][NX * NY];   // both, 2 x 2 blocks together: smooth enough for parts of a block
  int16_t small[2][25 * 19];  // both in blocks of 16 x 16 dots
  Field field[FIELDS];
  float per[FIELDS], hold[FIELDS], rest[FIELDS], sorted[FIELDS];  // for agree
  int16_t level[VH][VW / 8];  // the rows of the average in pieces of 8 dots, x 16
  // How much too bright a row of the average is as a whole, in light, x 16 (see straighten).
  int16_t crooked[VH + 1];
};
Hand* handAt = nullptr;

// The sums of one field, kept in registers while a row of dots runs through it.
struct Look {
  float xx = 0, xy = 0, yy = 0, xt = 0, yt = 0, tt = 0, ex = 0, ey = 0, et = 0, ee = 0;
  int n = 0;
  inline __attribute__((always_inline)) void add(float a, float b, float t, float e) {
    xx += a * a;
    xy += a * b;
    yy += b * b;
    xt += a * t;
    yt += b * t;
    tt += t * t;
    ex += a * e;
    ey += b * e;
    et += t * e;
    ee += e * e;
    n++;
  }
  inline __attribute__((always_inline)) void put(Field& f) const {
    f.xx += xx;
    f.xy += xy;
    f.yy += yy;
    f.xt += xt;
    f.yt += yt;
    f.tt += tt;
    f.ex += ex;
    f.ey += ey;
    f.et += et;
    f.ee += ee;
    f.n += n;
  }
};

// Fills the fields from two pictures in blocks, with the movement m assumed so far. W, H: blocks across
// and down. size: dots of a block. per: blocks of a field. stride: only every so many blocks are looked
// at.
void IRAM_ATTR lookAtFields(const int16_t* now, const int16_t* was, int W, int H, int size, int per,
                            int stride, const Motion& m, Field* F) {
  memset(F, 0, FIELDS * sizeof(Field));
  const float turn = m.turn * 0.005f, half = 0.125f / size, over = 1.0f / size;
  for (int y = 1; y < H - 1; y += stride) {
    const float v = (y + 0.5f) * size - 148, fx = (m.x - v * turn) * over, vt = v * 0.005f;
    const int i = (int)(fx + 64.5f) - 64, from = max(1, i), to = min(W - 1, W + i);
    const float restX = (fx - i) * size;
    Field* row = F + (y / per) * 13;
    int x = from + ((from - 1) % stride ? stride - (from - 1) % stride : 0);
    row += x / per;
    for (int end = x - x % per + per; x < to; row++, end += per) {
      Look f;
      for (const int stop = min(end, to); x < stop; x += stride) {
        const float u = (x + 0.5f) * size - 200, fy = (m.y + u * turn) * over;
        const int j = (int)(fy + 64.5f) - 64;
        if ((unsigned)(y - j) >= (unsigned)H) continue;
        const int16_t* q = was + y * W + x;
        const float a = (q[1] - q[-1]) * half, b = (q[W] - q[-W]) * half;
        f.add(a, b, u * 0.005f * b - vt * a,
              (now[(y - j) * W + x - i] - q[0]) * 0.25f - restX * a - (fy - j) * size * b);
      }
      f.put(*row);
    }
  }
}

// The same for single dots, against the average itself: finds the last fraction of a dot.
void IRAM_ATTR lookClosely(const uint8_t* in, const Motion& m, Field* F) {
  const int WIDE = 10, TALL = 12;
  memset(F, 0, FIELDS * sizeof(Field));
  const float turn = m.turn * 0.005f;
  for (int y = 12; y < VH - 12; y += TALL) {
    const float v = y - 147, fx = m.x - v * turn, vt = v * 0.005f;
    const int i = (int)(fx + 64.5f) - 64;
    int x = max(12, i + 4);
    const int to = min(VW - 12, VW + i - 2);
    const float restX = fx - i;
    Field* row = F + (y >> 5) * 13 + (x >> 5);
    for (int end = (x | 31) + 1; x < to; row++, end += 32) {
      Look f;
      for (const int stop = min(end, to); x < stop; x += WIDE) {
        const float u = x - 199, fy = m.y + u * turn;
        const int j = (int)(fy + 64.5f) - 64;
        if (y - j < 0 || y - j > VH - 2) continue;
        const uint8_t* p = in + (y - j) * VW + x - i;
        const int16_t* q = camCalm + y * VW + x;
        const int h = q[0], r = q[1], s = q[VW], l = q[VW + 1];
        const float a = (r + l - h - s) * (1 / 32.0f), b = (s + l - h - r) * (1 / 32.0f);
        f.add(a, b, u * 0.005f * b - vt * a,
              ((p[0] + p[1] + p[VW] + p[VW + 1]) * 16 - 2 * (m.off[x - i] + m.off[x - i + 1]) - h - r - s -
               l) * (1 / 64.0f) -
                  restX * a - (fy - j) * b);
      }
      f.put(*row);
    }
  }
}

// Looks for the step that most fields agree on. It begins at s and leaves the result there: x, y and, if
// turns is true, the turn. Returns how large a part of the picture fits, weighted by what there is to
// hold on to.
//
// noise: what is left in a field that fits, squared. off: so many dots, squared, a field may be beside
// the common movement. wide: how much more than noise a field may be off in the first pass and still be
// heard; it shrinks with every pass. want, pull: where there is little to hold on to (a dark room), the
// result leans on the expected step want, as strongly as pull says. seen: how much there is to hold on
// to, per field. usual: how much a good field is still beside it, 1 = the noise.
float agree(const Field* F, float noise, float off, float* s, bool turns, float wide, const float* want,
            float pull, float* seen, float* usual) {
  // How much a field counts by what is left in it: 1 / (1 + r x r), with r in 8ths.
  static float trust[65];
  if (!trust[0])
    for (int i = 0; i <= 64; i++) trust[i] = 1 / (1 + (i + 0.4f) * (i + 0.4f) / 64);
  float *const per = handAt->per, *const hold = handAt->hold, *const rest = handAt->rest,
               *const sorted = handAt->sorted;
  float all = 1e-6f, fits = 0;
  for (int k = 0; k < FIELDS; k++) {
    const Field& f = F[k];
    if (f.n < 3) {
      per[k] = 0;
      continue;
    }
    const float one = 1.0f / f.n, slopes = (f.xx + f.yy) * one;
    per[k] = 8 * one / (noise + off * slopes);
    hold[k] = min(slopes, 40.0f);
    all += hold[k];
  }
  *seen = all / FIELDS;
  for (int pass = 0; pass < 8; pass++) {
    float xx = pull, xy = 0, yy = pull, xt = 0, yt = 0, tt = pull, ex = pull * want[0], ey = pull * want[1],
          et = pull * want[2], good = 0;
    const float x0 = s[0], y0 = s[1], t0 = s[2];
    int n = 0;
    for (int k = 0; k < FIELDS; k++) {
      if (!per[k]) continue;
      const Field& f = F[k];
      const float left = f.ee - 2 * (f.ex * x0 + f.ey * y0 + f.et * t0) +
                         x0 * (f.xx * x0 + 2 * (f.xy * y0 + f.xt * t0)) + y0 * (f.yy * y0 + 2 * f.yt * t0) +
                         f.tt * t0 * t0;
      sorted[n++] = rest[k] = max(left, 0.0f) * per[k];
    }
    // The better fields tell how much noise there really is: 2 of 5 are at least as good as this one. In
    // the dark it is far more than the rule says. First every field is heard, then only those that agree.
    if (n) {
      std::nth_element(sorted, sorted + n * 2 / 5, sorted + n);
      *usual = sorted[n * 2 / 5] / 8;
    }
    const float ease = 1 / ((1 + wide) * max(1.0f, *usual * 1.5f));
    wide *= 0.35f;
    for (int k = 0; k < FIELDS; k++) {
      if (!per[k]) continue;
      const Field& f = F[k];
      const int r = (int)(rest[k] * ease);
      const float w = trust[r > 64 ? 64 : r];
      good += w * hold[k];
      xx += w * f.xx;
      xy += w * f.xy;
      yy += w * f.yy;
      xt += w * f.xt;
      yt += w * f.yt;
      tt += w * f.tt;
      ex += w * f.ex;
      ey += w * f.ey;
      et += w * f.et;
    }
    fits = good / all;
    const float det = max(xx * yy - xy * xy, 0.01f * xx * yy);
    const float one = 1 / det, a = (ex * yy - ey * xy) * one, b = (ey * xx - ex * xy) * one,
                h = (xt * yy - yt * xy) * one, k = (yt * xx - xt * xy) * one;
    const float c = turns ? (et - xt * a - yt * b) / max(tt - xt * h - yt * k, 0.5f * pull) : 0,
                x = a - c * h, y = b - c * k;
    const bool same = fabsf(x - s[0]) + fabsf(y - s[1]) + fabsf(c - s[2]) < 0.004f;
    s[0] = x;
    s[1] = y;
    s[2] = c;
    if (same && wide < 0.5f) break;
  }
  return fits;
}

// Finds the movement between the average and the new picture (in). On entry m.x and m.y hold the expected
// one. Returns false if the picture fits nowhere: it is broken, the camera was jerked, or this is another
// place.
bool followHand(Motion& m, const uint8_t* in) {
  Hand& h = *handAt;
  // Noise of the mean of a block, squared, together with what is left of the rows' faults.
  const float noise = 0.6f + 0.12f * camGain * camGain, wantX = m.x, wantY = m.y;
  // The new picture in blocks: the 2 rows in the middle of each.
  const int byX = (int)(wantX * 0.25f + 64.5f) - 64, byY = (int)(wantY * 0.25f + 64.5f) - 64,
            most4 = 16 + (int)(12 * sqrtf(noise));
  for (int y = 0; y < NY; y++) {
    const uint32_t* p = (const uint32_t*)(in + y * 4 * VW);
    int16_t* o = h.now + y * NX;
    for (int x = 0; x < NX; x++) {
      const uint32_t v = p[NX + x], w = p[2 * NX + x],
                     s = (v & 0x00FF00FF) + (v >> 8 & 0x00FF00FF) + (w & 0x00FF00FF) + (w >> 8 & 0x00FF00FF);
      o[x] = ((s & 0xFFFF) + (s >> 16)) >> 1;
    }
    // What a whole row of blocks has too much against the average is a fault of the row; in the dark it
    // is stronger than anything in the scene. Twice, the second time without what does not fit.
    const int16_t* q = h.was + constrain(y + byY, 0, NY - 1) * NX + byX;
    const int from = max(0, -byX), to = min(NX, NX - byX);
    int mid = 0;
    for (int pass = 0; pass < 2; pass++) {
      int sum = 0;
      for (int x = from; x < to; x++) {
        const int d = o[x] - q[x] - mid;
        sum += pass ? constrain(d, -most4, most4) : d;
      }
      mid += sum / (to - from);
    }
    for (int x = 0; x < NX; x++) o[x] -= mid;
  }
  for (int k = 0; k < 2; k++)
    for (int y = 0; y < NY; y++) {
      const int16_t *p = (k ? h.was : h.now) + y * NX, *q = y < NY - 1 ? p + NX : p;
      int16_t* o = h.soft[k] + y * NX;
      int left = p[0] + q[0];
      for (int x = 0; x < NX - 1; x++) {
        const int right = p[x + 1] + q[x + 1];
        o[x] = (left + right + 2) >> 2;
        left = right;
      }
      o[NX - 1] = (left + 1) >> 1;
    }
  for (int k = 0; k < 2; k++)
    for (int y = 0; y < 18; y++)
      for (int x = 0; x < 25; x++) {
        const int16_t* p = (k ? h.was : h.now) + (y * NX + x) * 4;
        int s = 8;
        for (int j = 0; j < 4; j++, p += NX) s += p[0] + p[1] + p[2] + p[3];
        h.small[k][y * 25 + x] = s >> 4;
      }
  Motion& g = m;
  float most = -2, x1 = 0, y1 = 0, turn1 = 0, seen = 0, usual = 0;
  // Two guesses: the camera goes on as it did, or it stands still. The first pass is a coarse one,
  // because it may have changed its way by 10 dots.
  for (int guess = 0; guess < 2; guess++) {
    if (guess && (fabsf(wantX) + fabsf(wantY) < 0.5f || most > 0.75f)) break;
    float x = guess ? 0 : wantX, y = guess ? 0 : wantY, turn = 0, fits = 0, there = 0, rest = 0;
    for (int pass = 0; pass < 4; pass++) {
      const bool coarse = pass < 1;
      g.x = x;
      g.y = y;
      g.turn = turn;
      lookAtFields(coarse ? h.small[0] : h.soft[0], coarse ? h.small[1] : h.soft[1], coarse ? 25 : NX,
                   coarse ? 18 : NY, coarse ? 16 : 4, coarse ? 2 : 8, coarse ? 1 : 2, g, h.field);
      float s[3] = {0, 0, 0};
      const float want[3] = {wantX - x, wantY - y, -turn};
      fits = agree(h.field, noise, coarse ? 6 : 1.5f, s, !coarse, pass < 2 ? 60 : 4, want, noise * 2, &there,
                   &rest);
      x = constrain(x + s[0], -24.0f, 24.0f);
      y = constrain(y + s[1], -24.0f, 24.0f);
      turn = constrain(turn + s[2], -2.0f, 2.0f);
      if (pass >= 2 && fabsf(s[0]) + fabsf(s[1]) + fabsf(s[2]) < 0.08f) break;
    }
    if (fits > most) {
      most = fits;
      x1 = x;
      y1 = y;
      turn1 = turn;
      seen = there;
      usual = rest;
    }
  }
  g.x = x1;
  g.y = y1;
  g.turn = turn1;
  m.fits = most;
  m.seen = seen;
  m.usual = usual;
  // usual is up to 1 in normal use, about 6 when a lamp is switched on, and 15 to 130 for a broken
  // picture or another place. (If there is hardly anything to be seen, nothing speaks against the
  // movement either.)
  const bool odd =
      (most < 0.2f && seen > noise * 0.05f) || fabsf(m.x) > 19 || fabsf(m.y) > 19 || fabsf(m.turn) > 1.2f;
  if (usual > 8 || (odd && usual > 2)) return false;
  // Most of the picture is as it was. Only something in it has moved, too fast to follow, and it is all
  // there is to see, for example a head in the dark.
  if (odd) {
    m.x = m.y = m.turn = 0;
    m.most = 8;
    return true;
  }
  float s[3] = {0, 0, 0};
  const float want[3] = {0, 0, 0};
  lookClosely(in, m, h.field);
  agree(h.field, 2 * noise, 0.3f, s, true, 1, want, noise * 2, &seen, &usual);
  // Too little to hold on to: the blocks decide.
  if (fabsf(s[0]) + fabsf(s[1]) + fabsf(s[2]) > 1) return true;
  m.x += s[0];
  m.y += s[1];
  m.turn = constrain(m.turn + s[2], -0.99f, 0.99f);
  return true;
}

// Prepares everything for one new picture: the movement, how many pictures may count, the weights for
// moving the average. in: the picture as it came. last = nullptr: begin a new average. pic: where the
// result goes.
void startHand(Motion& m, const uint8_t* in, const uint8_t* last, CamPic* pic) {
  static int age = 0;
  static int missed = 0;  // so many pictures in a row fitted nowhere
  m.now = pic->history;
  m.before = handAt->ages;
  const int strength = lroundf(stripesNow * 16);
  for (int x = 0; x < VW; x++) m.off[x] = (columnOff[x] >> 12) + (stripes[x] * strength >> 8);
  static float prevX, prevY;
  m.x = prevX * 0.8f;
  m.y = prevY * 0.8f;
  m.turn = 0;
  m.aside = m.loose = false;
  m.most = 30;
  // In the dark, noise alone can make a picture fit nowhere. A new average would show that noise bare for
  // a second, again and again. So one such picture is left out, in the dark up to 3 in a row. Then the
  // average goes on where it is: what has really changed is renewed patch by patch, and everything else
  // soon loses its past.
  const bool dark = camGain > 6;
  if (!last) {
    m.x = m.y = m.turn = 0;
    age = 0;
    missed = 0;
    m.noise = 0;
    m.wander = 0;
    m.age0 = false;
  } else if (!followHand(m, in)) {  // fits nowhere
    m.aside = missed < (dark && !camSlow ? 3 : 1) && age > 2;
    m.x = m.y = m.turn = 0;
    m.loose = true;
    if (m.aside) {
      m.x = prevX;
      m.y = prevY;
    } else
      m.most = 2;
    missed++;
  } else
    missed = 0;
  // In the dark, noise looks like a small movement, so a small one counts as standing still.
  if (camGain > 6 && fabsf(m.x) < 0.30f && fabsf(m.y) < 0.42f && fabsf(m.turn) < 0.40f)
    m.x = m.y = m.turn = 0;
  if (fabsf(m.turn) < 0.018f) m.turn = 0;
  if (fabsf(m.x) < 0.02f) m.x = 0;
  if (fabsf(m.y) < 0.02f) m.y = 0;
  prevX = m.x;
  prevY = m.y;
  // While the camera moves, near things move more than far ones, and the rim more than the middle. An
  // average of many pictures would smear and leave shadows. So the faster the movement, the fewer
  // pictures count: down to 5, in the dark down to 3. Places with few pictures behind them are cleaned
  // within the picture (calmPair in quiet_areas.h).
  const float far = fabsf(m.x) + fabsf(m.y) + 0.7f * fabsf(m.turn) - (dark ? 0.8f : 0.2f);
  if (far > 0) m.most = min(m.most, max(dark ? 3 : 5, (int)(30 / (1 + (dark ? 4.0f : 2.0f) * far))));
  // In the dark, with a good part of the picture going its own way, only the newest picture counts.
  if (m.fits < 0.6f && dark && !m.aside && far > 0) m.most = 1;
  if (m.aside) { m.x = m.y = m.turn = 0; }
  m.dx = (int)(m.x + 16.5f) - 16;
  m.dy = (int)(m.y + 16) - 16;
  // If all rows are off alike, that is no fault but a lamp. Then the average follows at once.
  const bool lamp = abs(m.common) * 2 > m.wander && m.wander > VH * 4;
  m.dark = camGain > 6;
  m.lampOn = lamp;
  // Strong faults count no more than usual ones: the strongest are cut off at black and cannot be seen as
  // a whole.
  const float usual = max(m.wander * 1.25f / VH, 4.0f);
  m.limit = 1.0f * usual;
  m.share = 1.46f;
  memcpy(m.rowWas, m.rowAge, VH);
  if (!m.age0) memset(m.rowWas, 0, VH);
  m.age0 = !m.aside;
  m.wander = m.moved = m.common = 0;
  memset(m.drift, 0, sizeof m.drift);
  m.age = m.aside ? 0 : age;
  if (age < 64 && !m.aside) age++;
  for (int j = 0; j < 10; j++) {  // the weights up and down are the same for 40 dots at a time
    const float t = m.y + (j * 40 - 180) * 0.005f * m.turn;
    const int i = (int)(t + 16) - 16;
    const SixDots w = taps(t - i);
    m.row[j] = i;
    int16_t* v = m.vertical[j];
    v[0] = w.l;
    v[1] = w.a;
    v[2] = w.b;
    v[3] = w.c;
    v[4] = w.d;
    v[5] = w.r;
  }
  if (!m.age) memset(m.now, 1, NX * NY);
  // Without an earlier picture to compare with, the faults of the rows have to be found within this one.
  if (!m.age || m.loose || abs(m.dy) > 1) rowsAlone(in, m.off);
}

// --- The loops over the dots ---
// Each of these routines exists twice: with the vector instructions of the ESP32-S3, which work on 8 or
// 16 dots at once, and as plain C (names that end in Plain) with exactly the same result, for other
// processors and for checking the first. The vector versions need their data at addresses that are
// multiples of 16 bytes and work on multiples of 8 or 16 dots.
//
// Six input rows times their weights, added up and rounded once at the end.
void firPlain(const int16_t* const* r, const int16_t* w, int16_t* out, int n) {
  for (int i = 0; i < n; i++) {
    int v = 2048;
    for (int j = 0; j < 6; j++) v += r[j][i] * w[j];
    out[i] = v >> 12;
  }
}

#ifdef __XTENSA__
#define LOAD_TAPS                                            \
  "ee.vldbc.16.ip q0, %7, 2\n\tee.vldbc.16.ip q1, %7, 2\n\t" \
  "ee.vldbc.16.ip q2, %7, 2\n\tee.vldbc.16.ip q3, %7, 2\n\t" \
  "ee.vldbc.16.ip q4, %7, 2\n\tee.vldbc.16.ip q5, %7, 2\n\t" \
  "1: ee.ldqa.u16.128.ip %9, 0\n\t"
#define SHIFTED_TAP(k)                                              \
  "ee.ld.128.usar.ip q6, %" #k ", 16\n\tee.ld.128.usar.ip q7, %" #k \
  ", 0\n\t"                                                         \
  "ee.src.q q6, q6, q7\n\tee.vmulas.s16.qacc q6, q" #k "\n\t"
#define SAVE_TAPS                                                            \
  "ee.srcmb.s16.qacc q6, %10, 0\n\t"                                         \
  "addi %8, %8, -1\n\tee.vst.128.ip q6, %6, 16\n\tbnez %8, 1b" : "+&a"(p0),  \
                                                                 "+&a"(p1),  \
                                                                 "+&a"(p2),  \
                                                                 "+&a"(p3),  \
                                                                 "+&a"(p4),  \
                                                                 "+&a"(p5),  \
                                                                 "+&a"(out), \
                                                                 "+&a"(w),   \
                                                                 "+&a"(n)    \
      : "a"(halfTap), "a"(12) : "memory"
alignas(16) static const uint16_t halfTap[8] = {2048, 2048, 2048, 2048, 2048, 2048, 2048, 2048};
#endif

// The same for six places in one row: p[i - 2] to p[i + 3]. p may be any address.
void IRAM_ATTR __attribute__((noinline)) firAcross(const int16_t* p, const int16_t* w, int16_t* out, int n) {
#ifdef __XTENSA__
  const int16_t *p0 = p - 2, *p1 = p - 1, *p2 = p, *p3 = p + 1, *p4 = p + 2, *p5 = p + 3;
  n >>= 3;
  asm volatile(LOAD_TAPS SHIFTED_TAP(0) SHIFTED_TAP(1) SHIFTED_TAP(2) SHIFTED_TAP(3) SHIFTED_TAP(4)
                   SHIFTED_TAP(5) SAVE_TAPS);
#else
  const int16_t* r[] = {p - 2, p - 1, p, p + 1, p + 2, p + 3};
  firPlain(r, w, out, n);
#endif
}

// Six rows, r[0] to r[5].
void IRAM_ATTR __attribute__((noinline))
firDown(const int16_t* const* r, const int16_t* w, int16_t* out, int n) {
#ifdef __XTENSA__
  const int16_t *p0 = r[0], *p1 = r[1], *p2 = r[2], *p3 = r[3], *p4 = r[4], *p5 = r[5];
  n >>= 3;
  asm volatile(LOAD_TAPS
               "ee.vld.128.ip q6, %0, 16\n\tee.vld.128.ip q7, %1, 16\n\t"
               "ee.vmulas.s16.qacc q6, q0\n\tee.vmulas.s16.qacc q7, q1\n\t"
               "ee.vld.128.ip q6, %2, 16\n\tee.vld.128.ip q7, %3, 16\n\t"
               "ee.vmulas.s16.qacc q6, q2\n\tee.vmulas.s16.qacc q7, q3\n\t"
               "ee.vld.128.ip q6, %4, 16\n\tee.vld.128.ip q7, %5, 16\n\t"
               "ee.vmulas.s16.qacc q6, q4\n\tee.vmulas.s16.qacc q7, q5\n\t" SAVE_TAPS);
#else
  firPlain(r, w, out, n);
#endif
}
#ifdef __XTENSA__
#undef LOAD_TAPS
#undef SAVE_TAPS
#undef SHIFTED_TAP
#endif

// What has changed: the new picture x 16, less the lines of the columns (off), less the average (was).
void changePlain(const uint8_t* in, const int16_t* off, const int16_t* was, int16_t* diff, int n) {
  for (int i = 0; i < n; i++) diff[i] = (in[i] << 4) - off[i] - was[i];
}
void IRAM_ATTR __attribute__((noinline))
change(const uint8_t* in, const int16_t* off, const int16_t* was, int16_t* diff, int n) {
#ifdef __XTENSA__
  if (!((uintptr_t)in & 15)) {
    n >>= 4;
    asm volatile(
        "1: ee.vld.128.ip q0, %0, 16\n\tee.zero.q q1\n\t"
        "ee.vld.128.ip q2, %1, 16\n\tee.vld.128.ip q3, %1, 16\n\t"
        "ee.vzip.8 q0, q1\n\t"
        "ee.vld.128.ip q4, %2, 16\n\tee.vld.128.ip q5, %2, 16\n\t"
        "ee.vadds.s16 q0, q0, q0\n\tee.vadds.s16 q1, q1, q1\n\t"
        "ee.vadds.s16 q0, q0, q0\n\tee.vadds.s16 q1, q1, q1\n\t"
        "ee.vadds.s16 q0, q0, q0\n\tee.vadds.s16 q1, q1, q1\n\t"
        "ee.vadds.s16 q0, q0, q0\n\tee.vadds.s16 q1, q1, q1\n\t"
        "ee.vsubs.s16 q0, q0, q2\n\tee.vsubs.s16 q1, q1, q3\n\t"
        "ee.vsubs.s16 q0, q0, q4\n\tee.vsubs.s16 q1, q1, q5\n\t"
        "addi %4, %4, -1\n\tee.vst.128.ip q0, %3, 16\n\tee.vst.128.ip q1, %3, 16\n\tbnez %4, 1b"
        : "+&a"(in), "+&a"(off), "+&a"(was), "+&a"(diff), "+&a"(n)
        :
        : "memory");
    return;
  }
#endif
  changePlain(in, off, was, diff, n);
}

// Adds each dot's share of the change to the average (st) and writes the finished dots (out), rounded at
// 1/16 of a step. f: how much of the change is taken over, of 256.
void blendPlain(const int16_t* was, const int16_t* d, const int16_t* f, int16_t* st, uint8_t* out, int n) {
  for (int i = 0; i < n; i++) {
    const int v = was[i] + ((d[i] * f[i] + 128) >> 8);
    st[i] = v;
    out[i] = shown(v - 2040);
  }
}

void IRAM_ATTR __attribute__((noinline))
blend(const int16_t* was, const int16_t* d, const int16_t* f, int16_t* st, uint8_t* out, int n) {
#ifdef __XTENSA__
  alignas(16) static const uint16_t bias[12] = {128, 128, 128, 128, 128, 128, 128, 128, 8, 1, 255, 0};
  const uint16_t* k = bias + 8;
  n >>= 4;
#define BLEND_EIGHT(q)                                        \
  "ee.vld.128.ip q6, %1, 16\n\tee.vld.128.ip q7, %2, 16\n\t"  \
  "ee.ldqa.u16.128.ip %7, 0\n\tee.vmulas.s16.qacc q6, q7\n\t" \
  "ee.vld.128.ip q6, %0, 16\n\tee.srcmb.s16.qacc " q          \
  ", %8, 0\n\t"                                               \
  "ee.vadds.s16 " q ", " q ", q6\n\tee.vst.128.ip " q         \
  ", %3, 16\n\t"                                              \
  "ee.vadds.s16 " q ", " q ", q2\n\tee.vmul.s16 " q ", " q    \
  ", q3\n\t"                                                  \
  "ee.vmax.s16 " q ", " q ", q5\n\tee.vmin.s16 " q ", " q ", q4\n\t"
  asm volatile(
      "wsr.sar %9\n\tee.vldbc.16.ip q2, %6, 2\n\tee.vldbc.16.ip q3, %6, 2\n\t"
      "ee.vldbc.16.ip q4, %6, 2\n\tee.zero.q q5\n\t"
      "1: " BLEND_EIGHT("q0")
          BLEND_EIGHT("q1") "ee.vunzip.8 q0, q1\n\taddi %5, %5, -1\n\tee.vst.128.ip q0, %4, 16\n\tbnez %5, 1b"
      : "+&a"(was), "+&a"(d), "+&a"(f), "+&a"(st), "+&a"(out), "+&a"(n), "+&a"(k)
      : "a"(bias), "a"(8), "a"(4)
      : "memory");
#undef BLEND_EIGHT
#else
  blendPlain(was, d, f, st, out, n);
#endif
}

// One row of the average, moved sideways, into m.past.
void IRAM_ATTR moveAcross(int y, Motion& m) {
  int16_t* p = m.rim + 24;
  memcpy(p, camCalm + constrain(y, 0, VH - 1) * VW, VW * 2);
  for (int i = 0; i < 24; i++) {
    p[-1 - i] = p[0];
    p[VW + i] = p[VW - 1];
  }
  const float sx = m.x - m.turn * ((y - 147) * 0.005f);
  const int i = (int)(sx + 16) - 16;
  const SixDots t = taps(sx - i);
  alignas(16) const int16_t w[8] = {(int16_t)t.l, (int16_t)t.a, (int16_t)t.b,
                                    (int16_t)t.c, (int16_t)t.d, (int16_t)t.r};
  firAcross(p + i, w, m.past[y & 7], VW);
}

// Row y of the average, moved to where the new picture is. step: 1 = the rows follow each other
// downwards, -1 = upwards. m.past keeps the last 8 rows that were moved sideways, so every further row
// needs only one new one.
void IRAM_ATTR moveDown(Motion& m, int y, int step, int16_t* was) {
  const int at = y + m.dy;
  if (y == (step > 0 ? 0 : VH - 1))
    for (int k = -3; k <= 4; k++) moveAcross(at + k, m);
  else
    moveAcross(at + (step > 0 ? 4 : -3), m);
  for (int j = 0; j < 10; j++) {
    const int x = j * 40, r = y + m.row[j] + 8;
    const int16_t* rows[6];
    for (int k = 0; k < 6; k++) rows[k] = m.past[(r + k - 2) & 7] + x;
    firDown(rows, m.vertical[j], was + x, 40);
  }
}

// So many pictures behind a block -> so much of the new one is taken over, of 256.
uint16_t shareOf[32];

// Sums of 8 dots at a time, n of them.
void sums8Plain(const int16_t* d, int32_t* a, int n) {
  for (int i = 0; i < n; i++, d += 8) a[i] = d[0] + d[1] + d[2] + d[3] + d[4] + d[5] + d[6] + d[7];
}
void IRAM_ATTR __attribute__((noinline)) sums8(const int16_t* d, int32_t* a, int n) {
#ifdef __XTENSA__
  alignas(16) static const int16_t ones[8] = {1, 1, 1, 1, 1, 1, 1, 1};
  int v;
  asm volatile(
      "ee.vld.128.ip q7, %4, 0\n"
      "1: ee.zero.accx\n\tee.vld.128.ip q0, %0, 16\n\taddi %2, %2, -1\n\tee.vmulas.s16.accx q0, q7\n\tee.srs.accx %3, %5, 0\n\ts32i %3, %1, 0\n\taddi %1, %1, 4\n\tbnez %2, 1b"
      : "+&a"(d), "+&a"(a), "+&a"(n), "=&a"(v)
      : "a"(ones), "a"(0)
      : "memory");
#else
  sums8Plain(d, a, n);
#endif
}

// Takes one number off every 8 dots, n times.
void takeOffPlain(int16_t* d, const int16_t* cut, int n) {
  for (int i = 0; i < n * 8; i++) d[i] = constrain(d[i] - cut[i >> 3], -32768, 32767);
}
void IRAM_ATTR __attribute__((noinline)) takeOff(int16_t* d, const int16_t* cut, int n) {
#ifdef __XTENSA__
  asm volatile(
      "1: ee.vldbc.16.ip q1, %1, 2\n\tee.vld.128.ip q0, %0, 0\n\taddi %2, %2, -1\n\tee.vsubs.s16 q0, q0, q1\n\tee.vst.128.ip q0, %0, 16\n\tbnez %2, 1b"
      : "+&a"(d), "+&a"(cut), "+&a"(n)
      :
      : "memory");
#else
  takeOffPlain(d, cut, n);
#endif
}

// Adds up 8 rows, column by column, n x 8 columns.
void addRowsPlain(const int16_t* d, int16_t* sum, int n) {
  for (int i = 0; i < n * 8; i++) {
    int v = d[i];
    for (int k = 1; k < 8; k++) v = constrain(v + d[k * VW + i], -32768, 32767);
    sum[i] = v;
  }
}
void IRAM_ATTR __attribute__((noinline)) addRows(const int16_t* d, int16_t* sum, int n) {
#ifdef __XTENSA__
  asm volatile(
      "1: ee.vld.128.xp q0, %0, %3\n\tee.vld.128.xp q1, %0, %3\n\tee.vld.128.xp q2, %0, %3\n\tee.vadds.s16 q0, q0, q1\n\tee.vld.128.xp q1, %0, %3\n\tee.vadds.s16 q0, q0, q2\n\t"
      "ee.vld.128.xp q2, %0, %3\n\tee.vadds.s16 q0, q0, q1\n\tee.vld.128.xp q1, %0, %3\n\tee.vadds.s16 q0, q0, q2\n\tee.vld.128.xp q2, %0, %3\n\tee.vadds.s16 q0, q0, q1\n\t"
      "ee.vld.128.xp q1, %0, %4\n\tee.vadds.s16 q0, q0, q2\n\taddi %2, %2, -1\n\tee.vadds.s16 q0, q0, q1\n\tee.vst.128.ip q0, %1, 16\n\tbnez %2, 1b"
      : "+&a"(d), "+&a"(sum), "+&a"(n)
      : "a"(VW * 2), "a"(16 - 7 * VW * 2)
      : "memory");
#else
  addRowsPlain(d, sum, n);
#endif
}

// Looks for lines in the average itself: what is left of the rows' faults. Against the row above, most
// pieces of such a row are too bright or too dark by the same amount, and it stands out from the rows
// around it. It is compared with the middle one of 9 rows: so an edge right across the picture is no line
// and stays. The result (h.crooked) is taken off with the next picture. real: what is stronger than this
// belongs to the scene, for example light under a door.
void straighten(Hand& h, int real) {
  static int16_t at[VH + 8];
  const int N = VW / 8;
  int16_t q[N];
  int sum = 0;
  for (int y = 1; y < VH; y++) {
    const int16_t *p = h.level[y], *o = h.level[y - 1];
    for (int g = 0; g < N; g++)
      q[g] = (p[g] - o[g]) * (int)flat[constrain((p[g] + o[g]) >> 5, 0, 255)] / (8 * RIM[g / 5]);
    std::nth_element(q, q + N / 2, q + N);
    at[y + 4] = sum += q[N / 2];
  }
  at[4] = 0;
  for (int k = 0; k < 4; k++) {
    at[3 - k] = at[5 + k];
    at[VH + 4 + k] = at[VH + 2 - k];
  }
  for (int y = 0; y < VH; y++) {
    int16_t w[9];
    memcpy(w, at + y, sizeof w);
    std::nth_element(w, w + 4, w + 9);
    const int off = at[y + 4] - w[4];
    h.crooked[y] = abs(off) < real ? off : 0;
  }
  h.crooked[VH] = 0;
}

// Finds out what has changed in one row against the moved average, and what of that is the fault of the
// row. in: this row of the new picture. row: 0 to 7 within the stripe. The result goes into
// m.changes[row].
void IRAM_ATTR readChanges(Motion& m, const uint8_t* in, int row) {
  int16_t* const diff = m.changes[row];
  // For the vector instructions.
  if ((uintptr_t)in & 15) {
    memcpy(m.rim, in, VW);
    in = (const uint8_t*)m.rim;
  }
  // First take off the lines of the average itself (see straighten).
  if (m.dark) {
    const float at = m.top + row + m.y;
    const int i = (int)(at + 64) - 64, part = (int)((at - i) * 256);
    if (i >= 0 && i < VH) {
      const int16_t* const c = handAt->crooked + i;
      const int e = c[0] * (256 - part) + (i < VH - 1 ? c[1] : c[0]) * part;
      int16_t off[VW / 8];
      for (int g = 0; g < VW / 8; g++)
        off[g] = (e >> 5) * (steep[constrain(m.was[row][8 * g + 4] >> 4, 0, 255)] * RIM[g / 5] >> 7) >> 8;
      if (e) takeOff(m.was[row], off, VW / 8);
    }
  }
  change(in, m.off, m.was[row], diff, VW);
  const int N = VW / 8;
  int32_t a[N];
  int16_t slope[N], level[N];
  sums8(diff, a, N);
  int line = 0;
  // In the dark: the middle one of the pieces, then the mean of those near it. So what has changed on its
  // own, for example a person who walks through, has no say. With the mean of all pieces it would pull
  // every row it covers up or down as a whole, and give broad bands across the picture.
  if (m.dark) {
    // What each piece says the fault is, in light, x 16.
    int16_t z[N], q[N];
    const uint8_t* p = in;
    int seen = 0;
    for (int j = 0, g = 0; j < 10; j++) {
      const int rim = RIM[j];
      for (int k = 0; k < 5; k++, g++, p += 8) {
        const int old = max(0, (m.was[row][p - in + 2] + m.was[row][p - in + 5]) >> 1),
                  b = min(old >> 4, 255);
        slope[g] = steep[b] * rim >> 7;
        level[g] = old;
        z[g] = constrain(a[g] / 64 * flat[b] / rim, -8000, 8000);
        const uint32_t u = ((const uint32_t*)p)[0], r = ((const uint32_t*)p)[1],
                       t = (u & 0x00FF00FF) + (u >> 8 & 0x00FF00FF) + (r & 0x00FF00FF) +
                           (r >> 8 & 0x00FF00FF);
        // Of a black piece nobody knows how far below black it would be.
        if ((t & 0xFFFF) + (t >> 16) >= 24) q[seen++] = z[g];
      }
    }
    // Nearly everything is black: then all pieces count.
    if (seen < 6) {
      memcpy(q, z, sizeof q);
      seen = N;
    }
    std::nth_element(q, q + seen / 2, q + seen);
    line = q[seen / 2];
    const int near = 16 + (int)camGain * 3;
    for (int pass = 0; pass < 3; pass++) {
      const int cut = near >> pass / 2;
      int sum = 0, all = 0;
      for (int g = 0; g < N; g++) {
        // Only pieces that should be above black: the others are cut off there.
        if (abs(z[g] - line) > cut || (m.dark && level[g] + (line * slope[g] >> 5) < 64)) continue;
        const int w = slope[g];
        sum += w * z[g];
        all += w;
      }
      if (all < 6 * 40) break;
      line = sum / all;
    }
  } else {
    // In the light: the mean of all pieces that have not changed on their own, weighted by how strongly a
    // fault shows in them.
    int sum = 0, den = 0, sumAll = 0, denAll = 0;
    const int gate = min(9200, 1100 + max(0, (int)camGain - 3) * 600);
    const uint8_t* p = in;
    for (int j = 0, g = 0; j < 10; j++) {
      const int rim = RIM[j];
      for (int k = 0; k < 5; k++, g++, p += 8) {
        const int v = a[g], old = (m.was[row][p - in + 2] + m.was[row][p - in + 5]) >> 1,
                  s = steep[abs(v) < gate ? constrain(old >> 4, 0, 255) : p[0]] * rim >> 7;
        slope[g] = s;
        level[g] = max(0, old);
        if (abs(v) >= gate) continue;
        sumAll += s * v;
        denAll += s * s;
        const uint32_t q = ((const uint32_t*)p)[0], r = ((const uint32_t*)p)[1],
                       t = (q & 0x00FF00FF) + (q >> 8 & 0x00FF00FF) + (r & 0x00FF00FF) +
                           (r >> 8 & 0x00FF00FF);
        // Not for black pieces: nobody knows how far below black they would be.
        if ((t & 0xFFFF) + (t >> 16) >= 24) {
          sum += s * v;
          den += s * s;
        }
      }
    }
    // Nearly everything is black: then all pieces count.
    if (den < 60000) {
      sum = sumAll;
      den = denAll;
    }
    line = den > 30000 ? sum * 4 / den : 0;
  }
  const int came = m.top + row + m.dy;
  // Rows that have come in from outside, or a picture that fits nowhere, cannot be compared. For them the
  // fault found within the picture counts.
  if (m.loose || (abs(m.dy) > 1 && (came < 1 || came > VH - 2))) line = rowOff[m.top + row];
  m.wander += abs(line);
  m.rough += abs(line);
  m.common += line;
  if (!line) return;
  // The whole fault is taken off the new picture, so that no change is missed and none is seen where
  // there is none. But the average has faults of its own from its first pictures, and compared with
  // itself it would keep them for ever. The faults are new in every picture, so the mean of all of them
  // is the truth. Therefore the average gives way a little, by as much as one picture counts in a mean. A
  // strong fault counts no more than a middling one: a row that is pulled up can be seen as a whole, one
  // that is pulled down is cut off at black.
  const int all = line * 131 >> 7, y = m.top + row, from = y + m.dy,
            had = from >= 0 && from < VH ? m.rowWas[from] : 0;
  m.rowAge[y] = min(had + 1, 42);
  const int give =
      m.lampOn ? 512 * constrain(all, -32, 32)
               : lroundf(constrain((float)all, -m.limit, m.limit) * min(1024 / (had + 1) * m.share, 700.0f));
  int16_t back[N];
  // Nothing gets darker than black: a dark place in a row that is pulled down says nothing about the
  // place.
  for (int g = 0; g < N; g++) {
    back[g] = -((give * slope[g] + 16384) >> 15);
    slope[g] = max((all * slope[g] + 16) >> 5, -(int)level[g]);
  }
  takeOff(diff, slope, N);
  takeOff(m.was[row], back, N);
}

// Compares 8 rows with the average, adds them to it and writes the finished dots (out) and blocks (blk).
// raw: the picture as it came. y, step: 1 = from row y downwards, -1 = upwards. counts: what a change
// counts at this brightness, of 1024. Returns how many pairs of dots have begun anew.
//
// A patch is 4 dots wide and 8 rows high. If it has changed by more than its noise, it forgets the old
// picture, and so do its neighbours on either side, because they hold its edges.
int IRAM_ATTR handStripe(Motion& m, const uint8_t* raw, int y, int step, uint8_t* out, uint8_t* blk,
                         const uint16_t* counts) {
  const int top = y & ~7;
  m.top = top;
  const uint8_t* in = raw + top * VW;
  int16_t* st = camCalm + top * VW;
  int moved = 0;
  // A new average begins with the picture as it is, less its lines.
  if (!m.age) {
    for (int k = 0; k < 8; k++)
      for (int j = 0; j < 10; j++) {
        const int off = rowOff[top + k] * RIM[j] >> 7;
        for (int x = j * 40; x < j * 40 + 40; x++) {
          const int i = k * VW + x, v = (in[i] << 4) - m.off[x] - (off * steep[in[i]] >> 5);
          if (!m.aside) st[i] = v;
          out[i] = shown(v - 2040);
        }
      }
    moved = VW / 2;
  } else {
    const bool still = !m.x && !m.y && !m.turn;
    m.rough = 0;
    for (int k = 0; k < 8; k++) {
      const int r = y + k * step - top;
      if (still)
        memcpy(m.was[r], st + r * VW, VW * 2);
      else
        moveDown(m, top + r, step, m.was[r]);
      readChanges(m, in + r * VW, r);
    }
    // Clearly more than noise is a change. How much noise there really is, the middle one of all patches
    // tells, because most of them don't change. With fixed limits for the worst noise a dark head in
    // front of a dim wall would not be noticed: it would be see-through and leave shadows. level: the
    // limit for one patch. trend: the limit for patches below each other, added up (drift).
    const int gain = max(3, (int)camGain), old = 115 * gain / 3 + (m.rough * 12 >> 5);
    const float wide = m.dark ? 4.5f : 6.5f;
    const int level = m.noise ? min(old, (int)(wide * m.noise) + 6) : old,
              trend = m.noise ? min(old, (int)(1.5f * wide * m.noise) + 9) : old;
    addRows(m.changes[0], m.sums, VW / 8);
    const int16_t* e = m.sums;
    for (int i = 0; i < NX; i++, e += 4) {
      const int total = e[0] + e[1] + e[2] + e[3],
                most = max(max(abs(e[0]), abs(e[1])), max(abs(e[2]), abs(e[3]))), norm = counts[in[4 * i]];
      const int tail = m.drift[i] = total + (m.drift[i] * 3 >> 2);
      // A single column counts double, so that thin upright things are noticed.
      const int strong = max(abs(total), most * 2) * norm >> 14;
      m.use[i + 1] = strong > level || abs(tail) * norm >> 14 > trend;
      m.often[min(abs(total) * norm >> 14, 255)]++;
    }
    const int sx = (m.dx + 2) >> 2, f0 = max(17, 256 / (min(m.age, m.most) + 1));
    for (int half = 0; half < 2; half++) {
      const int py = (top + 4 * half + m.dy + 2) >> 2;
      const bool inside = py >= 0 && py < NY;
      uint8_t* const history = m.now + ((top >> 2) + half) * NX;
      const uint8_t* const before = m.before + (inside ? py : 0) * NX + sx;
      uint32_t* w = (uint32_t*)m.weight;
      for (int i = 0; i < NX; i++, w += 2) {
        // Changed, beside a patch that has changed, or come in from outside.
        const bool reset =
            m.use[i] | m.use[i + 1] | m.use[i + 2] || !inside || (unsigned)(i + sx) >= (unsigned)NX;
        moved += reset;
        const int age = reset ? 1 : min(m.most, 1 + before[i]);
        history[i] = age;
        w[0] = w[1] = (uint32_t)max(f0, (int)shareOf[age]) * 0x10001;
      }
      for (int k = 4 * half; k < 4 * half + 4; k++)
        blend(m.was[k], m.changes[k], m.weight, st + k * VW, out + k * VW, VW);
    }
  }
  // For straighten.
  if (m.dark && !m.aside)
    for (int k = 0; k < 8; k++) {
      int32_t a[VW / 8];
      sums8(st + k * VW, a, VW / 8);
      for (int g = 0; g < VW / 8; g++) handAt->level[top + k][g] = a[g] >> 3;
    }
  // The blocks of 4 x 4 dots.
  for (int half = 0; half < 2; half++) {
    const uint32_t* o = (const uint32_t*)(out + 4 * half * VW);
    uint8_t* l = blk + ((top >> 2) + half) * NX;
    for (int b = 0; b < NX; b++, o++) {
      const uint32_t v = o[0], w = o[NX], q = o[2 * NX], z = o[3 * NX], even = 0x00FF00FF;
      const uint32_t s = (v & even) + (v >> 8 & even) + (w & even) + (w >> 8 & even) + (q & even) +
                         (q >> 8 & even) + (z & even) + (z >> 8 & even);
      l[b] = ((s & 0xFFFF) + (s >> 16) + 8) >> 4;
    }
  }
  m.moved += moved;
  return moved * 8;
}

// After the last stripe: measures how much noise is left, looks for lines in the average, and keeps ages
// and blocks for the next picture. blk: the blocks of the finished picture.
void finishHand(Motion& m, const uint8_t* blk) {
  if (m.dark && !m.aside) {
    // grain, for makeTone: how much pieces of a row differ from those 4 rows above and below.
    static uint16_t many[256];
    memset(many, 0, sizeof many);
    int all = 0, half = 0, mid = 0;
    for (int y = 10; y < VH - 10; y += 6)
      for (int g = 1; g < VW / 8 - 1; g++, all++)
        many[min(abs(2 * handAt->level[y][g] - handAt->level[y - 4][g] - handAt->level[y + 4][g]) >> 1,
                 255)]++;
    for (; mid < 255 && (half += many[mid]) * 2 < all; mid++) {}
    // From x 16 to steps, from the middle one of the sizes to the usual spread (1.4826), and from one
    // against the mean of two to a single one (1.2247).
    const float now = (mid + 0.5f) / 16 * 1.4826f / 1.2247f;
    // Back only slowly: the contrast must not go up and down with every pause of the hand.
    grain += (now - grain) * (!grain ? 1.0f : now > grain ? 0.3f : 0.05f);
  }
  int all = 0, half = 0, mid = 0;
  for (int i = 0; i < 256; i++) all += m.often[i];
  for (; mid < 255 && (half += m.often[mid]) * 2 < all; mid++) {}
  // The noise of a patch: also from the middle one to the usual spread.
  if (all > 1000) {
    const float now = (mid + 0.5f) / 0.6745f;
    m.noise += (now - m.noise) * (m.noise && now > m.noise ? 0.2f : m.noise ? 0.4f : 1.0f);
  }
  memset(m.often, 0, sizeof m.often);
  if (!m.aside && m.dark)
    straighten(*handAt, constrain(m.wander * 3 / VH, 64, 400));
  else
    memset(handAt->crooked, 0, sizeof handAt->crooked);
  if (!m.aside) {
    memcpy(handAt->ages, m.now, NX * NY);
    for (int i = 0; i < NX * NY; i++) handAt->was[i] = blk[i] * 4;
  }
  // 1.25 x the mean of the sizes is the usual spread.
  if (m.age) camWander = camWander + (m.wander * (1.25f / 16 / VH) - camWander) * 0.2f;
}
