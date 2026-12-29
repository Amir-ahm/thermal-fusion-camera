// The camera task. It takes every picture from the camera library, mends it if it came shifted, works out
// exposure and amplification for the next ones, removes noise and lines, and leaves a finished picture
// (CamPic) for the drawing side. It runs on processor core 0; loop() with the drawing runs on core 1.
//
// The parts, in the order in which a picture passes them (cameraTask): takenWith and fixShifted,
// LightMeter (has a lamp been switched?), watchLight (the next setting), calmCamera (noise, lines,
// brightness curve; on battery power with the help of motion.h).
//
// Called from outside: startCameraTask (setup), takeNewestCam (drawing and reports), stopCameraClock
// (empty battery).
#pragma once

// --- Has a lamp been switched? ---
// If it was a lamp, three quarters of all places (32 x 32 dots) are suddenly brighter, or darker. A hand
// that waves in front of the lens, or somebody who walks by, changes only some of them. The mean of the
// whole picture could not tell the two apart, and the room would get brighter and darker with every wave.
// All this is measured in the picture as it came: the filters further down would take new light for a
// fault in every row.
struct LightMeter {
  static const int ACROSS = 11, DOWN = 8, PLACES = ACROSS * DOWN;
  uint16_t ref[PLACES];  // how bright the places were in the last picture, x 16
  // mean: of all dots. level: of the middle half of the places, so a few very bright or dark ones don't
  // move it. fast: for so many pictures the light control may still take large steps. held: so many
  // pictures in a row have been left out.
  int mean, level, fast, held;
  // How much more light there is than in the average over time, because of our own new setting or a lamp
  // that is still getting brighter.
  float ratio = 1;
  float grown = 1;  // change of the light over several pictures, added up
  // changed: a new average is needed. lamp: a lamp has been switched, and no picture in the new light has
  // been shown yet. up, down: much too bright or too dark for the present setting. black, white: one end
  // of the picture is black; more than half of it is white.
  bool changed, lamp, up, down, black, white;
  bool coming = false;  // our last setting is not in the pictures yet

