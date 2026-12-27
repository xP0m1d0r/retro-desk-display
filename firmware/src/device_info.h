// Version, crash counter and why the device started. Filled once in main.cpp.
#pragma once
#include <stdint.h>

namespace device_info {

constexpr const char* VERSION = "1.0.0";

const char* lastRestart();
uint32_t crashes();

}  // namespace device_info
