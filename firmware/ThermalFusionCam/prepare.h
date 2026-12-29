// Everything that is worked out once for a whole picture. After it renderRows can draw any row.
// drawFrame (drawing.h) and sendView (reports.h) call prepare in the loop task. cam, heat: the pictures
// to be drawn, null = there is no live one.
#pragma once

void prepare(const CamPic* cam, const HeatPic* heat) {
  const uint32_t t0 = micros();
  cam = level(cam, 0);
  makeDetail(cam ? cam->gain : 1);
  if (cam && onBattery) makeCalm(cam->gain);
  // The blurred picture: the mean of 3 x 3 blocks, x 16.
  if (cam) {
    for (int y = 0; y < NY; y++) {
      const uint8_t *b = cam->blk + y * NX, *a = y ? b - NX : b, *c = y < NY - 1 ? b + NX : b;
      uint16_t* o = soft + y * NX;
      int l = a[0] + b[0] + c[0], m = l;
      for (int x = 0; x < NX; x++) {
        const int r = x < NX - 1 ? a[x + 1] + b[x + 1] + c[x + 1] : m;
        o[x] = (l + m + r) * 455 >> 8;
        l = m;
        m = r;
      }
    }
  }
  // Leaving SCAN ends the scan. The next one begins anew.
  if (mode != SCAN) {
    scan.fresh = true;
    sweeping = false;
  }
  if (heat && mode != NIGHT) {
    // The field is worked out anew after a change of the view or of a setting.
    static View was = {0, 0, 0};
    static uint32_t tuneWas = 0;
    const View v = cam ? cam->v : viewNow();
    if (v != was || tuneCount != tuneWas) {
      was = v;
      tuneWas = tuneCount;
      setField(v);
      scan.fresh = true;
    }
    if (cam) {
      for (int y = field.y0; y <= field.y1; y++)
        for (int x = 0; x < NX; x++) guide[y * NX + x] = cam->tone[cam->blk[y * NX + x] * 4];
      if (!frozen && findShift(heat->t, heat->usual, v.zoom)) setField(v);
    }
    // FUSION: the glow begins at WARM_FROM and is full 5 to 10 deg C above that, depending
    // on the hottest dots.
    if (mode == FUSION) {
      findWarm(heat);
      cutOut(warmth, WARM_FROM - 1, WARM_FROM,
             WARM_FROM + constrain(heat->hot - heat->usual - WARM_FROM, 5.0f, 10.0f), 0);
    } else if (mode == THERMAL)
      cutOut(heat->t, heat->lo, heat->usual, heat->hi, ROOM);
    else {
      if (!frozen && scan.fresh) {
        scan.lo = heat->least;
        scan.room = heat->usual;
        scan.hi = heat->most;
      }
      // The colour range opens at once, so that no temperature is cut off when it is written into the map.
      if (!frozen) {
        scan.lo = min(scan.lo, heat->least);
        scan.hi = max(scan.hi, heat->most);
      }
      cutOut(heat->t, scan.lo, scan.room, scan.hi, ROOM);
    }
    // While the camera sweeps in SCAN the measured colours are used without cut-out borders.
    if (cam && !sweeping) fitToCamera();
    // Without a camera picture the line half way between warm and cold is the border.
    else if (!cam)
      for (int i = 0; i < NN; i++) {
        fitA[i] = 0;
        fitB[i] = side[i] * 8;
      }
    if (mode == SCAN) lookAround(cam, heat);
  }
  prepUs = micros() - t0;
}
