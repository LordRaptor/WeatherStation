#pragma once

#include "core/views.h"
#include "ui/canvas.h"

struct StatusView {
  char network[33];
  char place[64];
  char lastUpdate[32];
  char lastNtpSync[32];
  char nextUpdate[32];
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
void drawStatus(Canvas& canvas, const StatusView& view);
void drawMessage(Canvas& canvas, const MessageView& view);
