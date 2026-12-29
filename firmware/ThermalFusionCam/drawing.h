// Draws the picture row by row, sends it to the screen, and lays short notices over it. loop calls
// drawFrame, sendView (reports.h) draws the same rows for the PC with renderRows, and wireless.h and
// commands.h call notice. Before the rows of a new picture prepare must have been called. Everything
// here runs in the loop task on core 1.
#pragma once

// Two strips of STRIP_ROWS rows: one is on its way to the screen while the next one is worked out.
uint16_t* strip;
uint16_t* strip2 = nullptr;

// One screen row out of a picture of blocks, with straight lines between the middles of the blocks. The
// middle of a block lies between its 2nd and 3rd dot, so a dot is 1/8, 3/8, 5/8 or 7/8 of the way from one
// middle to the next. first, last: the blocks that are wanted. The result is block value * 64 >> down.
template <class T>
inline __attribute__((always_inline)) void rowOfBlocks(const T* blocks, int y, int down, int16_t* out,
                                                       int first, int last) {
  const int n = constrain((y - 2) >> 2, 0, NY - 2), f = y < 2 ? 0 : y >= VH - 2 ? 8 : ((y - 2) & 3) * 2 + 1;
  const T *a = blocks + n * NX, *b = a + NX;
  int v = a[first] * (8 - f) + b[first] * f;
  out += first * 4;
  *out++ = v * 8 >> down;
  *out++ = v * 8 >> down;
  for (int i = first + 1; i <= last; i++) {
    const int next = a[i] * (8 - f) + b[i] * f, step = next - v;
    int at = v * 8 + step;
    for (int k = 0; k < 4; k++, at += 2 * step) *out++ = at >> down;
    v = next;
  }
  *out++ = v * 8 >> down;
  *out = v * 8 >> down;
}

// What colourNo needs for one row, filled by heatRow: slope and base of the line that fitToCamera has
// found, and the colour numbers x 16 inside (in) and outside (ex) of warm things.
int16_t slope[VW], base[VW], in[VW], ex[VW];
inline __attribute__((always_inline)) void heatRow(int y, int first, int last) {
  rowOfBlocks(fitA, y, 6, slope, first, last);
  rowOfBlocks(fitB, y, 6, base, first, last);
  rowOfBlocks(warmNo, y, 2, in, first, last);
  rowOfBlocks(coldNo, y, 2, ex, first, last);
}
// FUSION: narrows first to last to the blocks between which something is warm in this row, and one more
// on either side. False: nothing in this row is to be coloured.
inline __attribute__((always_inline)) bool warmPart(int y, int& first, int& last) {
  const int n = constrain((y - 2) >> 2, 0, NY - 2) * NX;  // as in rowOfBlocks
  auto none = [&](int x) {
    return !(warmNo[n + x] | coldNo[n + x] | warmNo[n + NX + x] | coldNo[n + NX + x]);
  };
  int a = first, b = last;
  while (a <= b && none(a)) a++;
  while (a < b && none(b)) b--;
  first = max(first, a - 1);
  last = min(last, b + 1);
  return a <= b;
}
// The colour number of a dot inside, outside, or on the border of a warm thing. heatRow must have been
// called for its row. brightness: that of the dot on the screen.
inline __attribute__((always_inline)) int colourNo(int x, int brightness) {
  const int s = ((slope[x] * brightness >> 7) + base[x]) >> 3, k = firm[s & ~255 ? (s < 0 ? 0 : 255) : s];
  return (ex[x] + ((in[x] - ex[x]) * k >> 8)) >> 4;
}

