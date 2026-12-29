// Turns the finished picture level. The camera may sit a little crooked in its housing; the setting
// "level" says by how many degrees (-6 to 6). The picture is turned on its way to the screen, just
// before its rows are drawn. Everything before that works with the chip's own rows and columns, because
// the chip's faults follow them. The chip shows a little more of the lens than the screen needs
// (setView in camera_chip.h), so no corner stays empty. The turn takes two passes: first up and down,
// then sideways. Each pass makes a dot from its 4 neighbours in a line with a cubic curve, so the
// picture stays sharp. The chip's vector instructions do 8 dots at a time. prepare and renderRows call
// level(). Everything here runs in the loop task.
#pragma once

// The work space, 12 KB in the fast memory (for the reason see quietStore in quiet_areas.h).
struct TiltWork {
  // Weights x 4096 for 16 positions between two dots and for 8 neighbours at once. A dot needs 4
  // weights; the 5th is there because the position drifts by up to one dot over the 8 neighbours.
  alignas(16) int16_t down[16][5][8], across[16][5][8];
  // 4 rows after the first pass, x 16, with 16 more dots at either end.
  alignas(16) int16_t line[4][VW + 32];
  // The finished rows: the 8 that are being drawn and the next 8.
  alignas(16) uint8_t rows[16][VW];
};
TiltWork tiltWork;
// The level picture. Its brightness curve is looked up for every dot, so it does not lie
// in the large memory.
CamPic tiltPic;
struct Tilt {
  // Its blocks of 4 x 4 dots, turned as well.
  uint8_t blk[NX * NY], history[NX * NY];
  // The picture it is made from, and the time stamp of that one.
  const CamPic* of;
  uint32_t at;
  int done;  // rows finished so far
  // The angle that weights and positions are worked out for; how much more of the lens the chip must show.
  float angle, more;
  // Positions x 65536 for both passes: of the first dot in the first row; the way for 8 dots to the
  // right, and for one row down.
  int32_t downAt, downX, downY, acrossAt, acrossX, acrossY;
};
Tilt* tilt = nullptr;

// Weights for one pass. step: how much more than one dot the position moves on from each dot to the next.
void turnWeights(int16_t (*to)[5][8], float step) {
  const float a = -0.75f, low = min(0.0f, 7 * step);
  auto cubic = [&](float t) {
    t = fabsf(t);
    return t < 1   ? ((a + 2) * t - (a + 3)) * t * t + 1
           : t < 2 ? ((a * t - 5 * a) * t + 8 * a) * t - 4 * a
                   : 0.0f;
  };
  for (int p = 0; p < 16; p++)
    for (int i = 0; i < 8; i++) {
      const float at = (p + 0.5f) / 16 + i * step - low;  // counted from the 2nd of the 5 dots
      int sum = 0;
      for (int j = 0; j < 5; j++) sum += to[p][j][i] = lroundf(4096 * cubic(at - (j - 1)));
      // The rounding error goes to the nearest dot: together the weights are exactly 4096.
      to[p][at < 1 ? (at < 0.5f ? 1 : 2) : at < 1.5f ? 2 : 3][i] += 4096 - sum;
    }
}
// Weights and positions for the present angle. A turn by a, made smaller by k, is split into a slope
// along the columns and a stretch along the rows.
void makeTilt() {
  Tilt& t = *tilt;
  const float a = levelAngle(), c = cosf(a), s = sinf(a), k = 1 / levelMore(), cx = (VW - 1) / 2.0f,
              cy = (VH - 1) / 2.0f, slope = -s / c, step = k * c - 1;
  turnWeights(tiltWork.down, slope);
  turnWeights(tiltWork.across, step);
  t.angle = a;
  t.more = 1 / k;
  t.downAt = lroundf(65536 * (cy - slope * cx - k / c * cy + min(0.0f, 7 * slope)));
  t.downX = lroundf(65536 * 8 * slope);
  t.downY = lroundf(65536 * k / c);
  t.acrossAt = lroundf(65536 * (cx - k * c * cx - k * s * cy + min(0.0f, 7 * step)));
  t.acrossX = lroundf(65536 * 8 * k * c);
  t.acrossY = lroundf(65536 * k * s);
}
// The two passes for 8 dots side by side. Down: out of 5 rows, result x 16. Across: out of 5
// places in a row, result 0 to 255. These plain versions define the result; the vector versions
// must give the same bits.
void turnDownPlain(const uint8_t* const* r, const int16_t (*w)[8], int16_t* out) {
  for (int i = 0; i < 8; i++) {
    int v = 0;
    for (int j = 0; j < 5; j++) v += r[j][i] * w[j][i];
    out[i] = v >> 8;
  }
}
void turnAcrossPlain(const int16_t* p, const int16_t (*w)[8], uint8_t* out) {
  for (int i = 0; i < 8; i++) {
    int v = 32768;
    for (int j = 0; j < 5; j++) v += p[i + j] * w[j][i];
    v >>= 16;
    out[i] = v < 0 ? 0 : v > 255 ? 255 : v;
  }
}
bool turnFast = false;  // the vector versions have passed turnTest
#ifdef __XTENSA__
// The rounding value for the 8 sums, and the largest brightness.
alignas(16) static const uint16_t turnNumbers[16] = {32768, 32768, 32768, 32768, 32768, 32768, 32768, 32768,
                                                     255,   255,   255,   255,   255,   255,   255,   255};
