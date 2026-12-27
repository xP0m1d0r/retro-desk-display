// Settings and the reason of the last restart, kept in flash.
#pragma once
#include <stddef.h>

#include "core/settings.h"

namespace storage {

void begin();
// False: nothing stored or damaged, `out` holds the factory settings.
bool load(Settings& out);
// Writes only when something changed, reads it back, and returns false when that fails.
bool save(const Settings& s);
// The only way to change settings: check, save, then use. On false nothing has changed.
bool change(JsonObjectConst in, char* error, size_t errorSize);
void eraseAll();

void saveRestartReason(const char* reason);
void takeRestartReason(char* out, size_t size);  // reads and removes it

}  // namespace storage
