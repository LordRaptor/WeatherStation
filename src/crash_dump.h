#pragma once

// The SDK writes the task stacks to flash when the firmware crashes, and they can contain a Wi-Fi
// password. Logs a summary and erases the dump, if there is one.
void eraseCrashDump();
