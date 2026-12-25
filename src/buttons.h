#pragma once

#include <cstdint>

enum class Button : uint8_t { Menu, Exit, Up, Down, Press };

struct ButtonPress {
  Button button;
  uint32_t time;  // millis()
};

// Collects presses in the background from here on, including the ones that woke the board.
void beginButtons();

// Waits up to `timeoutMs` for the next press.
bool nextPress(ButtonPress& press, uint32_t timeoutMs);

// Waits until no button is down. Returns early, with false, if there is a new press to handle.
bool waitForRelease(uint32_t timeoutMs);

// GPIO mask of the buttons that are up and can wake the board.
uint64_t releasedButtonMask();
