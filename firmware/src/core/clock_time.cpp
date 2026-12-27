#include "core/clock_time.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace clock_time {

namespace {

constexpr int32_t DAY = 86400;

int64_t floorDiv(int64_t a, int64_t b) {
    return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0);
}

bool readNumber(const char*& p, int limit, int& out) {
    if (!isdigit(static_cast<unsigned char>(*p))) return false;
    int value = 0;
    while (isdigit(static_cast<unsigned char>(*p))) {
        value = value * 10 + (*p++ - '0');
        if (value > limit) return false;
    }
    out = value;
    return true;
}

// [+-]hh[:mm[:ss]]
bool readSeconds(const char*& p, int32_t& out) {
    int sign = 1;
    if (*p == '+' || *p == '-') sign = (*p++ == '-') ? -1 : 1;
    int hours = 0, minutes = 0, seconds = 0;
    if (!readNumber(p, 167, hours)) return false;
    if (*p == ':' && !readNumber(++p, 59, minutes)) return false;
    if (*p == ':' && !readNumber(++p, 59, seconds)) return false;
    out = sign * (hours * 3600 + minutes * 60 + seconds);
    return true;
}

bool skipName(const char*& p) {
    const char* start = p;
    if (*p == '<') {
        while (*p && *p != '>') ++p;
        if (*p != '>') return false;
        ++p;
        return p - start > 2;
    }
    while (isalpha(static_cast<unsigned char>(*p))) ++p;
    return p - start >= 3;
}

// ,Mm.w.d[/time]
bool readChange(const char*& p, TimeZone::Change& out) {
    if (*p++ != ',') return false;
    if (*p++ != 'M') return false;
    if (!readNumber(p, 12, out.month) || out.month < 1 || *p++ != '.') return false;
    if (!readNumber(p, 5, out.week) || out.week < 1 || *p++ != '.') return false;
    if (!readNumber(p, 6, out.weekday)) return false;
    out.seconds = 7200;
    return *p != '/' || readSeconds(++p, out.seconds);
}

int weekdayOf(int64_t days) {
    return static_cast<int>(((days + 4) % 7 + 7) % 7);  // 1 January 1970 was a Thursday
}

void dateFromDays(int64_t days, int& year, int& month, int& day) {
    // Counts in 400-year blocks that start on 1 March, so a leap day is always the last day.
    days += 719468;
    const int64_t era = floorDiv(days, 146097);
    const int dayOfEra = static_cast<int>(days - era * 146097);
    const int yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const int dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const int m = (5 * dayOfYear + 2) / 153;
    day = dayOfYear - (153 * m + 2) / 5 + 1;
    month = m < 10 ? m + 3 : m - 9;
    year = static_cast<int>(era * 400) + yearOfEra + (month <= 2 ? 1 : 0);
}

int daysInMonth(int year, int month) {
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return month == 2 && leap ? 29 : days[month - 1];
}

int64_t changeMoment(int year, const TimeZone::Change& c, int32_t offsetBefore) {
    const int64_t first = daysFromDate(year, c.month, 1);
    int day = 1 + (c.weekday - weekdayOf(first) + 7) % 7 + (c.week - 1) * 7;
    while (day > daysInMonth(year, c.month)) day -= 7;
    return (first + day - 1) * DAY + c.seconds - offsetBefore;
}

bool isSummer(int64_t utc, const TimeZone& zone) {
    int year, month, day;
    dateFromDays(floorDiv(utc + zone.standardOffset, DAY), year, month, day);
    const int64_t start = changeMoment(year, zone.summerStart, zone.standardOffset);
    const int64_t end = changeMoment(year, zone.summerEnd, zone.summerOffset);
    // In the south, summer time runs over New Year, so its end comes first in the calendar.
    return start < end ? (utc >= start && utc < end) : (utc >= start || utc < end);
}

}  // namespace

bool parseZone(const char* rule, TimeZone& out) {
    TimeZone zone;
    const char* p = rule;
    int32_t west = 0;
    if (!skipName(p) || !readSeconds(p, west)) return false;
    zone.standardOffset = -west;  // POSIX counts west of Greenwich as positive
    if (*p) {
        if (!skipName(p)) return false;
        zone.summerOffset = zone.standardOffset + 3600;
        if (*p != ',') {
            if (!readSeconds(p, west)) return false;
            zone.summerOffset = -west;
        }
        if (!readChange(p, zone.summerStart) || !readChange(p, zone.summerEnd)) return false;
        zone.hasSummer = true;
    }
    if (*p) return false;
    out = zone;
    return true;
}

int64_t daysFromDate(int year, int month, int day) {
    year -= month <= 2 ? 1 : 0;
    const int64_t era = floorDiv(year, 400);
    const int yearOfEra = static_cast<int>(year - era * 400);
    const int dayOfYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
    const int dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

int isoWeek(int year, int month, int day) {
    // The week belongs to the year that holds its Thursday.
    const int64_t days = daysFromDate(year, month, day);
    const int64_t thursday = days - (weekdayOf(days) + 6) % 7 + 3;
    int y, m, d;
    dateFromDays(thursday, y, m, d);
    return static_cast<int>((thursday - daysFromDate(y, 1, 1)) / 7) + 1;
}

LocalTime toLocal(int64_t utc, const TimeZone& zone) {
    const int32_t offset = zone.hasSummer && isSummer(utc, zone) ? zone.summerOffset : zone.standardOffset;
    const int64_t local = utc + offset;
    const int64_t days = floorDiv(local, DAY);
    const int seconds = static_cast<int>(local - days * DAY);
    LocalTime t;
    dateFromDays(days, t.year, t.month, t.day);
    t.hour = seconds / 3600;
    t.minute = seconds / 60 % 60;
    t.second = seconds % 60;
    t.weekday = weekdayOf(days);
    t.week = isoWeek(t.year, t.month, t.day);
    return t;
}

const char* weekdayName(int weekday) {
    static const char* const names[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                        "Thursday", "Friday", "Saturday"};
    return names[weekday % 7];
}

const char* monthName(int month) {
    static const char* const names[] = {"January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December"};
    return names[(month + 11) % 12];
}

void formatDate(char* out, size_t size, const LocalTime& t, DateFormat format) {
    switch (format) {
        case DateFormat::MonthNameDay:
            snprintf(out, size, "%s %d, %d", monthName(t.month), t.day, t.year);
            break;
        case DateFormat::Iso:
            snprintf(out, size, "%04d-%02d-%02d", t.year, t.month, t.day);
            break;
        case DateFormat::Dots:
            snprintf(out, size, "%02d.%02d.%04d", t.day, t.month, t.year);
            break;
        case DateFormat::SlashDayFirst:
            snprintf(out, size, "%02d/%02d/%04d", t.day, t.month, t.year);
            break;
        case DateFormat::SlashMonthFirst:
            snprintf(out, size, "%02d/%02d/%04d", t.month, t.day, t.year);
            break;
        default:
            snprintf(out, size, "%d %s %d", t.day, monthName(t.month), t.year);
            break;
    }
}

void formatTime(char* out, size_t size, const LocalTime& t, bool hour24) {
    if (hour24) {
        snprintf(out, size, "%02d:%02d", t.hour, t.minute);
    } else {
        snprintf(out, size, "%d:%02d", t.hour % 12 == 0 ? 12 : t.hour % 12, t.minute);
    }
}

const char* amPm(const LocalTime& t) { return t.hour < 12 ? "AM" : "PM"; }

}  // namespace clock_time
