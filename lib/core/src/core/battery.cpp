#include "core/battery.h"

namespace {

struct Point {
  uint16_t millivolts;
  uint8_t percent;
};

// Typical values. Cells differ, also with the temperature.
constexpr Point kCurve[] = {{3300, 0},  {3450, 5},  {3680, 10}, {3740, 20}, {3790, 40},
                            {3870, 60}, {4000, 80}, {4200, 100}};
constexpr int kPoints = sizeof(kCurve) / sizeof(kCurve[0]);

}  // namespace

int batteryPercent(uint16_t millivolts) {
  if (millivolts <= kCurve[0].millivolts) return 0;
  for (int i = 1; i < kPoints; ++i) {
    const Point& high = kCurve[i];
    if (millivolts >= high.millivolts) continue;
    const Point& low = kCurve[i - 1];
    const int percent = low.percent + (high.percent - low.percent) * (millivolts - low.millivolts) /
                                          (high.millivolts - low.millivolts);
    return (percent + 5) / 10 * 10;
  }
  return 100;
}

bool isBatteryLow(uint16_t millivolts, bool wasLow) {
  return millivolts != 0 && millivolts < (wasLow ? 3760 : 3700);
}

bool isBatteryEmpty(uint16_t millivolts, bool wasEmpty) {
  return millivolts != 0 && millivolts < (wasEmpty ? 3600 : 3400);
}
