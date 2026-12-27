// The list of web APIs. They are asked one after the other, never two at once.
#include "sources/source.h"
#include "sources/weather.h"

const Source SOURCES[SOURCE_COUNT] = {
    {"weather", weather::HOST, 30, weather::wanted, weather::buildPath, weather::accept, weather::forget},
};
