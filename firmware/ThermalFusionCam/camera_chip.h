// The camera chip, an OV2640 without infrared filter behind a 160 degree lens: which part of its dots it
// sends, how much light it collects, its own column pattern (stripes), and the start of the camera
// library.
//
// Register numbers: 0x1xx belongs to the sensor bank of the chip, 0x0xx to its picture bank. After the
// start only the camera task talks to the chip (cameraTask in camera.h). Others leave their wish in
// camApply or stripesAsk.
//
// Called from outside: initCamera, setView and measureStripes (camera task), setLight, putRows and
// putGain (light control in camera.h), camLive and freeze (drawing, trigger).
#pragma once

// What the screen should show: the middle of the heat sensor's field is always the middle of the picture.
// The chip itself cuts this part out of its 1600 x 1200 dots and averages it down to 400 x 296, so the
// picture is always sharp. All modes use the same picture and only colour it differently, so changing the
// mode never touches the camera.
View viewNow() { return {tune.zoom, heatX(), tune.heatY}; }

View camView = {0, 0, 0};  // what the camera is set to
int camMost = 248;         // the most the chip may amplify, x 16 (see watchLight)
extern volatile bool camApply;
// 0 = 14 pictures a second, 1 = 7. In the dark the chip amplifies 15 times, and with the scene also its
// own noise and the lines from the power supply. With 1 it adds empty rows after every picture, during
// which it goes on collecting light: twice as much, so half the amplification, half the noise and half
// the lines. The functions below also know 2 (3.6 pictures a second), but watchLight does not go that
// far.
volatile int camSlow = 0;

// Lamps flicker twice as fast as the mains. BEAT is the length of one flicker, counted in rows of the
// camera; a row takes 56.06 us at a camera clock of 11 MHz. If the exposure is a number of whole beats,
// the light and dark bands in lamp light shrink from 1.3 to 2.4 % of the brightness to 0.1 %.
const int BEAT = (int)(1000000 / (2 * MAINS_HZ) / 56.06f);
// The last setting, which also counts after a restart of the camera: amplification x 16, and exposure in
// rows without the added ones.
int lightGain = 62, lightRows = BEAT * 6;
int gainNow = 0;                  // amplification of the picture in work, x 16
uint32_t gainAt = 0, rowsAt = 0;  // from when on the last setting is in the pictures (millis)

// The longest exposure at full speed: 6 beats, 60 ms with 50 Hz mains.
int fullLight() { return BEAT * 6; }

// How many rows are added to the 1248 of a picture when camSlow is on; whole beats.
int moreRows() { return ((1248 << camSlow) - 1248) / BEAT * BEAT; }

// How long light is collected in all, in rows. The chip goes on collecting during the added rows.
int exposed() { return lightRows + moreRows(); }

// Writes the added rows, with the chip's clock undivided. Like the next three functions it returns false
// if the chip did not take it.
bool setLight(sensor_t* s) {
  const int more = moreRows();
  return !s->set_reg(s, 0x111, 0xFF, 0x80) && !s->set_reg(s, 0x12D, 0xFF, more & 255) &&
         !s->set_reg(s, 0x12E, 0xFF, more >> 8);
}

// Exposure in rows. Its 16 bits are spread over three registers.
bool putRows(sensor_t* s, int rows) {
  return !s->set_reg(s, 0x104, 3, rows & 3) && !s->set_reg(s, 0x110, 0xFF, rows >> 2 & 255) &&
         !s->set_reg(s, 0x145, 0x3F, rows >> 10);
}

// Amplification x 16, from 16 to 256. In the register each of the four high bits doubles, the four low
// bits add sixteenths.
bool putGain(sensor_t* s, int gain) {
  int bits = 0;
  while (gain >= 32) {
    bits = bits * 2 + 16;
    gain >>= 1;
  }
  return !s->set_reg(s, 0x100, 0xFF, bits | (gain - 16));
}

// Switches the chip's own control of exposure and amplification off and writes the last setting again.
bool restoreLight(sensor_t* s) {
  lightRows = min(lightRows, fullLight());
  return !s->set_reg(s, 0x113, 0x05, 0) && setLight(s) && putRows(s, lightRows) && putGain(s, lightGain);
}
extern uint32_t viewIs;
void loadStripes();

