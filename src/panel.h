#pragma once

#include "ui/canvas.h"

// Shows the canvas, then hibernates the panel. A full refresh takes about 2 s and flickers. If
// `previous` is what the panel shows now, a fast refresh is used, which can leave faint traces.
void showOnPanel(const Canvas& canvas, const Canvas* previous = nullptr);
