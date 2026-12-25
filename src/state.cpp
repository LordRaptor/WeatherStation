#include "state.h"

#include <esp_attr.h>

#include <ctime>
#include <type_traits>

#include "debug_log.h"

static_assert(std::is_trivially_copyable<State>::value, "lives in RTC memory");
static_assert(sizeof(State) < 6 * 1024, "RTC memory has 8 KB, shared with the system");

static constexpr uint32_t kMagic = 0x57535431;
static constexpr uint32_t kLayout = (1u << 16) | sizeof(State);  // raise when fields change meaning
static constexpr uint32_t kEarliestTime = 1767225600;            // 2026-01-01

RTC_DATA_ATTR State state;

void initState() {
  if (state.magic == kMagic && state.layout == kLayout) return;
  LOG("No stored state");
  state = State{};
  state.magic = kMagic;
  state.layout = kLayout;
}

uint32_t currentTime() { return static_cast<uint32_t>(time(nullptr)); }

bool isClockSet() { return currentTime() >= kEarliestTime; }
