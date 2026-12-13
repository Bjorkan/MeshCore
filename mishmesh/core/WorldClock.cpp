#include <mishmesh/core/WorldClock.h>
#include <mishmesh/core/TimeFormat.h>
#include <stdio.h>

namespace mishmesh {

// Compact offsets/rules only; no city names or world-clock database.
// Saved tz_city indices remain valid through this legacy numeric mapping.
static const ZoneRule kZones[] = {
  { 0, DST_NONE },
  { 0, DST_EU },
  { 4, DST_EU },
  { 4, DST_NONE },
  { 8, DST_EU },
  { 8, DST_EG },
  { 8, DST_NONE },
  { 12, DST_NONE },
  { 14, DST_NONE },
  { 16, DST_NONE },
  { 20, DST_NONE },
  { 22, DST_NONE },
  { 23, DST_NONE },
  { 24, DST_NONE },
  { 26, DST_NONE },
  { 28, DST_NONE },
  { 32, DST_NONE },
  { 36, DST_NONE },
  { 38, DST_AU },
  { 40, DST_NONE },
  { 40, DST_AU },
  { 48, DST_NZ },
  { -40, DST_NONE },
  { -36, DST_US },
  { -32, DST_US },
  { -28, DST_NONE },
  { -28, DST_US },
  { -24, DST_US },
  { -24, DST_NONE },
  { -20, DST_US },
  { -20, DST_NONE },
  { -16, DST_CL },
  { -16, DST_US },
  { -12, DST_NONE },
};
static const uint8_t kLegacyZone[] = {
  0, 1, 1, 0, 2, 2, 2, 2, 2, 2, 2, 3, 4, 4, 4, 5, 6, 7, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15, 15, 16, 16, 16, 16, 16, 16, 17, 17, 18, 19, 20, 20, 21, 22, 23, 24, 24, 25, 26, 27, 28, 29, 29, 30, 30, 31, 32, 33, 33
};
static const uint8_t kCanonical[] = {
  0, 1, 4, 11, 12, 15, 16, 17, 20, 21, 22, 23, 24, 25, 26, 27, 29, 35, 37, 38, 39, 41, 42, 43, 44, 46, 47, 48, 49, 50, 52, 54, 55, 56
};

int worldCityCount() { return sizeof(kLegacyZone); }
int timezoneOptionCount() { return sizeof(kCanonical); }
int timezoneOptionId(int row) {
  return row >= 0 && row < timezoneOptionCount() ? kCanonical[row] : 0;
}
int timezoneOptionRow(int legacyId) {
  if (legacyId < 0 || legacyId >= worldCityCount()) return -1;
  return kLegacyZone[legacyId];
}
static ZoneRule zoneRule(int i) {
  if (i < 0 || i >= worldCityCount()) i = 0;
  return kZones[kLegacyZone[i]];
}
const char* formatTimezoneLabel(int id, char* out, int cap) {
  if (!out || cap <= 0) return "";
  ZoneRule z = zoneRule(id);
  char off[12];
  formatOffset(off, sizeof(off), z.quarters * 15);
  static const char* const names[] = {"", " US", " EU", " AU", " NZ", " CL", " EG"};
  snprintf(out, cap, "%s%s", off, names[z.dstRule]);
  return out;
}

static uint8_t weekdayOf(int16_t year, uint8_t month, uint8_t day) {
  LocalTime lt{};
  lt.year = year; lt.month = month; lt.day = day;
  return applyTz(composeUtc(lt, 0), 0).weekday;
}

// Day-of-month of the nth (1-based) `wd` (0=Sun) in the month.
static uint8_t nthWeekday(int16_t y, uint8_t m, uint8_t wd, int nth) {
  uint8_t w1 = weekdayOf(y, m, 1);
  return (uint8_t)(1 + ((wd + 7 - w1) % 7) + 7 * (nth - 1));
}

static uint8_t lastWeekday(int16_t y, uint8_t m, uint8_t wd) {
  uint8_t dim = daysInMonth(y, m);
  uint8_t wl = weekdayOf(y, m, dim);
  return (uint8_t)(dim - ((wl + 7 - wd) % 7));
}

static bool afterOrAt(const LocalTime& lt, uint8_t mo, uint8_t d, uint8_t h) {
  if (lt.month != mo) return lt.month > mo;
  if (lt.day != d) return lt.day > d;
  return lt.hour >= h;
}

static bool inDst(uint8_t rule, uint32_t epochUtc, int16_t baseOff) {
  if (rule == DST_NONE) return false;
  if (rule == DST_EU) {   // EU switches at a common UTC instant, not local time
    LocalTime u = applyTz(epochUtc, 0);
    return afterOrAt(u, 3, lastWeekday(u.year, 3, 0), 1) &&
           !afterOrAt(u, 10, lastWeekday(u.year, 10, 0), 1);
  }
  LocalTime lt = applyTz(epochUtc, baseOff);   // local standard time
  switch (rule) {
    case DST_US:
      return afterOrAt(lt, 3, nthWeekday(lt.year, 3, 0, 2), 2) &&
             !afterOrAt(lt, 11, nthWeekday(lt.year, 11, 0, 1), 2);
    case DST_AU:   // southern hemisphere: the DST span crosses new year
      return afterOrAt(lt, 10, nthWeekday(lt.year, 10, 0, 1), 2) ||
             !afterOrAt(lt, 4, nthWeekday(lt.year, 4, 0, 1), 3);
    case DST_NZ:
      return afterOrAt(lt, 9, lastWeekday(lt.year, 9, 0), 2) ||
             !afterOrAt(lt, 4, nthWeekday(lt.year, 4, 0, 1), 3);
    case DST_CL:
      return afterOrAt(lt, 9, nthWeekday(lt.year, 9, 0, 1), 0) ||
             !afterOrAt(lt, 4, nthWeekday(lt.year, 4, 0, 1), 0);
    case DST_EG:   // Friday=5, Thursday=4; ends at the end of the last Thursday
      return afterOrAt(lt, 4, lastWeekday(lt.year, 4, 5), 0) &&
             !afterOrAt(lt, 10, (uint8_t)(lastWeekday(lt.year, 10, 4) + 1), 0);
  }
  return false;
}

int16_t worldCityOffsetNow(int i, uint32_t epochUtc) {
  const ZoneRule c = zoneRule(i);
  int16_t base = c.quarters * 15;
  if (epochUtc == 0) return base;
  return (int16_t)(base + (inDst(c.dstRule, epochUtc, base) ? 60 : 0));
}

int16_t resolveTzOffset(int cityIndex, int16_t fixedMinutes, uint32_t epochUtc) {
  if (cityIndex < 0 || cityIndex >= worldCityCount()) return fixedMinutes;
  return worldCityOffsetNow(cityIndex, epochUtc);
}

}  // namespace mishmesh
