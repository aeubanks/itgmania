#include "DateTime.h"

#include <charconv>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>
#include <system_error>

#include "EnumHelper.h"
#include "LuaManager.h"
#include "RageUtil.h"
#include "StdString.h"
#include "global.h"

DateTime::DateTime() { Init(); }

void DateTime::Init() { ZERO(*this); }

bool DateTime::operator<(const DateTime& other) const {
  if (tm_year_ != other.tm_year_) {
    return tm_year_ < other.tm_year_;
  }
  if (tm_mon_ != other.tm_mon_) {
    return tm_mon_ < other.tm_mon_;
  }
  if (tm_mday_ != other.tm_mday_) {
    return tm_mday_ < other.tm_mday_;
  }
  if (tm_hour_ != other.tm_hour_) {
    return tm_hour_ < other.tm_hour_;
  }
  if (tm_min_ != other.tm_min_) {
    return tm_min_ < other.tm_min_;
  }
  if (tm_sec_ != other.tm_sec_) {
    return tm_sec_ < other.tm_sec_;
  }
  return false;
}

bool DateTime::operator==(const DateTime& other) const {
  if (tm_year_ != other.tm_year_) {
    return false;
  }
  if (tm_mon_ != other.tm_mon_) {
    return false;
  }
  if (tm_mday_ != other.tm_mday_) {
    return false;
  }
  if (tm_hour_ != other.tm_hour_) {
    return false;
  }
  if (tm_min_ != other.tm_min_) {
    return false;
  }
  if (tm_sec_ != other.tm_sec_) {
    return false;
  }
  return true;
}

bool DateTime::operator!=(const DateTime& other) const {
  return !(*this == other);
}

bool DateTime::operator>(const DateTime& other) const {
  if (tm_year_ != other.tm_year_) {
    return tm_year_ > other.tm_year_;
  }
  if (tm_mon_ != other.tm_mon_) {
    return tm_mon_ > other.tm_mon_;
  }
  if (tm_mday_ != other.tm_mday_) {
    return tm_mday_ > other.tm_mday_;
  }
  if (tm_hour_ != other.tm_hour_) {
    return tm_hour_ > other.tm_hour_;
  }
  if (tm_min_ != other.tm_min_) {
    return tm_min_ > other.tm_min_;
  }
  if (tm_sec_ != other.tm_sec_) {
    return tm_sec_ > other.tm_sec_;
  }
  return false;
}

DateTime DateTime::GetNowDateTime() {
  time_t now = time(nullptr);
  tm tNow;
  localtime_r(&now, &tNow);
  DateTime dtNow;
#define COPY_M(v) dtNow.v##_ = tNow.v;
  COPY_M(tm_year);
  COPY_M(tm_mon);
  COPY_M(tm_mday);
  COPY_M(tm_hour);
  COPY_M(tm_min);
  COPY_M(tm_sec);
#undef COPY_M
  return dtNow;
}

DateTime DateTime::GetNowDate() {
  DateTime t_now = GetNowDateTime();
  t_now.StripTime();
  return t_now;
}

void DateTime::StripTime() {
  tm_hour_ = 0;
  tm_min_ = 0;
  tm_sec_ = 0;
}

namespace {

char* AppendInt(char* p, char* end, int value) {
  auto result = std::to_chars(p, end, value);
  return result.ptr;
}

char* AppendTwoDigits(char* p, char* end, int value) {
  if (value >= 0 && value < 100) {
    *p++ = static_cast<char>('0' + value / 10);
    *p++ = static_cast<char>('0' + value % 10);
    return p;
  }
  return AppendInt(p, end, value);
}

void SkipAsciiSpace(const char*& p, const char* end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ||
                     *p == '\v' || *p == '\f')) {
    ++p;
  }
}

bool ParseSignedInt(const char*& p, const char* end, int& out) {
  SkipAsciiSpace(p, end);
  if (p + 1 < end && *p == '+' && p[1] >= '0' && p[1] <= '9') {
    ++p;
  }
  auto result = std::from_chars(p, end, out);
  if (result.ec != std::errc() || result.ptr == p) {
    return false;
  }
  p = result.ptr;
  return true;
}

}  // namespace

// Common SQL/XML format: "YYYY-MM-DD HH:MM:SS"
std::string DateTime::GetString() const {
  char buf[64];
  char* p = buf;
  char* end = buf + sizeof(buf);

  p = AppendInt(p, end, tm_year_ + 1900);
  *p++ = '-';
  p = AppendTwoDigits(p, end, tm_mon_ + 1);
  *p++ = '-';
  p = AppendTwoDigits(p, end, tm_mday_);

  if (tm_hour_ != 0 || tm_min_ != 0 || tm_sec_ != 0) {
    *p++ = ' ';
    p = AppendTwoDigits(p, end, tm_hour_);
    *p++ = ':';
    p = AppendTwoDigits(p, end, tm_min_);
    *p++ = ':';
    p = AppendTwoDigits(p, end, tm_sec_);
  }

  return std::string(buf, static_cast<size_t>(p - buf));
}

bool DateTime::FromString(std::string_view date_time) {
  Init();

  const char* p = date_time.data();
  const char* end = p + date_time.size();

  int year = 0;
  int mon = 0;
  int mday = 0;
  if (!ParseSignedInt(p, end, year) || p >= end || *p++ != '-' ||
      !ParseSignedInt(p, end, mon) || p >= end || *p++ != '-' ||
      !ParseSignedInt(p, end, mday)) {
    return false;
  }

  tm_year_ = year - 1900;
  tm_mon_ = mon - 1;
  tm_mday_ = mday;

  int hour = 0;
  int min = 0;
  int sec = 0;
  const char* time_p = p;
  if (ParseSignedInt(time_p, end, hour) && time_p < end && *time_p++ == ':' &&
      ParseSignedInt(time_p, end, min) && time_p < end && *time_p++ == ':' &&
      ParseSignedInt(time_p, end, sec)) {
    tm_hour_ = hour;
    tm_min_ = min;
    tm_sec_ = sec;
  }

  return true;
}