  // Judges one picture. fresh: there is none before it. k: how many times as much light its setting gives
  // as that of the last picture. Returns true if this picture has to be left out.
  bool read(const uint8_t* in, bool fresh, float k) {
    uint16_t now[PLACES] = {};
    int sum = 0, bright = 0, burnt = 0, n = 0;
    for (int y = 0; y < DOWN * 4; y++)
      for (int x = 0; x < ACROSS * 4; x++, n++) {
        const int v = in[(20 + y * 8) * VW + 25 + x * 8];
        now[(y >> 2) * ACROSS + (x >> 2)] += v;
        sum += v;
        bright += v >= 122;
        burnt += v >= 250;
      }
    mean = (sum + n / 2) / n;
    // [0] = all places, [1] = the two top rows of them, [2] = the two bottom rows. more, less: clearly
    // brighter or darker. known: can be compared. brighter, darker: also by a little.
    int more[4] = {}, less[4] = {}, known = 0, brighter = 0, darker = 0;
    float times[PLACES];  // how many times as much light as in the last picture
    for (int i = 0; i < PLACES; i++) {
      // It was white: nobody knows how bright.
      if (ref[i] >= 240 * 16 && (k != 1 || now[i] >= 240 * 16)) continue;
      float was = ref[i] / 16.0f;
      // What it would have been with the new setting, through the chip's brightness curve. 2.6 is black
      // in front of that curve.
      if (k != 1) {
        was = through(CURVE_IN, CURVE_OUT, 2.6f + (through(CURVE_OUT, CURVE_IN, was, 2) - 2.6f) * k, 0.5f);
        ref[i] = 16 * constrain(was, 0.0f, 255.0f);
      }
      const int end = i < 2 * ACROSS ? 1 : i >= PLACES - 2 * ACROSS ? 2 : 3;
      const bool a = now[i] > 16 * (was * 1.35f + 8), b = now[i] < 16 * (was * 0.7f - 4);
      const float r = times[known++] = max(through(CURVE_OUT, CURVE_IN, now[i] / 16.0f, 2) - 2.6f, 0.2f) /
                                       max(through(CURVE_OUT, CURVE_IN, was, 2) - 2.6f, 0.2f);
      brighter += r > 1.05f;
      darker += r < 0.95f;
      more[0] += a;
      more[end] += a;
      less[0] += b;
      less[end] += b;
    }
    // Many lamps fade in over half a second, by 10 to 60 % a picture. all: so many times as much light
    // has the whole picture. grown: the same over several pictures.
    float all = 1;
    if (!fresh && known >= PLACES / 4 && max(brighter, darker) * 4 >= known * 3) {
      std::nth_element(times, times + known / 2, times + known);
      all = times[known / 2];
      if (fabsf(all - 1) < 0.05f) all = 1;
    }
    const bool much = fabsf(all - 1) >= 0.1f, again = much && grown != 1 && (all > 1) == (grown > 1);
    grown = again ? grown * all : much ? all : 1;
    const bool enough = !fresh && known >= PLACES / 4;
    // creeping: a lamp that fades in or out. No picture has to be left out for it.
    const bool on = enough && more[0] * 4 >= known * 3, off = enough && less[0] * 4 >= known * 3,
               creeping = again && (grown > 1.7f || grown < 0.6f);
    if (on || off || creeping) grown = 1;
    // The lamp can switch while the rows are being read. Then one end of the picture is in the new light
    // and the other still in the old: look at one more picture before judging.
    const int side = 2 * ACROSS * 3 / 4;
    const bool half = !fresh && !on && !off && !held &&
                      ((more[1] >= side && more[2] < 5) || (more[2] >= side && more[1] < 5) ||
                       (less[1] >= side && less[2] < 5) || (less[2] >= side && less[1] < 5));
    if (!half) memcpy(ref, now, sizeof ref);
    // Once it is a lamp, the average goes along with what follows. Not at other times: the camera could
    // have been turned to something brighter.
    const bool fading = fast && all != 1 && !on && !off && !half && !creeping;
    if (fading) ratio *= all;
    int top = 0, bottom = 0;
    for (int i = 0; i < ACROSS; i++) {
      top += now[i];
      bottom += now[PLACES - 1 - i];
    }
    black = min(top, bottom) < 21 * 16 * ACROSS;
    white = burnt > n / 2;
    std::sort(now, now + PLACES);
    level = 0;
    for (int i = PLACES / 4; i < PLACES * 3 / 4; i++) level += now[i];
    level /= PLACES / 2 * 16;
    if (fresh) {
      fast = held = 0;
      lamp = false;
      ratio = 1;
    }
    lamp = lamp || on || off || creeping;
    // Also after a large step of our own, because what was white before it cannot be converted.
    changed = lamp || (fast && (k < 0.75f || k > 1.3f));
    up = on && mean >= 65 && bright > n / 8;
    down = off && ((camGain <= 5 && mean < 55) || (mean < 22 && bright * 250 < n));
    // Too bright: one more picture is left out, then the brightness curve can manage until the new
    // setting arrives. Too dark: there is nothing to be seen, so wait for the new setting.
    const bool wait = up || down || half ||
                      (lamp && ((held == 1 && mean > 130) || (held && held < 4 && mean < 22 && coming)));
    fast = lamp || fading ? 6 : max(fast - 1, 0);
    // The motion filter may have left out the one before.
    held = wait ? held + (held || !camAside ? 1 : 2) : 0;
    if (!wait) lamp = false;
    ratio *= k;
    return wait;
  }

  // For a small step of our own: converts the average over time to the new brightness instead of
  // beginning a new one. Its fractions, the movement and the ages of the blocks stay as they are.
  void adjust(bool battery) const {
    int16_t by[256];
    for (int i = 0; i < 256; i++) {
      const float n = through(CURVE_OUT, CURVE_IN, i, 2);
      const float v = through(CURVE_IN, CURVE_OUT, 2.6f + (n - 2.6f) * ratio, 0.5f);
      by[i] = lroundf(16 * (constrain(v, 0.0f, 255.0f) - i));
    }
    for (int i = 0; i < VW * VH; i++) camCalm[i] += by[constrain(camCalm[i] >> 4, 0, 255)];
    if (battery)
      for (auto& v : handAt->was) v += by[constrain(v >> 2, 0, 255)] >> 2;
  }

  // For the time after a lamp, while the chip changes its exposure in steps: keeps the room at its usual
  // grey. It moves only the middle of the brightness curve, black and white stay where they are, and it
  // lets go a little with every picture.
  void match(const uint16_t* hist, uint8_t* tone) const {
    int sum = 0, room = 0;
    auto middle = [](int v) { return min(64, min(v - 8, 247 - v)); };
    for (int i = 0; i < 256; i++) {
      const int v = tone[i * 4];
      sum += hist[i] * (113 - v);
      room += hist[i] * middle(v);
    }
    const int by = constrain(sum * 64 / max(room, 1), -(mean > 190 ? 8 : 4) * fast, 4 * fast);
    for (int i = 0; i < 1024; i++) tone[i] += by * middle(tone[i]) / 64;
  }
} meter;

