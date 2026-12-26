#include <unity.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

#include "ui/canvas.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/logo.h"
#include "ui/screens.h"

namespace {

constexpr int kEdge = 4;  // blank pixels on every side

Canvas canvas;
std::vector<Box> boxes;

void recordBox(void*, const Box& box) { boxes.push_back(box); }

template <size_t N>
void set(char (&out)[N], const char* text) {
  TEST_ASSERT_LESS_THAN_MESSAGE(N, strlen(text), text);
  strcpy(out, text);
}

void savePreview(const std::string& name) {
  std::filesystem::create_directories(".pio/previews");
  FILE* file = fopen((".pio/previews/" + name + ".pbm").c_str(), "wb");
  TEST_ASSERT_NOT_NULL(file);
  fprintf(file, "P4\n%d %d\n", Canvas::kWidth, Canvas::kHeight);
  for (int i = 0; i < Canvas::kStride * Canvas::kHeight; ++i) {
    fputc(~canvas.data()[i] & 0xFF, file);  // PBM: 1 = black
  }
  fclose(file);
}

int blackPixels(const Box& box) {
  int count = 0;
  for (int y = box.top; y < box.bottom; ++y) {
    for (int x = box.left; x < box.right; ++x) count += canvas.isBlack(x, y);
  }
  return count;
}

// A frame of blank pixels around every text and icon proves that nothing touches it, be it
// another text, a line, a bar or the curve.
void checkLayout(const std::string& name) {
  TEST_ASSERT_FALSE_MESSAGE(canvas.clipped(), name.c_str());
  const int w = Canvas::kWidth;
  const int h = Canvas::kHeight;
  const int edges = blackPixels({0, 0, w, kEdge}) + blackPixels({0, h - kEdge, w, h}) +
                    blackPixels({0, 0, kEdge, h}) + blackPixels({w - kEdge, 0, w, h});
  TEST_ASSERT_EQUAL_MESSAGE(0, edges, (name + ": ink at the edge").c_str());
  TEST_ASSERT_FALSE(boxes.empty());
  for (size_t i = 0; i < boxes.size(); ++i) {
    const Box& a = boxes[i];
    char where[160];
    snprintf(where, sizeof(where), "%s: something touches the box %d,%d-%d,%d", name.c_str(),
             a.left, a.top, a.right, a.bottom);
    const Box outer = {a.left - 2, a.top - 2, a.right + 2, a.bottom + 2};
    TEST_ASSERT_EQUAL_MESSAGE(blackPixels(a), blackPixels(outer), where);
    for (size_t j = 0; j < i; ++j) {
      const Box& b = boxes[j];
      const bool apart = a.right <= b.left || b.right <= a.left || a.bottom <= b.top ||
                         b.bottom <= a.top;
      TEST_ASSERT_TRUE_MESSAGE(apart, where);
    }
  }
}

template <typename View>
void check(const std::string& name, void (*draw)(Canvas&, const View&), const View& view) {
  boxes.clear();
  draw(canvas, view);
  savePreview(name);
  checkLayout(name);
}

void checkBoth(const std::string& name, const WeatherView& view) {
  check("a-" + name, drawDayCurve, view);
  check("b-" + name, drawDayParts, view);
}

void setHours(WeatherView& view, const int (&temperatures)[kChartHours],
              const int (&rain)[kChartHours]) {
  for (int i = 0; i < kChartHours; ++i) {
    view.hourTemperatures[i] = temperatures[i];
    view.hourRain[i] = rain[i];
  }
}

WeatherView todayView() {
  WeatherView view = {};
  set(view.date, "Fri 9 October");
  view.icon = Icon::PartlyCloudy;
  view.temperature = 4;
  view.feelsLike = 1;
  view.wind = 18;
  view.high = 12;
  view.low = 4;
  view.hasNightLow = true;
  view.nightLow = 2;
  set(view.rainLine, "Rain from 15:00");
  set(view.updated, "Updated 07:00");
  setHours(view, {4, 5, 6, 8, 10, 11, 12, 12, 11, 9, 8, 8, 7, 7, 6, 6},
           {5, 5, 5, 10, 10, 15, 20, 40, 80, 85, 80, 70, 50, 30, 20, 10});
  view.currentHourIndex = 0;
  view.parts[0] = {Icon::PartlyCloudy, 6, 10, true};
  view.parts[1] = {Icon::PartlyCloudy, 12, 20, false};
  view.parts[2] = {Icon::Rain, 9, 85, false};
  view.parts[3] = {Icon::Drizzle, 7, 50, false};
  view.days[0] = {"Sat", Icon::Rain, 11, 6};
  view.days[1] = {"Sun", Icon::PartlyCloudy, 13, 5};
  view.days[2] = {"Mon", Icon::Clear, 15, 4};
  view.days[3] = {"Tue", Icon::Overcast, 12, 7};
  view.dayCount = 4;
  return view;
}

WeatherView tomorrowView() {
  WeatherView view = todayView();
  view.tomorrow = true;
  view.hasNightLow = false;
  set(view.heading, "Tomorrow, Sat 10 October");
  view.icon = Icon::PartlyCloudyNight;
  view.temperature = 7;
  view.feelsLike = 5;
  view.high = 11;
  view.low = 6;
  set(view.rainLine, "Rain until 11:00");
  set(view.updated, "Updated 20:00");
  setHours(view, {6, 6, 7, 7, 8, 9, 10, 10, 11, 11, 10, 9, 8, 8, 7, 7},
           {90, 85, 75, 60, 40, 30, 20, 10, 5, 5, 0, 0, 0, 0, 5, 5});
  view.currentHourIndex = -1;
  view.parts[0] = {Icon::Rain, 7, 90, false};
  view.parts[1] = {Icon::Overcast, 9, 40, false};
  view.parts[2] = {Icon::PartlyCloudy, 11, 10, false};
  view.parts[3] = {Icon::Clear, 8, 5, false};
  view.days[0] = {"Sun", Icon::PartlyCloudy, 13, 5};
  view.days[1] = {"Mon", Icon::Clear, 15, 4};
  view.days[2] = {"Tue", Icon::Overcast, 12, 7};
  view.days[3] = {"Wed", Icon::Thunder, 16, 9};
  return view;
}

WeatherView coldView() {
  WeatherView view = todayView();
  set(view.date, "Wed 30 December");
  view.icon = Icon::Snow;
  view.temperature = -12;
  view.feelsLike = -20;
  view.wind = 104;
  view.high = -12;
  view.low = -18;
  view.hasNightLow = false;
  set(view.rainLine, "Snow from 15:00");
  setHours(view, {-18, -18, -17, -16, -15, -14, -13, -12, -12, -13, -14, -15, -16, -16, -17, -18},
           {5, 5, 10, 10, 20, 30, 40, 45, 70, 80, 90, 90, 70, 60, 50, 40});
  view.currentHourIndex = 7;
  view.parts[0] = {Icon::Fog, -16, 20, false};
  view.parts[1] = {Icon::Overcast, -13, 45, false};
  view.parts[2] = {Icon::Snow, -12, 90, true};
  view.parts[3] = {Icon::Snow, -17, 100, false};
  const char* labels[] = {"Wed", "Mon", "Wed", "Sun"};
  for (int i = 0; i < 4; ++i) {
    view.days[i] = {"", i % 2 ? Icon::Fog : Icon::Snow, -12, -18};
    set(view.days[i].label, labels[i]);
  }
  return view;
}

StatusView statusView() {
  StatusView view = {};
  set(view.network, "Home");
  view.signal = -78;
  set(view.place, "München, Germany");
  set(view.lastUpdate, "Fri 9 October 07:00");
  set(view.lastNtpSync, "Fri 9 October 07:00");
  set(view.nextUpdate, "Fri 9 October 08:00");
  set(view.version, "1.2.0");
  return view;
}

}  // namespace