// Gives the chip all its settings for the present line-up, after the start and after every change.
// Returns false if it did not take one of them; the caller then has to try again.
bool setView(sensor_t* s) {
  const View v = viewNow();
  const float all = levelMore() / v.zoom;  // this part of the lens, 1 = all of it
  const int w = constrain((int)(1600 * all / 8 + 0.5f) * 8, 400, 1600),
            h = constrain((int)(1184 * all / 8 + 0.5f) * 8, 296, 1200);
  // Right and down as on the screen, whichever way the picture is mirrored.
  int x = (1600 - w) / 2 + (int)lroundf(v.cx * DOTS_PER_DEG),
      y = (1200 - h) / 2 + (int)lroundf(v.cy * DOTS_PER_DEG);
  x = constrain(x, 0, 1600 - w) & ~1;
  y = constrain(y, 0, 1200 - h) & ~1;
  // The chip sends 4 rows more than the camera library takes. It reports the end of a picture only 15 us
  // after the last row. If this processor core is busy at that moment, the library hears of the end
  // before it has the last 8 rows: the picture is lost and the next one comes 40 rows too low. With 4
  // spare rows (0.6 ms) that does not happen. Don't take 8: the library counts in eights, and they would
  // become the start of the next picture.
  const int more = min(1200 - y, (h * (VH + 4) + VH / 2) / VH);
  if (s->set_res_raw(s, 0, 0, 0, 0, x, y, w, more, VW, VH + 4, false, false) != 0) return false;
  // Divider of the output clock: the slower, the fewer lost and damaged pictures. 8 works up to zoom 2.2.
  // Above that it must be 7, with which the driver sometimes misses the end of a picture.
  s->set_reg(s, 0x0D3, 0xFF, v.zoom > 2.2f ? 7 : 8);
  s->set_hmirror(s, CAM_HMIRROR != tune.desk);
  s->set_vflip(s, CAM_VFLIP);
  // No colour balance. In the dark it wanders and makes everything up to 2.4 times brighter and darker
  // again, with all stripes, lines and noise. It also cuts off what is darker than black. Without it
  // black lies at 9 of 255, so a row that is too dark can still be seen as a whole and corrected.
  s->set_whitebal(s, 0);
  s->set_awb_gain(s, 0);
  s->set_contrast(s, 0);  // contrast is done on the finished picture (makeTone)
  // Dark corners, dead and hot dots are corrected by the chip itself.
  s->set_lenc(s, 1);
  s->set_bpc(s, 1);
  s->set_wpc(s, 1);
  if (!restoreLight(s)) return false;
  // The column pattern depends only on what is left and right, not on the height.
  viewIs = 1u << 31 | (uint32_t)x << 20 ^ (uint32_t)w << 10 ^ (uint32_t)(tune.desk != 0);
  loadStripes();
  // What it really shows: at zoom 1, for example, the window cannot move.
  camView = {1600.0f / w, (x + w / 2 - 800) / DOTS_PER_DEG, (y + h / 2 - 600) / DOTS_PER_DEG};
  return true;
}

// --- Stripes ---
// Without any light, the mean of every column over 24 pictures is the chip's own column pattern. It is
// measured on the command "stripes learn" and kept in the flash memory, for one part of the lens only.
// How it is taken off the pictures stands in row_lines.h.
extern int16_t stripes[VW];
void knowStripes();
// 1 = please measure, 2 = please forget. The answer: 0 = done, -1 = no pictures, -2 = too much light.
volatile int stripesAsk = 0;
uint32_t viewIs = 0;  // number of the part of the lens that the chip shows now

// Fetches the pattern for this part of the lens. If there is none, it is all zeros and columnOff learns
// the lines.
void loadStripes() {
  Preferences p;
  memset(stripes, 0, sizeof stripes);
  if (p.begin("stripes", true)) {
    if (p.getUInt("view", 0) == viewIs) p.getBytes("shape", stripes, sizeof stripes);
    p.end();
  }
  knowStripes();
}