// --- Noise and lines ---
// Makes a finished picture (p) from the picture as it came (in). fresh: there is none before it.
//
// On battery power the average over time moves along with the camera (motion.h). Without it the average
// stands still: every dot is averaged, except where something moves. There two dots are judged together,
// by the change of the pairs on either side, here and one row up, because a dot that jumps alone is
// noise.
//
// In both cases this function also learns the lines of the columns and makes the blocks of 4 x 4 dots and
// the brightness curve.
void IRAM_ATTR calmCamera(const uint8_t* in, CamPic* p, bool fresh) {
  static uint16_t follow[256];  // mean change x 4 -> how much of it is taken over, of 256
  // What a change counts at every brightness, of 1024: noise is stronger in the dark. full: it counts as
  // it is, where lines of the scene move.
  static uint16_t counts[256], full[256];
  static int madeFor = -1, T = 0;
  static bool madeOn = false;
  if (!steep[0]) makeSteep();
  if (!shareOf[1])
    for (int i = 1; i < 32; i++) shareOf[i] = 256 / i;
  // The more the chip amplifies, the larger is the noise that must not count as movement: 1.6 steps at
  // 3 times, 4.2 at 15 times. T: a change of a dot, x 16, that is more than noise.
  if (madeFor != camGain || madeOn != onBattery) {
    madeFor = camGain;
    madeOn = onBattery;
    const float noise = 0.9f + 0.22f * madeFor;
    for (int i = 0; i < 256; i++)
      follow[i] = 32 + 224 * constrain((i / 4.0f - 1.65f * noise) / (1.45f * noise), 0.0f, 1.0f);
    T = 35 * noise;
    for (int i = 0; i < 256; i++) {
      counts[i] = madeOn ? lroundf(1024 * noise / noiseAt(i, madeFor)) : 1024;
      full[i] = 1024;
    }
  }
  if (!madeOn) findLines(in, T, fresh);
  // A dot x 16, without the fault of its row.
  auto unlined = [&](int v, int off) __attribute__((always_inline)) {
    return (v << 4) - (off * steep[v] >> 5);
  };
  static uint16_t sum[NX];
  static uint16_t hist[256];
  // For every column: how much more often it is brighter than its neighbours than darker.
  static int16_t vote[VW];
  static Two* const two = (Two*)large((VW / 2 + 1) * sizeof(Two));  // used without battery power only
  // For how many pictures a row has stood still; for how many nearly nothing has moved in it.
  static uint8_t still[VH], quiet[VH];
  memset(hist, 0, sizeof hist);
  memset(vote, 0, sizeof vote);
  int moving = 0;  // pairs of dots that follow by more than half
  const int w = VW, h = VH, hx = w / 16, hy = h / 16;
  static int gainWas = 0;
  // When light comes on, the lines shrink with the amplification. Not the other way round: what has been
  // learnt in good light is hardly the lines.
  if (gainWas && camGain < gainWas) {
    const float k = powf((float)camGain / gainWas, 0.7f);
    for (int x = 0; x < w; x++) columnOff[x] *= k;
    stripesNow *= k;
  }
  // When it gets dark at once, the pattern is as strong as the amplification says. (It is measured at
  // 16 times.)
  if (madeOn && meter.changed && camGain > gainWas) stripesNow = camGain / 16.0f;
  static bool batteryWas = false;
  // New light in the room needs a new average. A small step of the camera needs only the old average in
  // the new brightness.
  const bool start = fresh || madeOn != batteryWas || meter.changed;
  const float by = start ? 1 : meter.ratio;
  if (by != 1) meter.adjust(madeOn);
  meter.ratio = 1;
  batteryWas = madeOn;
  gainWas = camGain;
  for (int x = 0; x < w / 2; x++) {
    two[x].off0 = (columnOff[2 * x] >> 12) - 8 + 2048;
    two[x].off1 = (columnOff[2 * x + 1] >> 12) - 8 + 2048;
    two[x].above = 0;
  }
  int16_t* st = camCalm;
  uint8_t* out = p->px;
  memset(sum, 0, sizeof sum);
  int base = 0;              // what the rows above have in common (x 16)
  int whole = 0, bands = 0;  // how the picture as a whole has changed (x 16); strength of broad bands
  static const uint8_t* last = nullptr;
  Motion& motion = *hand;
  if (madeOn) startHand(motion, in, start ? nullptr : last, p);
  last = p->blk;
  if (fresh || madeOn || start) {
    memset(still, 0, sizeof still);
    memset(quiet, 0, sizeof quiet);
  } else {
    // How one row has changed as a whole. Real changes count only as T.
    auto middle = [&](int y, int step) {
      int m = 0;
      for (int k = 0; k < 4; k++) {
        int s = 0;
        for (int j = 0; j < 10; j++) {
          const int line = rowOff[y] * RIM[j] >> 7;
          for (int x = j * 40; x < j * 40 + 40; x += step) {
            const int d = unlined(in[y * w + x], line) - st[y * w + x] - m;
            s += d < -T ? -T : d > T ? T : d;
          }
        }
        m += s / (w / step);
      }
      return m;
    };
    int first[8], all[19];
    for (int y = 0; y < 8; y++) first[y] = middle(y, 4);
    for (int i = 0; i < 19; i++) all[i] = middle(4 + i * 16, 8);
    std::sort(first, first + 8);
    std::sort(all, all + 19);
    base = first[3];
    whole = all[9];
  }
  // Without battery power: row by row, against an average that stands still.
  if (!madeOn)
    for (int y = 0; y < h; y++, in += w, st += w, out += w) {
      if (start)
        for (int x = 0; x < w; x++) {
          st[x] = unlined(in[x], rowOff[y] * RIM[x / 40] >> 7);
          out[x] = shown(st[x] - (x & 1 ? two[x / 2].off1 : two[x / 2].off0));
        }
      else {
        const int all = rowChange(in, st, two, rowOff[y], base - T, base + T);
        int e = (all - w * base) / w;
        if (abs(e) > T / 3) e = largeWander(two, base, T, e);
        int mid = base;
        // A row that has changed as a whole by more than T has no fault: lines of the scene are moving up
        // or down, for example a blind that swings. Their change counts in full, otherwise they would
        // follow half a second late and with a third less contrast.
        const uint16_t* worth = abs(e) > T ? full : counts;
        // More than 12 steps: that is the scene.
        if (abs(e) > 192) {
          mid = base += e;
          e = 0;
        } else
          base += e / 8;
        // Broad bands, too, up to 3 steps and whatever makes them (lamps in bright light, an unclean
        // supply): a row in which nothing moves may only change as the whole picture does.
        if (quiet[y] > 16 && abs(mid - whole) <= 48) {
          e += mid - whole;
          bands += abs(mid - whole);
        }
        // The longer a row has stood still, the more of it is taken out. All of it at once would keep the
        // fault of the first picture for ever.
        const int cut = still[y] <= 16 ? 0 : e - e * 16 / still[y];
        const int moved = rowFollow(in, st, out, two, worth, follow, e, cut);
        moving += moved;
        still[y] = moved * 20 > w * 3 ? 0 : still[y] < 255 ? still[y] + 1 : 255;
        quiet[y] = moved > 22 ? 0 : quiet[y] < 255 ? quiet[y] + 1 : 255;
      }
      for (int b = 0; b < NX; b++) {
        const uint8_t* q = out + b * 4;
        sum[b] += q[0] + q[1] + q[2] + q[3];
      }
      if ((y & 3) == 3) {
        uint8_t* l = p->blk + (y >> 2) * NX;
        for (int b = 0; b < NX; b++) {
          l[b] = (sum[b] + 8) >> 4;
          sum[b] = 0;
        }
      }
      if ((y & 3) == 0 && y >= hy && y < h - hy)
        for (int x = hx; x < w - hx; x += 4) hist[out[x]]++;
      // Every 4th row votes: is this column brighter than its neighbours?
      if ((y & 3) == 1) {
        int near = 0;
        for (int x = 0; x < 17; x++) near += out[x];
        for (int x = 0; x < w; x++) {
          const int d = out[x] * 17 - near;
          if (abs(d) < 20 * 17) vote[x] += (d > 0) - (d < 0);  // strong edges don't count
          if (x >= 8 && x < w - 9) near += out[x + 9] - out[x - 8];
        }
      }
    }
  else {
    // On battery power, in stripes of 8 rows. Their order is chosen so that no row of the average is
    // overwritten before it has been read.
    const int step = motion.dy < 0 ? -1 : 1;
    for (int k = 0; k < h; k += 8) {
      const int y = step > 0 ? k : h - k - 1;
      moving += handStripe(motion, in, y, step, out + (y & ~7) * w, p->blk, counts);
    }
    for (int y = (hy + 3) & ~3; y < h - hy; y += 4) {
      const uint8_t* o = out + y * w;
      for (int x = hx; x < w - hx; x += 4) hist[o[x]]++;
    }
    alignas(16) static uint8_t col[VW];
    // How much each column stands out from its 16 neighbours, added up over all rows looked at, x 17.
    static int32_t beside[VW];
    memset(beside, 0, sizeof beside);
    int looked = 0;
    // Is this column brighter than its neighbours? Here the picture as it came is asked, less the known
    // lines.
    for (int y = 1; y < h; y += 8) {
      const uint8_t* q = in + y * w;
      for (int x = 0; x < w; x++) col[x] = shown(q[x] * 16 - motion.off[x] - 2040);
      int near = 0;
      for (int x = 0; x < 17; x++) near += col[x];
      for (int x = 0; x < w; x++) {
        const int d = col[x] * 17 - near;
        if (abs(d) < 20 * 17) vote[x] += (d > 0) - (d < 0);
        if (x >= 8 && x < w - 9) near += col[x + 9] - col[x - 8];
        beside[x] += d < -340 ? -340 : d > 340 ? 340 : d;
      }
      looked++;
    }
    float with = 0, all = 0;  // how much of the pattern (stripes) is still in the picture?
    for (int x = 0; x < w; x++) {
      with += (float)beside[x] * stripesFine[x];
      all += (float)stripesFine[x] * stripesFine[x];
    }
    if (all > 0) stripesNow = constrain(stripesNow + 0.35f * with * 256 / (17 * looked * all), 0.0f, 8.0f);
  }
  if (madeOn) finishHand(motion, p->blk);
  // In good light a picture that fits nowhere is shown all the same, as it came. When the camera is
  // shaken, every 4th or 5th picture is like that, and without them the screen would stand still and
  // jump. In the dark such a picture is only noise, so the one before stays.
  camAside = madeOn && motion.aside && camGain > 6;
  // 1.25 x the mean of the sizes is the usual spread.
  camBands = camBands + (bands * 1.25f / 16 / h - camBands) * 0.1f;
  // The lines grow with the chip's amplification: 2 to 14 steps at most.
  const int32_t most = 65536 + camGain * 55000;
  // The lines of the columns are learnt quickly during the first 28 pictures at one amplification, and
  // whenever the camera turns: then the lines stay in place and the scene does not. While everything
  // stands still it goes 64 times slower. Otherwise a post or a door frame would be learnt as a line and
  // fade away.
  static int learntAt = 0, learnt = 0;
  if (fresh || abs(camGain - learntAt) * 4 > learntAt) {
    learntAt = camGain;
    learnt = 0;
  }
  const int slower = learnt < 28 || moving > VW * VH / 2 / 25 || (madeOn && fabsf(motion.x) > 0.5f) ? 0 : 6;
  if (learnt < 28) learnt++;
  for (int x = 0; x < w; x++)
    columnOff[x] += (vote[x] * (learnt < 5 ? 2048 : madeOn ? 2048 : 512) - (columnOff[x] >> 8)) >> slower;
  // What a column has in common with its 16 neighbours belongs to the scene. An 8th of that is taken back
  // with every picture, or a dark band would grow above and below a bright face.
  static int32_t around[VW];
  int32_t run = 0;
  for (int x = 0; x < 17; x++) run += columnOff[x];
  for (int x = 0; x < w; x++) {
    around[x] = run / 17;
    if (x >= 8 && x < w - 9) run += columnOff[x + 9] - columnOff[x - 8];
  }
  for (int x = 0; x < w; x++)
    columnOff[x] = constrain(columnOff[x] - (around[x] >> (3 + slower)), -most, most);
  int n = 0, total = 0;
  for (int i = 0; i < 256; i++) {
    n += hist[i];
    total += hist[i] * i;
  }
  camMean = n ? total / n : 0;
  int half = 0, burnt = 0;
  for (int i = 122; i < 256; i++) {
    half += hist[i];
    if (i >= 250) burnt += hist[i];
  }
  camHalf = n ? half * 1000 / n : 0;
  camBurnt = n ? burnt * 1000 / n : 0;
  // The first picture of a new average still contains all the noise. calmPair (quiet_areas.h) takes most
  // of it out on the screen, so this one measurement must not push black up for seconds.
  if (madeOn && meter.fast && camGain > 6) grain = min(grain, 1.2f);
  const bool lit = meter.fast && camMean >= 65;
  makeTone(hist, p->tone, start || lit || by != 1);
  if (lit) meter.match(hist, p->tone);
  p->v = camView;
  p->gain = camGain;
}

