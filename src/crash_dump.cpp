#include "crash_dump.h"

#include <esp_core_dump.h>
#include <esp_partition.h>

#include <algorithm>
#include <iterator>

#include "debug_log.h"

static void logSummary() {
#if DEBUG
  static esp_core_dump_summary_t summary;
  if (esp_core_dump_get_summary(&summary) != ESP_OK) {
    LOG("Crash dump: not readable");
    return;
  }
  LOG("Crash dump: task %s, PC 0x%08x, app %.16s", summary.exc_task,
      static_cast<unsigned>(summary.exc_pc), reinterpret_cast<char*>(summary.app_elf_sha256));
  for (uint32_t i = 0; i < summary.exc_bt_info.depth; ++i) {
    LOG("  called from 0x%08x", static_cast<unsigned>(summary.exc_bt_info.bt[i]));
  }
#endif
}

void eraseCrashDump() {
  const esp_partition_t* const partition = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, nullptr);
  if (partition == nullptr) return;

  // The header is written last, so also look at the data behind it to find an unfinished dump
  uint8_t start[64];
  if (esp_partition_read(partition, 0, start, sizeof(start)) != ESP_OK) return;
  if (std::all_of(std::begin(start), std::end(start), [](uint8_t b) { return b == 0xFF; })) return;

  logSummary();
  const esp_err_t result = esp_partition_erase_range(partition, 0, partition->size);
  LOG("Crash dump: %s", result == ESP_OK ? "erased" : "could not be erased");
  (void)result;
}
