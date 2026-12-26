#include "ui/screens.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/logo.h"

namespace {

// The panel's outermost pixels stay blank, the bezel may cover them.
constexpr int kMargin = 8;
constexpr int kRight = Canvas::kWidth - kMargin;

// Both weather views share the left column.
constexpr int kNowLeft = 14;
constexpr int kNowRight = 236;
constexpr int kNowDivider = 243;
constexpr int kMainLeft = 256;

// Returns the first font in which the text fits, or the last one.
const Font& fitFont(std::initializer_list<const Font*> candidates, const char* text, int width) {
  for (const Font* font : candidates) {
    if (textWidth(*font, text) <= width) return *font;
  }
  return **(candidates.end() - 1);
}

void drawHighLow(Canvas& canvas, std::initializer_list<const Font*> fonts, int x, int y, int width,
                 const WeatherView& view, Align align = Align::Left) {
  char text[32];
  snprintf(text, sizeof(text), "High %d°  Low %d°", view.high, view.low);
  if (textWidth(**(fonts.end() - 1), text) > width) {  // next to "Freezing rain until 11:00"
    snprintf(text, sizeof(text), "%d° / %d°", view.high, view.low);
  }
  canvas.drawText(fitFont(fonts, text, width), x, y, text, align);
}

constexpr int kBatteryWidth = 30;

// A battery that is almost empty, as high as the capitals in bold 22.
void drawLowBattery(Canvas& canvas, int x, int baseline) {
  constexpr int kWidth = kBatteryWidth - 3;
  constexpr int kHeight = 14;
  const int top = baseline - kHeight - 1;
  canvas.fillRect({x, top, x + kWidth, top + 2});
  canvas.fillRect({x, top + kHeight - 2, x + kWidth, top + kHeight});
  canvas.fillRect({x, top, x + 2, top + kHeight});
  canvas.fillRect({x + kWidth - 2, top, x + kWidth, top + kHeight});
  canvas.fillRect({x + kWidth, top + 4, x + kWidth + 3, top + kHeight - 4});
  canvas.fillRect({x + 4, top + 4, x + 9, top + kHeight - 4});  // the little that is left
}

// "Paused until 06:06", white on black with a small moon in front. `edge` is that of the plate.
void drawPaused(Canvas& canvas, int edge, int y, const char* updated, Align align) {
  constexpr int kPadding = 5;
  constexpr int kRadius = 6;
  char text[48];
  snprintf(text, sizeof(text), "    %s", updated);  // the moon goes into the spaces
  const int width = textWidth(fonts::kBold16, text);
  const int left = align == Align::Right ? edge - kPadding - width : edge + kPadding;
  canvas.drawInvertedText(fonts::kBold16, left, y, text);
  const auto isInside = [](int dx, int dy, int radius) {
    return dx * dx + dy * dy <= radius * radius;
  };
  for (int dy = -kRadius; dy <= kRadius; ++dy) {
    for (int dx = -kRadius; dx <= kRadius; ++dx) {
      if (isInside(dx, dy, kRadius) && !isInside(dx - 3, dy + 2, kRadius - 1)) {
        canvas.setPixel(left + kRadius + dx, y - kRadius + dy, false);
      }
    }
  }
}

void drawUpdated(Canvas& canvas, int y, const WeatherView& view) {
  if (view.offline) {
    // The plate's edge lines up with the text above.
    canvas.drawInvertedText(fonts::kBold16, kNowLeft + 5, y, view.updated);
  } else if (view.paused) {
    drawPaused(canvas, kNowLeft, y, view.updated, Align::Left);
  } else {
    canvas.drawText(fonts::kBold16, kNowLeft, y, view.updated);
  }
}

// Icon, temperature and details of the current weather, starting at `top`, 165 pixels high.
// Returns the baseline for another line below.
int drawNow(Canvas& canvas, int top, const WeatherView& view) {
  constexpr int kIconSize = 84;
  constexpr int kTemperatureLeft = 100;
  char text[24];
  drawIcon(canvas, view.icon, kMargin + 2, top, kIconSize);
  snprintf(text, sizeof(text), "%d°", view.temperature);
  const Font& font =
      fitFont({&fonts::kBold90, &fonts::kBold72}, text, kNowRight + 4 - kTemperatureLeft);
  // Digits are about 0.7 em high; keep them centred next to the icon.
  canvas.drawText(font, kTemperatureLeft, top + 43 + font.size * 35 / 100, text);

  snprintf(text, sizeof(text), "Feels like %d°", view.feelsLike);
  canvas.drawText(fonts::kBold26, kNowLeft, top + 110, text);
  if (view.batteryLow) drawLowBattery(canvas, kNowDivider - 8 - kBatteryWidth, top + 109);
  int y = top + 138;
  if (!view.tomorrow) {  // Tomorrow's high and low stand next to its heading instead.
    drawHighLow(canvas, {&fonts::kRegular23}, kNowLeft, y, kNowRight - kNowLeft, view);
    y += 27;
  }
  snprintf(text, sizeof(text), "Wind %d km/h", view.wind);
  canvas.drawText(fonts::kRegular23, kNowLeft, y, text);
  return y + 27;
}

void drawNightLow(Canvas& canvas, int y, const WeatherView& view) {
  constexpr int kIcyRoads = 3;  // roads can freeze although the air is slightly warmer than 0
  char text[24];
  snprintf(text, sizeof(text), "Night low %d°", view.nightLow);
  if (view.nightLow <= kIcyRoads) {
    canvas.drawInvertedText(fonts::kBold20, kNowLeft + 5, y, text);
  } else {
    canvas.drawText(fonts::kRegular23, kNowLeft, y, text);
  }
}

void formatRange(char* out, size_t size, const DayColumn& day) {
  snprintf(out, size, "%d° / %d°", day.high, day.low);
}

// One size for all days, so that the list stays even
const Font& dayRangeFont(const WeatherView& view, int width) {
  const Font* font = &fonts::kRegular23;
  for (int i = 0; i < view.dayCount; ++i) {
    char text[24];
    formatRange(text, sizeof(text), view.days[i]);
    const Font& fitting =
        fitFont({&fonts::kRegular23, &fonts::kBold18}, text, width);
    if (fitting.size < font->size) font = &fitting;
  }
  return *font;
}

// --- Day curve ---

constexpr int kChartRight = 570;
constexpr int kHourWidth = 20;
constexpr int kBarWidth = 14;
constexpr int kAxisY = 226;
constexpr int kFullBar = 50;  // height of 100%
constexpr int kLineBottom = 158;
constexpr int kOutline = 2;  // of the hollow bars for past hours

int hourX(int index) { return kMainLeft + kBarWidth / 2 + index * kHourWidth; }

bool isBlank(const Canvas& canvas, const Box& box) {
  for (int y = box.top; y < box.bottom; ++y) {
    for (int x = box.left; x < box.right; ++x) {
      if (canvas.isBlack(x, y)) return false;
    }
  }
  return true;
}

// Puts the label where nothing has been drawn yet: just above the point if possible, then
// further up, then below. Leaves it out if there is no room.
void drawPointLabel(Canvas& canvas, int x, int lineY, int temperature) {
  constexpr int kGap = 4;
  constexpr int kHeight = 15;  // of digits in this font
  const Font& font = fonts::kBold20;
  char text[12];
  snprintf(text, sizeof(text), "%d°", temperature);
  const int width = textWidth(font, text);
  // Centre the digits rather than digits and degree sign.
  const int left = std::max(kMainLeft, std::min(x - width / 2 + 2, kChartRight + 4 - width));
  const auto tryAt = [&](int baseline) {
    const Box box = {left - kGap, baseline - kHeight - kGap, left + width + kGap, baseline + kGap};
    if (!isBlank(canvas, box)) return false;
    canvas.drawText(font, left, baseline, text);
    return true;
  };
  for (int offset = 8; offset <= 26; offset += 2) {
    if (tryAt(lineY - offset)) return;
  }
  for (int offset = 8; offset <= 20; offset += 2) {
    if (tryAt(lineY + offset + kHeight)) return;
  }
}

// Past hours are dotted and hollow, so that the eye goes to what is still ahead.
void drawChart(Canvas& canvas, int lineTop, const WeatherView& view) {
  const int16_t* temperatures = view.hourTemperatures;
  const int maxIndex = std::max_element(temperatures, temperatures + kChartHours) - temperatures;
  const int minIndex = std::min_element(temperatures, temperatures + kChartHours) - temperatures;
  const int highest = temperatures[maxIndex];
  const int range = std::max(1, highest - temperatures[minIndex]);
  // A nearly constant temperature should look like it, so limit the scale.
  const float scale = std::min(9.0f, static_cast<float>(kLineBottom - lineTop) / range);
  const float top = lineTop + (kLineBottom - lineTop - range * scale) / 2;
  const auto lineY = [&](int index) { return top + (highest - temperatures[index]) * scale; };

  int maxRain = 0;
  for (int i = 0; i < kChartHours; ++i) {
    const int rain = std::min<int>(view.hourRain[i], 100);
    maxRain = std::max(maxRain, rain);
    const int left = hourX(i) - kBarWidth / 2;
    const int height = (rain * kFullBar + 50) / 100;
    canvas.fillRect({left, kAxisY - height, left + kBarWidth, kAxisY});
    if (i < view.currentHourIndex && height > 2 * kOutline) {
      canvas.fillRect({left + kOutline, kAxisY - height + kOutline, left + kBarWidth - kOutline,
                       kAxisY},
                      false);
    }
  }
  canvas.fillRect({kMainLeft, kAxisY, kChartRight, kAxisY + 2});
  constexpr int kFullY = kAxisY - kFullBar;
  for (int x = kMainLeft; x < kChartRight; x += 6) canvas.fillRect({x, kFullY, x + 2, kFullY + 1});

  for (int i = 0; i + 1 < kChartHours; ++i) {
    if (i >= view.currentHourIndex) {
      canvas.drawLine(hourX(i), lineY(i), hourX(i + 1), lineY(i + 1), 4);
      continue;
    }
    constexpr int kDots = 3;
    for (int dot = 0; dot < kDots; ++dot) {
      const float part = (dot + 0.5f) / kDots;
      const float x = hourX(i) + kHourWidth * part;
      const float y = lineY(i) + (lineY(i + 1) - lineY(i)) * part;
      canvas.drawLine(x, y, x, y, 3);
    }
  }

  const auto label = [&](int index) {
    drawPointLabel(canvas, hourX(index), static_cast<int>(lineY(index)), temperatures[index]);
  };
  const int last = kChartHours - 1;
  label(maxIndex);
  if (maxIndex != 0) label(0);
  if (maxIndex != last) label(last);
  if (temperatures[minIndex] < std::min(temperatures[0], temperatures[last])) label(minIndex);

  char text[40];
  const bool hasCurrent = view.currentHourIndex >= 0 && view.currentHourIndex < kChartHours;
  for (int i = 0; i < kChartHours; ++i) {
    snprintf(text, sizeof(text), "%d", kChartFirstHour + i);
    if (i == view.currentHourIndex) {
      canvas.drawInvertedText(fonts::kBold16, hourX(i), kAxisY + 18, text, Align::Center);
    } else if (i % 3 == 0 && !(hasCurrent && std::abs(i - view.currentHourIndex) == 1)) {
      canvas.drawText(fonts::kBold18, hourX(i), kAxisY + 18, text, Align::Center);
    }
  }
  snprintf(text, sizeof(text), "Chance of rain: max %d%%", maxRain);
  canvas.drawText(fonts::kBold16, kMainLeft, 263, text);
}

// --- Text blocks ---

// Copies as many characters as fit and returns where the next line starts. Breaks at spaces
// unless a single word is too long.
const char* takeLine(const Font& font, const char* text, int width, char* out, size_t size) {
  while (*text == ' ') ++text;
  const char* end = text;       // of the characters that fit
  const char* lastSpace = nullptr;
  int used = 0;
  const char* next = text;
  while (*next != '\0' && *next != '\n') {
    const char* start = next;
    const uint32_t code = nextCodePoint(next);
    const Glyph* glyph = font.find(code);
    used += glyph != nullptr ? glyph->advance : 0;
    if (used > width || static_cast<size_t>(next - text) >= size) {
      if (code == ' ') {
        lastSpace = start;
      }
      if (lastSpace != nullptr) end = lastSpace;
      memcpy(out, text, end - text);
      out[end - text] = '\0';
      return end;
    }
    if (code == ' ') lastSpace = start;
    end = next;
  }
  memcpy(out, text, end - text);
  out[end - text] = '\0';
  return *end == '\n' ? end + 1 : end;
}

int countLines(const Font& font, int width, int maxLines, const char* text) {
  int count = 0;
  while (*text != '\0' && count < maxLines) {
    char line[200];
    text = takeLine(font, text, width, line, sizeof(line));
    while (*text == ' ') ++text;
    ++count;
  }
  return count;
}

// Draws up to maxLines lines, the last one with an ellipsis if there is more text. Returns the
// baseline after the last line.
int drawWrapped(Canvas& canvas, const Font& font, int x, int y, int width, int lineHeight,
                int maxLines, const char* text) {
  static constexpr char kEllipsis[] = "...";
  for (int i = 0; i < maxLines && *text != '\0'; ++i) {
    char line[200];
    const char* rest = takeLine(font, text, width, line, sizeof(line) - sizeof(kEllipsis));
    while (*rest == ' ') ++rest;
    if (i == maxLines - 1 && *rest != '\0') {
      takeLine(font, text, width - textWidth(font, kEllipsis), line,
               sizeof(line) - sizeof(kEllipsis));
      strcat(line, kEllipsis);
    }
    canvas.drawText(font, x, y, line);
    y += lineHeight;
    text = rest;
  }
  return y;
}

}  // namespace