// --- Exposure and amplification ---
// What was this picture taken with? The registers are ahead of the pictures: a new amplification is in
// every picture whose first row is read after the write, a new exposure in the one after that. taken:
// when its first row was read. Returns how many times as much light this setting gives as that of the
// last picture.
float takenWith(uint32_t taken, bool fresh) {
  const int before = fresh ? 0 : gainNow * camLines;
  if (fresh || (int32_t)(taken - gainAt) > 0) gainNow = lightGain;
  if (fresh || (int32_t)(taken - rowsAt) >= 0) camLines = exposed();
  camGain = gainNow / 16;
  meter.coming = gainNow != lightGain || camLines != exposed();
  return before ? (float)(gainNow * camLines) / before : 1;
}

// Decides about the next setting. The chip's own control is not used, because it is content anywhere
// between a brightness of 54 and 127 and hunts for a second after every change. Here a lamp is answered
// at once, in one step, and so is the start. Everything else goes slowly, in steps nobody sees.
void watchLight(bool fresh) {
  // Pictures in a row: dark = too dark at full amplification, light = bright enough for full speed,
  // beside = outside the wanted zone. since: pictures since the start. safe: seconds in a row without
  // anything bright. white: pictures with burnt places in this second.
  static int dark = 0, light = 0, safe = 0, beside = 0, white = 0, since = 0;
  static uint32_t at = 0;
  sensor_t* s = esp_camera_sensor_get();
  if (!s) return;
  white += camBurnt > 8;
  if (ageOf(at) >= 1000) {
    at = millis();
    TaskHandle_t lib = xTaskGetHandle("cam_task");
    camLibStack = lib ? uxTaskGetStackHighWaterMark(lib) : 0;
    // Something close to the night lights, for example a face: if 0.8 % of the picture is white in
    // 4 pictures of the last second, the limit for the amplification is halved. After five safe seconds
    // twice as much is allowed again.
    safe = camHalf < 4 ? safe + 1 : 0;
    if (white >= 4 && camGain > 4 && camMost > 62) {
      camMost /= 2;
      safe = 0;
    } else if (safe >= 5 && camMost < 248) {
      camMost *= 2;
      safe = 0;
    }
    white = 0;
  }
  since = fresh ? 0 : min(since + 1, 100);
  if (fresh) {
    dark = light = beside = 0;
    meter.fast = 6;
  }
  if (meter.coming) return;  // the last setting is still on its way
  // SCAN needs every picture and never goes to half speed.
  const int mean = meter.mean, level = meter.level, most = mode == SCAN ? 0 : 1;
  // Half speed only if full amplification is still too dark. The way back begins at 7 times, because that
  // is about 15 times at full speed.
  dark = camGain >= 14 && mean < 24 ? dark + 1 : 0;
  light = camGain <= 7 || mean > 80 ? light + 1 : 0;
  // At the start: learn in the right light behind the start screen.
  const int need = camSlow ? 16 : since < 12 ? 2 : 20;
  const int slow = meter.up                         ? 0
                   : camSlow > most                 ? most
                   : dark >= need && camSlow < most ? camSlow + 1
                   : light >= 12 && camSlow         ? camSlow - 1
                                                    : (int)camSlow;
  const bool speed = slow != camSlow, sudden = fresh || meter.fast;
  // The lamp switched while this picture was being read, so its brightness says nothing yet.
  if (!speed && ((meter.up && mean < 115) || (meter.down && mean > 26 && !meter.black))) return;
  if (meter.down && mean < 22) camMost = 248;
  if (!speed && sudden && mean >= 50 && mean <= 76 && gainNow <= camMost) return;
  // No lamp: only after half a second outside the wide zone (44 to 92), then step by step into the narrow
  // one (54 to 72).
  if (!speed && !sudden) {
    if (level >= (beside > 6 ? 54 : 44) && level <= (beside > 6 ? 72 : 92) && gainNow <= camMost) {
      beside = 0;
      return;
    }
    if (beside < 7 && ++beside < 7) return;
  }
  // How much more or less light is needed for a brightness of 62? This goes back through the chip's
  // curve, which leaves black (9) where it is.
  const float seen = through(CURVE_OUT, CURVE_IN, sudden ? mean : level, 2) - 2.6f;
  float by = sudden && mean >= 50 && mean <= 76
                 ? 1.0f
                 : (through(CURVE_OUT, CURVE_IN, 62, 2) - 2.6f) / max(seen, 0.25f);
  if (meter.down && meter.black) by = 16;  // one end is already black, the rest still in the old light
  // All white tells only that it is at least about 13 times too much. So take off four stops, five coming
  // from the dark, and measure again.
  if (mean > 220 && meter.white)
    by = gainNow > 124 ? 1.0f / 32 : 1.0f / 16;
  else if (!sudden && !speed)
    by = by < 0.7f || by > 1.4f ? constrain(by, 0.75f, 1.33f) : constrain(by, 0.89f, 1.12f);
  if (!sudden && !speed && gainNow > camMost) by = min(by, 0.89f);  // above the limit it always goes down
  const float want = by * gainNow * camLines;
  if (speed) {
    camSlow = slow;
    dark = light = 0;
    if (!setLight(s)) {
      camApply = true;
      return;
    }
  }
  // If at all possible, keep six whole lamp beats and change only the amplification. At a bright window
  // the exposure gets shorter by whole beats, down to one. Only then are single rows used, which can show
  // bands in lamp light. (15, not 16: rather 2 beats at 1 time than 1 beat at 1.94 times.)
  const int beats = (int)(want / (15 * BEAT));
  const int rows = slow    ? fullLight()
                   : beats ? min(fullLight(), beats * BEAT)
                           : max(1, (int)lroundf(want / 16));
  const int total = slow ? rows + moreRows() : rows;
  // Step size of the register at this amplification.
  const int unit = want >= 128 * total ? 8 : want >= 64 * total ? 4 : want >= 32 * total ? 2 : 1;
  // A lower limit is reached in steps, too.
  const int limit = sudden || speed ? camMost : max(camMost, (int)(gainNow * 0.89f));
  const int next = constrain((int)lroundf(want / (total * unit)) * unit, 16, limit);
  if (!speed && rows == lightRows && next == gainNow) return;
  if ((rows != lightRows && !putRows(s, rows)) || (next != gainNow && !putGain(s, next))) {
    camApply = true;
    return;
  }
  lightRows = rows;
  lightGain = next;
  gainAt = millis();
  // Taking added rows away works at once. Adding them, or a new exposure, needs one more read-out.
  rowsAt = gainAt + (speed && total < camLines && rows == fullLight() ? 0 : 65);
}

