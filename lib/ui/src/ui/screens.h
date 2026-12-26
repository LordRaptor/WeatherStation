#pragma once

#include "core/views.h"
#include "ui/canvas.h"

struct StatusView {
  char network[33];
  int signal;  // dBm, 0 = unknown
  char place[64];
  char lastUpdate[32];
  char lastNtpSync[32];
  char nextUpdate[32];
  char battery[32];  // empty without a battery monitor
  char lastError[96];
  char note[64];
  char version[32];
};

struct MessageView {
  char title[48];
  char detail[160];  // the screen adds "Press the rotary switch to retry"
};

void drawDayCurve(Canvas& canvas, const WeatherView& view);
void drawDayParts(Canvas& canvas, const WeatherView& view);
void drawDetails(Canvas& canvas, const DetailsView& view);

// Explains the weather icons. `page` counts from 0.
constexpr int kIconPages = 2;
void drawIconPage(Canvas& canvas, int page);

void drawStatus(Canvas& canvas, const StatusView& view);
void drawMessage(Canvas& canvas, const MessageView& view);
