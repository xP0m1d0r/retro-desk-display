// Local time, time zones and date texts. No Arduino, no hardware.
//
// WHY: our own time zone code instead of setenv("TZ") and localtime_r(),
// see AI.md "Own time zone code instead of the C library"
#pragma once
#include <stddef.h>
#include <stdint.h>

struct LocalTime {
    int year = 1970;
    int month = 1;    // 1-12
    int day = 1;      // 1-31
    int hour = 0;     // 0-23
    int minute = 0;
    int second = 0;
    int weekday = 4;  // 0 = Sunday
    int week = 1;     // ISO week, 1-53
};

// One POSIX time zone rule such as "CET-1CEST,M3.5.0,M10.5.0/3".
struct TimeZone {
    struct Change {
        int month = 0;
        int week = 0;      // 1-5, 5 = last
        int weekday = 0;   // 0 = Sunday
        int32_t seconds = 7200;  // after midnight, may be negative or more than a day
    };
    int32_t standardOffset = 0;  // seconds east of UTC
    int32_t summerOffset = 0;
    bool hasSummer = false;
    Change summerStart;
    Change summerEnd;
};

enum class DateFormat : uint8_t { DayMonthName, MonthNameDay, Iso, Dots, SlashDayFirst, SlashMonthFirst, Count };

namespace clock_time {

// Before this moment (1 January 2026) a clock value is not believable.
constexpr int64_t EARLIEST_VALID_UTC = 1767225600;

bool parseZone(const char* rule, TimeZone& out);
LocalTime toLocal(int64_t utc, const TimeZone& zone);

int64_t daysFromDate(int year, int month, int day);  // days since 1 January 1970
int isoWeek(int year, int month, int day);

const char* weekdayName(int weekday);
const char* monthName(int month);

void formatDate(char* out, size_t size, const LocalTime& t, DateFormat format);
void formatTime(char* out, size_t size, const LocalTime& t, bool hour24);  // "9:05" or "09:05"
const char* amPm(const LocalTime& t);

}  // namespace clock_time