// Without its clock the camera stops sending and needs hardly any power.
void stopCameraClock() {
  gpio_set_level((gpio_num_t)CAM_XCLK, 0);
  esp_rom_gpio_connect_out_signal(CAM_XCLK, SIG_GPIO_OUT_IDX, false, false);
}

// --- Shifted pictures ---
volatile uint32_t camShifted = 0;

// Now and then the camera library starts a picture one buffer too early: 40 old rows on top, everything
// else 40 rows too low. It has the right size, and there is no message; on the screen it is a jump. It is
// always the one after a damaged picture, and of those the library tells (brokenAt).
//
// Such a picture fits the average when it is moved up by 40 rows, and its top fits the old bottom. Then
// it is moved back here. The last 40 rows, which never arrived, are taken from the average.
//
// p: the picture, corrected in place. after: the one before was damaged. Returns false if the picture has
// to be left out: it follows a damaged one, and because the camera is being swung nothing fits the
// average, so it cannot be seen whether it is shifted.
bool fixShifted(uint8_t* p, bool fresh, bool after) {
  static uint8_t end[16];  // 16 dots of the last rows of the picture before, as they came
  int here = 0, moved = 0, top = 0, n = 0, nt = 0, low = 255, high = 0;
  bool same = true;  // the old rows on top are these, byte for byte
  for (int i = 0; i < 16; i++) {
    const uint8_t v = p[i * 423 + 11];
    same = same && v == end[i];
    low = min(low, (int)v);
    high = max(high, (int)v);
    end[i] = p[280 * 400 + i * 423 + 11];
  }
  same = same && high - low >= 8;  // in a black or white area nothing can be told apart
  if (fresh) return !after;
  for (int y = 44; y < 296; y += 10)
    for (int x = 3; x < 400; x += 6, n++) {
      here += abs((int)p[y * 400 + x] - (camCalm[y * 400 + x] >> 4));
      moved += abs((int)p[y * 400 + x] - (camCalm[(y - 40) * 400 + x] >> 4));
    }
  if (!same && here < 3 * n) return true;        // fits where it is
  if (!same && moved * 2 > here) return !after;  // fits nowhere: real movement
  for (int y = 1; y < 16; y += 3)
    for (int x = 3; x < 400; x += 6, nt++)
      top += abs((int)p[y * 400 + x] - (camCalm[(280 + y) * 400 + x] >> 4));
  if (!same && top / nt > here / n / 2 + 4) return !after;
  memmove(p, p + 40 * 400, 256 * 400);
  for (int i = 256 * 400; i < 296 * 400; i++) p[i] = max(camCalm[i], (int16_t)0) >> 4;
  camShifted = camShifted + 1;
  return true;
}

