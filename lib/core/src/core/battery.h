#pragma once

#include <cstdint>

// Charge of a LiPo cell at rest. Millivolts of 0 mean that the voltage is unknown, which is neither
// low nor empty.

// In steps of 10, as the voltage says little between 20% and 60%.
int batteryPercent(uint16_t millivolts);

// Time to charge. `wasLow` is the previous result, so that the symbol does not come and go.
bool isBatteryLow(uint16_t millivolts, bool wasLow);

// Time to stop updating, because a deep discharge damages the cell.
bool isBatteryEmpty(uint16_t millivolts, bool wasEmpty);