// Measures the pattern, or forgets it. That takes 30 pictures, about 2 seconds.
void measureStripes(sensor_t* s) {
  Preferences p;
  if (stripesAsk == 2) {
    if (p.begin("stripes", false)) {
      p.clear();
      p.end();
    }
    loadStripes();
    stripesAsk = 0;
    return;
  }
  // Shortest exposure, full amplification, and no added rows, even if camSlow is on.
  s->set_reg(s, 0x113, 0x05, 0);
  s->set_reg(s, 0x12D, 0xFF, 0);
  s->set_reg(s, 0x12E, 0xFF, 0);
  putGain(s, 256);
  putRows(s, 1);
  static int32_t *const sum = (int32_t*)large(2 * VW * sizeof(int32_t)), *const count = sum + VW;
  static float* const mean = (float*)large(2 * VW * sizeof(float));
  int n = 0, level = 0;
  memset(sum, 0, 2 * VW * sizeof(int32_t));
  for (int i = 0; i < 30; i++) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) break;
    // The first 6 pictures may still show the old setting. Every row counts against its own middle value,
    // which takes the faults of whole rows out. Dots that differ by more than 14 steps are lamps, which
    // show even at the shortest exposure, and are left out.
    if (i >= 6 && fb->len >= (size_t)(VW * VH)) {
      for (int y = 0; y < VH; y++) {
        const uint8_t* const q = fb->buf + y * VW;
        uint8_t some[50];
        for (int k = 0; k < 50; k++) some[k] = q[k * 8 + 3];
        std::nth_element(some, some + 25, some + 50);
        const int mid = some[25];
        level += mid;
        for (int x = 0; x < VW; x++) {
          const int d = q[x] - mid;
          if (abs(d) <= 14) {
            sum[x] += d;
            count[x]++;
          }
        }
      }
      n++;
    }
    esp_camera_fb_return(fb);
  }
  if (!restoreLight(s)) {
    camApply = true;
    stripesAsk = -1;
    return;
  }
  if (n < 20) {
    stripesAsk = -1;
    return;
  }
  for (int x = 0; x < VW; x++) mean[x] = mean[VW + x] = (float)sum[x] / max(1, (int)count[x]);
  std::nth_element(mean + VW, mean + VW + VW / 2, mean + 2 * VW);
  const float mid = mean[VW + VW / 2];
  // Too much light: black alone gives 9.
  if (level > 40 * n * VH) {
    stripesAsk = -2;
    return;
  }
  for (int x = 0; x < VW; x++) stripes[x] = constrain(lroundf((mean[x] - mid) * 256), -8000L, 8000L);
  if (p.begin("stripes", false)) {
    p.putBytes("shape", stripes, sizeof stripes);
    p.putUInt("view", viewIs);
    p.end();
  }
  knowStripes();
  stripesAsk = 0;
}

// Starts the camera library and gives the chip its settings. Returns false if there is no camera. The
// library needs 32 KB of fast memory in one piece, so setup calls this early.
bool initCamera() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = CAM_D0;
  c.pin_d1 = CAM_D1;
  c.pin_d2 = CAM_D2;
  c.pin_d3 = CAM_D3;
  c.pin_d4 = CAM_D4;
  c.pin_d5 = CAM_D5;
  c.pin_d6 = CAM_D6;
  c.pin_d7 = CAM_D7;
  c.pin_xclk = CAM_XCLK;
  c.pin_pclk = CAM_PCLK;
  c.pin_vsync = CAM_VSYNC;
  c.pin_href = CAM_HREF;
  c.pin_sccb_sda = CAM_SIOD;
  c.pin_sccb_scl = CAM_SIOC;
  c.pin_pwdn = -1;
  c.pin_reset = -1;
  c.xclk_freq_hz = CAM_XCLK_HZ;
  c.pixel_format = PIXFORMAT_GRAYSCALE;
  c.frame_size = FRAMESIZE_CIF;  // 400 x 296 dots = VW x VH
  // One arriving, one in work, one spare. With 2 buffers one picture in 8 is lost.
  c.fb_count = 3;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;
  if (esp_camera_init(&c) != ESP_OK) return false;
  sensor_t* s = esp_camera_sensor_get();
  // All settings here are made for the OV2640. A camera with another chip counts as not found.
  if (s && s->id.PID == OV2640_PID && setView(s)) return true;
  esp_camera_deinit();  // half started is worse than not started
  return false;
}

// The camera is read by a task of its own. So a camera that stops cannot freeze the screen, the trigger
// or the battery gauge, although the library waits up to 8 s for a picture. Three pictures: one is being
// filled, one is ready, one is being drawn.
CamPic camPics[3], *camFill = &camPics[0], *camReady = &camPics[1], *camDraw = &camPics[2];
int16_t* camCalm = nullptr;  // average over time of every dot, x 16
portMUX_TYPE camLock = portMUX_INITIALIZER_UNLOCKED;
SemaphoreHandle_t camTick = nullptr;  // given when a new picture is ready
// camNew: camReady has not been drawn yet. camApply: the settings have changed, and the camera task
// writes them after its next picture.
volatile bool camNew = false, camApply = false;
// Finished pictures, and restarts of the camera, since the start.
volatile uint32_t camFrames = 0, camRestarts = 0;
volatile unsigned camLibStack = 0;  // spare stack of the library's own task, in bytes
// Average brightness, 0 to 255; the chip's amplification, 1 = none; its exposure in rows.
volatile int camMean = 0, camGain = 0, camLines = 0;
volatile int camBurnt = 0, camHalf = 0;  // white dots, and dots above half, of 1000

// May the camera picture be shown? In the dark pictures come half as often, so they count as live twice
// as long.
bool camLive() { return frozen ? heldCam : camOK && camDraw->at && ageOf(camDraw->at) < OLD_MS << camSlow; }

// HOLD on or off. It remembers what is on the screen, because only that may be shown while the picture
// stands still.
void freeze(bool on) {
  if (on && !frozen) {
    heldCam = drawnCam;
    heldHeat = drawnHeat;
  }
  frozen = justFrozen = on;
}