void setUp() {
  canvas.clear();
  canvas.setBoxListener(recordBox, nullptr);
  boxes.clear();
}
void tearDown() {}

void test_canvas_format() {
  for (int i = 0; i < Canvas::kStride * Canvas::kHeight; ++i) {
    TEST_ASSERT_EQUAL_HEX8(0xFF, canvas.data()[i]);
  }
  canvas.setPixel(0, 0, true);
  canvas.setPixel(791, 271, true);
  canvas.setPixel(9, 1, true);
  TEST_ASSERT_EQUAL_HEX8(0x7F, canvas.data()[0]);
  TEST_ASSERT_EQUAL_HEX8(0xFE, canvas.data()[99 * 272 - 1]);
  TEST_ASSERT_EQUAL_HEX8(0xBF, canvas.data()[100]);
  TEST_ASSERT_FALSE(canvas.clipped());
  canvas.setPixel(792, 0, true);
  canvas.setPixel(0, -1, true);
  TEST_ASSERT_TRUE(canvas.clipped());
}

void test_utf8_decoding() {
  const char* text = "a\xC2\xB0\xE2\x82\xAC\xF0\x9F\x98\x80";
  TEST_ASSERT_EQUAL_HEX32('a', nextCodePoint(text));
  TEST_ASSERT_EQUAL_HEX32(0xB0, nextCodePoint(text));
  TEST_ASSERT_EQUAL_HEX32(0x20AC, nextCodePoint(text));
  TEST_ASSERT_EQUAL_HEX32(0x1F600, nextCodePoint(text));
  TEST_ASSERT_EQUAL_HEX32(0, nextCodePoint(text));
  TEST_ASSERT_EQUAL_HEX32(0, nextCodePoint(text));
}

