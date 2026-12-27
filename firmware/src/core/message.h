// Checks a message from the network before it reaches the display.
#pragma once
#include "core/model.h"

namespace message {

constexpr int MAX_LINES = 10;

// Returns nullptr when everything is fine, otherwise the reason. `out` is only changed
// when the message is fine. An empty text removes the message.
const char* set(const char* text, Message& out);

}  // namespace message