// White corners (heat is measured between them) and the cross on the place that SPOT measures, as far
// as they lie in this row.
void IRAM_ATTR drawMarks(int y, uint16_t* out) {
  auto dot = [&](int x, uint16_t col) {
    if (x >= 0 && x < VW) out[x] = col;
  };
  for (int c = 0; c < 4; c++) {
    const int sx = c & 1 ? -1 : 1, sy = c & 2 ? -1 : 1, X = c & 1 ? fieldX1 - 1 : fieldX0,
              dy = (y - (c & 2 ? fieldY1 - 1 : fieldY0)) * sy;
    if (dy < -1 || dy > 10) continue;
    if (dy == 0)
      for (int k = 0; k <= 10; k++) dot(X + k * sx, C_WHITE);
    else if (dy == -1)
      for (int k = -1; k <= 10; k++) dot(X + k * sx, C_BLACK);
    else
      dot(X, C_WHITE);
    if (dy >= 0) dot(X - sx, C_BLACK);
  }
  // The cross is about as large as the 4 x 4 heat dots that SPOT looks at.
  if (y == crossY)
    for (int x = crossX - 12; x <= crossX + 12; x++) out[x] = C_WHITE;
  else if (abs(y - crossY) <= 10)
    out[crossX] = C_WHITE;
}

// SCAN: one row of the whole screen from the blocks of the cover, with straight lines between
// their middles. The colour itself comes from table565. grey: the row's brightness, 2 dots more on
// either side. px, blur: the camera's row and its surroundings, for the edges on warm things; px
// null = no camera picture.
void IRAM_ATTR coverRow(int y, const uint8_t* grey, const uint8_t* px, const int16_t* blur, uint16_t* out) {
  // For this row: the colour number of each block, and how much of it is measured.
  static uint8_t v[NX + 2], sure[NX + 2];
  // It begins in the middle of the block to the left of the screen, 2 dots outside.
  static uint16_t whole[VW + 4];
  const int f = ((y + 2) & 3) * 64 + 32, at = ((y + 2) >> 2) * CW;
  const uint8_t *a = cover + at, *b = a + CW, *p = share + at, *q = p + CW;
  for (int i = 0; i < NX + 2; i++) {
    sure[i] = p[i] + ((q[i] - p[i]) * f >> 8);
    v[i] = !p[i] ? b[i] : !q[i] ? a[i] : a[i] + ((b[i] - a[i]) * f >> 8);
  }
  // For each of 8 dots its table, and what is added to the colour number: both hide the
  // steps between the colours.
  const uint16_t* tables[8];
  int adds[8], froms[8];
  for (int k = 0; k < 8; k++) {
    const int p = PATTERN[y & 7][(k + 6) & 7];
    tables[k] = table565 + (p >> 1) * 33 * 64;
    adds[k] = (p ^ 5) << 8;
    // The rim of what is measured is soft: not all dots end at the same share.
    froms[k] = 8 * (100 + p * 8);
  }
  uint16_t* to = whole;
  const uint8_t* g = grey - 2;
  for (int i = 0; i <= NX; i++, to += 4, g += 4) {
    // Each round draws 4 dots: the first or the second half of the 8.
    const int sl = sure[i], sm = sure[i + 1], second = (i & 1) * 4;
    const uint16_t* const* table = tables + second;
    const int *add = adds + second, *from = froms + second;
    if (!(sl | sm)) {
      for (int k = 0; k < 4; k++) to[k] = table[k][32 * 64 + (g[k] >> 2)];
      continue;
    }
    const int l = sl ? v[i] : v[i + 1], m = sm ? v[i + 1] : l, step = (m - l) * 64;
    int c = l * 256 + (m - l) * 32;
    // The usual case: measured everywhere and not warm.
    if ((sl & sm) == 255 && !(px && (l > EDGES_FROM * 8 - 8 || m > EDGES_FROM * 8 - 8))) {
      to[0] = table[0][((c + add[0]) >> 11) * 64 + (g[0] >> 2)];
      c += step;
      to[1] = table[1][((c + add[1]) >> 11) * 64 + (g[1] >> 2)];
      c += step;
      to[2] = table[2][((c + add[2]) >> 11) * 64 + (g[2] >> 2)];
      c += step;
      to[3] = table[3][((c + add[3]) >> 11) * 64 + (g[3] >> 2)];
      continue;
    }
    for (int k = 0; k < 4; k++, c += step) {
      int n = (c + add[k]) >> 11, d = g[k] >> 2;
      if (sl * 8 + (sm - sl) * (2 * k + 1) < from[k])
        n = 32;
      else if (n >= EDGES_FROM) {
        const int x = constrain(i * 4 - 2 + k, 0, VW - 1);
        d = px ? min(32 + lineMap[(px[x] * 4 - blur[x]) & 2047], 63) : 32;
      }
      to[k] = table[k][n * 64 + d];
    }
  }
  memcpy(out, whole + 2, VW * 2);
}

