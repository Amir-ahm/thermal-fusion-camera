// Battery gauge: turns voltages into a percentage, a low battery warning and a stop. It uses nothing
// from Arduino. sampleBattery (sidebar.h) calls burst and sample every 50 ms; the sidebar shows percent
// and state. The voltage divider sees the switched input of the booster under load. There is no signal
// for charging. Zero volts at the start can mean two things: power from USB with the switch off, or a
// missing sense wire. The percentage is worked out from the battery's voltage at rest: the voltage here
// plus what is lost on the way while the camera runs (loss, in mV).
#pragma once

#include <algorithm>
#include <stdint.h>

struct BatteryGauge {
  explicit BatteryGauge(int lossMv) : loss(lossMv) {}
  const int loss;
  int mv = 0;        // filtered voltage before the divider
  int percent = -1;  // -1 = not known: input missing, or the first seconds
  // The percentage of the last time, which the sketch keeps through power off. -1 = none.
  int saved = -1;
  // valid: the reading can be trusted. seen: it has been valid once. low: warning. noisy:
  // the voltage jumps about.
  bool valid = false, seen = false, low = false, noisy = false;
  // The battery is empty: the camera must stop.
  bool stop = false;
  // In mV at this point: the camera stops at STOP; the red warning comes some minutes earlier, at WARN.
  static const int STOP = 3000, WARN = 3100;

  // The voltage in mV before the divider, from 16 readings at the pin; it sorts them. The two extremes on
  // each side are left out, and the result is doubled, because the two resistors are equal. A burst that is
  // split between zero and a real voltage is a bad connection and not a voltage in between: it gives 0.
  static int burst(uint16_t (&pin)[16]) {
    std::sort(pin, pin + 16);
    if (pin[2] < 250 && pin[13] >= 1000) return 0;
    int sum = 0;
    for (int i = 2; i < 14; ++i) sum += pin[i];
    return (sum + 3) / 6;
  }

  // How full, in %, is a lithium cell of this kind (3500 mAh, 4.2 V) at this voltage at rest (mV)?
  // These are typical values.
  static float charge(int rest) {
    static const int V[] = {3000, 3220, 3350, 3420, 3470, 3520, 3560,
                            3620, 3690, 3780, 3880, 3980, 4070, 4180};
    static const int P[] = {0, 5, 10, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100};
    if (rest <= V[0]) return 0;
    for (int i = 1; i < 14; ++i)
      if (rest < V[i]) return P[i - 1] + (P[i] - P[i - 1]) * (rest - V[i - 1]) / (float)(V[i] - V[i - 1]);
    return 100;
  }

  // How much is left of what can be used, in %. At STOP the camera ends. The cell is not empty then,
  // but the rest is out of reach.
  float usable(int here) const {
    const float none = charge(STOP + loss), left = (charge(here + loss) - none) * 100 / (100 - none);
    return left > 0 ? left : 0;
  }

  bool lost() const { return seen && !valid; }
  const char* state() const { return !valid ? (seen ? "lost" : "unknown") : noisy ? "noisy" : "ok"; }

