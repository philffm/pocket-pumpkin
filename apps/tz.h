// tz.h: the time zone of the Palm clock, and UTC, for apps that talk to the outside (node times, servers' time stamps).
// TimGetSeconds() is UTC (libpumpkin: sys_time()); the date and time that TimSecondsToDateTime() gives are local, because
// libpumpkin adds the host's zone (DateTime.c, sys_gmtoff). PrefGetPreference(prefTimeZone) is NOT reliable for this: it is
// only what Preferences kept, and it can be another zone than the clock shows. So the offset is taken from the clock itself.
#ifndef KTZ_H
#define KTZ_H
#define KTZ_UNIX_DELTA 2082844800UL
static Int32 ktzDays(Int32 y, Int32 m, Int32 d) {   // days since 1970-01-01 of a calendar date
  Int32 era, yoe, doy, doe;
  y -= m <= 2;
  era = (y >= 0 ? y : y - 399) / 400;
  yoe = y - era * 400;
  doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
static UInt32 ktzUtc(void) { return (UInt32)(TimGetSeconds() - KTZ_UNIX_DELTA); }   // unix seconds, UTC
static Int32 ktzOffset(void) {   // seconds east of UTC, as the Palm clock shows it (daylight saving included)
  DateTimeType dt;
  UInt32 now = TimGetSeconds();
  Int32 local;
  TimSecondsToDateTime(now, &dt);
  local = ktzDays(dt.year, dt.month, dt.day) * 86400 + dt.hour * 3600 + dt.minute * 60 + dt.second;
  return local - (Int32)(now - KTZ_UNIX_DELTA);
}
#endif
