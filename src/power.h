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

// Turns everything off and sleeps until the time is over or a button is pressed. Wait for the
// buttons to be released first: one that is down cannot wake the board. `crashed` keeps the crash
// count.
[[noreturn]] void enterDeepSleep(uint32_t seconds, bool crashed = false);