  // Takes one voltage (value, in mV) at the time now (ms) and judges about once a second. A pause
  // between the calls never counts as many seconds of low voltage. The stop at 3 V does not depend on
  // the smoothing of the display.
  void sample(uint32_t now, int value) {
    if (!count) start = now;
    ++count;
    if (value >= 2000 && value <= 4400) {
      ++good;
      sum += value;
    }
    if (now - start < 950 || count < 6) return;

    const bool enough = good * 4 >= count * 3;
    const bool clean = good * 10 >= count * 9;
    const int mean = good ? (sum + good / 2) / good : 0;
    const bool lowEvidence = good >= 4 && good * 2 >= count;
    count = good = sum = 0;

    // A loose wire must not clear a warning or reset the timer of the stop. Only measured low intervals
    // count, never a missing input as 0 V.
    if (lowEvidence && mean <= STOP) {
      if (++critical >= 11) stop = true;
    } else if (enough && critical)
      --critical;
    // Nearly empty. This ends only when the battery is being charged.
    if (!low) {
      if (lowEvidence && mean <= WARN)
        ++weak;
      else if (enough && mean >= WARN + 50)
        weak = 0;
      if (weak >= 3 || critical >= 2) low = true;
    } else {
      recovered = (clean && mean >= WARN + 100) ? recovered + 1 : 0;
      if (recovered >= 5) {
        low = false;
        recovered = weak = critical = 0;
      }
    }

    // One bad second must not change anything: valid and the number are kept through two bad intervals.
    // Three in a row, about 3 s, mean that the reading is lost.
    if (valid && !enough) {
      if (++bad < 3) return;
    } else
      bad = 0;
    if (!enough || (lost() && !clean)) {
      if (percent >= 0) saved = percent;  // When it comes back, the number goes on.
      valid = noisy = false;
      percent = -1;
      first = 0;
      seconds = away = 0;
      mv = 0;
      quiet = reconnect = 0;
      bad = 0;
      return;
    }
    // Three clean intervals in a row are needed to trust it again. Then the last number goes on.
    if (lost()) {
      if (++reconnect < 3) return;
      const float now = usable(mean);
      // With clearly another charge than the last one the number begins anew.
      if (saved >= 0 && saved <= 100 && now < saved + 12 && now > saved - 12) {
        percent = saved;
        level = soon = (float)percent;
        first = 0;
        seconds = 0;
      }
    }

    // Large swings within a burst are common in this device. What matters for the display is whether
    // the means of one second stay the same.
    const bool jump = valid && (mean > previous + 150 || mean < previous - 150);
    previous = mean;
    mv = valid ? (4 * mv + mean + 2) / 5 : mean;
    valid = seen = true;
    if (jump || !clean) {
      noisy = true;
      quiet = 0;
    } else if (noisy && ++quiet >= 5)
      noisy = false;
    // In the first seconds the voltage reads about 35 mV too low.
    follow(usable(mean + (percent < 0 ? 35 : 0)));
  }

 private:
  // The number that is shown goes down one by one. The voltage wobbles by some percent with every
  // change of the load, so it is averaged over 4 minutes. A battery cannot fill itself, so the number
  // goes up only when the voltage clearly shows a charger: 12 % more for half a minute. Then it goes up
  // one by one, no faster than a charger of 1 A can fill the battery. After switching on, the last
  // number goes on unless the voltage clearly shows that the battery has been charged. A rested battery
  // looks fuller than it is for some minutes. So full now and nearly full at the last time is no proof:
  // it has to stay full for 3 minutes first.
  void follow(float now) {
    if (percent < 0) {
      first += now;
      if (++seconds < 8) return;
      level = soon = first / seconds;
      first = 0;
      seconds = 0;
      const bool charged = level >= saved + 12 || (level >= 98 && saved <= 90);
      if (saved >= 0 && saved <= 100 && !charged && level > saved - 12) level = (float)saved;
      percent = (int)(level + 0.5f);
    }
    level += (now - level) / 240;
    soon += (now - soon) / 20;
    if (low && level > 10) level = 10;
    if ((int)(level + 0.5f) < percent) --percent;  // at most 1 % a second
    away = soon > percent + 12 || (soon > 98 && percent <= 90) ? away + 1 : 0;
    if (away >= 30 && away % 120 == 30) level = (float)++percent;
    full = soon > 98.5f && percent > 90 && percent < 97 ? full + 1 : 0;
    if (full >= 180 && full % 5 == 0) level = (float)++percent;
  }

  float level = 0, soon = 0, first = 0;
  int seconds = 0, away = 0, full = 0;
  uint32_t start = 0;
  int count = 0, good = 0, sum = 0, previous = 0;
  int quiet = 0, critical = 0, weak = 0, recovered = 0, reconnect = 0, bad = 0;
};