// A notice such as "WIFI ON" is a see-through panel over the picture, which stays visible behind it. It
// fades in and out and leaves nothing behind.
const int NOTICE_W = 320, NOTICE_H = 44, NOTICE_Y = VH - 70;
const uint32_t NOTICE_MS = 3000, NOTICE_FADE = 350;
// For each dot of the panel: how much of it is panel (upper 4 bits) and letter (lower 4 bits).
uint8_t* noticeMask = nullptr;
uint32_t noticeFrom = 0;  // when it began, 0 = none
int noticeNow = 0;        // how strong it is in the picture being drawn, of 256
void noticeStep() {       // once for each picture
  const uint32_t t = noticeFrom ? ageOf(noticeFrom) : NOTICE_MS;
  if (t >= NOTICE_MS)
    noticeFrom = noticeNow = 0;
  else
    noticeNow = min(256u, (unsigned)(min(t + 60, NOTICE_MS - t) * 256 / NOTICE_FADE));
}
void noticeRow(int y, uint16_t* out) {
  if (!noticeNow || y < NOTICE_Y || y >= NOTICE_Y + NOTICE_H) return;
  const uint8_t* mask = noticeMask + (y - NOTICE_Y) * NOTICE_W;
  out += (VW - NOTICE_W) / 2;
  for (int x = 0; x < NOTICE_W; x++) {
    if (!mask[x]) continue;
    const int panel = (mask[x] >> 4) * noticeNow, letter = (mask[x] & 15) * noticeNow;  // both 0 to 15 * 256
    // Like tinted glass: 55 % of the picture comes through the panel. The letters cover it by 82 %.
    const int keep = 256 - panel * 115 / 3840, lift = panel * 26 / 3840, white = letter * 210 / 3840;
    auto mix = [&](int c) {
      c = (c * keep >> 8) + lift;
      return c + ((255 - c) * white >> 8);
    };
    const uint16_t v = __builtin_bswap16(out[x]);  // The screen wants the two bytes the other way round.
    const int r = mix(v >> 8 & 248), g = mix(v >> 3 & 252), b = mix(v << 3 & 248);
    out[x] = __builtin_bswap16((r & 248) << 8 | (g & 252) << 3 | b >> 3);
  }
}