// --- The task ---
// The camera task, on core 0 with priority 1. After the start nobody else talks to the camera.
void cameraTask(void*) {
  bool fresh = true;
  // Pictures to leave out after a start or a change: they still show a mix.
  int skip = 3;
  // Not found at start-up: goes on looking, for example until the cable sits right.
  while (!camOK) {
    if (initCamera())
      camOK = camCame = true;
    else
      vTaskDelay(pdMS_TO_TICKS(3000));
  }
  for (;;) {
    // The idle task of this core must get a turn, or the watchdog restarts the board after 5 seconds.
    // With Wi-Fi on, cleaning a picture takes longer than the next one needs to arrive, so
    // esp_camera_fb_get never waits and does not give it that turn.
    vTaskDelay(1);
    camera_fb_t* fb = esp_camera_fb_get();
    // The camera has stopped: start it again, every 3 s until it answers.
    if (!fb) {
      for (;;) {
        esp_camera_deinit();
        camRestarts = camRestarts + 1;
        if (initCamera()) break;
        vTaskDelay(pdMS_TO_TICKS(3000));
      }
      fresh = true;
      skip = 3;
      continue;
    }
    // The settings have changed.
    if (camApply) {
      camApply = false;
      esp_camera_fb_return(fb);
      sensor_t* c = esp_camera_sensor_get();
      if (c && !setView(c)) camApply = true;  // not taken: again with the next picture
      fresh = true;
      skip = 3;
      continue;
    }
    if (stripesAsk > 0) {
      esp_camera_fb_return(fb);
      if (sensor_t* c = esp_camera_sensor_get())
        measureStripes(c);
      else
        stripesAsk = -1;
      fresh = true;
      skip = 4;
      continue;
    }
    if (skip) {
      skip--;
      esp_camera_fb_return(fb);
      continue;
    }
    if (fb->len >= (size_t)(VW * VH)) {
      const uint32_t t0 = micros();
      const uint32_t taken = fb->timestamp.tv_sec * 1000 + fb->timestamp.tv_usec / 1000;
      // A picture that is left out must not take a change of the light with it.
      static float gone = 1;
      const float k = gone * takenWith(taken, fresh);
      const bool good = fixShifted(fb->buf, fresh, taken - brokenAt < 3);
      gone = good ? 1 : k;
      if (!good) {
        esp_camera_fb_return(fb);
        continue;
      }
      const bool wait = meter.read(fb->buf, fresh, k);
      watchLight(fresh);
      handMemory();
      if (!wait) calmCamera(fb->buf, camFill, fresh);
      camCalcUs = micros() - t0;
      if (!wait && !camAside) {
        camFill->at = max(1UL, millis());  // not 0, which means never
        // When the first row is read; in a room that is about the middle of the exposure.
        camFill->taken = taken;
        camFill->lines = camLines;
        fresh = false;
        portENTER_CRITICAL(&camLock);
        CamPic* t = camFill;
        camFill = camReady;
        camReady = t;
        camNew = true;
        camFrames = camFrames + 1;
        portEXIT_CRITICAL(&camLock);
        xSemaphoreGive(camTick);
      }
    }
    esp_camera_fb_return(fb);
  }
}

