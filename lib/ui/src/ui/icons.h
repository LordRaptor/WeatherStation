#pragma once

#include "core/views.h"
#include "ui/canvas.h"

// Draws the icon into a square of `size` pixels, usable from about 40 pixels.
void drawIcon(Canvas& canvas, Icon icon, int x, int y, int size);