static const std::string LAST_DAYS_NAME[NUM_LAST_DAYS] = {
    "Today", "Yesterday", "Day2Ago", "Day3Ago", "Day4Ago", "Day5Ago", "Day6Ago",
};

std::string LastDayToString(int last_day_index) {
  return LAST_DAYS_NAME[last_day_index];
}

static const char* DAY_OF_WEEK_TO_NAME[DAYS_IN_WEEK] = {
    "Sunday",   "Monday", "Tuesday",  "Wednesday",
    "Thursday", "Friday", "Saturday",
};

std::string DayOfWeekToString(int day_of_week_index) {
  return DAY_OF_WEEK_TO_NAME[day_of_week_index];
}

std::string HourInDayToString(int hour_in_day_index) {
  return ssprintf("Hour%02d", hour_in_day_index);
}

static const char* MonthNames[] = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December",
};
XToString(Month);
XToLocalizedString(Month);
LuaXType(Month);

std::string LastWeekToString(int last_week_index) {
  switch (last_week_index) {
    case 0:
      return "ThisWeek";
      break;
    case 1:
      return "LastWeek";
      break;
    default:
      return ssprintf("Week%02dAgo", last_week_index);
      break;
  }
}

std::string LastDayToLocalizedString(int last_day_index) {
  std::string s = LastDayToString(last_day_index);
  Replace(s, "Day", "");
  Replace(s, "Ago", " Ago");
  return s;
}

std::string LastWeekToLocalizedString(int last_week_index) {
  std::string s = LastWeekToString(last_week_index);
  Replace(s, "Week", "");
  Replace(s, "Ago", " Ago");
  return s;
}

std::string HourInDayToLocalizedString(int hour_index) {
  int begin_hour = hour_index;
  begin_hour--;
  wrap(begin_hour, 24);
  begin_hour++;

  return ssprintf("%02d:00+", begin_hour);
}

tm AddDays(tm start, int days_to_move) {
  /*
   * This causes problems on macOS, which doesn't correctly handle range that
   * are below their normal values (eg. mday = 0).  According to the manpage, it
   * should adjust them:
   *
   * "If structure members are outside their legal interval, they will be
   * normalized (so that, e.g., 40 October is changed into 9 November)."
   *
   * Instead, it appears to simply fail.
   *
   * Refs:
   *  http://bugs.php.net/bug.php?id=10686
   *  http://sourceforge.net/tracker/download.php?group_id=37892&atid=421366&file_id=79179&aid=91133
   *
   * Note "Log starting 2004-03-07 03:50:42"; mday is 7, and PrintCaloriesBurned
   * calls us with iDaysToMove = -7, resulting in an out-of-range value 0.  This
   * seems legal, but macOS chokes on it.
   */
  /*	start.tm_mday += iDaysToMove;
          time_t seconds = mktime( &start );
          ASSERT( seconds != (time_t)-1 );
          */

  /* This handles DST differently: it returns the time that was exactly
   * n*60*60*24 seconds ago, where the above code always returns the same time
   * of day.  I prefer the above behavior, but I'm not sure that it
   * mattersmatters. */
  time_t seconds = mktime(&start);
  seconds += days_to_move * 60 * 60 * 24;

  tm time;
  localtime_r(&seconds, &time);
  return time;
}

tm GetYesterday(tm start) { return AddDays(start, -1); }

int GetDayOfWeek(tm time) {
  int day_of_week = time.tm_wday;
  ASSERT(day_of_week < DAYS_IN_WEEK);
  return day_of_week;
}

tm GetNextSunday(tm start) {
  return AddDays(start, DAYS_IN_WEEK - GetDayOfWeek(start));
}

tm GetDayInYearAndYear(int day_in_year_index, int year) {
  /* If iDayInYearIndex is 200, set the date to Jan 200th, and let mktime
   * round it.  This shouldn't suffer from the macOS mktime() issue described
   * above, since we're not giving it negative values. */
  tm when;
  ZERO(when);
  when.tm_mon = 0;
  when.tm_mday = day_in_year_index + 1;
  when.tm_year = year - 1900;
  time_t then = mktime(&when);

  localtime_r(&then, &when);
  return when;
}

LuaFunction(MonthToString, MonthToString(Enum::Check<Month>(L, 1)));
LuaFunction(
    MonthToLocalizedString, MonthToLocalizedString(Enum::Check<Month>(L, 1)));
LuaFunction(MonthOfYear, GetLocalTime().tm_mon);
LuaFunction(DayOfMonth, GetLocalTime().tm_mday);
LuaFunction(Hour, GetLocalTime().tm_hour);
LuaFunction(Minute, GetLocalTime().tm_min);
LuaFunction(Second, GetLocalTime().tm_sec);
LuaFunction(Year, GetLocalTime().tm_year + 1900);
LuaFunction(Weekday, GetLocalTime().tm_wday);
LuaFunction(DayOfYear, GetLocalTime().tm_yday);
LuaFunction(GetUnixTime, static_cast<double>(time(nullptr)));

/*
 * (c) 2001-2004 Chris Danford
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
