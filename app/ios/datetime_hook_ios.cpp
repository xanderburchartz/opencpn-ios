// Hook in ocpn::toUsrDateTimeFormat (model/src/datetime.cpp, OpenCPN patch 0046): dates
// and times in the core (MOB label, notifications, routes and tracks) in the same form as
// the iOS layer (ocpnios_FormatDateTime, ios_tr.cpp): order and form from the iOS region,
// names from the app's language. Only the standard "$..." formats with a date, in the
// zone the caller asks for (local time or UTC); their time is shown without seconds, as
// iOS shows times (the core adds the seconds of wxLOCALE_TIME_FMT). Anything else (a time
// without a date, a plugin's own format string, LMT) returns an empty string, and the core
// formats it.
//
// Not taken over from the core: its correction for a device whose own time zone is UTC
// during summer time (the "bug in wxWidgets 3.0" branch in toUsrDateTimeFormat); Qt
// converts with the zone database instead.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#include <wx/datetime.h>
#include <wx/string.h>

#include "ios_datetime.h"         // ocpnios_FormatDateTime (ios_tr.cpp)
#include "model/config_vars.h"  // g_datetime_format
#include "model/ios_hooks.h"
#include "ocpn_plugin.h"  // DateTimeFormatOptions

wxString ocpnios_LocalizedDateTime(const DateTimeFormatOptions& options, const wxDateTime& dt) {
  if (!dt.IsValid()) return wxString();
  const wxString tz = options.time_zone.empty() ? g_datetime_format : options.time_zone;
  // LMT at the caller's longitude (options.longitude) stays with the core; an unknown zone
  // is UTC there and in ocpnios_FormatDateTime.
  if (tz == "LMT") return wxString();
  const wxString f = options.format_string.empty() ? wxString("$weekday_short_date_time")
                                                   : options.format_string;
  char what;
  bool weekday = false;
  if (f == "$weekday_short_date_time") {
    what = 'b';
    weekday = true;
  } else if (f == "$weekday_short_date") {
    what = 'd';
    weekday = true;
  } else if (f == "$short_date_time" || f == "$long_date_time") {
    what = 'b';
  } else if (f == "$short_date" || f == "$long_date") {
    what = 'd';
  } else {
    return wxString();
  }
  return ocpnios_FormatDateTime(dt, what, weekday, tz, options.show_timezone ? 1 : 0);
}