void test_invalid_utf8_gives_replacements_and_terminates() {
  for (const char* invalid : {"\xFF", "\xC3", "\x80", "\xE2\x82", "\xC0\x80"}) {
    const char* text = invalid;
    TEST_ASSERT_EQUAL_HEX32(0xFFFD, nextCodePoint(text));
    while (nextCodePoint(text) != 0) {
    }
    TEST_ASSERT_EQUAL_PTR(invalid + strlen(invalid), text);
  }
}

void test_fonts_contain_needed_characters() {
  const Font* textFonts[] = {&fonts::kRegular23, &fonts::kBold16, &fonts::kBold18,
                             &fonts::kBold20,    &fonts::kBold22, &fonts::kBold26};
  for (const Font* font : textFonts) {
    const Glyph* replacement = font->find(0xFFFD);
    TEST_ASSERT_NOT_NULL(replacement);
    for (uint32_t code : {0x20, 0x7E, 0xB0, 0xDF, 0xFC, 0xFF}) {
      TEST_ASSERT_NOT_NULL(font->find(code));
      TEST_ASSERT_TRUE(font->find(code) != replacement);
    }
    TEST_ASSERT_TRUE(font->find(0x4E2D) == replacement);
  }
  for (const Font* font : {&fonts::kBold44, &fonts::kBold72, &fonts::kBold90}) {
    const char* text = "-0123456789°";
    while (const uint32_t code = nextCodePoint(text)) TEST_ASSERT_NOT_NULL(font->find(code));
    TEST_ASSERT_NULL(font->find('A'));
  }
}

constexpr Icon kAllIcons[] = {
    Icon::Clear,     Icon::PartlyCloudy, Icon::Overcast,   Icon::Fog,
    Icon::Drizzle,   Icon::Showers,      Icon::Rain,       Icon::HeavyRain,
    Icon::Snow,      Icon::HeavySnow,    Icon::Thunder,    Icon::Hail,
    Icon::FreezingRain, Icon::ClearNight, Icon::PartlyCloudyNight, Icon::ShowersNight};

void test_icons() {
  for (int size : {46, 48, 64, 84}) {
    std::vector<std::vector<bool>> seen;
    for (Icon icon : kAllIcons) {
      canvas.clear();
      drawIcon(canvas, icon, 8, 8, size);
      TEST_ASSERT_FALSE(canvas.clipped());
      // An icon must not draw outside its square.
      const int inside = blackPixels({8, 8, 8 + size, 8 + size});
      TEST_ASSERT_GREATER_THAN(size, inside);
      TEST_ASSERT_EQUAL(inside, blackPixels({0, 0, Canvas::kWidth, Canvas::kHeight}));
      std::vector<bool> pixels;
      for (int y = 8; y < 8 + size; ++y) {
        for (int x = 8; x < 8 + size; ++x) pixels.push_back(canvas.isBlack(x, y));
      }
      for (const auto& other : seen) {
        int different = 0;
        for (size_t i = 0; i < pixels.size(); ++i) different += pixels[i] != other[i];
        TEST_ASSERT_GREATER_THAN(size / 2, different);
      }
      seen.push_back(pixels);
    }
  }
  canvas.clear();
  for (int i = 0; i < 16; ++i) {
    drawIcon(canvas, kAllIcons[i], 8 + i % 8 * 97, 8 + i / 8 * 130, 84);
    drawIcon(canvas, kAllIcons[i], 8 + i % 8 * 97, 94 + i / 8 * 130, 46);
  }
  savePreview("icons");
}

void test_freezing_rain() {
  WeatherView view = todayView();
  view.icon = Icon::FreezingRain;
  view.days[0].icon = Icon::HeavySnow;
  set(view.rainLine, "Freezing rain until 11:00");
  checkBoth("freezing", view);
  view = coldView();
  view.tomorrow = true;
  view.currentHourIndex = -1;
  view.parts[2].isCurrent = false;
  set(view.heading, "Tomorrow, Wed 30 September");
  set(view.rainLine, "Freezing rain until 11:00");
  checkBoth("freezing-tomorrow", view);
}

void test_today() { checkBoth("today", todayView()); }

void test_today_at_every_hour() {
  WeatherView view = todayView();
  for (int i = -1; i <= kChartHours; ++i) {
    view.currentHourIndex = i;
    boxes.clear();
    drawDayCurve(canvas, view);
    checkLayout("a-hour-sweep, hour " + std::to_string(i));
  }
}

// Pixels of the bar for one hour, without its outline
int barInk(int index) {
  const int left = 256 + index * 20;
  return blackPixels({left + 2, 214, left + 12, 226});
}

