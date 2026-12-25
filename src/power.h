#pragma once

#include <cstdint>

// Sets the power switches and releases the pins held during deep sleep. Call first.
void beginPower();

// Restarts the time limit for being awake. When it runs out the firmware counts as crashed.
void extendAwakeLimit();

// Number of boots in a row that ended in a crash, a watchdog reset or a brownout.
uint32_t crashCount();

// 10 minutes, then 20, then 60. For wakes that cannot follow the schedule.
uint32_t retryDelay(uint32_t failures);

// Turns everything off and sleeps until the time is over or one of `wakeButtons` is pressed, a GPIO
// mask from wakeButtonMask(). `crashed` keeps the crash count.
[[noreturn]] void enterDeepSleep(uint32_t seconds, uint64_t wakeButtons, bool crashed = false);