// For the drawing side: puts the newest finished picture into camDraw, if there is a new one.
void takeNewestCam() {
  portENTER_CRITICAL(&camLock);
  if (camNew) {
    CamPic* t = camDraw;
    camDraw = camReady;
    camReady = t;
    camNew = false;
  }
  portEXIT_CRITICAL(&camLock);
}

// Gets the memory for all this and starts the camera task. Returns false if there is not enough. The
// pictures lie at addresses that are multiples of 16 bytes, for the vector instructions.
bool startCameraTask() {
  for (CamPic& c : camPics) {
    c.px = (uint8_t*)heap_caps_aligned_calloc(16, 1, VW * VH + 32, MALLOC_CAP_SPIRAM);
    c.blk = (uint8_t*)heap_caps_calloc(NX * NY, 1, MALLOC_CAP_SPIRAM);
    c.history = (uint8_t*)heap_caps_calloc(NX * NY, 1, MALLOC_CAP_SPIRAM);
    if (!c.px || !c.blk || !c.history) return false;
  }
  if (!(handAt = (Hand*)heap_caps_calloc(1, sizeof(Hand), MALLOC_CAP_SPIRAM))) return false;
  hand = handLarge = (Motion*)heap_caps_aligned_calloc(16, 1, sizeof(Motion), MALLOC_CAP_SPIRAM);
  if (hand)
    for (Row** r : {&hand->past, &hand->changes, &hand->was})
      if (!(*r = (Row*)heap_caps_aligned_calloc(16, 8, sizeof(Row), MALLOC_CAP_SPIRAM))) return false;
  if (!hand) return false;
  if (!(camCalm = (int16_t*)heap_caps_aligned_calloc(16, VW * VH, 2, MALLOC_CAP_SPIRAM)) ||
      !(rowOff = (int16_t*)heap_caps_calloc(VH * 5, 2, MALLOC_CAP_SPIRAM)))
    return false;
  camTick = xSemaphoreCreateBinary();
  return camTick && xTaskCreatePinnedToCore(cameraTask, "camera", 6144, nullptr, 1, nullptr, 0) == pdPASS;
}
