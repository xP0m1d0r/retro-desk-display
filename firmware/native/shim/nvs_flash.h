#pragma once
#include "Preferences.h"

inline void nvs_flash_deinit() {}
inline void nvs_flash_init() {}
inline void nvs_flash_erase() { fakeFlash = FakeFlash(); }