// Draws the rows yStart to yStart + rows - 1 into out, in the screen's format. A picture must be drawn
// from top to bottom, because level and calmPair go along with them. cam: null = no camera picture.
// heat: is there a heat picture? Every row is first drawn as if nothing were warm: grey, or in THERMAL
// the blue of the surroundings. Then the colours of the warm things are laid over it. IRAM_ATTR keeps
// the routine in the chip's own fast memory. From flash it would share the bus with the camera's
// pictures in the large memory.
void IRAM_ATTR renderRows(int yStart, int rows, const CamPic* cam, bool heat, uint16_t* out) {
  cam = level(cam, yStart + rows + 8);        // calmPair looks a few rows ahead.
  static uint8_t bright[VW], padded[VW + 4];  // brightness; the same with sharper detail
  uint8_t* const grey = padded + 2;           // coverRow looks 2 dots beyond either end.
  // Only the detail: the camera's edges on warm things in THERMAL.
  static int8_t line[VW];
  static int16_t blur[VW];  // brightness of the surroundings x 4
  // The camera's row and the next one, x 4, with quiet areas averaged.
  alignas(16) static int16_t two[2 * VW];
  // Quiet areas are only averaged on the battery. In the other modes the camera gives no more than the
  // edges, and there is no time left for it. steep[0]: the tables that noiseAt needs exist.
  const bool quiet = cam && onBattery && (mode == NIGHT || mode == FUSION) && steep[0];
  const bool scanning = mode == SCAN && heat, thermal = mode == THERMAL || mode == SCAN;
  heat = heat && mode != NIGHT;
  if (!cam) {
    memset(grey, thermal ? PLAIN : 0, VW);
    memset(bright, 0, sizeof bright);
    memset(line, 0, sizeof line);
  }
  const int from = constrain(fieldX0, 0, VW), to = constrain(fieldX1, 0, VW);
  auto lim = [](int v) __attribute__((always_inline)) { return v < 0 ? 0 : v > 255 ? 255 : v; };
  for (int y = yStart; y < yStart + rows; y++, out += VW) {
    const uint8_t* dots = PATTERN[y & 7];
    const int edge = heat && !scanning ? fadeY[y] : 0;  // SCAN draws the whole screen from its cover.
    if (cam) {
      const uint8_t *px = cam->px + y * VW, *tone = cam->tone;
      rowOfBlocks(soft, y, 8, blur, 0, NX - 1);
      auto sharpen = [&](int x, int g) __attribute__((always_inline)) {
        const int d = (g - blur[x]) & 2047, v = tone[g - noiseMap[d]];
        bright[x] = v;
        grey[x] = v + (edgeMap[d] * room[v] >> 5);
      };
      if (quiet) {
        if (!(y & 1)) calmPair(cam->px, cam->history, y, two);
        const int16_t* const now = two + (y & 1 ? VW : 0);
        for (int x = 0; x < VW; x++) sharpen(x, now[x]);
      } else {
        for (int x = 0; x < VW; x++) sharpen(x, px[x] * 4);
        if (thermal && edge)
          for (int x = from; x < to; x++) line[x] = lineMap[(px[x] * 4 - blur[x]) & 2047];
      }
    }
    if (scanning)
      coverRow(y, grey, cam ? cam->px + y * VW : nullptr, blur, out);
    else if (thermal) {
      const uint16_t* room8[8];
      for (int k = 0; k < 8; k++) room8[k] = cool565[dots[k]];
      for (int x = 0; x < VW; x++) out[x] = room8[x & 7][grey[x]];
    } else
      for (int x = 0; x < VW; x++) out[x] = gray565[grey[x] + dots[x & 7]];
    int first = field.x0, last = field.x1;
    if (edge && (thermal || warmPart(y, first, last))) {
      heatRow(y, first, last);
      for (int x = max(from, first * 4), end = min(to, last * 4 + 4); x < end; x++) {
        const int f = fadeX[x] < edge ? fadeX[x] : edge, i = colourNo(x, bright[x]), g = grey[x],
                  p = 384 + dots[x & 7];
        if (!f || (!i && !thermal)) continue;
        int red, green, blue;
        if (!thermal) {
          red = (g * mulR[i] >> 8) + addR[i];
          green = (g * mulG[i] >> 8) + addG[i];
          blue = (g * mulB[i] >> 8) + addB[i];
        } else if (const int k = asCool[i]; k == 256) {
          const int l = light[g];
          red = palR[i] * l >> 8;
          green = palG[i] * l >> 8;
          blue = palB[i] * l >> 8;
        } else {
          const int l = 256 + ((light[g] - 256) * k >> 8), e = line[x] * (256 - k) >> 8;
          red = (palR[i] * l >> 8) + e;
          green = (palG[i] * l >> 8) + e;
          blue = (palB[i] * l >> 8) + e;
        }
        // Near the edge of the field: between plain and heat.
        if (f < 255) {
          const int r0 = thermal ? coolR[g] : g, g0 = thermal ? coolG[g] : g, b0 = thermal ? coolB[g] : g;
          red = r0 + ((lim(red) - r0) * (f + 1) >> 8);
          green = g0 + ((lim(green) - g0) * (f + 1) >> 8);
          blue = b0 + ((lim(blue) - b0) * (f + 1) >> 8);
        }
        // These tables also limit the brightness to 0 to 255.
        out[x] = outR[p + red] | outG[p + green] | outB[p + blue];
      }
    }
    if (heat) drawMarks(y, out);
    noticeRow(y, out);
  }
}

