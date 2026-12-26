#pragma once

#include <cstdint>

// Measures the battery through the voltage divider on IO8, see docs/battery.md. Call it while the
// radio is off, as its current pulls the voltage down. Returns millivolts, 0 if nothing plausible is
// connected. Takes about 0.1 s.
uint16_t measureBattery(float calibration);
