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

enum class ButtonState { Released, Pressed, Stuck };

// Waits until no button is down. Returns early, with Pressed, if there is a new press to handle.
// After the timeout a button is Stuck: held down or chattering.
ButtonState waitForRelease(uint32_t timeoutMs);

// GPIO mask of the buttons that can wake the board: those that are up and, with `onlyQuiet`, have
// not changed for a while. Others would wake it at once, over and over.
uint64_t wakeButtonMask(bool onlyQuiet);

bool isPressWaiting();
