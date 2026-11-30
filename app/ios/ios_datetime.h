// Dates and times as iOS shows them (ios_tr.cpp): in the order and form of the iOS region,
// names of days and months in the app's language, a time with the iOS 24-hour switch.
// For the iOS layer and for the date hook in the core (datetime_hook_ios.cpp).
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifndef OCPNIOS_IOS_DATETIME_H
#define OCPNIOS_IOS_DATETIME_H

#include <wx/datetime.h>
#include <wx/string.h>

// what: 'd' date, 't' time, 'b' both, 'm' day and month with the time (no year).
// weekday: with the short day of the week ("zo 29-11-2026").
// tz: "" = the setting (Settings > Units > Date and Time, g_datetime_format); "Local Time",
//     "UTC" or "LMT" = that zone. LMT is at the ship's last known longitude (gLon);
//     anything else is UTC, as in the core. The core's date hook
//     (datetime_hook_ios.cpp) leaves LMT to the core, which uses the caller's longitude.
// zone: -1 = as the iOS layer shows it (" UTC" or " LMT" after the time, nothing for
//        local time), 0 = never a zone, 1 = always (UTC and LMT: their name; local time:
//        its abbreviation, CET or CEST, as the core shows it with %Z).
wxString ocpnios_FormatDateTime(const wxDateTime& dt, char what, bool weekday,
                                const wxString& tz = wxString(), int zone = -1);

// A calendar day as such, without a time zone (a date in a list, the day of the tide
// window). weekday: 0 none, 1 short ("zo"), 2 long ("zondag", as %A).
wxString ocpnios_FormatDate(int year, int month, int day, int weekday);

// Whether the setting shows times in UTC (everything but "Local Time").
bool ocpnios_TimeIsUtc();

// The name of the zone of Settings > Units for a caption: "UTC" or "LMT" (translated), ""
// for local time.
wxString ocpnios_TimeZoneName();

// The ETA of the chart's status box, without a zone (its caption carries it): today the
// time, another day within 6 days the day of the week and the time, else day and month.
wxString ocpnios_FormatEta(const wxDateTime& dt);

// How often the iOS layer's catalogue was looked for (test hook, test_screen_ios.cpp).
int ocpnios_CatalogueTries();

#endif  // OCPNIOS_IOS_DATETIME_H