// p: the first of 5 rows that lie VW bytes apart, at an address that 8 divides.
inline __attribute__((always_inline)) void turnDownFast(const uint8_t* p, const int16_t (*w)[8],
                                                        int16_t* out) {
#define TURN_ROW \
  "ee.vld.l.64.xp q0, %0, %3\n\tee.zero.q q1\n\tee.vld.128.ip q2, %1, 16\n\tee.vzip.8 q0, q1\n\tee.vmulas.s16.qacc q0, q2\n\t"
  asm volatile("ee.zero.qacc\n\t" TURN_ROW TURN_ROW TURN_ROW TURN_ROW TURN_ROW
               "ee.srcmb.s16.qacc q3, %4, 0\n\tee.vst.128.ip q3, %2, 16"
               : "+&a"(p), "+&a"(w), "+&a"(out)
               : "a"(VW), "a"(8)
               : "memory");
#undef TURN_ROW
}
// p: any address. It reads up to 7 numbers more than it needs on either side; the spare dots of
// line allow for that.
inline __attribute__((always_inline)) void turnAcrossFast(const int16_t* p, const int16_t (*w)[8],
                                                          uint8_t* out) {
#define TURN_PLACE \
  "ee.ld.128.usar.ip q0, %0, 16\n\tee.ld.128.usar.ip q1, %0, -16\n\tee.vld.128.ip q2, %1, 16\n\tee.src.q q0, q0, q1\n\taddi %0, %0, 2\n\tee.vmulas.s16.qacc q0, q2\n\t"
  const uint16_t* n = turnNumbers;
  asm volatile(
      "ee.ldqa.u16.128.ip %3, 16\n\t" TURN_PLACE TURN_PLACE TURN_PLACE TURN_PLACE TURN_PLACE
      "ee.srcmb.s16.qacc q3, %4, 0\n\tee.vld.128.ip q4, %3, 0\n\tee.zero.q q5\n\tee.vmin.s16 q3, q3, q4\n\tee.vmax.s16 q3, q3, q5\n\tee.vunzip.8 q3, q5\n\tee.vst.l.64.ip q3, %2, 8"
      : "+&a"(p), "+&a"(w), "+&a"(out), "+&a"(n)
      : "a"(16)
      : "memory");
#undef TURN_PLACE
}
#endif
// Compares the vector versions with the plain ones, first with hard contrasts, then with chance numbers. It
// needs the weights and uses the rows of tiltWork, so it runs once before the first picture.
bool turnTest() {
#ifdef __XTENSA__
  TiltWork& w = tiltWork;
  uint8_t* const px = w.rows[0];
  uint32_t seed = 991;
  auto next = [&] {
    seed = 1664525 * seed + 1013904223;
    return seed >> 16;
  };
  for (int n = 0; n < 200; n++) {
    alignas(16) int16_t a[8], b[8];
    alignas(16) uint8_t c[8], d[8];
    const int p = next() & 15, x = (next() % 50) * 8, y = next() % 8;
    for (int i = 0; i < 13 * VW; i += n < 20 ? 1 : 7) px[i] = n < 20 ? ((i ^ i / VW) & 1 ? 255 : 0) : next();
    const uint8_t* r[5];
    for (int j = 0; j < 5; j++) r[j] = px + (y + j) * VW + x;
    turnDownPlain(r, w.down[p], a);
    turnDownFast(r[0], w.down[p], b);
    if (memcmp(a, b, sizeof a)) return false;
    for (int i = 0; i < VW + 32; i++)
      w.line[0][i] = n < 20 ? (i & 1 ? 5000 : -900) : (int)(next() % 6000) - 900;
    const int16_t* q = w.line[0] + next() % 400;
    turnAcrossPlain(q, w.across[p], c);
    turnAcrossFast(q, w.across[p], d);
    if (memcmp(c, d, sizeof c)) return false;
  }
#endif
  return true;
}
// Finishes the rows above row "to". It works on 4 rows at a time and in them on columns of 8 dots, so
// that what is read lies close together: the picture lies in the slow memory, and row by row the turn
// takes 28 ms. The finished rows stay in the fast memory, because the drawing only needs the 8 it is at
// and a few more.
void IRAM_ATTR __attribute__((noinline)) levelRows(int to) {
  Tilt& t = *tilt;
  TiltWork& W = tiltWork;
  const uint8_t* const from = t.of->px;
  for (; t.done < to; t.done += 4) {
    const int y0 = t.done;
    if (y0 >= 16 && !(y0 & 7)) memcpy(W.rows[0], W.rows[8], 8 * VW);
    uint8_t* out = W.rows[y0 < 8 ? y0 : 8 + (y0 & 7)];
    for (int x = 0; x < VW; x += 8) {
      int at = t.downAt + (x >> 3) * t.downX + y0 * t.downY;
      for (int k = 0; k < 4; k++, at += t.downY) {
        const int n = (at >> 16) - 1;
        const int16_t(*w)[8] = W.down[at >> 12 & 15];
        int16_t* const o = W.line[k] + 16 + x;
#ifdef __XTENSA__
        if (turnFast && n >= 0 && n + 4 < VH) {
          turnDownFast(from + n * VW + x, w, o);
          continue;
        }
#endif
        const uint8_t* r[5];
        for (int j = 0; j < 5; j++) r[j] = from + constrain(n + j, 0, VH - 1) * VW + x;
        turnDownPlain(r, w, o);
      }
    }
    for (int k = 0; k < 4; k++) {
      int16_t* const line = W.line[k] + 16;
      // Beyond either end the last dot is repeated.
      for (int i = 0; i < 16; i++) {
        line[-1 - i] = line[0];
        line[VW + i] = line[VW - 1];
      }
      int at = t.acrossAt + (y0 + k) * t.acrossY;
      for (int x = 0; x < VW; x += 8, at += t.acrossX, out += 8) {
        const int16_t* const p = line + (at >> 16) - 1;
        const int16_t(*w)[8] = W.across[at >> 12 & 15];
#ifdef __XTENSA__
        if (turnFast) {
          turnAcrossFast(p, w, out);
          continue;
        }
#endif
        turnAcrossPlain(p, w, out);
      }
    }
  }
  // As in every picture, row y lies at px + y * VW, but only the last 16 rows are there.
  tiltPic.px = W.rows[0] - max(0, t.done - 16) * VW;
}
// The picture as it is to be drawn: the camera's own if no turn is set, else the level one with all
// rows above row "to" finished. to = 0 starts a new picture: its blocks and its brightness curve are
// ready, but no rows. The rows must be asked for from top to bottom.
const CamPic* IRAM_ATTR level(const CamPic* cam, int to) {
  if (!cam || !tune.level || cam == &tiltPic) return cam;
  if (!tilt) {
    static bool tried = false;
    if (tried) return cam;
    tried = true;
    tilt = (Tilt*)heap_caps_aligned_calloc(16, 1, sizeof(Tilt), MALLOC_CAP_SPIRAM);
    if (!tilt) return cam;
    makeTilt();
    turnFast = turnTest();
  }
  Tilt& t = *tilt;
  if (t.angle != levelAngle()) {
    makeTilt();
    t.of = nullptr;
  }
  if (!to || t.of != cam || t.at != cam->at) {
    t.of = cam;
    t.at = cam->at;
    t.done = 0;
    CamPic& p = tiltPic;
    p.px = tiltWork.rows[0];
    p.blk = t.blk;
    p.history = cam->history ? t.history : nullptr;
    memcpy(p.tone, cam->tone, sizeof p.tone);
    p.gain = cam->gain;
    p.lines = cam->lines;
    p.at = cam->at;
    p.taken = cam->taken;
    p.v = {cam->v.zoom * t.more, cam->v.cx, cam->v.cy};
    const float k = 1 / t.more, c = k * cosf(t.angle), s = k * sinf(t.angle), cx = (NX - 1) / 2.0f,
                cy = (NY - 1) / 2.0f;
    // The blocks: between the 4 around each place.
    for (int y = 0; y < NY; y++) {
      int u = lroundf(65536 * (cx - c * cx + s * (y - cy))),
          v = lroundf(65536 * (cy + s * cx + c * (y - cy)));
      const int du = lroundf(65536 * c), dv = lroundf(-65536 * s);
      for (int x = 0; x < NX; x++, u += du, v += dv) {
        const int a = constrain(u, 0, (NX - 1) * 65536 - 1), b = constrain(v, 0, (NY - 1) * 65536 - 1),
                  i = a >> 16, j = b >> 16, f = a >> 8 & 255, g = b >> 8 & 255;
        const uint8_t* q = cam->blk + j * NX + i;
        t.blk[y * NX + x] =
            ((q[0] * (256 - f) + q[1] * f) * (256 - g) + (q[NX] * (256 - f) + q[NX + 1] * f) * g + 32768) >>
            16;
        if (cam->history) t.history[y * NX + x] = cam->history[(j + (g >> 7)) * NX + i + (f >> 7)];
      }
    }
  }
  // The same picture is drawn once more: from the top again.
  if (to && to <= t.done - 8) t.done = 0;
  if (to > t.done) levelRows(min((to + 7) & ~7, VH));
  return &tiltPic;
}
