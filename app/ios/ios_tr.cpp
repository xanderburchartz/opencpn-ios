// Texts of the iOS layer in the app's language. The iOS layer has its own catalogue,
// opencpn-ios (app/i18n/<language>.po, built into SharedSupport/locale/<language>/
// LC_MESSAGES/opencpn-ios.mo by app/CMakeLists.txt). A text is looked up there first,
// then in OpenCPN's own catalogue (the same words as the rest of the app where it has
// them); for Dutch the text written next to the English in the code is the fallback, so
// a text not yet in nl.po still shows in Dutch.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#include <wx/intl.h>
#include <wx/string.h>
#include <wx/translation.h>

namespace {

// The catalogue is added to the translations in use: OpenCPN makes a new set when the
// language changes (Settings > Screen > Language), and at start it loads its catalogues
// again into the same set, which drops ours ("altijd" and "licht" from OpenCPN's catalogue
// again at night, build 13). So check that it is loaded, not only which set it was added to.
int g_catalogueTries = 0;  // AddCatalog calls, for the test hook (review 3: shown, not assumed)

void EnsureCatalogue() {
  // The last set and language without a catalogue of ours (English, or a language we do not
  // translate): not searched and loaded again on every text (review 2, B2). Judged by
  // IsLoaded after AddCatalog: for English AddCatalog says true (nothing needed) and loads
  // nothing (review 3). The set is compared by address: a new set could get the address of
  // a deleted one, but with the same language the result would be the same.
  static wxTranslations* failedSet = nullptr;
  static wxString failedLang;
  wxTranslations* t = wxTranslations::Get();
  if (!t || t->IsLoaded("opencpn-ios")) return;
  const wxLocale* l = wxGetLocale();
  const wxString lang = l ? l->GetCanonicalName() : wxString();
  if (t == failedSet && lang == failedLang) return;
  g_catalogueTries++;
  t->AddCatalog("opencpn-ios");
  if (t->IsLoaded("opencpn-ios")) return;
  failedSet = t;
  failedLang = lang;
}

}  // namespace

int ocpnios_CatalogueTries() { return g_catalogueTries; }

// Also for the texts of the iOS layer written with _() (connections_ios.cpp, source_scan.cpp):
// _() looks in every catalogue added, so the catalogue is added when the app has started
// (frame_ios.cpp) and again when the language changes.
void ocpnios_TrEnsure() { EnsureCatalogue(); }

wxString ocpnios_Tr(const char* en, const char* nl) {
  EnsureCatalogue();
  const wxString msgid = wxString::FromUTF8(en);
  const wxString own = wxGetTranslation(msgid, "opencpn-ios");
  if (own != msgid) return own;
  const wxString core = wxGetTranslation(msgid);
  if (core != msgid) return core;
  const wxLocale* l = wxGetLocale();
  if (nl && l && l->GetCanonicalName().StartsWith("nl")) return wxString::FromUTF8(nl);
  return msgid;
}

// A word that OpenCPN's catalogue translates for another meaning ("Light" as a navigation
// light, German "Leuchtfeuer"), with a context of its own in our catalogue (msgctxt). Only
// our catalogue is asked: the core's _("Light") (AIS aids to navigation) keeps its words.
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl) {
  EnsureCatalogue();
  const wxString msgid = wxString::FromUTF8(en);
  const wxString own = wxGetTranslation(msgid, "opencpn-ios", wxString::FromUTF8(ctx));
  if (own != msgid) return own;
  const wxLocale* l = wxGetLocale();
  if (nl && l && l->GetCanonicalName().StartsWith("nl")) return wxString::FromUTF8(nl);
  return msgid;
}

// The Done button of a sheet, with the word iOS uses ("Fertig", not "Beendet"): OpenCPN's
// own "Done" is the status of a chart catalogue, a past participle in several languages
// (OCI-210).
wxString ocpnios_DoneText() { return ocpnios_TrC("button", "Done", "Gereed"); }

// Whether the app's language is Dutch (for the few places that still choose by language).
bool ocpnios_LangIs(const char* prefix) {
  const wxLocale* l = wxGetLocale();
  return l && l->GetCanonicalName().StartsWith(prefix);
}

// Dates and times as iOS shows them (testers, build 13: dates were in the American order).
// The order and form of a date come from the region set in iOS (Settings > General >
// Language & Region), the names of days and months from the app's language; a time is in
// the form of the iOS region including its 24-hour switch (QLocale::system()). The time zone
// is the one chosen in Settings > Units > Date and Time, as in the core
// (model/src/datetime.cpp): "Local Time" is the device's time, "LMT" local mean time at the
// ship's last known longitude, anything else UTC; the zone's name after the time for UTC and
// LMT.
// what: 'd' date, 't' time, 'b' both, 'm' day and month with the time (no year, for a
// small box such as the ETA on the chart); weekday: with the day of the week ("za 28 nov").
#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>
#include <QTimeZone>
#include <wx/datetime.h>

#include "ios_datetime.h"
#include "model/config_vars.h"  // g_datetime_format
#include "model/own_ship.h"     // gLon (LMT)