void drawDayCurve(Canvas& canvas, const WeatherView& view) {
  canvas.clear();

  canvas.drawText(fonts::kBold22, kNowLeft, 28, view.date);
  const int nextLine = drawNow(canvas, 42, view);
  if (view.hasNightLow) drawNightLow(canvas, nextLine, view);
  drawUpdated(canvas, 256, view);
  canvas.fillRect({kNowDivider, kMargin + 2, kNowDivider + 2, Canvas::kHeight - kMargin - 2});

  if (view.tomorrow) {
    const int width = kChartRight - kMainLeft;
    canvas.drawText(fitFont({&fonts::kBold22, &fonts::kBold20}, view.heading, width), kMainLeft,
                    28, view.heading);
    canvas.drawText(fonts::kBold20, kMainLeft, 54, view.rainLine);
    const int left = width - textWidth(fonts::kBold20, view.rainLine) - 10;
    drawHighLow(canvas, {&fonts::kBold18, &fonts::kBold16}, kChartRight, 54, left, view,
                Align::Right);
    drawChart(canvas, 92, view);
  } else {
    canvas.drawText(fonts::kBold22, kMainLeft, 28, view.rainLine);
    drawChart(canvas, 66, view);
  }

  constexpr int kDaysDivider = 580;
  constexpr int kDaysLeft = 590;
  constexpr int kIconLeft = 641;
  constexpr int kIconSize = 46;
  constexpr int kRowHeight = 64;
  canvas.fillRect({kDaysDivider, kMargin + 2, kDaysDivider + 2, Canvas::kHeight - kMargin - 2});
  const Font& font = dayRangeFont(view, kRight - (kIconLeft + kIconSize + 2));
  for (int i = 0; i < view.dayCount; ++i) {
    const DayColumn& day = view.days[i];
    const int middle = kMargin + 32 + i * kRowHeight;
    char text[24];
    formatRange(text, sizeof(text), day);
    canvas.drawText(fonts::kBold22, kDaysLeft, middle + 8, day.label);
    drawIcon(canvas, day.icon, kIconLeft, middle - kIconSize / 2, kIconSize);
    canvas.drawText(font, kRight, middle + 8, text, Align::Right);
  }
}

