// Sets the clock from a time server. The time is UTC; core/clock_time turns it into local time.
#pragma once
#include <stdint.h>

namespace time_sync {

// Call often while online. Asks again every 30 seconds until the first answer.
void step(int64_t nowMs, const char* server);

bool known();   // false until the first good answer after the start
int64_t utc();  // 0 while the time is not known

}  // namespace time_sync