void test_past_hours_are_faded() {
  WeatherView view = todayView();
  for (uint8_t& rain : view.hourRain) rain = 80;
  view.currentHourIndex = 5;
  boxes.clear();
  drawDayCurve(canvas, view);
  for (int i = 0; i < 5; ++i) TEST_ASSERT_EQUAL(0, barInk(i));
  for (int i = 5; i < kChartHours; ++i) TEST_ASSERT_EQUAL(120, barInk(i));

  view.currentHourIndex = kChartHours;
  drawDayCurve(canvas, view);
  for (int i = 0; i < kChartHours; ++i) TEST_ASSERT_EQUAL(0, barInk(i));

  view.currentHourIndex = -1;
  drawDayCurve(canvas, view);
  for (int i = 0; i < kChartHours; ++i) TEST_ASSERT_EQUAL(120, barInk(i));
}

// Only the box of inverted text has black corners.
int highlightedHours() {
  int count = 0;
  for (const Box& box : boxes) {
    const bool isPlate =
        canvas.isBlack(box.left, box.top) && canvas.isBlack(box.right - 1, box.bottom - 1);
    if (box.top > 226 && box.top < 240 && isPlate) ++count;
  }
  return count;
}

void test_current_hour_is_highlighted_on_the_axis() {
  WeatherView view = todayView();
  for (int i = -1; i <= kChartHours; ++i) {
    view.currentHourIndex = i;
    boxes.clear();
    drawDayCurve(canvas, view);
    TEST_ASSERT_EQUAL(i >= 0 && i < kChartHours ? 1 : 0, highlightedHours());
  }
}

// Plates in the left column above the update time
int nightPlates(void (*draw)(Canvas&, const WeatherView&), const WeatherView& view) {
  boxes.clear();
  draw(canvas, view);
  int count = 0;
  for (const Box& box : boxes) {
    const bool isPlate =
        canvas.isBlack(box.left, box.top) && canvas.isBlack(box.right - 1, box.bottom - 1);
    if (box.right < 243 && box.top > 200 && box.bottom < 242 && isPlate) ++count;
  }
  return count;
}

void test_night_low_stands_out_when_roads_may_freeze() {
  WeatherView view = todayView();
  for (int low : {-12, 0, 3}) {
    view.nightLow = low;
    TEST_ASSERT_EQUAL(1, nightPlates(drawDayCurve, view));
    checkLayout("a-night-low " + std::to_string(low));
  }
  view.nightLow = 4;
  TEST_ASSERT_EQUAL(0, nightPlates(drawDayCurve, view));
  checkLayout("a-night-low 4");
  const size_t withNightLow = boxes.size();
  view.hasNightLow = false;
  TEST_ASSERT_EQUAL(0, nightPlates(drawDayCurve, view));
  TEST_ASSERT_EQUAL(withNightLow - 1, boxes.size());
}

void test_line_at_100_percent_rain() {
  WeatherView view = todayView();
  for (uint8_t& rain : view.hourRain) rain = 0;
  drawDayCurve(canvas, view);
  const Box line = {256, 176, 570, 177};
  TEST_ASSERT_INT_WITHIN(40, 105, blackPixels(line));  // dotted
  TEST_ASSERT_TRUE(canvas.isBlack(256, 176));
  view.hourRain[5] = 100;
  view.currentHourIndex = -1;
  drawDayCurve(canvas, view);
  TEST_ASSERT_EQUAL(14, blackPixels({356, 176, 370, 177}));  // the bar reaches the line
  TEST_ASSERT_EQUAL(0, blackPixels({356, 175, 370, 176}));
}

void test_axis_keeps_its_ends_outside_the_chart_hours() {
  WeatherView view = todayView();
  for (int i : {-1, static_cast<int>(kChartHours)}) {
    view.currentHourIndex = i;
    boxes.clear();
    drawDayCurve(canvas, view);
    int labels = 0;
    for (const Box& box : boxes) labels += box.top > 226 && box.bottom < 250 && box.left > 250 && box.right < 580;
    TEST_ASSERT_EQUAL(6, labels);  // 7, 10, 13, 16, 19, 22
  }
}