void drawDayParts(Canvas& canvas, const WeatherView& view) {
  constexpr int kDividerY = 180;
  constexpr int kFirstColumn = 318;  // centre
  constexpr int kColumnWidth = 135;
  static constexpr const char* kPartNames[4] = {"Morning", "Midday", "Afternoon", "Evening"};
  canvas.clear();

  drawNow(canvas, 6, view);
  canvas.fillRect({kNowDivider, kMargin + 2, kNowDivider + 2, Canvas::kHeight - kMargin - 2});
  canvas.fillRect({kMargin + 2, kDividerY, kRight, kDividerY + 2});
  canvas.drawText(fonts::kBold22, kNowLeft, 214, view.date);
  drawUpdated(canvas, 246, view);

  int labelY = 28;
  int iconTop = 38;
  int iconSize = 64;
  if (view.tomorrow) {
    canvas.drawText(fonts::kBold22, kMainLeft, 24, view.heading);
    drawHighLow(canvas, {&fonts::kRegular23}, kRight, 24, kRight - kMainLeft, view, Align::Right);
    labelY = 52;
    iconTop = 59;
    iconSize = 46;
  }
  for (int i = 0; i < 4; ++i) {
    const PartOfDay& part = view.parts[i];
    const int x = kFirstColumn + i * kColumnWidth;
    char text[16];
    if (part.isCurrent) {
      canvas.drawInvertedText(fonts::kBold22, x, labelY, kPartNames[i], Align::Center);
    } else {
      canvas.drawText(fonts::kBold22, x, labelY, kPartNames[i], Align::Center);
    }
    drawIcon(canvas, part.icon, x - iconSize / 2, iconTop, iconSize);
    snprintf(text, sizeof(text), "%d°", part.temperature);
    canvas.drawText(fonts::kBold44, x + 4, 146, text, Align::Center);
    snprintf(text, sizeof(text), "%d%% rain", part.rainProbability);
    canvas.drawText(fonts::kRegular23, x, 171, text, Align::Center);
  }

  constexpr int kHalfWidth = 54;
  constexpr int kDayIconSize = 48;
  const Font& font = dayRangeFont(view, 2 * kHalfWidth);
  for (int i = 0; i < view.dayCount; ++i) {
    const DayColumn& day = view.days[i];
    const int x = kFirstColumn + i * kColumnWidth;
    char text[24];
    formatRange(text, sizeof(text), day);
    canvas.drawText(fonts::kBold22, x - kHalfWidth, 217, day.label);
    drawIcon(canvas, day.icon, x + kHalfWidth - kDayIconSize, 186, kDayIconSize);
    canvas.drawText(font, x - kHalfWidth, 257, text);
  }
}

