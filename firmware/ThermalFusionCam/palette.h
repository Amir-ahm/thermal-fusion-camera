// The colours of the screen: the heat palette, the grey scale, and the dot pattern that hides the
// coarse colour steps of the screen (16 bits a dot). setup calls buildPalette once. fusion.h, drawing.h
// and sidebar.h use the tables.
#pragma once

// The heat palette by colour number: 0 = coldest, 255 = hottest. ROOM (common.h) is the
// number of the surroundings.
uint8_t palR[256], palG[256], palB[256];
// The screen shows only 32 steps of red and blue and 64 of green. So every dot gets 0 to 7 from this
// pattern added before its colour is cut to these steps, and the eye averages the result: no visible
// borders in dark, smooth areas. Each number occurs 8 times, and all rows and columns have nearly the
// same sum. A pattern without this property, such as the usual one of 4 x 4 dots, makes every second
// row 2 to 5 % brighter: fine lines across all smooth areas.
const uint8_t PATTERN[8][8] = {{7, 0, 3, 1, 7, 0, 6, 3}, {2, 6, 6, 7, 1, 3, 0, 4}, {4, 4, 1, 3, 6, 1, 3, 7},
                               {5, 3, 2, 4, 0, 7, 5, 2}, {0, 2, 4, 2, 6, 5, 1, 7}, {7, 2, 4, 5, 1, 5, 3, 0},
                               {1, 6, 0, 5, 4, 6, 3, 5}, {2, 5, 7, 2, 4, 1, 6, 0}};
// Grey in the screen's byte order. Index: brightness 0 to 255 plus the number from PATTERN.
uint16_t gray565[264];

// One colour as the screen wants it: 5 bits of red, 6 of green, 5 of blue, the high byte first.
static inline __attribute__((always_inline)) uint16_t pack(int r, int g, int b) {
  uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  return (c >> 8) | (c << 8);
}

void buildPalette() {
  // Position, R, G, B: calm grey-blue up to the middle, orange to white for what is warm.
  static const uint8_t stops[][4] = {{0, 5, 8, 21},        {40, 23, 35, 63},    {92, 61, 84, 110},
                                     {130, 126, 111, 122}, {166, 207, 109, 68}, {205, 251, 163, 51},
                                     {233, 255, 217, 106}, {255, 255, 255, 233}};
  int s = 0;
  for (int i = 0; i < 256; i++) {
    while (i > stops[s + 1][0]) s++;
    int a = stops[s][0], span = stops[s + 1][0] - a;
    palR[i] = stops[s][1] + (stops[s + 1][1] - stops[s][1]) * (i - a) / span;
    palG[i] = stops[s][2] + (stops[s + 1][2] - stops[s][2]) * (i - a) / span;
    palB[i] = stops[s][3] + (stops[s + 1][3] - stops[s][3]) * (i - a) / span;
  }
  // Green has twice as many steps, so less of it is cut off. With 2 less the average stays grey.
  for (int i = 0; i < 264; i++) {
    const int v = min(i, 255), g = max(v - 2, 0);
    gray565[i] = pack(v, g, v);
  }
}