// Labels must find a free place next to curves of any shape.
void test_random_days() {
  uint32_t state = 1;
  const auto random = [&](int from, int to) {
    state = state * 1664525 + 1013904223;
    return from + static_cast<int>((state >> 8) % (to - from + 1));
  };
  for (int run = 0; run < 400; ++run) {
    WeatherView view = run % 2 ? tomorrowView() : todayView();
    const int maxStep = random(0, 6);
    int temperature = random(-15, 35);
    for (int i = 0; i < kChartHours; ++i) {
      view.hourTemperatures[i] = temperature;
      view.hourRain[i] = random(0, 100);
      temperature += random(-maxStep, maxStep);
    }
    view.currentHourIndex = view.tomorrow ? -1 : random(-1, kChartHours);
    view.temperature = random(-29, 45);
    view.feelsLike = random(-39, 50);
    view.high = random(-9, 45);
    view.low = random(-29, view.high);
    view.hasNightLow = !view.tomorrow && random(0, 1) == 1;
    view.nightLow = random(-29, 30);
    for (DayColumn& day : view.days) {
      day.icon = static_cast<Icon>(random(0, 15));
      day.high = random(-19, 45);
      day.low = random(-29, 30);
    }
    for (PartOfDay& part : view.parts) {
      part = {static_cast<Icon>(random(0, 15)), static_cast<int16_t>(random(-29, 45)),
              static_cast<uint8_t>(random(0, 100)), false};
    }
    if (!view.tomorrow) view.parts[random(0, 3)].isCurrent = true;
    boxes.clear();
    drawDayCurve(canvas, view);
    // Everything except the point labels adds up to 27 boxes today, 28 with the night's low and 28
    // for tomorrow. At least the maximum must have its label.
    TEST_ASSERT_GREATER_THAN(view.tomorrow || view.hasNightLow ? 28 : 27, boxes.size());
    checkLayout("a-random " + std::to_string(run));
    boxes.clear();
    drawDayParts(canvas, view);
    checkLayout("b-random " + std::to_string(run));
  }
}

void test_afternoon() {
  WeatherView view = todayView();
  view.icon = Icon::Rain;
  view.temperature = 11;
  view.feelsLike = 9;
  view.currentHourIndex = 8;
  view.hasNightLow = false;
  set(view.rainLine, "Rain until 20:00");
  set(view.updated, "Updated 15:00");
  view.parts[0].isCurrent = false;
  view.parts[2].isCurrent = true;
  checkBoth("afternoon", view);
}

void test_tomorrow() { checkBoth("tomorrow", tomorrowView()); }

void test_offline() {
  WeatherView view = todayView();
  view.offline = true;
  set(view.updated, "Offline, data from Wed 07:00");
  view.nightLow = -28;
  checkBoth("offline", view);
}

void test_extreme_cold() { checkBoth("cold", coldView()); }

void test_extreme_cold_tomorrow() {
  WeatherView view = coldView();
  view.tomorrow = true;
  view.currentHourIndex = -1;
  view.parts[2].isCurrent = false;
  view.offline = true;
  set(view.heading, "Tomorrow, Wed 30 September");  // the longest one
  set(view.date, "Wed 30 September");
  set(view.rainLine, "No rain expected");
  set(view.updated, "Offline, data from Wed 20:00");
  checkBoth("cold-tomorrow", view);
}