namespace {

constexpr int kDetailsLeft = 14;
constexpr int kDetailsHourWidth = 23;
constexpr int kDetailsBarWidth = 14;

int detailsX(int hour) {
  return kDetailsLeft + kDetailsBarWidth / 2 + hour * kDetailsHourWidth;
}

// Draws the values so that `low` is at `bottom` and `high` at `top`.
template <typename T>
void drawDetailsCurve(Canvas& canvas, const T* values, float low, float high, int top, int bottom,
                      bool dotted) {
  const auto valueY = [&](int i) { return bottom - (values[i] - low) / (high - low) * (bottom - top); };
  for (int i = 0; i + 1 < DetailsView::kHours; ++i) {
    const float y0 = valueY(i);
    const float y1 = valueY(i + 1);
    if (!dotted) {
      canvas.drawLine(detailsX(i), y0, detailsX(i + 1), y1, 3);
      continue;
    }
    constexpr int kDots = 4;
    for (int dot = 0; dot < kDots; ++dot) {
      const float part = (dot + 0.5f) / kDots;
      const float x = detailsX(i) + kDetailsHourWidth * part;
      const float y = y0 + (y1 - y0) * part;
      canvas.drawLine(x, y, x, y, 2);
    }
  }
}

}  // namespace

void drawDetails(Canvas& canvas, const DetailsView& view) {
  constexpr int kHours = DetailsView::kHours;
  constexpr int kTextLeft = 14;
  constexpr int kDivider = 566;
  constexpr int kAxis = 234;
  constexpr int kRainHeight = 24;
  canvas.clear();

  canvas.drawText(fonts::kBold22, kTextLeft, 28, view.heading);
  if (view.batteryLow) {
    drawLowBattery(canvas, kTextLeft + textWidth(fonts::kBold22, view.heading) + 11, 28);
  }
  const int updatedRight = kDivider - 12;
  if (view.offline) {
    canvas.drawInvertedText(fonts::kBold16, updatedRight - 5, 27, view.updated, Align::Right);
  } else if (view.paused) {
    drawPaused(canvas, updatedRight, 27, view.updated, Align::Right);
  } else {
    canvas.drawText(fonts::kBold16, updatedRight, 27, view.updated, Align::Right);
  }

  canvas.drawText(fonts::kBold16, kTextLeft, 52, view.temperatureLine);
  const auto warm = std::minmax_element(view.temperatures, view.temperatures + kHours);
  const auto felt = std::minmax_element(view.feelsLike, view.feelsLike + kHours);
  const float low = std::min(*warm.first, *felt.first);
  // Small differences should look small: at least 5 degrees and 20 percent from bottom to top
  const float high = std::max<float>(std::max(*warm.second, *felt.second), low + 50);
  drawDetailsCurve(canvas, view.feelsLike, low, high, 63, 114, true);
  drawDetailsCurve(canvas, view.temperatures, low, high, 63, 114, false);

  canvas.drawText(fonts::kBold16, kTextLeft, 136, view.humidityLine);
  if (view.hasHumidity) {
    const auto range = std::minmax_element(view.humidity, view.humidity + kHours);
    const float top = std::max<float>(*range.second, 20);
    drawDetailsCurve(canvas, view.humidity, std::min<float>(*range.first, top - 20), top, 147, 180,
                     false);
  }

  canvas.drawText(fonts::kBold16, kTextLeft, 203, view.rainLine);
  if (view.hasRain) {
    // The full height is at least 2 mm, so that a few drops do not look like a downpour.
    const int most = std::max<int>(*std::max_element(view.rain, view.rain + kHours), 20);
    for (int i = 0; i < kHours; ++i) {
      if (view.rain[i] == 0) continue;
      const int height = std::max(2, (view.rain[i] * kRainHeight + most / 2) / most);
      const int left = detailsX(i) - kDetailsBarWidth / 2;
      canvas.fillRect({left, kAxis - height, left + kDetailsBarWidth, kAxis});
    }
  }
  canvas.fillRect({kDetailsLeft, kAxis, detailsX(kHours - 1) + kDetailsBarWidth / 2, kAxis + 2});
  for (int i = 0; i < kHours; ++i) {
    char text[8];
    snprintf(text, sizeof(text), "%d", i);
    if (i == view.currentHour) {
      canvas.drawInvertedText(fonts::kBold16, detailsX(i), 253, text, Align::Center);
    } else if (i % 3 == 0 && std::abs(i - view.currentHour) > 1) {
      canvas.drawText(fonts::kBold18, detailsX(i), 253, text, Align::Center);
    }
  }

  canvas.fillRect({kDivider, kMargin + 2, kDivider + 2, Canvas::kHeight - kMargin - 2});
  for (int i = 0; i < DetailsView::kRows; ++i) {
    const int y = 34 + i * 30;
    canvas.drawText(fonts::kBold20, kDivider + 12, y, view.rows[i].label);
    canvas.drawText(fonts::kBold20, kRight, y, view.rows[i].value, Align::Right);
  }
}

