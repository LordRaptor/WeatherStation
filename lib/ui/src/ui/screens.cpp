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

void drawUpdated(Canvas& canvas, int y, const WeatherView& view) {
  if (view.offline) {
    // The plate's edge lines up with the text above.
    canvas.drawInvertedText(fonts::kBold16, kNowLeft + 5, y, view.updated);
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
  snprintf(text, sizeof(text), "Chance of rain: max %d%%, dots = 100%%", maxRain);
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

void drawStatus(Canvas& canvas, const StatusView& view) {
  constexpr int kLeft = 20;
  constexpr int kRightEdge = Canvas::kWidth - kLeft;
  constexpr int kValueLeft = 186;
  constexpr int kLogoGap = 20;
  constexpr int kLogoTop = 68;
  constexpr int kFirstLine = 68;
  constexpr int kLastLine = 260;
  constexpr int kShortRows = 5;     // network to next update, one line each
  constexpr int kVariableLines = 4;  // for error and note together
  const int logoLeft = kRightEdge - kLogo.width;
  const int width = logoLeft - kLogoGap - kValueLeft;
  canvas.clear();

  canvas.drawText(fonts::kBold26, kLeft, 30, "Status");
  char version[48];
  snprintf(version, sizeof(version), "Version %s", view.version);
  canvas.drawText(fonts::kRegular23, kRightEdge, 30, version, Align::Right);
  canvas.fillRect({kLeft, 42, kRightEdge, 44});
  canvas.drawBitmap(kLogo, logoLeft, kLogoTop);

  const Font& font = fonts::kRegular23;
  const char* error = view.lastError[0] != '\0' ? view.lastError : "None";
  const bool hasNote = view.note[0] != '\0';
  const int errorLines = countLines(font, width, kVariableLines - hasNote, error);
  const int noteLines = countLines(font, width, kVariableLines - errorLines, view.note);
  // Spread out while there is little to show.
  const int lineHeight = std::min(
      30, (kLastLine - kFirstLine) / (kShortRows + errorLines + noteLines - 1));

  int y = kFirstLine;
  const auto row = [&](const char* label, const char* value, int maxLines) {
    canvas.drawText(fonts::kBold20, kLeft, y, label);
    y = drawWrapped(canvas, font, kValueLeft, y, width, lineHeight, maxLines,
                    value[0] != '\0' ? value : "-");
  };
  row("Network", view.network, 1);
  row("Place", view.place, 1);
  row("Last update", view.lastUpdate, 1);
  row("Last clock sync", view.lastNtpSync, 1);
  row("Next update", view.nextUpdate, 1);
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
