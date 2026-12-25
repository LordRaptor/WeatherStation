#pragma once

// Call before a button changes the state: draws again, in memory, what the panel shows. Fast
// refreshes need the old image, which does not survive deep sleep.
void recallScreen();

// Draws the screen that fits the state and shows it on the panel. Without `force` the panel is left
// alone if it already shows the same image. `clean` asks for a full refresh.
void renderScreen(bool force, bool clean);