void drawIconPage(Canvas& canvas, int page) {
  constexpr int kPerPage = 8;
  constexpr int kColumns = 4;
  constexpr int kColumnWidth = 190;
  constexpr int kFirstColumn = Canvas::kWidth / 2 - kColumnWidth * 3 / 2;  // centre
  constexpr int kRowHeight = 108;
  constexpr int kIconSize = 80;
  static constexpr struct {
    Icon icon;
    const char* name;
  } kIcons[kIconPages][kPerPage] = {
      {{Icon::Clear, "Clear"},
       {Icon::PartlyCloudy, "Partly cloudy"},
       {Icon::Overcast, "Overcast"},
       {Icon::Fog, "Fog"},
       {Icon::ClearNight, "Clear night"},
       {Icon::PartlyCloudyNight, "Partly cloudy night"},
       {Icon::Thunder, "Thunderstorm"},
       {Icon::Hail, "Storm with hail"}},
      {{Icon::Drizzle, "Drizzle"},
       {Icon::Showers, "Showers"},
       {Icon::Rain, "Rain"},
       {Icon::HeavyRain, "Heavy rain"},
       {Icon::FreezingRain, "Freezing rain"},
       {Icon::ShowersNight, "Showers at night"},
       {Icon::Snow, "Snow"},
       {Icon::HeavySnow, "Heavy snow"}}};
  canvas.clear();

  char text[24];
  canvas.drawText(fonts::kBold26, 20, 30, "Weather icons");
  canvas.drawText(fonts::kBold16, 224, 29,
                  page + 1 < kIconPages ? "Menu: next page, Exit: weather"
                                        : "Menu: status, Exit: weather");
  snprintf(text, sizeof(text), "Page %d of %d", page + 1, kIconPages);
  canvas.drawText(fonts::kBold22, Canvas::kWidth - 20, 30, text, Align::Right);
  canvas.fillRect({20, 42, Canvas::kWidth - 20, 44});
  for (int i = 0; i < kPerPage; ++i) {
    const int x = kFirstColumn + i % kColumns * kColumnWidth;
    const int top = 52 + i / kColumns * kRowHeight;
    drawIcon(canvas, kIcons[page][i].icon, x - kIconSize / 2, top, kIconSize);
    canvas.drawText(fonts::kBold20, x, top + kIconSize + 18, kIcons[page][i].name, Align::Center);
  }
}

