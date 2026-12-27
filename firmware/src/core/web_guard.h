// Decides if a web request may pass. Pure functions, the web server in net/web.cpp calls them.
//
// WHY: the checks look strict for a home gadget, see AI.md "DON'T loosen the checks on web requests"
#pragma once
#include <stddef.h>

namespace web_guard {

// Only names that a stranger's DNS server cannot point at this device:
// an IP address, a single word, or a name that exists only in home networks.
bool hostAllowed(const char* host);

// For requests that change something. `origin` and `contentType` may be nullptr.
// Returns nullptr when the request is fine, otherwise the reason.
const char* writeProblem(const char* host, const char* origin, const char* contentType);

// `header` is the value of "Authorization". The user name does not matter.
bool passwordOk(const char* header, const char* password);

// A random password without letters that look alike. `random` holds size - 1 random bytes.
void makePassword(char* out, size_t size, const unsigned char* random);

}  // namespace web_guard