namespace {

// The app's language with the iOS region: dates in the region's order with names in the
// app's language.
QLocale DateLocale() {
  const wxLocale* l = wxGetLocale();
  const QString lang =
      l ? QString::fromUtf8(l->GetCanonicalName().BeforeFirst('_').utf8_str().data())
        : QStringLiteral("en");
  return QLocale(QLocale(lang).language(), QLocale::system().territory());
}

// The region's short date without its year: "dd-MM-y" gives "dd-MM", "M/d/yy" "M/d",
// "y-MM-dd" "MM-dd".
QString DayMonth(const QLocale& loc, const QDate& d) {
  QString f = loc.dateFormat(QLocale::ShortFormat);
  f.remove(QRegularExpression("^[^dM]*y+[^dM]*|[^dM]*y+[^dM]*$"));
  return loc.toString(d, f);
}

QString Time(const QTime& t) {
  // The system's own format: it follows the 24-hour switch, a QLocale made from language
  // and territory does not. So AM and PM come from the system's language, not the app's.
  return QLocale::system().toString(t, QLocale::system().timeFormat(QLocale::ShortFormat));
}

// The time zone to show, as ocpn::toUsrDateTimeFormat chooses it: "Local Time", "LMT" (at
// the ship's last known longitude, gLon) or UTC for anything else.
enum class Zone { kLocal, kUtc, kLmt };

Zone ZoneOf(const wxString& tz) {
  const wxString eff = tz.empty() ? g_datetime_format : tz;
  if (eff == "Local Time") return Zone::kLocal;
  if (eff == "LMT") return Zone::kLmt;
  return Zone::kUtc;
}

QDateTime InZone(const wxDateTime& dt, Zone z) {
  switch (z) {
    case Zone::kLocal: return QDateTime::fromSecsSinceEpoch(dt.GetTicks());
    case Zone::kLmt:
      return QDateTime::fromSecsSinceEpoch(
          dt.GetTicks(), QTimeZone::fromSecondsAheadOfUtc(int(gLon * 3600. / 15.)));
    default: return QDateTime::fromSecsSinceEpoch(dt.GetTicks(), QTimeZone::UTC);
  }
}

QString ZoneName(Zone z) {
  return QString::fromUtf8((z == Zone::kLmt ? _("LMT") : _("UTC")).utf8_str().data());
}

}  // namespace

bool ocpnios_TimeIsUtc() { return g_datetime_format != "Local Time"; }

wxString ocpnios_TimeZoneName() {
  const Zone z = ZoneOf(wxString());
  return z == Zone::kLocal ? wxString() : wxString::FromUTF8(ZoneName(z).toUtf8().constData());
}

wxString ocpnios_FormatDateTime(const wxDateTime& dt, char what, bool weekday,
                                const wxString& tz, int zone) {
  if (!dt.IsValid()) return wxString();
  const QLocale loc = DateLocale();
  const Zone z = ZoneOf(tz);
  const bool utc = z != Zone::kLocal;  // UTC or LMT: the zone's name after the time
  const QDateTime q = InZone(dt, z);
  QString date =
      what == 'm' ? DayMonth(loc, q.date()) : loc.toString(q.date(), QLocale::ShortFormat);
  if (weekday) date = loc.toString(q.date(), "ddd") + " " + date;
  QString time = Time(q.time());
  // The zone after the time (see ios_datetime.h).
  if (zone == 1 || (zone == -1 && utc))
    time += " " + (utc ? ZoneName(z) : q.timeZoneAbbreviation());
  QString out = what == 'd' ? date : what == 't' ? time : date + " " + time;
  return wxString::FromUTF8(out.toUtf8().constData());
}

// A calendar day as such (a date without a time, such as "2026-11-12" in a list or the day
// of the tide window): no time zone, so it cannot move to the day before.
wxString ocpnios_FormatDate(int year, int month, int day, int weekday) {
  const QDate d(year, month, day);
  if (!d.isValid()) return wxString();
  const QLocale loc = DateLocale();
  QString out = loc.toString(d, QLocale::ShortFormat);
  if (weekday) out = loc.toString(d, weekday == 2 ? "dddd" : "ddd") + " " + out;
  return wxString::FromUTF8(out.toUtf8().constData());
}

// The ETA in the chart's status box, without the zone (the caption names it, "ETA (UTC)"
// or "ETA (LMT)", ocpnios_TimeZoneName): today the time, another day within 6 days the
// day of the week and the time, else day and month (review 2: "11/30 1:05 PM UTC" made the
// box almost as wide as an iPhone).
wxString ocpnios_FormatEta(const wxDateTime& dt) {
  if (!dt.IsValid()) return wxString();
  const QLocale loc = DateLocale();
  const Zone z = ZoneOf(wxString());
  auto at = [z](qint64 secs) { return InZone(wxDateTime((time_t)secs), z); };
  const QDateTime q = at(dt.GetTicks());
  const QDate today = at(wxDateTime::Now().GetTicks()).date();
  // Another day than today shows its weekday (over midnight "01:30" read as tonight;
  // review 3), from 6 days on the day and month (a weekday would repeat today's).
  const qint64 days = today.daysTo(q.date());
  QString out = Time(q.time());
  if (days >= 6)
    out = DayMonth(loc, q.date()) + " " + out;
  else if (days != 0)
    out = loc.toString(q.date(), "ddd") + " " + out;
  return wxString::FromUTF8(out.toUtf8().constData());
}