// Four bars like on a phone, the missing ones as a short stub. Returns the left edge.
static int drawSignal(Canvas& canvas, int right, int baseline, int dbm) {
  constexpr int kBars = 4;
  constexpr int kBarWidth = 5;
  constexpr int kPitch = 8;
  constexpr int kMinimum[kBars] = {-200, -75, -67, -60};  // dBm
  char text[16];
  snprintf(text, sizeof(text), "%d dBm", dbm);
  canvas.drawText(fonts::kRegular23, right, baseline, text, Align::Right);
  const int left =
      right - textWidth(fonts::kRegular23, text) - 8 - (kBars - 1) * kPitch - kBarWidth;
  for (int i = 0; i < kBars; ++i) {
    const int height = dbm >= kMinimum[i] ? 4 * (i + 1) : 2;
    const int x = left + i * kPitch;
    canvas.fillRect({x, baseline - height, x + kBarWidth, baseline});
  }
  return left;
}

void drawStatus(Canvas& canvas, const StatusView& view) {
  constexpr int kLeft = 20;
  constexpr int kRightEdge = Canvas::kWidth - kLeft;
  constexpr int kValueLeft = 186;
  constexpr int kLogoGap = 20;
  constexpr int kLogoTop = 68;
  constexpr int kFirstLine = 68;
  constexpr int kLastLine = 260;
  const bool hasBattery = view.battery[0] != '\0';
  const int shortRows = 5 + hasBattery;      // network to battery, one line each
  const int variableLines = 4 - hasBattery;  // for error and note together
  const int logoLeft = kRightEdge - kLogo.width;
  const int width = logoLeft - kLogoGap - kValueLeft;
  canvas.clear();

  canvas.drawText(fonts::kBold26, kLeft, 30, "Status");
  canvas.drawText(fonts::kBold16, kLeft + 110, 29, "Menu: weather icons");
  char version[48];
  snprintf(version, sizeof(version), "Version %s", view.version);
  canvas.drawText(fonts::kRegular23, kRightEdge, 30, version, Align::Right);
  canvas.fillRect({kLeft, 42, kRightEdge, 44});
  canvas.drawBitmap(kLogo, logoLeft, kLogoTop);

  const Font& font = fonts::kRegular23;
  const char* error = view.lastError[0] != '\0' ? view.lastError : "None";
  const bool hasNote = view.note[0] != '\0';
  const int errorLines = countLines(font, width, variableLines - hasNote, error);
  const int noteLines = countLines(font, width, variableLines - errorLines, view.note);
  // Spread out while there is little to show.
  const int lineHeight = std::min(
      30, (kLastLine - kFirstLine) / (shortRows + errorLines + noteLines - 1));

  int y = kFirstLine;
  const auto row = [&](const char* label, const char* value, int maxLines) {
    canvas.drawText(fonts::kBold20, kLeft, y, label);
    y = drawWrapped(canvas, font, kValueLeft, y, width, lineHeight, maxLines,
                    value[0] != '\0' ? value : "-");
  };
  const int signalLeft = view.signal != 0
                             ? drawSignal(canvas, kValueLeft + width, y, view.signal)
                             : kValueLeft + width + 16;
  canvas.drawText(fonts::kBold20, kLeft, y, "Network");
  y = drawWrapped(canvas, font, kValueLeft, y, signalLeft - 16 - kValueLeft, lineHeight, 1,
                  view.network[0] != '\0' ? view.network : "-");
  row("Place", view.place, 1);
  row("Last update", view.lastUpdate, 1);
  row("Last clock sync", view.lastNtpSync, 1);
  row("Next update", view.nextUpdate, 1);
  if (hasBattery) row("Battery", view.battery, 1);
  row("Last error", error, errorLines);
  if (hasNote) row("Note", view.note, noteLines);
}

void drawMessage(Canvas& canvas, const MessageView& view) {
  constexpr int kLeft = 24;
  constexpr int kWidth = Canvas::kWidth - 2 * kLeft;
  canvas.clear();

  const int y = drawWrapped(canvas, fonts::kBold26, kLeft, 44, kWidth, 32, 2, view.title);
  drawWrapped(canvas, fonts::kRegular23, kLeft, y + 10, kWidth, 30, 4, view.detail);
  canvas.fillRect({kLeft, 222, Canvas::kWidth - kLeft, 224});
  canvas.drawText(fonts::kBold22, kLeft, 252, "Press the rotary switch to retry");
}