void test_heat() {
  WeatherView view = todayView();
  view.icon = Icon::Clear;
  view.temperature = 38;
  view.feelsLike = 41;
  view.high = 38;
  view.low = 24;
  set(view.rainLine, "No rain expected");
  setHours(view, {24, 25, 27, 30, 32, 34, 36, 37, 38, 38, 37, 35, 33, 30, 28, 27},
           {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  view.currentHourIndex = 9;
  view.hasNightLow = false;
  view.parts[0] = {Icon::Clear, 27, 0, false};
  view.parts[1] = {Icon::Clear, 34, 0, false};
  view.parts[2] = {Icon::Clear, 38, 0, true};
  view.parts[3] = {Icon::Thunder, 32, 5, false};
  for (int i = 0; i < 4; ++i) {
    view.days[i].high = 38;
    view.days[i].low = 24;
  }
  checkBoth("heat", view);
}

void test_full_rain_and_flat_temperature() {
  WeatherView view = todayView();
  view.icon = Icon::Drizzle;
  set(view.rainLine, "Rain until 23:00");
  setHours(view, {8, 8, 8, 9, 9, 9, 8, 8, 8, 8, 9, 9, 8, 8, 8, 8},
           {100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100});
  view.currentHourIndex = 4;
  for (PartOfDay& part : view.parts) part = {Icon::Rain, 8, 100, false};
  view.parts[0].isCurrent = true;
  checkBoth("full-rain", view);
}

void test_night() {
  WeatherView view = todayView();
  view.icon = Icon::ClearNight;
  view.temperature = -5;
  view.feelsLike = -9;
  view.high = 3;
  view.low = -6;
  view.hasNightLow = false;
  set(view.updated, "Updated 23:00");
  setHours(view, {-5, -6, -6, -4, -1, 1, 3, 3, 2, 0, -2, -3, -4, -4, -5, -5},
           {0, 0, 0, 0, 0, 5, 5, 10, 10, 5, 0, 0, 0, 0, 0, 0});
  set(view.rainLine, "No rain expected");
  view.currentHourIndex = -1;
  view.parts[0].isCurrent = false;
  checkBoth("night", view);
}

void test_falling_temperature_and_missing_days() {
  WeatherView view = todayView();
  setHours(view, {21, 21, 20, 19, 12, 9, 8, 7, 6, 5, 4, 4, 5, 6, 8, 9},
           {0, 0, 40, 90, 100, 100, 80, 60, 50, 40, 30, 20, 10, 0, 0, 0});
  view.dayCount = 2;
  checkBoth("falling", view);
}

// The logo is drawn unchanged, and its frame is blank up to the line above and the texts.
void checkStatus(const std::string& name, const StatusView& view) {
  check(name, drawStatus, view);
  const Box* logo = nullptr;
  for (const Box& box : boxes) {
    if (box.right - box.left == kLogo.width && box.bottom - box.top == kLogo.height) logo = &box;
  }
  TEST_ASSERT_NOT_NULL(logo);
  int logoPixels = 0;
  const int stride = (kLogo.width + 7) / 8;
  for (int y = 0; y < kLogo.height; ++y) {
    for (int x = 0; x < kLogo.width; ++x) {
      const bool black = kLogo.rows[y * stride + x / 8] & (0x80 >> (x % 8));
      TEST_ASSERT_EQUAL(black, canvas.isBlack(logo->left + x, logo->top + y));
      logoPixels += black;
    }
  }
  const Box frame = {logo->left - 16, logo->top - 16, logo->right + 16, logo->bottom + 16};
  TEST_ASSERT_EQUAL_MESSAGE(logoPixels, blackPixels(frame), (name + ": logo clearance").c_str());
}

void test_bitmap() {
  const uint8_t rows[] = {0x80, 0x40, 0x01, 0x80};
  const Bitmap bitmap = {10, 2, rows};
  canvas.drawBitmap(bitmap, 100, 50);
  TEST_ASSERT_TRUE(canvas.isBlack(100, 50));
  TEST_ASSERT_TRUE(canvas.isBlack(109, 50));
  TEST_ASSERT_TRUE(canvas.isBlack(107, 51));
  TEST_ASSERT_TRUE(canvas.isBlack(108, 51));
  TEST_ASSERT_EQUAL(4, blackPixels({0, 0, Canvas::kWidth, Canvas::kHeight}));
}

void test_status() { checkStatus("status", statusView()); }

void test_status_signal() {
  const int cases[][2] = {{-100, 1}, {-76, 1}, {-75, 2}, {-68, 2},
                          {-67, 3},  {-61, 3}, {-60, 4}, {-30, 4}};
  for (const auto& [signal, bars] : cases) {
    StatusView view = statusView();
    view.signal = signal;
    const std::string text = std::to_string(signal) + " dBm";
    checkStatus("status-signal" + std::to_string(signal), view);
    const int right = Canvas::kWidth - 20 - kLogo.width - 20;
    const int left = right - textWidth(fonts::kRegular23, text.c_str()) - 37;
    for (int i = 0; i < 4; ++i) {
      TEST_ASSERT_TRUE_MESSAGE(canvas.isBlack(left + 8 * i, 67), text.c_str());
      TEST_ASSERT_EQUAL_MESSAGE(i < bars, canvas.isBlack(left + 8 * i, 68 - 4 * (i + 1)),
                                text.c_str());
    }
  }
  StatusView view = statusView();
  view.signal = 0;
  checkStatus("status-no-signal", view);
}

DetailsView detailsView() {
  DetailsView view = {};
  set(view.heading, "Today, Fri 9 October");
  set(view.updated, "Updated 20:06");
  view.currentHour = 20;
  const int temperatures[] = {45, 42, 38, 35, 33, 31, 30, 40, 50, 60, 80, 100,
                              110, 120, 121, 110, 90, 82, 80, 70, 70, 60, 60, 55};
  const int humidity[] = {91, 94, 95, 94, 94, 93, 93, 93, 96, 96, 92, 88,
                          86, 86, 81, 80, 83, 87, 86, 87, 87, 88, 89, 91};
  const int rain[] = {0, 0, 0, 0, 0, 2, 6, 11, 8, 3, 0, 0, 0, 0, 4, 21, 32, 18, 9, 4, 1, 0, 0, 0};
  for (int i = 0; i < DetailsView::kHours; ++i) {
    view.temperatures[i] = temperatures[i];
    view.feelsLike[i] = temperatures[i] - 20 - i % 5 * 4;
    view.humidity[i] = humidity[i];
    view.rain[i] = rain[i];
  }
  view.hasHumidity = view.hasRain = true;
  set(view.temperatureLine, "Temperature 3° to 12°, dots = feels like 1° to 9°");
  set(view.humidityLine, "Humidity 80% to 96%");
  set(view.rainLine, "Rain or snow 11.9 mm, most at 16:00");
  const char* const rows[][2] = {{"Humidity", "87%"},     {"Pressure", "1028 hPa"},
                                 {"Trend", "rising"},     {"Wind", "9 km/h"},
                                 {"Max gust", "23 km/h"}, {"Max UV", "0.7"},
                                 {"Sunrise", "08:16"},    {"Sunset", "15:56"}};
  for (int i = 0; i < DetailsView::kRows; ++i) {
    view.rows[i].label = rows[i][0];
    set(view.rows[i].value, rows[i][1]);
  }
  return view;
}

void test_details() { check("details", drawDetails, detailsView()); }

void test_paused() {
  WeatherView view = tomorrowView();
  view.paused = true;
  set(view.heading, "Sat 10 October");
  set(view.updated, "Paused until 06:06");
  checkBoth("paused", view);
  view = todayView();  // after midnight, with the night's low
  view.paused = true;
  set(view.updated, "Paused until 06:06");
  checkBoth("paused-night", view);
  DetailsView details = detailsView();
  details.paused = true;
  set(details.heading, "Wed 30 September");
  set(details.updated, "Paused until 06:06");
  check("details-paused", drawDetails, details);
}

void test_failed_update() {
  WeatherView view = tomorrowView();
  view.offline = true;
  set(view.updated, "Update failed, data 22:08");
  checkBoth("failed-update", view);
}

void test_details_at_every_hour() {
  DetailsView view = detailsView();
  for (int hour = 0; hour < DetailsView::kHours; ++hour) {
    view.currentHour = hour;
    boxes.clear();
    drawDetails(canvas, view);
    checkLayout("details at " + std::to_string(hour));
  }
}

void test_details_extremes() {
  DetailsView view = detailsView();
  view.offline = true;
  set(view.heading, "Today, Wed 30 September");
  set(view.updated, "Offline, data from Wed 20:00");
  set(view.temperatureLine, "Temperature -28° to -18°, dots = feels like -39° to -29°");
  set(view.humidityLine, "Humidity 100% to 100%");
  set(view.rainLine, "Rain or snow 123.4 mm, most at 20:00");
  set(view.rows[4].value, "154 km/h");
  for (int i = 0; i < DetailsView::kHours; ++i) {
    view.temperatures[i] = i % 2 ? -280 : -180;
    view.feelsLike[i] = i % 2 ? -390 : -290;
    view.humidity[i] = i % 2 ? 100 : 5;
    view.rain[i] = 500;
  }
  check("details-extreme", drawDetails, view);
}

void test_details_unknown_values() {
  DetailsView view = detailsView();
  view.hasHumidity = view.hasRain = false;
  set(view.humidityLine, "Humidity unknown");
  set(view.rainLine, "Rain unknown");
  for (auto& row : view.rows) set(row.value, "-");
  check("details-unknown", drawDetails, view);
}

void drawIconPages(Canvas& target, const int& page) { drawIconPage(target, page); }

void test_icon_pages() {
  int icons = 0;
  for (int page = 0; page < kIconPages; ++page) {
    check("icons-" + std::to_string(page + 1), drawIconPages, page);
    for (const Box& box : boxes) {
      if (box.right - box.left != 80 || box.bottom - box.top != 80) continue;
      ++icons;
    }
  }
  TEST_ASSERT_EQUAL(sizeof(kAllIcons) / sizeof(kAllIcons[0]), icons);
}

void test_battery() {
  StatusView status = statusView();
  set(status.battery, "About 70%, 3.92 V");
  checkStatus("status-battery", status);

  for (WeatherView weather : {todayView(), tomorrowView(), coldView()}) {
    weather.batteryLow = true;
    weather.feelsLike = -20;  // the widest one
    checkBoth("low-battery", weather);
  }
  // The symbol keeps its distance to the text on the left and to the divider
  WeatherView weather = coldView();
  const Box space = {200, 152 - 16, 243, 152};
  check("a-low-battery-cold", drawDayCurve, weather);
  TEST_ASSERT_EQUAL(0, blackPixels(space));
  weather.batteryLow = true;
  check("a-low-battery-cold", drawDayCurve, weather);
  TEST_ASSERT_GREATER_THAN(100, blackPixels(space));
  TEST_ASSERT_EQUAL(0, blackPixels({space.left, space.top, 205, space.bottom}));
  TEST_ASSERT_EQUAL(0, blackPixels({235, space.top, space.right, space.bottom}));

  DetailsView details = detailsView();
  details.batteryLow = true;
  details.offline = true;
  set(details.heading, "Today, Wed 30 September");
  set(details.updated, "Offline, data from Wed 23:08");
  check("details-low-battery", drawDetails, details);

  MessageView message = {};
  set(message.title, "Battery empty, please charge");
  set(message.detail, "The battery voltage is too low. Charge it over USB, then press the rotary switch.");
  check("message-battery", drawMessage, message);
}

void test_status_typical_error() {
  StatusView view = statusView();
  set(view.lastError, "Fri 9 October 07:00: The weather server cannot be reached");
  set(view.note, "SD card not readable, using the last known settings");
  checkStatus("status-error", view);
}

void test_status_widest_texts() {
  StatusView view = statusView();
  const auto fill = [](char* out, size_t size, const char* unit) {
    out[0] = '\0';
    while (strlen(out) + strlen(unit) < size) strcat(out, unit);
  };
  fill(view.network, sizeof(view.network), "Ñg");
  fill(view.place, sizeof(view.place), "Ñg");
  // Accents above, descenders below: the tallest lines
  checkStatus("status-accents", view);
  fill(view.network, sizeof(view.network), "W");
  fill(view.place, sizeof(view.place), "W");
  fill(view.lastError, sizeof(view.lastError), "W");
  fill(view.note, sizeof(view.note), "W");
  checkStatus("status-widest", view);
  fill(view.battery, sizeof(view.battery), "W");
  checkStatus("status-widest-battery", view);
}

void test_status_longest_texts() {
  StatusView view = statusView();
  set(view.network, "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW");
  set(view.place, "Llanfairpwllgwyngyllgogerychwyrndrobwll, United Kingdom, Wales");
  set(view.lastError,
      "Could not reach the weather server through any of the 8 networks: connection timed out (-11)");
  checkStatus("status-long-error", view);
  set(view.note, "SD card not readable, using the last known configuration. WW");
  set(view.version, "1.2.0-beta.12+debug.abcdef0");
  checkStatus("status-long", view);
  set(view.lastError, "");
  checkStatus("status-long-note", view);
}

void test_status_special_characters() {
  StatusView view = {};
  set(view.network, "Caf\xC3\xA9 \xE4\xB8\xAD\xF0\x9F\x98\x80 \xFF");  // CJK, emoji, invalid
  set(view.place, "Łódź, Poland");
  set(view.version, "dev");
  checkStatus("status-characters", view);
}

void test_message() {
  MessageView view = {};
  set(view.title, "No Wi-Fi connection");
  set(view.detail, "None of the 2 configured networks could be reached. Check /config.json on the "
                   "SD card.");
  check("message", drawMessage, view);
}

void test_message_longest_texts() {
  MessageView view = {};
  set(view.title, "WWWWWWWWWWWWWW WWWWWWWWWWWWWWWW WWWWWWWWWWWWWWW");
  set(view.detail,
      "The time zone \"Europe/Berlin\" in /config.json is not a POSIX rule. Use for example "
      "CET-1CEST,M3.5.0,M10.5.0/3 and see the README for a list of common values.");
  check("message-long", drawMessage, view);
  std::string wide(159, 'W');
  set(view.detail, wide.c_str());
  check("message-widest", drawMessage, view);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_canvas_format);
  RUN_TEST(test_utf8_decoding);
  RUN_TEST(test_invalid_utf8_gives_replacements_and_terminates);
  RUN_TEST(test_fonts_contain_needed_characters);
  RUN_TEST(test_icons);
  RUN_TEST(test_freezing_rain);
  RUN_TEST(test_today);
  RUN_TEST(test_today_at_every_hour);
  RUN_TEST(test_past_hours_are_faded);
  RUN_TEST(test_axis_keeps_its_ends_outside_the_chart_hours);
  RUN_TEST(test_night_low_stands_out_when_roads_may_freeze);
  RUN_TEST(test_line_at_100_percent_rain);
  RUN_TEST(test_current_hour_is_highlighted_on_the_axis);
  RUN_TEST(test_random_days);
  RUN_TEST(test_afternoon);
  RUN_TEST(test_tomorrow);
  RUN_TEST(test_offline);
  RUN_TEST(test_extreme_cold);
  RUN_TEST(test_extreme_cold_tomorrow);
  RUN_TEST(test_heat);
  RUN_TEST(test_full_rain_and_flat_temperature);
  RUN_TEST(test_night);
  RUN_TEST(test_falling_temperature_and_missing_days);
  RUN_TEST(test_bitmap);
  RUN_TEST(test_status);
  RUN_TEST(test_status_signal);
  RUN_TEST(test_details);
  RUN_TEST(test_paused);
  RUN_TEST(test_failed_update);
  RUN_TEST(test_details_at_every_hour);
  RUN_TEST(test_details_extremes);
  RUN_TEST(test_details_unknown_values);
  RUN_TEST(test_icon_pages);
  RUN_TEST(test_status_typical_error);
  RUN_TEST(test_battery);
  RUN_TEST(test_status_widest_texts);
  RUN_TEST(test_status_longest_texts);
  RUN_TEST(test_status_special_characters);
  RUN_TEST(test_message);
  RUN_TEST(test_message_longest_texts);
  return UNITY_END();
}