// For the command "stat". calcMs: the part of drawMs that is spent on working out the rows.
uint32_t drawnFrames = 0, drawMs = 0, calcMs = 0;
// Pictures drawn without a camera or heat picture although the sensor is there.
uint32_t blankFrames = 0, coldFrames = 0;

// Draws one picture: waits for a new camera picture (at most 100 ms), takes the heat of the same
// moment, and works out each strip while the one before it is on its way to the screen.
void drawFrame() {
  if (!frozen) {                                             // HOLD: the same pictures once more.
    if (camOK) xSemaphoreTake(camTick, pdMS_TO_TICKS(100));  // A new picture, or carry on without.
    takeNewestCam();
    takeHeat(camLive() ? camDraw : nullptr);
  }
  const CamPic* cam = camLive() ? camDraw : nullptr;
  const HeatPic* heat = heatLive() ? heatDraw : nullptr;
  drawnCam = cam;
  drawnHeat = heat;
  if (camOK && camFrames && !cam && !frozen) blankFrames++;
  if (thOK && thFrames && !heat && !frozen) coldFrames++;
  prepare(cam, heat);
  noticeStep();
  const uint32_t t0 = micros();
  uint32_t calcUs = 0;
  tft.startWrite();
  for (int y = 0; y < VH; y += STRIP_ROWS) {
    uint16_t* to = (y / STRIP_ROWS) & 1 ? strip2 : strip;
    const uint32_t r0 = micros();
    renderRows(y, STRIP_ROWS, cam, heat, to);
    calcUs += micros() - r0;
    // This waits for the strip before, not for this one.
    tft.pushImageDMA(VX, VY + y, VW, STRIP_ROWS, (lgfx::swap565_t*)to);
  }
  tft.waitDMA();
  tft.endWrite();
  drawMs = (micros() - t0) / 1000;
  calcMs = calcUs / 1000;
  drawnFrames++;
}

// Puts a short text over the picture for 3 seconds. The letters are drawn at twice their size and then
// made smaller, so that their edges are smooth.
void notice(const char* text) {
  if (!noticeMask) noticeMask = (uint8_t*)large(NOTICE_W * NOTICE_H);
  LGFX_Sprite big;
  big.setPsram(true);
  big.setColorDepth(8);
  if (!noticeMask || !big.createSprite(NOTICE_W * 2, NOTICE_H * 2)) return;
  big.fillScreen(0);
  big.setFont(&fonts::DejaVu56);
  big.setTextDatum(lgfx::textdatum_t::middle_center);
  big.setTextColor(0xFFFFFFu);
  big.drawString(text, NOTICE_W, NOTICE_H + 2);
  const uint8_t* p = (const uint8_t*)big.getBuffer();
  // A panel with round corners.
  const float half = min(big.textWidth(text) / 4.0f + 20, NOTICE_W / 2.0f) - 14, round = 14;
  for (int y = 0; y < NOTICE_H; y++)
    for (int x = 0; x < NOTICE_W; x++) {
      const uint8_t* q = p + (y * NOTICE_W * 2 + x) * 2;
      const int lit = (q[0] > 127) + (q[1] > 127) + (q[NOTICE_W * 2] > 127) + (q[NOTICE_W * 2 + 1] > 127);
      const float dx = max(fabsf(x + 0.5f - NOTICE_W / 2) - half, 0.0f),
                  dy = max(fabsf(y + 0.5f - NOTICE_H / 2) - (NOTICE_H / 2 - round), 0.0f);
      noticeMask[y * NOTICE_W + x] =
          (int)(15 * constrain(round + 0.5f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f) + 0.5f) << 4 |
          lit * 15 / 4;
    }
  noticeFrom = max(1UL, millis());
}
