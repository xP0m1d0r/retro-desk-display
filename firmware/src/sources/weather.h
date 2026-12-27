// Weather from Open-Meteo: which request to send, and how to read the answer.
// No network code in here. core/fetcher.cpp does the talking.
#pragma once
#include <stddef.h>

#include "core/model.h"
#include "sources/source.h"

namespace weather {

constexpr const char* HOST = "api.open-meteo.com";

bool wanted(const Settings& s);
bool buildPath(const Settings& s, char* out, size_t size);
bool parse(const char* json, size_t length, Weather& out);
bool accept(const char* json, size_t length, const Moment& now, Data& data);
void forget(Data& data);

enum class Sky { Clear, PartlyCloudy, Cloudy, Fog, Drizzle, Rain, Snow, Storm, Unknown };
Sky sky(int code);
const char* description(int code);

}  // namespace weather
