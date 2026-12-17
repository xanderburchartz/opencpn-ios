// Weather Routing's window as an iOS sheet (OCI-91): a segment Routings | Settings |
// Result, a form for a new routing (from, to, departure, boat, Compute; the rest under
// Advanced), places found by name or tapped on the chart, the result as a summary with
// "Create Route". In place of the plugin's desktop window with its menu bar, two lists and
// seventeen dialogs (testers: "no easy way to create a weather routing", opencpn-ios #3).
//
// Compiled into the plugin (app/cmake/ios-plugins.cmake, EXTRA_SRC), so it uses the
// plugin's own classes: every routing is a RouteMapOverlay of the plugin, computed, stored
// and drawn by it. The plugin's panel stays, hidden: its list is the plugin's selection.
// The progress block and the half panel while computing are wr_progress_ios.cpp's.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QInputMethod>
#include <QInputMethodQueryEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QTextDocument>
#include <QTimeZone>
#include <QTimer>

#include <dirent.h>

#include <map>
#include <memory>
#include <set>

#include <wx/wx.h>
#include <wx/aui/aui.h>
#include <wx/clrpicker.h>
#include <wx/filename.h>
#include <wx/grid.h>
#include <wx/spinctrl.h>

#include "tinyxml.h"
#include "Polar.h"  // the fixed one (a friend of the sheet), before Boat.h takes the one beside it
#include "Utilities.h"
#include "Boat.h"
#include "BoatDialog.h"
#include "RouteMapOverlay.h"
#include "weather_routing_pi.h"
#include "FilterRoutesDialog.h"
#include "WeatherRouting.h"
#include "RouteSimplifier.h"
#include "SunCalculator.h"
#include "ocpn_plugin.h"

#include "ios_datetime.h"
#include "place_search.h"
#include "polar_table.h"
#include "polar_view_ios.h"
#include "position_field_ios.h"
#include "share_sheet.h"
#include "wr_form_view.h"
#include "wr_run_rows.h"

QPushButton* ocpnios_MakeHeaderButton(QWidget* parent, const QString& text, bool bold);  // window_fit.cpp
void ocpnios_BalanceTitle(QWidget* header);                       // window_fit.cpp
void ocpnios_ShowChoiceSheet(const QString& title, const QString& message,
                             const std::vector<QString>& choices,
                             const std::vector<bool>& destructive, QWidget* anchor,
                             const QString& cancel, std::function<void(int)> done,
                             const std::vector<bool>& at_once);  // action_sheet.mm
void ocpnios_AskText(const QString& title, const QString& message, const QString& value, bool number, const QString& ok,
                     const QString& cancel, std::function<void(QString)> done, const QString& unit = {},
                     const QString& clear = {});  // action_sheet.mm
wxString ocpnios_Tr(const char* en, const char* nl);              // ios_tr.cpp
wxString ocpnios_DoneText();  // ios_tr.cpp
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);
int ocpnios_WrState(const QString& v, int* pct, QString* label);  // wr_progress_ios.cpp
bool ocpnios_OnLand(double lat, double lon);  // coast_ios.cpp
void ocpnios_GribForView(double latMin, double lonMin, double latMax, double lonMax);  // open_in_ios.cpp
void ocpnios_ShowArea(double latMin, double lonMin, double latMax, double lonMax, double share);

using wrform::FormView;
using wrform::Row;
using wrform::Section;
using Config = RouteMapConfiguration;

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }
wxString W(const QString& s) { return wxString::FromUTF8(s.toUtf8().constData()); }
QString T(const char* en, const char* nl) { return Q(ocpnios_Tr(en, nl)); }
// English and Dutch of a text in a table, for scripts/ios-po.py.
#define N_T(en, nl) en, nl

// ---- times. The plugin keeps UTC in the fields of a wxDateTime (Now().ToUTC()).

wxDateTime Real(const wxDateTime& plugin) { return plugin.FromUTC(); }
qint64 Epoch(const wxDateTime& plugin) { return qint64(Real(plugin).GetTicks()); }
wxDateTime Plugin(qint64 secs) { return wxDateTime(time_t(secs)).ToUTC(); }
QString When(const wxDateTime& plugin) {
  if (!plugin.IsValid()) return "---";
  // With the year only when it is another one.
  const bool far = Real(plugin).GetYear() != wxDateTime::Now().GetYear();
  return Q(ocpnios_FormatDateTime(Real(plugin), far ? 'b' : 'm', true));
}
QDateTime Shown(qint64 secs) {
  return ocpnios_TimeIsUtc() ? QDateTime::fromSecsSinceEpoch(secs, QTimeZone::utc())
                             : QDateTime::fromSecsSinceEpoch(secs);
}
QString Span(double secs) {
  const long m = std::lround(secs / 60);
  const long d = m / 1440, h = m % 1440 / 60;
  if (d) return QString("%1 %2 %3 %4").arg(d).arg(Q(ocpnios_TrC("wr", "d", "d"))).arg(h).arg(Q(ocpnios_TrC("wr", "h", "u")));
  if (h && m % 60 == 0) return QString("%1 %2").arg(h).arg(Q(ocpnios_TrC("wr", "h", "u")));
  return h ? QString("%1 %2 %3 min").arg(h).arg(Q(ocpnios_TrC("wr", "h", "u"))).arg(m % 60) : QString("%1 min").arg(m);
}
QString Num(double v, int dec) { return std::isfinite(v) ? QLocale::system().toString(v, 'f', dec) : QString("---"); }
QString Speed(double kn, int dec = 1) {
  return std::isfinite(kn) ? Num(toUsrSpeed_Plugin(kn), dec) + " " + Q(getUsrSpeedUnit_Plugin()) : QString("---");
}
QString Dist(double nm) {
  return std::isfinite(nm) ? Num(toUsrDistance_Plugin(nm), nm < 100 ? 1 : 0) + " " + Q(getUsrDistanceUnit_Plugin())
                           : QString("---");
}
QString LatLon(double lat, double lon) {
  return Q(toSDMM_PlugIn(1, lat, true)).trimmed() + "  " + Q(toSDMM_PlugIn(2, lon, true)).trimmed();
}

// ---- the settings of a routing: one table for the form's Advanced page, the Settings tab
// (for new routings) and the app's configuration.

enum Group { kLimits, kBoat, kWeather, kCompute };
struct Field {
  const char* key;
  Group group;
  const char *en, *nl;
  std::function<double(const Config&)> get;
  std::function<void(Config&, double)> set;
  double lo = 0, hi = 1, step = 0;  // step 0: a switch
  std::function<QString(double)> fmt = nullptr;
  std::function<bool(const Config&)> on = nullptr;  // enabled
};

#define GET(F) [](const Config& c) { return double(c.F); }
#define SETD(F) [](Config& c, double v) { c.F = v; }
#define SETB(F) [](Config& c, double v) { c.F = v != 0; }
#define PCT(F) [](const Config& c) { return c.F * 100; }, [](Config& c, double v) { c.F = v / 100; }

const std::vector<Field>& Fields() {
  static const auto kn = [](double v) { return Speed(v, 0); };
  static const auto deg = [](double v) { return Num(v, 0) + QString::fromUtf8("°"); };
  static const auto pct = [](double v) { return Num(v, 0) + " %"; };
  static const auto sec = [](double v) {
    return v < 60 ? Num(v, 0) + " s" : Num(v / 60, v == 60 * std::floor(v / 60) ? 0 : 1) + " min";
  };
  static const auto grib = [](const Config& c) { return c.UseMotor; };
  static const std::vector<Field> f = {
      {"MaxTrueWindKnots", kLimits, N_T("Max. True Wind", "Max. ware wind"), GET(MaxTrueWindKnots), SETD(MaxTrueWindKnots), 0, 200, 1, kn},
      {"MaxApparentWindKnots", kLimits, N_T("Max. Apparent Wind", "Max. schijnbare wind"), GET(MaxApparentWindKnots), SETD(MaxApparentWindKnots), 0, 200, 1, kn},
      {"MaxSwellMeters", kLimits, N_T("Max. Waves", "Max. golven"), GET(MaxSwellMeters), SETD(MaxSwellMeters), 0, 100, 0.5, [](double v) { return Num(v, 1) + " m"; }},
      {"DetectLand", kLimits, N_T("Avoid Land", "Land vermijden"), GET(DetectLand), SETB(DetectLand)},
      {"SafetyMarginLand", kLimits, N_T("Distance from Land", "Afstand tot land"), GET(SafetyMarginLand), SETD(SafetyMarginLand), 0, 100, 0.5,
       [](double v) { return Num(toUsrDistance_Plugin(v), 1) + " " + Q(getUsrDistanceUnit_Plugin()); },
       [](const Config& c) { return c.DetectLand; }},
      {"AvoidCycloneTracks", kLimits, N_T("Avoid Cyclone Tracks", "Cycloonbanen vermijden"), GET(AvoidCycloneTracks), SETB(AvoidCycloneTracks)},
      {"CycloneMonths", kLimits, N_T("Cyclones: Months around", "Cyclonen: maanden eromheen"), GET(CycloneMonths), [](Config& c, double v) { c.CycloneMonths = int(v); }, 0, 6, 1,
       [](double v) { return Num(v, 0); }, [](const Config& c) { return bool(c.AvoidCycloneTracks); }},
      {"CycloneDays", kLimits, N_T("Cyclones: Days around", "Cyclonen: dagen eromheen"), GET(CycloneDays), [](Config& c, double v) { c.CycloneDays = int(v); }, 0, 183, 1,
       [](double v) { return Num(v, 0); }, [](const Config& c) { return bool(c.AvoidCycloneTracks); }},
      {"DetectBoundary", kLimits, N_T("Avoid Boundaries", "Grensgebieden vermijden"), GET(DetectBoundary), SETB(DetectBoundary)},
      {"WindVSCurrent", kLimits, N_T("Wind against Current", "Wind tegen stroom"), GET(WindVSCurrent), SETD(WindVSCurrent), 0, 100, 1, [](double v) { return Num(v, 0); }},
      {"UpwindEfficiency", kBoat, N_T("Speed Upwind", "Snelheid aan de wind"), PCT(UpwindEfficiency), 0, 200, 1, pct},
      {"DownwindEfficiency", kBoat, N_T("Speed Downwind", "Snelheid voor de wind"), PCT(DownwindEfficiency), 0, 200, 1, pct},
      {"NightCumulativeEfficiency", kBoat, N_T("Speed at Night", "Snelheid 's nachts"), PCT(NightCumulativeEfficiency), 0, 200, 1, pct},
      {"OptimizeTacking", kBoat, N_T("Optimize Tacking", "Kruisen optimaliseren"), GET(OptimizeTacking), SETB(OptimizeTacking)},
      {"TackingTime", kBoat, N_T("Time per Tack", "Tijd per overstag"), GET(TackingTime), SETD(TackingTime), 0, 1000, 10, sec},
      {"JibingTime", kBoat, N_T("Time per Gybe", "Tijd per gijp"), GET(JibingTime), SETD(JibingTime), 0, 1000, 10, sec},
      {"SailPlanChangeTime", kBoat, N_T("Time per Sail Change", "Tijd per zeilwissel"), GET(SailPlanChangeTime), SETD(SailPlanChangeTime), 0, 1800, 30, sec},
      {"UseMotor", kBoat, N_T("Use Engine", "Motor gebruiken"), GET(UseMotor), SETB(UseMotor)},
      {"MotorSpeedThreshold", kBoat, N_T("Engine below", "Motor onder"), GET(MotorSpeedThreshold), SETD(MotorSpeedThreshold), 0, 20, 0.5, [](double v) { return Speed(v); }, grib},
      {"MotorSpeed", kBoat, N_T("Speed on Engine", "Snelheid op de motor"), GET(MotorSpeed), SETD(MotorSpeed), 0.5, 20, 0.5, [](double v) { return Speed(v); }, grib},
      {"UseGrib", kWeather, N_T("GRIB Wind", "Wind uit GRIB"), GET(UseGrib), SETB(UseGrib)},
      {"Currents", kWeather, N_T("Currents", "Stroming"), GET(Currents), SETB(Currents)},
      {"AllowDataDeficient", kWeather, N_T("Continue without Data", "Doorgaan zonder gegevens"), GET(AllowDataDeficient), SETB(AllowDataDeficient)},
      {"WindStrength", kWeather, N_T("Wind Strength", "Windsterkte"), PCT(WindStrength), 0, 500, 5, pct},
      {"ByDegrees", kCompute, N_T("Course Step", "Koersstap"), GET(ByDegrees), SETD(ByDegrees), 0.5, 60, 0.5, [](double v) { return Num(v, 1) + QString::fromUtf8("°"); }},
      {"MaxDivertedCourse", kCompute, N_T("Max. Detour", "Max. omweg"), GET(MaxDivertedCourse), SETD(MaxDivertedCourse), 0, 180, 5, deg},
      {"MaxSearchAngle", kCompute, N_T("Search Angle", "Zoekhoek"), GET(MaxSearchAngle), SETD(MaxSearchAngle), 0, 180, 5, deg},
      {"MaxLatitude", kCompute, N_T("Max. Latitude", "Max. breedte"), GET(MaxLatitude), SETD(MaxLatitude), 0, 90, 1, deg},
      {"MaxCourseAngle", kCompute, N_T("Max. Course Angle", "Max. koershoek"), GET(MaxCourseAngle), SETD(MaxCourseAngle), 0, 180, 5, deg},
      {"FromDegree", kCompute, N_T("Wind Angle from", "Windhoek vanaf"), GET(FromDegree), SETD(FromDegree), 0, 180, 1, deg},
      {"ToDegree", kCompute, N_T("Wind Angle to", "Windhoek tot"), GET(ToDegree), SETD(ToDegree), 0, 180, 1, deg},
      {"InvertedRegions", kCompute, N_T("Inverted Regions", "Omgekeerde gebieden"), GET(InvertedRegions), SETB(InvertedRegions)},
      {"Anchoring", kCompute, N_T("Anchoring", "Ankeren toestaan"), GET(Anchoring), SETB(Anchoring)},
      {"RungeKutta", kCompute, N_T("Runge Kutta (slower)", "Runge Kutta (trager)"), [](const Config& c) { return double(c.Integrator == Config::RUNGE_KUTTA); },
       [](Config& c, double v) { c.Integrator = v != 0 ? Config::RUNGE_KUTTA : Config::NEWTON; }},
  };
  return f;
}
#undef GET
#undef SETD
#undef SETB
#undef PCT

const std::vector<int>& Steps() {
  static const std::vector<int> s = {60, 300, 600, 900, 1200, 1800, 3600, 7200, 10800, 14400, 21600, 43200, 86400};
  return s;
}

// What the GRIB panel has (grib_pi, patch "grib_pi: on iOS, tell other plugins ...").
struct GribRange {
  bool known = false;
  qint64 start = 0, end = 0;  // 0: no file
  double latMin = 0, latMax = 0, lonMin = 0, lonMax = 0;
  bool Has(qint64 t) const { return start && t >= start && t <= end; }
  bool Covers(double lat, double lon) const {
    if (!start || lat < latMin || lat > latMax) return false;
    if (lonMax - lonMin >= 359) return true;
    for (double x : {lon, lon - 360, lon + 360})
      if (x >= lonMin && x <= lonMax) return true;
    return false;
  }
};
GribRange s_grib;

// ---- ends on land. A harbour found by name, a mark in a marina or the boat in its berth
// lies on land in the coastline the plugin avoids (OpenCPN's GSHHS, coarse in the app), and
// such a routing failed with "Land" at its first or last step.

// Open water: free over more than half of the horizon as far as the boat gets in a good half of a
// time step (a routing reaches its end in one straight step), and clear of the coast by its
// own distance from land. Not so in a harbour, a narrow inlet or deep in a bay.
bool OpenWater(double lat, double lon, double clear, double room) {
  const double k = std::cos(deg2rad(lat));
  int open = 0;
  for (int j = 0; j < 24; j++) {
    const double b = j * M_PI / 12, dy = std::cos(b) / 60, dx = std::sin(b) / 60 / k;
    open += !PlugIn_GSHHS_CrossesLand(lat, lon, lat + room * dy, lon + room * dx);
    if (clear > 0 && PlugIn_GSHHS_CrossesLand(lat, lon, lat + clear * dy, lon + clear * dx)) return false;
  }
  return open >= 13;
}
// The nearest open water at sea, within 15 NM.
bool NearestSea(double lat, double lon, double clear, double room, double* outLat, double* outLon) {
  const double k = std::cos(deg2rad(lat));
  for (double r = 0.2; r <= 15; r += r < 2 ? 0.2 : 0.5)
    for (int i = 0; i < 24; i++) {
      const double a = i * M_PI / 12;
      const double la = lat + r * std::cos(a) / 60, lo = lon + r * std::sin(a) / 60 / k;
      if (ocpnios_OnLand(la, lo) || !OpenWater(la, lo, clear, room)) continue;
      *outLat = la;
      *outLon = lo;
      return true;
    }
  return false;
}

}  // namespace

// Four shades that stay apart under the red filter of dusk and night.
// The wind speed chosen in the row of chips over the plot: its place among those of the polar.
constexpr int kAllWinds = -1, kMaxWind = -2;
static int s_plotWind = kAllWinds;

wxColour ocpnios_WrNightShade(int i) {
  static const int v[] = {0x60, 0xa0, 0xc8, 0xff};
  return wxColour(v[i & 3], v[i & 3], v[i & 3]);
}

struct ocpnios_WrSheet : public QObject {
  struct Page {
    QString title;
    std::function<std::vector<Section>()> build;
    QString search;  // the search field's hint, or empty for none
    std::function<void()> entered;  // the keyboard's search key
    std::function<void()> left;     // Back
    std::function<bool()> stays;    // Back, first: true keeps the page (it asks something)
    int scroll = 0;
    bool live = false;  // built again every second
    // At the right of the title: Done, which closes the sheet, on a page that only shows
    // something; its own action on a form; nothing on a page to choose on, which goes back
    // by itself (Xander, 12 Dec: Done under Advanced closed the sheet and computed nothing).
    enum { kDone, kChoice, kAct } right = kDone;
    QString act;
    std::function<void()> run;
    std::function<bool()> can;
    // Beside Back, as the Polar plugin has them: how it is shown, and what to do with its file.
    std::function<void()> look;
    std::function<void(QPoint)> file;
    bool actWhenCan = false;  // its action only while there is something to do: room for the title
  };

  WeatherRouting& wr;
  QWidget* body = nullptr;
  wrform::SegmentBar* seg = nullptr;
  QLineEdit* find = nullptr;
  QWidget* findBox = nullptr;
  QScrollArea* area = nullptr;
  FormView* view = nullptr;
  wxWindow* host = nullptr;
  QPointer<QPushButton> back, look, file, add, more, act;
  QPointer<QLabel> title;
  int tab = 0;
  std::vector<Page> pages;  // over the tabs; empty: the tabs
  QString key;              // what the tabs show now, to see a change

  // The form.
  Config edit;
  RouteMapOverlay* editing = nullptr;  // nullptr: a new routing
  QString formError;

  // Choosing a place.
  bool choosingEnd = false;
  bool searching = false, searchFailed = false;
  QString searched;
  std::vector<ocpnios_Place> found;
  std::set<RouteMapOverlay*> routed;  // Create Route done since it was computed
  std::set<RouteMapOverlay*> wasBusy;

  explicit ocpnios_WrSheet(WeatherRouting& w) : QObject(w.GetHandle()), wr(w) {
    setObjectName("ocpnios_wrsheet");
    Build();
  }

  // ---- the window
  void Build() {
    body = new QWidget;
    body->setObjectName("ocpnios_wrbody");
    body->setStyleSheet("#ocpnios_wrbody { background: transparent; }");
    auto* col = new QVBoxLayout(body);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);
    seg = new wrform::SegmentBar(body, [this](int i) {
      tab = i;
      Refresh(true);
    });
    col->addWidget(seg);
    findBox = new QWidget(body);
    auto* fb = new QHBoxLayout(findBox);
    fb->setContentsMargins(16, 10, 16, 2);
    find = new QLineEdit(findBox);
    find->setClearButtonEnabled(true);
    // Only by a tap on it: as the window's one field Qt gave it the focus when the window
    // opened, and the keyboard came up over pages without a field.
    find->setFocusPolicy(Qt::ClickFocus);
    find->setInputMethodHints(Qt::ImhNoPredictiveText);
    find->setProperty("enterKeyType", int(Qt::EnterKeySearch));
    find->setProperty("ocpnios_keepstyle", true);
    fb->addWidget(find);
    col->addWidget(findBox);
    area = new QScrollArea(body);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // the rows over the full width
    area->setWidgetResizable(true);
    area->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
    area->viewport()->setAutoFillBackground(false);
    view = new FormView(area);
    view->dayText = [](const QDateTime& d) {
      const QDate x = d.date();
      const wxDateTime noon(time_t(QDateTime(x, QTime(12, 0)).toSecsSinceEpoch()));
      // Day and month in the form of the iOS region: the same text without its time.
      QString s = Q(ocpnios_FormatDateTime(noon, 'm', true, "Local Time", 0));
      return s.remove(Q(ocpnios_FormatDateTime(noon, 't', false, "Local Time", 0))).trimmed();
    };
    area->setWidget(view);
    col->addWidget(area, 1);

    connect(find, &QLineEdit::textChanged, this, [this] {
      found.clear();
      searched.clear();
      searchFailed = false;
      if (!pages.empty()) Show();
    });
    connect(find, &QLineEdit::returnPressed, this, [this] {
      if (!pages.empty() && pages.back().entered) pages.back().entered();
      find->clearFocus();
    });

    // The plugin's panel stays hidden: its list holds the plugin's selection.
    host = new wxWindow(&wr, wxID_ANY);
    QWidget* hq = host->GetHandle();
    hq->setAutoFillBackground(false);
    hq->setAttribute(Qt::WA_NoSystemBackground);
    hq->setObjectName("ocpnios_wrhost");
    hq->setStyleSheet("#ocpnios_wrhost { background: transparent; }");
    host->Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});
    body->setParent(hq);
    body->show();
    QPointer<QWidget> b(body);
    host->Bind(wxEVT_SIZE, [b](wxSizeEvent& e) {
      e.Skip();
      if (b) b->setGeometry(0, 0, e.GetSize().x, e.GetSize().y);
    });
    wr.m_panel->Hide();
    wr.GetSizer()->Add(host, 1, wxEXPAND);
    wr.GetHandle()->setProperty("ocpnios_wrsheet", true);  // wr_ios.cpp, wr_progress_ios.cpp

    qApp->installEventFilter(this);
    auto* t = new QTimer(this);
    t->setInterval(1000);
    connect(t, &QTimer::timeout, this, [this] { Tick(); });
    t->start();
    LoadDefaults();
    ListSettings(false);
  }

  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (obj == qApp && ev->type() == QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent*>(ev)->propertyName() == "ocpnios_look")
      QTimer::singleShot(0, this, [this] {
        HeaderIcons();
        Show();
      });
    return false;
  }

  // As the plugin shows its window: the header is there only after the first show.
  void Shown(bool on) {
    if (!on) return;
    QTimer::singleShot(0, this, [this] {
      Header();
      if (!pages.empty()) AskGrib();  // back from the GRIB panel, with the form as it was
      Refresh(true);
    });
    QTimer::singleShot(350, this, [this] { Header(); });
  }

  void Header() {
    QWidget* top = wr.GetHandle();
    QWidget* header = top->findChild<QWidget*>("ocpnios_sheet_header");
    auto* row = header ? qobject_cast<QBoxLayout*>(header->layout()) : nullptr;
    if (!row) return;
    if (auto* old = top->findChild<QPushButton*>("ocpnios_menu_button")) old->hide();
    title = header->findChild<QLabel*>("ocpnios_sheet_title");
    if (!back) {
      auto* group = new QWidget(header);
      auto* g = new QHBoxLayout(group);
      g->setContentsMargins(0, 0, 0, 0);
      g->setSpacing(4);
      back = ocpnios_MakeHeaderButton(group, QString(), false);
      look = ocpnios_MakeHeaderButton(group, QString(), false);
      file = ocpnios_MakeHeaderButton(group, QString(), false);
      add = ocpnios_MakeHeaderButton(group, QString(), false);
      more = ocpnios_MakeHeaderButton(group, QString(), false);
      for (QPushButton* b : {back.data(), look.data(), file.data(), add.data(), more.data()}) {
        b->setIconSize(QSize(24, 24));
        b->setMinimumWidth(44);
        g->addWidget(b);
      }
      back->setAccessibleName(T("Back", "Terug"));
      look->setAccessibleName(Q(ocpnios_TrC("polar", "View", "Weergave")));
      file->setAccessibleName(Q(ocpnios_TrC("polar", "File", "Bestand")));
      add->setAccessibleName(T("New Routing", "Nieuwe routering"));
      more->setAccessibleName(T("More", "Meer"));
      HeaderIcons();
      row->insertWidget(0, group, 0);
      group->show();
      connect(back, &QPushButton::clicked, this, [this] { QTimer::singleShot(0, this, [this] { Back(); }); });
      connect(look, &QPushButton::clicked, this, [this] {
        QTimer::singleShot(0, this, [this] {
          auto f = pages.empty() ? std::function<void()>() : pages.back().look;
          if (f) f();
        });
      });
      connect(file, &QPushButton::clicked, this, [this] {
        const QPoint at = file->mapToGlobal(QPoint(file->width() / 2, file->height()));
        QTimer::singleShot(0, this, [this, at] {
          auto f = pages.empty() ? std::function<void(QPoint)>() : pages.back().file;
          if (f) f(at);
        });
      });
      connect(add, &QPushButton::clicked, this, [this] { QTimer::singleShot(0, this, [this] { New(); }); });
      connect(more, &QPushButton::clicked, this, [this] {
        const QPoint at = more->mapToGlobal(QPoint(more->width() / 2, more->height()));
        QTimer::singleShot(0, this, [this, at] { MainMenu(at); });
      });
    }
    if (!act) {
      QPushButton* done = header->findChild<QPushButton*>("ocpnios_sheet_done");
      if (done && row->indexOf(done) >= 0) {
        act = ocpnios_MakeHeaderButton(header, QString(), true);
        row->insertWidget(row->indexOf(done), act, 0);
        act->hide();
        connect(act, &QPushButton::clicked, this, [this] {
          QTimer::singleShot(0, this, [this] {
            if (pages.empty() || !pages.back().run || (pages.back().can && !pages.back().can())) return;
            auto f = pages.back().run;
            f();
          });
        });
      }
    }
    HeaderState();
  }
  void HeaderIcons() {
    auto icon = [](const char* name) {
      QImage img = ocpnios_SymbolImage(name, 22).convertToFormat(QImage::Format_ARGB32_Premultiplied);
      QPainter p(&img);
      p.setCompositionMode(QPainter::CompositionMode_SourceIn);
      p.fillRect(img.rect(), QColor(QString(ocpnios_ButtonText())));
      p.end();
      return QIcon(QPixmap::fromImage(img));
    };
    if (back) back->setIcon(icon("chevron.left"));
    if (look) look->setIcon(icon("slider.horizontal.3"));
    if (file) file->setIcon(icon("doc"));
    if (add) add->setIcon(icon("plus"));
    if (more) more->setIcon(icon("ellipsis"));
  }
  void HeaderState() {
    const bool sub = !pages.empty();
    if (back) back->setVisible(sub);
    if (look) look->setVisible(sub && pages.back().look);
    if (file) file->setVisible(sub && pages.back().file);
    if (add) add->setVisible(!sub);
    if (more) more->setVisible(!sub);
    const int right = sub ? int(pages.back().right) : int(Page::kDone);
    if (act) {
      act->setVisible(right == Page::kAct && (!pages.back().actWhenCan || pages.back().can()));
      if (right == Page::kAct) {
        act->setText(pages.back().act);
        act->setEnabled(!pages.back().can || pages.back().can());
      }
      if (QPushButton* done = act->parentWidget()->findChild<QPushButton*>("ocpnios_sheet_done")) 
        // Nothing to save: Done, as on a page that only shows something (OCI-181).
        done->setVisible(right == Page::kDone || (right == Page::kAct && pages.back().actWhenCan && !pages.back().can()));
    }
    if (title) {
      const QString t = sub ? pages.back().title : Q(wxGetTranslation("Weather Routing", "opencpn-weather_routing_pi"));
      if (title->property("ocpnios_full").toString() != t) {
        title->setProperty("ocpnios_full", t);
        title->setText(t);
      }
      if (QWidget* header = title->parentWidget()) {
        ocpnios_BalanceTitle(header);
        // Done stays at the edge: the room that centres the title is between the two, and
        // gives way when the title does not fit (as in polar_ios.cpp).
        auto* row = qobject_cast<QBoxLayout*>(header->layout());
        if (QWidget* br = header->findChild<QWidget*>("ocpnios_title_balance_r"); br && row) {
          if (row->indexOf(br) != row->indexOf(title) + 1) {
            row->removeWidget(br);
            row->insertWidget(row->indexOf(title) + 1, br, 0);
          }
          row->activate();
          const int need = title->fontMetrics().horizontalAdvance(title->property("ocpnios_full").toString()) + 12;
          if (need > title->width()) br->setFixedWidth(std::max(0, br->minimumWidth() - (need - title->width())));
          row->activate();
        }
        // Shortened to its room again (window_fit.cpp, TitleResize).
        QResizeEvent ev(title->size(), title->size());
        QCoreApplication::sendEvent(title, &ev);
        // Once the buttons that came or went have their places: the width above can be that
        // of the page before, and a short title was cut off beside free room.
        QTimer::singleShot(0, this, [this] { TitleRoom(); });
      }
    }
  }
  void TitleRoom() {
    QWidget* header = title ? title->parentWidget() : nullptr;
    QWidget* br = header ? header->findChild<QWidget*>("ocpnios_title_balance_r") : nullptr;
    if (!br || !header->layout()) return;
    header->layout()->activate();
    const int need = title->fontMetrics().horizontalAdvance(title->property("ocpnios_full").toString()) + 12;
    if (need <= title->width() || !br->width()) return;
    br->setFixedWidth(std::max(0, br->width() - (need - title->width())));
    header->layout()->activate();
  }

  // ---- pages
  void Push(Page p) {
    if (!pages.empty()) pages.back().scroll = area->verticalScrollBar()->value();
    pages.push_back(std::move(p));
    {
      QSignalBlocker b(find);
      find->clear();
    }
    found.clear();
    searched.clear();
    Show(0);
  }
  void Back() {
    if (pages.empty()) return;
    if (auto stays = pages.back().stays; stays && stays()) return;
    find->clearFocus();
    auto left = pages.back().left;
    pages.pop_back();
    if (left) left();
    Show(pages.empty() ? 0 : pages.back().scroll);
  }
  void Home() {
    pages.clear();
    Refresh(true);
  }
  // Builds what is on the screen again. scroll < 0: stays where it is.
  void Show(int scroll = -1) {
    const int keep = scroll < 0 ? area->verticalScrollBar()->value() : scroll;
    const bool sub = !pages.empty();
    seg->setVisible(!sub);
    if (!sub)
      seg->Set({Q(ocpnios_TrC("wr", "Routings", "Routeringen")), T("Settings", "Instellingen"), Q(ocpnios_TrC("wr", "Result", "Resultaat"))}, tab);
    const bool field = sub && !pages.back().search.isEmpty();
    if (!field && find->hasFocus()) find->clearFocus();
    findBox->setVisible(field);
    if (field) {
      find->setPlaceholderText(pages.back().search);
      const wrform::Look k;
      find->setFixedHeight(std::max(38, ocpnios_TextPx(17) + 20));
      find->setStyleSheet(QString("QLineEdit { background: %1; color: %2; border: none; border-radius: %3px;"
                                  " padding: 0px 12px; font-size: %4px; placeholder-text-color: %5; }")
                              .arg(k.fill.name(), k.fg.name()).arg(find->height() / 2)
                              .arg(ocpnios_TextPx(17)).arg(k.grey.name()));
    }
    view->Set(sub ? pages.back().build() : tab == 0 ? Routings() : tab == 1 ? Settings() : Result());
    HeaderState();
    area->widget()->updateGeometry();
    QCoreApplication::sendPostedEvents(area, QEvent::LayoutRequest);
    area->verticalScrollBar()->setValue(keep);
  }
  void Refresh(bool force) {
    const QString k = Key();
    if (!force && k == key) return;
    key = k;
    if (pages.empty()) Show(force ? 0 : -1);
    else if (force) Show();
  }
  // What the tabs show, in short.
  QString Key() {
    QStringList s{QString::number(tab)};
    for (WeatherRoute* w : wr.m_WeatherRoutes) {
      RouteMapOverlay* r = w->routemapoverlay;
      s << QString::number(quintptr(r)) << Q(w->State) << Q(w->Start) << Q(w->End) << Q(w->StartTime)
        << Q(w->BoatFilename) << QString::number(oldPolar.count(r)) << QString::number(r->m_bEndRouteVisible) << QString::number(IsWaiting(r));
    }
    for (const auto& p : RouteMap::Positions) s << Q(p.Name) << QString::number(p.lat, 'f', 5) << QString::number(p.lon, 'f', 5);
    s << QString::number(quintptr(wr.FirstCurrentRouteMap()));
    return s.join('|');
  }
  void Tick() {
    for (auto it = oldPolar.begin(); it != oldPolar.end();) it = Of(*it) ? std::next(it) : oldPolar.erase(it);
    if (!wr.IsShown()) return;
    if (!pages.empty() && pages.back().live) Show();
    // A routing that was computed while this is open: its result.
    for (WeatherRoute* w : wr.m_WeatherRoutes) {
      RouteMapOverlay* r = w->routemapoverlay;
      const bool busy = r->Running() || IsWaiting(r);
      if (busy) {
        if (wasBusy.insert(r).second) oldPolar.erase(r);
        routed.erase(r);
      } else if (wasBusy.erase(r)) {
        wr.UpdateRouteMap(r);
        if (r->Finished() && pages.empty() && wr.m_RunningRouteMaps.empty() && r == wr.FirstCurrentRouteMap()) tab = 2;
      }
    }
    Refresh(false);
  }

  // ---- routings
  WeatherRoute* Of(RouteMapOverlay* r) {
    for (WeatherRoute* w : wr.m_WeatherRoutes)
      if (w->routemapoverlay == r) return w;
    return nullptr;
  }
  bool IsWaiting(RouteMapOverlay* r) {
    return std::find(wr.m_WaitingRouteMaps.begin(), wr.m_WaitingRouteMaps.end(), r) != wr.m_WaitingRouteMaps.end();
  }
  bool Busy(RouteMapOverlay* r) { return r->Running() || IsWaiting(r); }
  // The routing the sheet shows is the plugin's selected one (FIXUP in CurrentRouteMaps):
  // it draws its isochrones and works on it. Not the selection of the plugin's list, which
  // does not last in the hidden panel.
  RouteMapOverlay* current = nullptr;
  void Select(RouteMapOverlay* r) {
    current = r;
    wr.OnWeatherRouteSelected();
  }
  // Start and destination, the boat's position as "Boat".
  static QString FromName(const Config& c) {
    if (c.StartType == Config::START_FROM_BOAT) return T("Boat Position", "Bootpositie");
    return c.Start.empty() ? QString() : Q(c.Start);
  }
  static QString Name(const Config& c) { return FromName(c) + QString::fromUtf8(" → ") + Q(c.End); }
  static QString BoatName(const wxString& file) { return Q(wxFileName(file).GetName()); }

  std::vector<Section> Routings() {
    std::vector<Section> out;
    Section s;
    const std::vector<WeatherRoute*> list = Listed();
    if (const size_t hidden = wr.m_WeatherRoutes.size() - list.size(); hidden || Filtering()) {
      Row f;
      f.kind = wrform::kNav;
      f.symbol = "line.3.horizontal.decrease.circle";
      f.title = T("Filter", "Filter");
      f.value = QString("%1 / %2").arg(list.size()).arg(wr.m_WeatherRoutes.size());
      f.tap = [this] { FilterPage(); };
      s.rows.push_back(f);
    }
    for (WeatherRoute* w : list) {
      RouteMapOverlay* r = w->routemapoverlay;
      const Config c = r->GetConfiguration();
      Row row;
      row.kind = wrform::kTwoLine;
      row.title = Name(c);
      QString label;
      row.state = IsWaiting(r) ? int(kWrWaiting) : ocpnios_WrState(Q(w->State), &row.pct, &label);
      if (row.state == kWrWaiting) label = T("Waiting", "Wacht");
      const QString start = c.UseCurrentTime && !r->Finished() ? T("Now", "Nu") : When(c.StartTime);
      row.sub = start + QString::fromUtf8("  ·  ") + BoatName(c.boatFileName) + "\n";
      if (row.state == kWrDone && r->EndTime().IsValid())
        row.sub += T("Arrival", "Aankomst") + " " + When(r->EndTime()) +
                   (oldPolar.count(r) ? QString::fromUtf8("  ·  ") + T("Old Polar", "Oude polair") : QString());
      else
        row.sub += row.state == kWrNone ? T("Not computed", "Niet berekend") : label;
      if (!r->m_bEndRouteVisible && row.state == kWrDone) row.sub += QString::fromUtf8("  ·  ") + T("Hidden", "Verborgen");
      if (const QString x = Extras(w); !x.isEmpty() && r->Finished()) row.sub += "\n" + x;
      row.tap = [this, r] { Open(r); };
      row.swipe = {{T("Duplicate", "Dupliceer"), false, [this, r] { Duplicate(r); }},
                   {Q(wxGetTranslation("Delete", "opencpn")), true, [this, r] { Delete(r); }}};
      row.menu = [this, r](QPoint at) { RoutingMenu(r, at); };
      s.rows.push_back(row);
    }
    Row nw;
    nw.kind = wrform::kAction;
    nw.title = T("New Routing", "Nieuwe routering");
    nw.symbol = "plus.circle.fill";
    nw.tap = [this] { New(); };
    s.rows.push_back(nw);
    s.head = Q(ocpnios_TrC("wr", "Routings", "Routeringen"));
    out.push_back(s);

    Section p;
    p.head = T("Positions", "Posities");
    for (const auto& x : RouteMap::Positions) {
      Row row;
      row.kind = wrform::kTwoLine;
      row.title = Q(x.Name);
      row.sub = LatLon(x.lat, x.lon);
      const long id = x.ID;
      row.swipe = {{Q(wxGetTranslation("Delete", "opencpn")), true, [this, id] { DeletePosition(id); }}};
      row.tap = [this, id] { PositionPage(id); };
      p.rows.push_back(row);
    }
    Row ad;
    ad.kind = wrform::kAction;
    ad.title = T("Add Position", "Positie toevoegen");
    ad.symbol = "plus.circle.fill";
    ad.tap = [this] { ChoosePlace([](const wxString&, bool) {}, false); };
    p.rows.push_back(ad);
    Row bt;
    bt.kind = wrform::kAction;
    bt.symbol = "location.fill";
    bt.title = T("Boat's Place as Position", "Bootplaats als positie");
    bt.enabled = HaveFix();
    bt.tap = [this] {
      wxCommandEvent ev;
      wr.OnUpdateBoat(ev);
      Refresh(true);
    };
    p.rows.push_back(bt);
    out.push_back(p);
    return out;
  }
  // A tap on a routing: computed, its result; else the form.
  void Open(RouteMapOverlay* r) {
    if (!Of(r)) return;
    Select(r);
    if (Busy(r) || r->Finished()) {
      tab = 2;
      Refresh(true);
      if (r->Finished()) GoTo(r);
    } else {
      Edit(r);
    }
  }
  void GoTo(RouteMapOverlay* r) {
    const Config c = r->GetConfiguration();
    if (std::isnan(c.StartLat) || std::isnan(c.EndLat)) return;
    Zoom(c);
  }
  // Both ends on the chart, in the half above the sheet.
  static void Zoom(const Config& c) {
    const double lo0 = heading_resolve(c.StartLon), lo1 = lo0 + heading_resolve(c.EndLon - c.StartLon);
    ocpnios_ShowArea(std::min(c.StartLat, c.EndLat), std::min(lo0, lo1), std::max(c.StartLat, c.EndLat),
                     std::max(lo0, lo1), 0.5);
  }
  void Duplicate(RouteMapOverlay* r) {
    if (!Of(r)) return;
    Config c = r->GetConfiguration();
    if (!wr.AddConfiguration(c)) return;
    RouteMapOverlay* n = wr.m_WeatherRoutes.back()->routemapoverlay;
    n->LoadBoat();
    Select(n);
    Refresh(true);
  }
  void Delete(RouteMapOverlay* r) {
    if (!Of(r)) return;
    routed.erase(r);
    wasBusy.erase(r);
    if (current == r) current = nullptr;
    if (editing == r) editing = nullptr;
    wr.StopAll();  // as the plugin's own Delete
    wr.DeleteRouteMaps({r});
    RequestRefresh(wr.GetParent());
    wr.ScheduleAutoSave();
    Refresh(true);
  }
  void DeletePosition(long id) {
    auto& all = RouteMap::Positions;
    auto at = std::find_if(all.begin(), all.end(), [id](const RouteMapPosition& p) { return p.ID == id; });
    if (at == all.end()) return;
    wr.m_ConfigurationDialog.RemoveSource(at->Name);
    wr.m_ConfigurationBatchDialog.RemoveSource(at->Name);
    all.erase(at);
    wxListCtrl* l = wr.m_panel->m_lPositions;
    const long row = l->FindItem(0, wxUIntPtr(id));
    if (row >= 0) l->DeleteItem(row);
    wr.UpdateConfigurations();
    wr.ScheduleAutoSave();
    Refresh(true);
  }
  void Compute(RouteMapOverlay* r) {
    if (!Of(r)) return;
    Select(r);
    r->m_bEndRouteVisible = true;
    if (r->Finished()) r->Reset();
    oldPolar.erase(r);
    ToSea(r);
    wr.Start(r);
    wr.UpdateComputeState();
    wr.UpdateRouteMap(r);
    wasBusy.insert(r);
    tab = 2;
    Home();
    GoTo(r);
  }
  // An end on land goes to the nearest open water, as a position of its own ("IJmuiden, at
  // sea"), so that it shows what was computed.
  void ToSea(RouteMapOverlay* r) {
    Config c = r->GetConfiguration();
    if (!c.DetectLand || !c.RouteGUID.IsEmpty()) return;
    c.Update();
    if (std::isnan(c.StartLat) || std::isnan(c.EndLat)) return;
    QElapsedTimer t;
    t.start();
    bool moved = false;
    const double room = std::clamp(3.0 * c.DeltaTime / 3600, 1.0, 5.0);
    const QString sea = ", " + T("at sea", "op zee");
    for (bool end : {false, true}) {
      const double la = end ? c.EndLat : c.StartLat, lo = heading_resolve(end ? c.EndLon : c.StartLon);
      double a = 0, b = 0;
      if (!ocpnios_OnLand(la, lo) && OpenWater(la, lo, c.SafetyMarginLand, room)) continue;
      if (!NearestSea(la, lo, c.SafetyMarginLand, room, &a, &b)) continue;
      QString base = end ? Q(c.End) : FromName(c);
      if (base.endsWith(sea)) base.chop(sea.size());  // moved before, for another time step
      const wxString name = Keep(W(base + sea), a, b, wxString());
      if (end) {
        c.End = name;
        c.EndGUID = wxString();
      } else {
        c.Start = name;
        c.StartGUID = wxString();
        c.StartType = Config::START_FROM_POSITION;
      }
      moved = true;
      wxLogMessage("ocpnios wr: %s is on land or closed in, %.1f NM to open water", end ? "destination" : "start",
                   DistGreatCircle_Plugin(la, lo, a, b));
    }
    wxLogMessage("ocpnios wr: coast looked at in %d ms", int(t.elapsed()));
    if (!moved) return;
    c.Update();
    r->SetConfiguration(c);
    r->LoadBoat();
    r->Reset();
    wr.UpdateRouteMap(r);
  }
  void Stop(RouteMapOverlay* r) {
    if (!Of(r)) return;
    Select(r);
    if (IsWaiting(r)) wr.m_WaitingRouteMaps.remove(r);
    if (r->Running()) {
      wxCommandEvent ev;
      wr.OnStop(ev);
    }
    wr.UpdateRouteMap(r);
    Refresh(true);
  }

  // ---- menus (shown as iOS menus, context_menu_ios.mm)
  using Entry = std::tuple<QString, const char*, std::function<void()>>;
  void Menu(const std::vector<std::vector<Entry>>& groups, const QPoint& at) {
    auto* m = new QMenu(body);
    for (const auto& g : groups) {
      if (g.empty()) continue;
      if (!m->isEmpty()) m->addSeparator();
      for (const auto& [text, symbol, run] : g) {
        QAction* a = m->addAction(text);
        a->setProperty("ocpnios_symbol", QString(symbol));
        auto f = run;
        // After the menu is gone.
        connect(a, &QAction::triggered, this, [this, f] { QTimer::singleShot(0, this, [f] { f(); }); });
      }
    }
    m->exec(at);
    m->deleteLater();
  }
  void RoutingMenu(RouteMapOverlay* r, const QPoint& at) {
    if (!Of(r)) return;
    const bool busy = Busy(r);
    std::vector<Entry> a, b;
    if (busy)
      a.push_back({Q(ocpnios_TrC("wr", "Stop", "Stop")), "stop.circle", [this, r] { Stop(r); }});
    else
      a.push_back({Q(ocpnios_TrC("wr", "Compute", "Bereken")), "play.circle", [this, r] { Compute(r); }});
    if (!busy) a.push_back({T("Edit", "Wijzig"), "pencil", [this, r] { if (Of(r)) { Select(r); Edit(r); } }});
    a.push_back({T("Duplicate", "Dupliceer"), "plus.square.on.square", [this, r] { Duplicate(r); }});
    b.push_back({T("Show on Chart", "Toon op kaart"), "scope", [this, r] { if (Of(r)) { Select(r); GoTo(r); } }});
    if (r->Finished())
      b.push_back({r->m_bEndRouteVisible ? T("Hide Route", "Verberg route") : T("Show Route", "Toon route"),
                   r->m_bEndRouteVisible ? "eye.slash" : "eye", [this, r] {
                     if (!Of(r)) return;
                     r->m_bEndRouteVisible = !r->m_bEndRouteVisible;
                     wr.UpdateRouteMap(r);
                     RequestRefresh(wr.GetParent());
                     Refresh(false);
                   }});
    Menu({a, b, {{Q(wxGetTranslation("Delete", "opencpn")), "trash", [this, r] { Delete(r); }}}}, at);
  }
  void MainMenu(const QPoint& at) {
    std::vector<Entry> a, b, c;
    const bool any = !wr.m_WeatherRoutes.empty();
    const bool busy = !wr.m_RunningRouteMaps.empty() || !wr.m_WaitingRouteMaps.empty();
    if (any && !busy)
      a.push_back({T("Compute All", "Bereken alles"), "play.circle", [this] {
                     // The plugin passes over what is computed, also with an old polar.
                     for (RouteMapOverlay* r : oldPolar)
                       if (Of(r) && r->Finished()) r->Reset();
                     wxCommandEvent ev;
                     wr.OnComputeAll(ev);
                     tab = 0;
                     Refresh(true);
                   }});
    if (busy)
      a.push_back({Q(ocpnios_TrC("wr", "Stop", "Stop")), "stop.circle", [this] {
                     wr.StopAll();
                     Refresh(true);
                   }});
    if (RouteMapOverlay* r = wr.FirstCurrentRouteMap())
      if (!busy)
        a.push_back({T("More Routings", "Meer routeringen"), "calendar", [this, r] { Departures(r); }});
    if (any && !busy)
      a.push_back({T("Clear Results", "Wis resultaten"), "arrow.counterclockwise", [this] {
                     wxCommandEvent ev;
                     wr.OnResetAll(ev);
                     routed.clear();
                     Refresh(true);
                   }});
    std::vector<Entry> v, h;
    v.push_back({T("Cursor Position", "Cursorpositie"), "scope", [this] { CursorPage(false); }});
    v.push_back({T("Route Position", "Routepositie"), "point.topleft.down.curvedto.point.bottomright.up", [this] { CursorPage(true); }});
    v.push_back({T("Report", "Rapport"), "doc.text", [this] { ReportPage(); }});
    v.push_back({Q(ocpnios_TrC("wr", "Statistics", "Statistieken")), "chart.bar", [this] { StatisticsPage(); }});
    if (any) v.push_back({T("Filter and Order", "Filter en volgorde"), "line.3.horizontal.decrease.circle", [this] { FilterPage(); }});
    h.push_back({T("Information", "Informatie"), "info.circle", [this] { InfoPage(); }});
    h.push_back({T("Manual", "Handleiding"), "book", [] { wxLaunchDefaultBrowser("https://opencpn-manuals.github.io/main/weather_routing/index.html"); }});
    b.push_back({T("Open File", "Open bestand"), "folder", [this] { OpenFile(); }});
    if (any || !RouteMap::Positions.empty())
      b.push_back({T("Share File", "Deel bestand"), "square.and.arrow.up", [this] { ShareAll(); }});
    if (any)
      b.push_back({T("Save All as Tracks", "Bewaar alles als tracks"), "record.circle", [this] {
                     int n = 0;
                     for (WeatherRoute* w : Listed())
                       if (w->routemapoverlay->ReachedDestination()) n += AddTrack(w->routemapoverlay);
                     wxMessageBox(W(QString::number(n) + " " + T("tracks saved", "tracks bewaard")), _("Weather Routing"), wxOK);
                   }});
    if (any)
      c.push_back({Q(wxGetTranslation("Delete All", "opencpn")), "trash", [this] {
                     const QString del = Q(wxGetTranslation("Delete All", "opencpn"));
                     ocpnios_ShowChoiceSheet(T("All routings", "Alle routeringen"), QString(), {del}, {true}, more,
                                             Q(wxGetTranslation("Cancel", "opencpn")), [this](int) {
                                               Forget();
                                               wxCommandEvent ev;
                                               wr.OnDeleteAll(ev);
                                               Refresh(true);
                                             }, {true});
                   }});
    if (!RouteMap::Positions.empty())
      c.push_back({T("Delete All Positions", "Verwijder alle posities"), "trash", [this] {
                     ocpnios_ShowChoiceSheet(T("All positions", "Alle posities"), QString(), {T("Delete All Positions", "Verwijder alle posities")},
                                             {true}, more, Q(wxGetTranslation("Cancel", "opencpn")), [this](int) {
                                               wxCommandEvent ev;
                                               wr.OnDeleteAllPositions(ev);
                                               wr.UpdateConfigurations();
                                               Refresh(true);
                                             }, {true});
                   }});
    Menu({a, v, b, h, c}, at);
  }
  // Another file takes the place of what is here, as on the desktop, but: it is looked at
  // first, asked for when there is something to lose, and its contents go on in the app's own
  // file. The plugin would save later changes into the opened file and start again with the old one.
  void OpenFile() {
    wxFileDialog d(&wr, W(T("Open File", "Open bestand")), wr.m_FileName.GetPath(), wxString(), "*.xml", wxFD_OPEN);
    if (d.ShowModal() != wxID_OK) return;
    const wxString path = d.GetPath();
    TiXmlDocument doc;
    if (!doc.LoadFile(path.utf8_str().data()) || !doc.RootElement() ||
        strcmp(doc.RootElement()->Value(), "OpenCPNWeatherRoutingConfiguration")) {
      wxMessageBox(W(T("Not a file of Weather Routing", "Geen bestand van Weerroutering")), _("Weather Routing"), wxOK);
      return;
    }
    if (wr.m_WeatherRoutes.empty() && RouteMap::Positions.empty()) return Replace(path);
    ocpnios_ShowChoiceSheet(T("All routings and positions are replaced", "Alle routeringen en posities worden vervangen"),
                            QString(), {T("Replace", "Vervang")}, {true}, more,
                            Q(wxGetTranslation("Cancel", "opencpn")), [this, path](int) { Replace(path); }, {true});
  }
  void Replace(const wxString& path) {
    const wxFileName own = wr.m_FileName;
    Forget();
    wxCommandEvent ev;
    wr.OnDeleteAllPositions(ev);
    wr.OnDeleteAll(ev);
    wr.OpenXML(path);
    wr.m_FileName = own;
    wr.ScheduleAutoSave();
    tab = 0;
    Home();
  }
  void Forget() {
    wr.StopAll();
    current = editing = nullptr;
    routed.clear();
    wasBusy.clear();
  }
  // All of it as a file: to Files, mail or another device.
  void ShareAll() {
    const wxFileName own = wr.m_FileName;
    const QString path = QDir::tempPath() + "/" + T("Weather Routing", "Weerroutering") + ".xml";
    wr.SaveXML(W(path));
    wr.m_FileName = own;
    ocpnios_ShareFile(path.toUtf8().constData());
  }
  // More routings from one (the plugin's batch window): later departures, other boats, wind
  // strengths, and every start with every destination chosen.
  struct Batch {
    int more = 4, days = 0, hours = 6, windMin = 100, windMax = 100, windStep = 10, within = 0;
    std::set<wxString> boats, from, to;
  } batch;
  static Row Slide(const QString& t, int v, int lo, int hi, int step, const QString& unit, std::function<void(int)> f) {
    Row n;
    n.kind = wrform::kSlider;
    n.title = t;
    n.v = v, n.lo = lo, n.hi = hi, n.step = step;
    n.fmt = [unit](double x) { return Num(x, 0) + unit; };
    n.changed = [f](double x) { f(int(std::lround(x))); };
    return n;
  }
  // A page to choose some of a list.
  void Pick(const QString& title, const std::vector<std::pair<QString, wxString>>& all, std::set<wxString>* chosen) {
    Page p;
    p.title = title;
    p.right = Page::kChoice;
    p.build = [this, all, chosen] {
      Section s;
      for (const auto& [name, id] : all) {
        Row r;
        r.title = name;
        r.check = chosen->count(id);
        const wxString k = id;
        r.tap = [this, chosen, k] {
          if (!chosen->erase(k)) chosen->insert(k);
          Show();
        };
        s.rows.push_back(r);
      }
      return std::vector<Section>{s};
    };
    Push(p);
  }
  Row PickRow(const QString& title, std::set<wxString>* chosen, std::function<std::vector<std::pair<QString, wxString>>()> all) {
    Row r;
    r.kind = wrform::kNav;
    r.title = title;
    r.value = chosen->size() == 1 ? (title == T("Boats", "Boten") ? BoatName(*chosen->begin()) : Q(*chosen->begin()))
                                  : QString::number(chosen->size());
    r.tap = [this, title, chosen, all] { Pick(title, all(), chosen); };
    return r;
  }
  // The configurations to add.
  std::vector<Config> BatchOf(RouteMapOverlay* r) {
    std::vector<Config> out;
    if (!Of(r)) return out;
    Config c = r->GetConfiguration();
    const bool boatStart = c.StartType == Config::START_FROM_BOAT;
    const long step = batch.days * 24L + batch.hours;
    auto place = [](const wxString& n, double* la, double* lo) {
      for (const auto& p : RouteMap::Positions)
        if (p.Name == n) return *la = p.lat, *lo = p.lon, true;
      return false;
    };
    std::set<wxString> from = batch.from;
    if (from.empty() || boatStart) from = {c.Start};
    for (int t = 0; t <= batch.more; t++) {
      if (t && !step) break;
      for (const wxString& a : from)
        for (const wxString& b : batch.to) {
          double la0, lo0, la1, lo1;
          if (a == b) continue;
          if (batch.within && place(a, &la0, &lo0) && place(b, &la1, &lo1) &&
              DistGreatCircle_Plugin(la0, lo0, la1, lo1) > batch.within)
            continue;
          for (const wxString& boat : batch.boats)
            for (int w = batch.windMin; w <= std::max(batch.windMin, batch.windMax); w += batch.windStep) {
              Config x = c;
              x.StartTime = c.StartTime + wxTimeSpan::Hours(t * step);
              if (t) x.UseCurrentTime = false;
              if (!boatStart && a != c.Start) x.Start = a, x.StartGUID = wxString();
              if (b != c.End) x.End = b, x.EndGUID = wxString();
              x.boatFileName = boat;
              x.WindStrength = w / 100.;
              // The one it is made from is there already.
              if (!t && a == c.Start && b == c.End && boat == c.boatFileName && std::fabs(x.WindStrength - c.WindStrength) < 0.001) continue;
              out.push_back(x);
            }
        }
    }
    return out;
  }
  void Departures(RouteMapOverlay* r) {
    if (!Of(r)) return;
    const Config c = r->GetConfiguration();
    batch.boats = {c.boatFileName};
    batch.from = {c.Start};
    batch.to = {c.End};
    batch.windMin = batch.windMax = int(std::lround(c.WindStrength * 100));
    batch.within = 0;
    Page p;
    p.title = T("More Routings", "Meer routeringen");
    p.right = Page::kAct;
    p.act = Q(ocpnios_TrC("wr", "Add", "Voeg toe"));
    p.run = [this, r] { AddBatch(r, true); };
    p.can = [this, r] {
      const size_t n = BatchOf(r).size();
      return n > 0 && n <= 1000;
    };
    p.build = [this, r] {
      const QString h = " " + Q(ocpnios_TrC("wr", "h", "u")), d = " " + Q(ocpnios_TrC("wr", "d", "d"));
      auto redo = [this] { recount.start(400, this); };
      Section s;
      s.head = Of(r) ? Name(r->GetConfiguration()) : QString();
      s.rows = {Slide(T("Extra Departures", "Extra vertrektijden"), batch.more, 0, 100, 1, "", [this, redo](int v) { batch.more = v, redo(); }),
                Slide(T("Days between", "Dagen ertussen"), batch.days, 0, 30, 1, d, [this, redo](int v) { batch.days = v, redo(); }),
                Slide(T("Hours between", "Uren ertussen"), batch.hours, 0, 23, 1, h, [this, redo](int v) { batch.hours = v, redo(); })};
      Section m;
      auto places = [] {
        std::vector<std::pair<QString, wxString>> v;
        for (const auto& x : RouteMap::Positions) v.push_back({Q(x.Name), x.Name});
        return v;
      };
      const bool boatStart = Of(r) && r->GetConfiguration().StartType == Config::START_FROM_BOAT;
      if (!boatStart) m.rows.push_back(PickRow(T("From", "Van"), &batch.from, places));
      m.rows.push_back(PickRow(T("To", "Naar"), &batch.to, places));
      m.rows.push_back(PickRow(T("Boats", "Boten"), &batch.boats, [] {
        std::vector<std::pair<QString, wxString>> v;
        for (const QFileInfo& f : QDir(Q(BoatDir())).entryInfoList({"*.xml"}, QDir::Files, QDir::Name | QDir::IgnoreCase))
          v.push_back({f.completeBaseName(), BoatDir() + W(f.fileName())});
        return v;
      }));
      if (batch.from.size() > 1 || batch.to.size() > 1)
        m.rows.push_back(Slide(T("At most apart (0: any)", "Hooguit uit elkaar (0: alle)"), batch.within, 0, 5000, 50, " NM",
                               [this, redo](int v) { batch.within = v, redo(); }));
      Section w;
      w.head = T("Wind Strength", "Windsterkte");
      w.rows = {Slide(T("From", "Van"), batch.windMin, 0, 300, 5, " %", [this, redo](int v) { batch.windMin = v, redo(); }),
                Slide(T("To", "Naar"), batch.windMax, 0, 300, 5, " %", [this, redo](int v) { batch.windMax = v, redo(); }),
                Slide(T("Steps of", "Stappen van"), batch.windStep, 5, 100, 5, " %", [this, redo](int v) { batch.windStep = v, redo(); })};
      const int n = int(BatchOf(r).size());
      auto add = [this, r](bool compute) { AddBatch(r, compute); };
      Section go, only;
      Row b;
      b.kind = wrform::kPrimary;
      b.title = T("Add and Compute", "Toevoegen en berekenen") + QString(" (%1)").arg(n);
      b.enabled = n > 0 && n <= 1000;
      b.tap = [add] { add(true); };
      go.rows = {b};
      Row k = b;
      k.kind = wrform::kAction;
      k.title = T("Add without Computing", "Toevoegen zonder berekenen");
      k.tap = [add] { add(false); };
      only.rows = {k};
      return std::vector<Section>{s, m, w, go, only};
    };
    Push(p);
  }
  void AddBatch(RouteMapOverlay* r, bool compute) {
    std::vector<Config> all = BatchOf(r);
    for (Config& x : all) {
      if (!wr.AddConfiguration(x)) break;
      RouteMapOverlay* o = wr.m_WeatherRoutes.back()->routemapoverlay;
      o->LoadBoat();
      o->m_bEndRouteVisible = true;
      if (compute) wr.Start(o);
    }
    wr.UpdateComputeState();
    wr.ScheduleAutoSave();
    tab = 0;
    Home();
  }
  QBasicTimer recount;  // the number on the batch's button, once the slider rests

  // ---- the form
  void New() {
    AskGrib();
    edit = defaults;
    editing = nullptr;
    formError.clear();
    // From where the boat is, when it is known; the destination is asked.
    const bool fix = HaveFix();
    edit.StartType = fix ? Config::START_FROM_BOAT : Config::START_FROM_POSITION;
    edit.Start = edit.End = wxString();
    edit.RouteGUID = edit.StartGUID = edit.EndGUID = wxString();
    edit.UseCurrentTime = true;
    edit.StartTime = Plugin(RoundUp(QDateTime::currentSecsSinceEpoch()));
    if (!wxFileName::FileExists(edit.boatFileName)) edit.boatFileName = BoatDir() + "Boat.xml";
    Form(T("New Routing", "Nieuwe routering"));
  }
  void Edit(RouteMapOverlay* r) {
    AskGrib();
    edit = r->GetConfiguration();
    editing = r;
    formError.clear();
    Form(T("Edit Routing", "Wijzig routering"));
  }
  static qint64 RoundUp(qint64 s) { return (s + 299) / 300 * 300; }
  static bool HaveFix() {
    const double la = Config::GetBoatLat(), lo = Config::GetBoatLon();
    return std::isfinite(la) && std::isfinite(lo) && (la != 0 || lo != 0);
  }
  // The start and destination of `edit` as they are now.
  bool Ends(double* la0, double* lo0, double* la1, double* lo1) const {
    bool a = false, b = false;
    if (edit.StartType == Config::START_FROM_BOAT && HaveFix()) *la0 = Config::GetBoatLat(), *lo0 = Config::GetBoatLon(), a = true;
    for (const auto& p : RouteMap::Positions) {
      if (edit.StartType == Config::START_FROM_POSITION && p.Name == edit.Start && !a) *la0 = p.lat, *lo0 = p.lon, a = true;
      if (p.Name == edit.End && !b) *la1 = p.lat, *lo1 = p.lon, b = true;
    }
    return a && b;
  }
  void Form(const QString& name) {
    Page p;
    p.title = name;
    p.build = [this] { return FormRows(); };
    ComputeRight(p);
    pages.clear();
    Push(p);
  }
  std::vector<Section> FormRows() {
    std::vector<Section> out;
    const bool route = !edit.RouteGUID.IsEmpty();  // along an OpenCPN route: its ends are fixed
    double a = 0, b = 0, c = 0, d = 0;
    const bool ends = Ends(&a, &b, &c, &d);
    {
      Section s;
      Row f;
      f.kind = wrform::kNav;
      f.symbol = "smallcircle.filled.circle";
      f.title = T("From", "Van");
      f.value = FromName(edit).isEmpty() ? T("Choose", "Kies") : FromName(edit);
      f.enabled = !route;
      f.tap = [this] { ChooseEnd(false); };
      Row t;
      t.kind = wrform::kNav;
      t.symbol = "mappin.circle";
      t.title = T("To", "Naar");
      t.value = edit.End.empty() ? T("Choose", "Kies") : Q(edit.End);
      t.enabled = !route;
      t.tap = [this] { ChooseEnd(true); };
      s.rows = {f, t};
      if (ends) s.foot = Dist(DistGreatCircle_Plugin(a, b, c, d)) + " " + T("in a straight line", "in een rechte lijn");
      out.push_back(s);
    }
    {
      Section s;
      s.head = T("Departure", "Vertrek");
      if (ocpnios_TimeIsUtc()) s.head += " (" + Q(ocpnios_TimeZoneName()) + ")";
      Row g;
      g.kind = wrform::kSegment;
      g.cells = {T("Now", "Nu"), T("Choose Time", "Kies tijd")};
      g.sel = edit.UseCurrentTime ? 0 : 1;
      g.pick = [this](int i) {
        edit.UseCurrentTime = i == 0;
        Show();
      };
      s.rows.push_back(g);
      const qint64 start = edit.UseCurrentTime ? QDateTime::currentSecsSinceEpoch() : Epoch(edit.StartTime);
      if (!edit.UseCurrentTime) {
        Row w;
        w.kind = wrform::kWheel;
        w.when = ::Shown(start);
        // From the GRIB's first day, or today, or the time it has when that is earlier.
        qint64 first = QDateTime::currentSecsSinceEpoch();
        if (s_grib.start) first = std::min(first, s_grib.start);
        first = std::min(first, start);
        QDateTime f = ::Shown(first);
        f.setTime(QTime(0, 0));
        w.from = f;
        w.days = std::max<int>(17, f.date().daysTo(::Shown(QDateTime::currentSecsSinceEpoch()).date()) + 17);
        w.timed = [this](QDateTime t) {
          edit.StartTime = Plugin(t.toSecsSinceEpoch());
          foot.start(400, this);
        };
        s.rows.push_back(w);
        if (const wxDateTime at = wr.m_ConfigurationDialog.m_GribTimelineTime; at.IsValid()) {
          Row g2;
          g2.kind = wrform::kAction;
          g2.symbol = "clock";
          g2.title = T("Time of the GRIB Panel", "Tijd van het GRIB-paneel");
          g2.tap = [this, at] {
            edit.StartTime = at;
            Show();
          };
          s.rows.push_back(g2);
        }
      }
      if (edit.UseGrib) s.foot = GribText(start);
      out.push_back(s);
    }
    {
      Section s;
      Row r;
      r.kind = wrform::kNav;
      r.symbol = "sailboat";
      r.title = T("Boat", "Boot");
      r.value = BoatName(edit.boatFileName);
      r.tap = [this] { ChooseBoat(); };
      Row t;
      t.kind = wrform::kNav;
      t.symbol = "timer";
      t.title = T("Time Step", "Tijdstap");
      t.value = Span(edit.DeltaTime);
      t.tap = [this] { ChooseStep(edit); };
      Row v;
      v.kind = wrform::kNav;
      v.symbol = "slider.horizontal.3";
      v.title = T("Advanced", "Geavanceerd");
      v.tap = [this] { PushAdvanced(); };
      s.rows = {r, t, v};
      out.push_back(s);
    }
    if (NeedsGrib(ends, a, b, c, d)) out.push_back(GribRow([this] { ForGrib(edit); }, ends));
    if (!formError.isEmpty()) {
      Section s;
      s.rows = FixRows(edit.boatFileName);
      if (s.rows.empty()) {
        Row e;
        e.kind = wrform::kNote;
        e.destructive = true;
        e.title = formError;
        s.rows = {e};
      }
      out.push_back(s);
    }
    {
      Section s;
      Row g;
      g.kind = wrform::kPrimary;
      g.title = Q(ocpnios_TrC("wr", "Compute", "Bereken"));
      g.enabled = ends;
      g.tap = [this] { Save(true); };
      s.rows = {g};
      out.push_back(s);
      Section k;
      Row o;
      o.kind = wrform::kAction;
      o.title = T("Save without Computing", "Bewaar zonder berekenen");
      o.enabled = ends;
      o.tap = [this] { Save(false); };
      k.rows = {o};
      out.push_back(k);
    }
    return out;
  }
  void PushAdvanced() {
    Page p;
    p.title = T("Advanced", "Geavanceerd");
    p.build = [this] { return FieldRows(edit); };
    ComputeRight(p);
    Push(p);
  }
  // Compute in the form and under Advanced; what is missing is said in the form.
  void ComputeRight(Page& p) {
    p.right = Page::kAct;
    p.act = Q(ocpnios_TrC("wr", "Compute", "Bereken"));
    p.run = [this] {
      double a, b, c, d;
      const bool ends = Ends(&a, &b, &c, &d);
      formError = ends ? QString() : T("Choose From and To", "Kies Van en Naar");
      if (pages.size() > 1) pages.resize(1);
      if (ends) return Save(true);
      Show(0);
    };
  }
  QBasicTimer foot;  // the GRIB line under the wheel, once the wheel stands still
  void timerEvent(QTimerEvent* e) override {
    if (e->timerId() == save.timerId()) {
      save.stop();
      return SaveDefaults();
    }
    if (e->timerId() == overlap.timerId()) {
      if (QApplication::mouseButtons() & Qt::LeftButton) return;
      return SaveOverlap();
    }
    if (e->timerId() == recount.timerId()) {
      if (QApplication::mouseButtons() & Qt::LeftButton) return;
      recount.stop();
      return Show();
    }
    if (e->timerId() != foot.timerId()) return QObject::timerEvent(e);
    if (QApplication::mouseButtons() & Qt::LeftButton) return;
    foot.stop();
    if (pages.size() == 1) Show();
  }
  bool event(QEvent* e) override {
    // Own tests only: wr_progress_ios.cpp sets this with a script's command.
    if (e->type() == QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent*>(e)->propertyName() == "ocpnios_test") {
      const QString c = property("ocpnios_test").toString();
      if (!c.isEmpty()) wxLogMessage("ocpnios wr sheet test: %s %s", W(c), Test(c) ? "done" : "unknown");
    }
    return QObject::event(e);
  }
  void Save(bool compute) {
    find->clearFocus();
    if (editing && !Of(editing)) editing = nullptr;
    Config c = edit;
    c.Update();
    if (std::isnan(c.StartLat) || std::isnan(c.EndLat)) return;
    RouteMapOverlay* r = editing;
    if (!r) {
      if (!wr.AddConfiguration(c)) return;
      r = wr.m_WeatherRoutes.back()->routemapoverlay;
    } else {
      if (Busy(r)) Stop(r);
      r->SetConfiguration(c);
      r->Reset();
      oldPolar.erase(r);
    }
    const wxString err = r->LoadBoat();
    wr.UpdateRouteMap(r);
    wr.ScheduleAutoSave();
    editing = r;
    if (!err.empty()) {
      formError = Q(err);
      return Show();
    }
    // The boat and the time step are kept for the next one.
    defaults.boatFileName = c.boatFileName;
    defaults.DeltaTime = c.DeltaTime;
    SaveDefaults();
    Select(r);
    if (compute) return Compute(r);
    tab = 0;
    Home();
  }

  // ---- a boat: the plugin's boat files, and its polars (a polar becomes a boat with it)
  static wxString BoatDir() {
    return weather_routing_pi::StandardPath() + "boats" + wxFileName::GetPathSeparator();
  }
  static QString PolarDir() { return Q(weather_routing_pi::StandardPath()) + "polars"; }
  // A polar as a boat file names it: its place in the folder of polars. The boat files the plugin
  // writes itself have the whole path, maybe that of the app's container before an update.
  static QString Rel(const QString& f) {
    const int at = f.lastIndexOf("/polars/");
    return at < 0 ? f : f.mid(at + 8);
  }
  static QString PolarName(const QString& f) {  // without QFileInfo: 70 us each, for 700 files
    QString n = f.mid(f.lastIndexOf('/') + 1);
    if (const int dot = n.lastIndexOf('.'); dot >= 0) n.truncate(dot);
    return n.replace('_', ' ');
  }
  // The polar files under a folder. With readdir: Qt's iterator asks iOS for the attributes of
  // every file, 1.2 s for the 700 polars on an iPad (OCI-200).
  static void ListPolars(const QString& dir, QStringList* out) {
    DIR* d = opendir(QFile::encodeName(dir).constData());
    if (!d) return;
    while (const dirent* e = readdir(d)) {
      if (e->d_name[0] == '.') continue;
      const QString name = QFile::decodeName(e->d_name), path = dir + "/" + name;
      const bool unknown = e->d_type != DT_REG && e->d_type != DT_DIR;
      if (e->d_type == DT_DIR || (unknown && QFileInfo(path).isDir())) {
        if (name != "Not Polar") ListPolars(path, out);
        continue;
      }
      const QString ext = name.section('.', -1).toLower();
      if (ext == "pol" || ext == "csv" || ext == "txt") out->append(path);
    }
    closedir(d);
  }
  // One that came with the app: the plugin puts its own over it again after an update.
  static bool Bundled(const QString& path) {
    static const QSet<QString> all = [] {
      QStringList l;
      ListPolars(Q(GetPluginDataDir("weather_routing_pi")) + "/data/polars", &l);
      QSet<QString> s;
      for (const QString& f : l) s.insert(Rel(f));
      return s;
    }();
    return all.contains(Rel(path));
  }
  // The name for an own copy of such a polar.
  static QString OwnName(const QString& path) {
    const QFileInfo f(path);
    const QString ext = f.suffix().toLower();
    return FreeName(PolarDir(), f.completeBaseName() + " " + T("own", "eigen"), ext == "gz" || ext == "bz2" ? QString("pol") : f.suffix());
  }
  // The boat files with this polar.
  static std::vector<wxString> BoatsWith(const QString& polar) {
    std::vector<wxString> out;
    for (const QFileInfo& f : QDir(Q(BoatDir())).entryInfoList({"*.xml"}, QDir::Files, QDir::Name | QDir::IgnoreCase))
      for (const QString& p : BoatPolars(W(f.absoluteFilePath())))
        if (Rel(p) == Rel(polar)) {
          out.push_back(W(f.absoluteFilePath()));
          break;
        }
    return out;
  }
  // One that came with the app, and still with the polars it came with.
  static bool BundledBoat(const QString& path) {
    const QString from = Q(GetPluginDataDir("weather_routing_pi")) + "/data/boats/" + QFileInfo(path).fileName();
    if (!QFile::exists(from)) return false;
    QStringList a = BoatPolars(W(from)), b = BoatPolars(W(path));
    for (QStringList* l : {&a, &b})
      for (QString& f : *l) f = Rel(f);
    return a == b;
  }
  // The plugin reads a boat again when its file has another time, in whole seconds.
  static void SaveDoc(TiXmlDocument& doc, const wxString& file) {
    const qint64 was = QFileInfo(Q(file)).lastModified().toSecsSinceEpoch();
    if (!doc.SaveFile(file.utf8_str().data()) || QFileInfo(Q(file)).lastModified().toSecsSinceEpoch() > was) return;
    QFile f(Q(file));
    if (f.open(QIODevice::ReadWrite)) f.setFileTime(QDateTime::fromSecsSinceEpoch(was + 1), QFileDevice::FileModificationTime);
  }
  static void Repoint(const QString& from, const QString& to) {
    for (const wxString& file : BoatsWith(from)) {
      TiXmlDocument doc;
      if (!doc.LoadFile(file.utf8_str().data()) || !doc.RootElement()) continue;
      for (TiXmlElement* e = doc.RootElement()->FirstChildElement("Polar"); e; e = e->NextSiblingElement("Polar"))
        if (const char* f = e->Attribute("FileName"); f && Rel(QString::fromUtf8(f)) == Rel(from))
          e->SetAttribute("FileName", Rel(to).toUtf8().constData());
      SaveDoc(doc, file);
    }
  }
  // The list of polars, name and path: 700 files, so once per page.
  using PolarFiles = std::shared_ptr<std::vector<std::pair<QString, QString>>>;
  static PolarFiles AllPolars() {
    auto files = std::make_shared<std::vector<std::pair<QString, QString>>>();
    QStringList l;
    ListPolars(PolarDir(), &l);
    for (const QString& f : l) files->push_back({PolarName(f), f});
    std::sort(files->begin(), files->end(), [](const auto& a, const auto& b) { return a.first.compare(b.first, Qt::CaseInsensitive) < 0; });
    return files;
  }
  // A boat file holds its polars, one for each set of sails.
  static QStringList BoatPolars(const wxString& file) {
    QStringList out;
    TiXmlDocument doc;
    if (!doc.LoadFile(file.utf8_str().data()) || !doc.RootElement()) return out;
    for (TiXmlElement* e = doc.RootElement()->FirstChildElement("Polar"); e; e = e->NextSiblingElement("Polar"))
      if (const char* f = e->Attribute("FileName")) out << QString::fromUtf8(f);
    return out;
  }
  // Takes polar `drop` out (-1: none), adds `add` (empty: none), sets the percentage of polar
  // `share` (-1: none) and moves polar `up` before the one above it (-1: none).
  static void ChangeBoat(const wxString& file, int drop, const QString& add, int share = -1, int percent = 0, int up = -1) {
    TiXmlDocument doc;
    if (!doc.LoadFile(file.utf8_str().data()) || !doc.RootElement()) return;
    TiXmlElement* root = doc.RootElement();
    int i = 0;
    for (TiXmlElement *e = root->FirstChildElement("Polar"), *next; e; e = next, i++) {
      next = e->NextSiblingElement("Polar");
      // Which polar is the fastest where depends on the others: the plugin works that out
      // again for a boat without these.
      e->RemoveAttribute("CrossOverContours");
      e->RemoveAttribute("StandaloneContours");
      if (i == share) e->SetAttribute("CrossOverPercentage", percent);
      if (i == up)
        if (TiXmlElement* above = e->PreviousSibling("Polar") ? e->PreviousSibling("Polar")->ToElement() : nullptr) {
          const TiXmlElement copy(*e);
          root->InsertBeforeChild(above, copy);
          root->RemoveChild(e);
          continue;
        }
      if (i == drop) root->RemoveChild(e);
    }
    if (!add.isEmpty()) {
      TiXmlElement pl("Polar");
      pl.SetAttribute("FileName", add.toUtf8().constData());
      pl.SetAttribute("CrossOverPercentage", "0");
      root->InsertEndChild(pl);
    }
    SaveDoc(doc, file);
  }
  // ---- a polar a boat file names that is not there: a boat from another device (OCI-206)
  // Where the plugin finds it (Boat.cpp, FIXUP): the path itself, or its place in the folder
  // of polars. Empty: not there.
  static QString Found(const QString& f) {
    if (f.isEmpty()) return QString();
    if (QFileInfo::exists(f)) return f;
    const QString in = PolarDir() + "/" + Rel(f);
    return QFileInfo::exists(in) ? in : QString();
  }
  // The polars of a boat that are not there, by their place in the file.
  static std::vector<int> Missing(const wxString& file) {
    std::vector<int> out;
    if (file.empty()) return out;
    const QStringList l = BoatPolars(file);
    for (int i = 0; i < l.size(); i++)
      if (Found(l[i]).isEmpty()) out.push_back(i);
    return out;
  }
  // The file name of a polar, also of one with a Windows path.
  static QString FileOf(const QString& f) { return f.mid(std::max(f.lastIndexOf('/'), f.lastIndexOf('\\')) + 1); }
  // A polar in the app with the same file name; it is offered, not taken.
  static QString SameName(const QString& f) {
    const QString name = FileOf(f);
    QStringList l;
    ListPolars(PolarDir(), &l);
    for (const QString& x : l)
      if (FileOf(x).compare(name, Qt::CaseInsensitive) == 0) return x;
    return QString();
  }
  // Polar `i` of the boat becomes `path`.
  void ReplacePolar(const wxString& file, int i, const QString& path) {
    TiXmlDocument doc;
    if (!doc.LoadFile(file.utf8_str().data()) || !doc.RootElement()) return;
    int k = 0;
    for (TiXmlElement* e = doc.RootElement()->FirstChildElement("Polar"); e; e = e->NextSiblingElement("Polar"), k++) {
      // Its crossover areas were made with the other one, or on the other device.
      e->RemoveAttribute("CrossOverContours");
      e->RemoveAttribute("StandaloneContours");
      if (k == i) e->SetAttribute("FileName", Rel(path).toUtf8().constData());
    }
    SaveDoc(doc, file);
    wxLogMessage("ocpnios wr: polar %d of %s is now %s", i, file.utf8_str().data(), Rel(path).toUtf8().constData());
    BoatSaved(file);
    formError.clear();
  }
  // What to do about the missing polars of a boat: which one, and how to replace it.
  std::vector<Row> FixRows(const wxString& file) {
    std::vector<Row> out;
    const QStringList polars = BoatPolars(file);
    for (int i : Missing(file)) {
      Row n;
      n.kind = wrform::kNote;
      n.destructive = true;
      n.title = T("Polar missing", "Polair ontbreekt") + ": " + FileOf(polars[i]);
      out.push_back(n);
      if (const QString same = SameName(polars[i]); !same.isEmpty())
        out.push_back(Act(T("Use the One in the App", "Gebruik die in de app"), "checkmark.circle", [this, file, i, same] {
          ReplacePolar(file, i, same);
          Show();
        }));
      out.push_back(Act(T("Choose Polar...", "Kies polair..."), "list.bullet", [this, file, i] { ChooseFor(file, i); }));
    }
    return out;
  }
  void ChooseFor(const wxString& file, int i) {
    PolarsPage(T("Choose Polar", "Kies polair"), {ocpnios_OpenFromFilesRow([this, file, i] {
                 const QStringList l = CopyPolars(false);
                 if (l.isEmpty()) return;
                 ReplacePolar(file, i, l[0]);
                 Back();
               })},
               [this, file, i](const QString& f) {
                 ReplacePolar(file, i, f);
                 Back();
               });
  }
  // A page with only that, where the plugin's own page cannot be shown without the polar.
  void FixPage(const wxString& file, const QString& title) {
    Page p;
    p.title = title;
    p.right = Page::kChoice;
    p.build = [this, file] {
      Section s;
      s.rows = FixRows(file);
      if (s.rows.empty()) {
        Row r;
        r.kind = wrform::kNote;
        r.title = T("All polars are there", "Alle polairs zijn er");
        s.rows.push_back(r);
      }
      return std::vector<Section>{s};
    };
    Push(p);
  }
  void BoatPage(const wxString& file) {
    Page p;
    p.title = BoatName(file);
    p.right = Page::kChoice;
    p.build = [this, file] {
      const QStringList polars = BoatPolars(file);
      const std::vector<int> missing = Missing(file);
      std::vector<Section> out;
      if (!missing.empty()) {
        Section f;
        f.rows = FixRows(file);
        out.push_back(f);
      }
      Section s;
      s.head = T("Polars of This Boat", "Polairs van deze boot");
      for (int i = 0; i < polars.size(); i++) {
        Row r;
        r.kind = wrform::kNav;
        r.title = QFileInfo(polars[i]).completeBaseName().replace('_', ' ');
        // Without it the plugin has no polar to show; the rows above say what to do.
        if (std::find(missing.begin(), missing.end(), i) != missing.end()) {
          r.value = T("Missing", "Ontbreekt");
          r.tap = [this, file, i] { ChooseFor(file, i); };
        } else {
          r.tap = [this, file, i] { PolarPage(file, i); };
        }
        if (polars.size() > 1)
          r.swipe = {{Q(wxGetTranslation("Delete", "opencpn")), true, [this, file, i] {
                        ChangeBoat(file, i, QString());
                        BoatSaved(file);
                        Show();
                      }}};
        s.rows.push_back(r);
      }
      Row a;
      a.kind = wrform::kAction;
      a.symbol = "plus.circle.fill";
      a.title = T("Add Polar", "Polair toevoegen");
      a.tap = [this, file] { AddPolar(file); };
      s.rows.push_back(a);
      s.foot = T("With more polars, such as one for each sail: the fastest for the wind at that time.",
                 "Met meer polairs, bijvoorbeeld per zeil: de snelste bij de wind van dat moment.");
      Section e;
      e.rows = {Nav(T("Crossover Chart", "Crossover-kaart"), QString(), [this, file] { CrossPage(file); }),
                Act(T("Save Boat as", "Bewaar boot als"), "plus.square.on.square", [this, file] { CopyBoat(file); }),
                Act(T("Share Boat", "Deel boot"), "square.and.arrow.up", [file] { ocpnios_ShareFile(file.utf8_str().data()); })};
      out.push_back(s);
      out.push_back(e);
      return out;
    };
    Push(p);
  }
  // The page to choose a polar, as in the Polar plugin; `first`: the rows on top.
  void PolarsPage(const QString& title, std::vector<Row> first, std::function<void(const QString&)> take) {
    const auto all = std::make_shared<std::vector<ocpnios_WrPolar>>(ocpnios_WrPolarApi().all());
    const auto open = std::make_shared<bool>(false);
    Page p;
    p.title = title;
    p.right = Page::kChoice;
    p.search = T("Search Polars", "Zoek polairs");
    p.build = [this, all, open, first, take] {
      return ocpnios_PolarList(*all, find->text().trimmed(), QString(), first, *open,
                               [this, open] {
                                 *open = !*open;
                                 Show();
                               },
                               take);
    };
    Push(p);
  }
  void AddPolar(const wxString& file) {
    PolarsPage(T("Add Polar", "Polair toevoegen"),
               {ocpnios_OpenFromFilesRow([this, file] { PolarsFromFiles(file); }),
                Act(T("New Polar", "Nieuwe polair"), "plus.circle.fill", [this, file] { NewPolar(file); })},
               [this, file](const QString& f) {
                 ChangeBoat(file, -1, Rel(f));
                 BoatSaved(file);
                 Back();
               });
  }
  // The boats: a tap takes one, the i opens it (OCI-196). Those that came with the app are in a
  // closed group; the polars are on the page of a boat and of a new one.
  void ChooseBoat() {
    const auto open = std::make_shared<bool>(false);
    Page p;
    p.title = T("Boat", "Boot");
    p.right = Page::kChoice;
    p.search = T("Search Boats", "Zoek boten");
    p.build = [this, open] {
      const QString q = find->text().trimmed();
      Section own, came;
      own.head = T("Your Boats", "Je boten");
      std::vector<Row> rest;
      int n = 0;
      for (const QFileInfo& f : QDir(Q(BoatDir())).entryInfoList({"*.xml"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
        const QString path = f.absoluteFilePath();
        QStringList polars;
        for (const QString& x : BoatPolars(W(path))) polars << PolarName(x);
        const bool theirs = BundledBoat(path);
        n += theirs;
        Row r;
        r.kind = wrform::kTwoLine;
        r.title = f.completeBaseName();
        r.sub = polars.join(", ");
        if (!q.isEmpty() && !r.title.contains(q, Qt::CaseInsensitive) && !r.sub.contains(q, Qt::CaseInsensitive)) continue;
        r.check = r.title == BoatName(edit.boatFileName);
        r.tap = [this, path] { TakeBoat(W(path)); };
        r.info = [this, path] { BoatPage(W(path)); };
        if (!theirs) own.rows.push_back(r);
        else if (r.check || !q.isEmpty()) came.rows.push_back(r);
        else rest.push_back(r);
      }
      if (q.isEmpty()) {
        own.rows.push_back(Act(T("New Boat...", "Nieuwe boot..."), "plus.circle.fill", [this] { NewBoat(); }));
        Row f;
        f.title = T("Included Example Boats", "Meegeleverde voorbeeldboten");
        f.value = QString::number(n);
        f.fold = *open ? 2 : 1;
        f.tap = [this, open] {
          *open = !*open;
          Show();
        };
        came.rows.push_back(f);
        if (*open) came.rows.insert(came.rows.end(), rest.begin(), rest.end());
      } else {
        came.head = T("Included Example Boats", "Meegeleverde voorbeeldboten");
      }
      std::vector<Section> out;
      for (const Section& x : {own, came})
        if (!x.rows.empty()) out.push_back(x);
      return out;
    };
    Push(p);
  }
  // The row a choice belongs to, for its popover: the page itself is taller than the screen.
  QWidget* At(const QString& row) {
    if (!rowMark) {
      rowMark = new QWidget(view);
      rowMark->setAttribute(Qt::WA_TransparentForMouseEvents);
      rowMark->setAttribute(Qt::WA_NoSystemBackground);
    }
    rowMark->setGeometry(view->RectOf(row));
    return rowMark;
  }
  QPointer<QWidget> rowMark;
  void NewBoat() {
    ocpnios_ShowChoiceSheet(T("New Boat", "Nieuwe boot"), QString(),
                            {T("Choose Polar...", "Kies polair..."), T("Open Boat from Files...", "Open boot uit Bestanden...")}, {},
                            At(T("New Boat...", "Nieuwe boot...")), Q(wxGetTranslation("Cancel", "opencpn")), [this](int i) {
                              if (i == 1) return BoatFromFile();
                              PolarsPage(T("Polar of the New Boat", "Polair van de nieuwe boot"), {ocpnios_OpenFromFilesRow([this] {
                                           const QStringList l = CopyPolars(false);
                                           if (!l.isEmpty()) BoatFromPolar(l[0]);
                                         })},
                                         [this](const QString& f) { BoatFromPolar(f); });
                            }, {true});
  }
  void TakeBoat(const wxString& file) {
    edit.boatFileName = file;
    Back();
  }
  // A new boat with this polar, under a name the user gives; the routing takes it.
  void BoatFromPolar(const QString& path) {
    ocpnios_AskText(T("New Boat", "Nieuwe boot"), T("Name", "Naam"), PolarName(path), false, "OK", Q(wxGetTranslation("Cancel", "opencpn")),
                    [this, path](QString name) {
                      const QString file = FreeName(Q(BoatDir()).chopped(1), name, "xml");
                      if (file.isEmpty()) return;
                      TiXmlDocument doc;
                      doc.LinkEndChild(new TiXmlDeclaration("1.0", "utf-8", ""));
                      auto* root = new TiXmlElement("OpenCPNWeatherRoutingBoat");
                      root->SetAttribute("version", "1.10");
                      root->SetAttribute("creator", "Opencpn Weather Routing plugin");
                      auto* pl = new TiXmlElement("Polar");
                      pl->SetAttribute("FileName", Rel(path).toUtf8().constData());
                      pl->SetAttribute("CrossOverPercentage", "0");
                      root->LinkEndChild(pl);
                      doc.LinkEndChild(root);
                      if (!doc.SaveFile(file.toUtf8().constData())) return;
                      Back();  // the list of polars
                      TakeBoat(W(file));
                    });
  }
  void ChooseStep(Config& c) {
    Page p;
    p.title = T("Time Step", "Tijdstap");
    p.right = Page::kChoice;
    p.build = [this, &c] {
      Section s;
      for (int v : Steps()) {
        Row r;
        r.kind = wrform::kInfo;
        r.title = Span(v);
        r.check = std::lround(c.DeltaTime) == v;
        r.tap = [this, &c, v] {
          c.DeltaTime = v;
          if (&c == &defaults) SaveDefaults();
          Back();
        };
        s.rows.push_back(r);
      }
      s.foot = T("A smaller step computes longer and follows the coast closer.",
                 "Een kleinere stap rekent langer en volgt de kust nauwkeuriger.");
      return std::vector<Section>{s};
    };
    Push(p);
  }

  // ---- a place: search by name, the boat, the chart, the positions and marks there are
  void ChooseEnd(bool end) {
    ChoosePlace(
        [this, end](const wxString& name, bool boat) {
          if (end) {
            edit.End = name;
            edit.EndGUID = wxString();
          } else {
            edit.StartType = boat ? Config::START_FROM_BOAT : Config::START_FROM_POSITION;
            edit.Start = name;
            edit.StartGUID = wxString();
          }
          formError.clear();
        },
        !end);
  }
  using Chosen = std::function<void(const wxString&, bool)>;
  void ChoosePlace(Chosen take, bool boat) {
    auto marks = std::make_shared<std::vector<PlugIn_Waypoint>>();
    // Not the points of routes: a route of a routing has dozens, "001" and on.
    std::set<wxString> inRoute;
    for (const wxString& g : GetRouteGUIDArray())
      if (auto route = GetRoute_Plugin(g))
        for (auto* n = route->pWaypointList->GetFirst(); n; n = n->GetNext()) inRoute.insert(n->GetData()->m_GUID);
    for (const wxString& g : GetWaypointGUIDArray()) {
      if (inRoute.count(g)) continue;
      PlugIn_Waypoint w;
      if (GetSingleWaypoint(g, &w) && !w.m_MarkName.Strip(wxString::both).empty()) marks->push_back(w);
    }
    std::sort(marks->begin(), marks->end(), [](const auto& a, const auto& b) { return a.m_MarkName.CmpNoCase(b.m_MarkName) < 0; });
    Page p;
    p.title = T("Choose Position", "Kies positie");
    p.right = Page::kChoice;
    p.search = T("Place, Harbour or Mark", "Plaats, haven of markering");
    p.entered = [this] { Online(); };
    p.build = [this, take, marks, boat] {
      const QString q = find->text().trimmed();
      std::vector<Section> out;
      if (q.isEmpty()) {
        Section s;
        if (boat) {
          Row b;
          b.kind = wrform::kAction;
          b.symbol = "location.fill";
          b.title = T("Boat Position", "Bootpositie");
          b.enabled = HaveFix();
          b.tap = [this, take] {
            take(_("Boat"), true);
            Back();
          };
          s.rows.push_back(b);
        }
        Row c;
        c.kind = wrform::kAction;
        c.symbol = "hand.tap";
        c.title = T("Choose on Chart", "Kies op de kaart");
        c.tap = [this, take] { OnChart(take); };
        s.rows.push_back(c);
        Row e;
        e.kind = wrform::kAction;
        e.symbol = "textformat.123";
        e.title = T("Enter Position", "Positie invoeren");
        e.tap = [this, take] { EnterPosition(take); };
        s.rows.push_back(e);
        out.push_back(s);
      } else {
        Section s;
        s.head = "OpenStreetMap";
        for (const ocpnios_Place& x : found) {
          Row r;
          r.kind = wrform::kTwoLine;
          r.title = x.name;
          r.sub = x.detail.isEmpty() ? LatLon(x.lat, x.lon) : x.detail;
          const ocpnios_Place y = x;
          r.tap = [this, take, y] {
            take(Keep(W(y.name), y.lat, y.lon, wxString()), false);
            find->clearFocus();
            Back();
          };
          s.rows.push_back(r);
        }
        if (searched != q || searching || searchFailed) {
          Row r;
          r.kind = wrform::kAction;
          r.symbol = "magnifyingglass";
          r.title = searching ? T("Searching", "Zoeken")
                    : searchFailed && searched == q ? T("No connection. Search again", "Geen verbinding. Opnieuw zoeken")
                                   : T("Search for", "Zoek") + QString::fromUtf8(" “") + q + QString::fromUtf8("”");
          r.enabled = !searching;
          r.tap = [this] { Online(); };
          s.rows.insert(s.rows.begin(), r);
        } else if (found.empty()) {
          Row r;
          r.kind = wrform::kNote;
          r.title = T("Nothing found", "Niets gevonden");
          s.rows.push_back(r);
        }
        s.foot = QString::fromUtf8("© OpenStreetMap");
        out.push_back(s);
      }
      Section a;
      a.head = T("Positions", "Posities");
      for (const auto& x : RouteMap::Positions) {
        if (!q.isEmpty() && !Q(x.Name).contains(q, Qt::CaseInsensitive)) continue;
        Row r;
        r.kind = wrform::kTwoLine;
        r.title = Q(x.Name);
        r.sub = LatLon(x.lat, x.lon);
        const wxString n = x.Name;
        r.tap = [this, take, n] {
          take(n, false);
          Back();
        };
        a.rows.push_back(r);
      }
      if (!a.rows.empty()) out.push_back(a);
      Section m;
      m.head = T("Marks", "Markeringen");
      int n = 0;
      for (const auto& x : *marks) {
        if (!q.isEmpty() && !Q(x.m_MarkName).contains(q, Qt::CaseInsensitive)) continue;
        if (++n > 60) break;
        Row r;
        r.kind = wrform::kTwoLine;
        r.title = Q(x.m_MarkName);
        r.sub = LatLon(x.m_lat, x.m_lon);
        const wxString nm = x.m_MarkName, g = x.m_GUID;
        const double la = x.m_lat, lo = x.m_lon;
        r.tap = [this, take, nm, g, la, lo] {
          take(Keep(nm, la, lo, g), false);
          Back();
        };
        m.rows.push_back(r);
      }
      if (!m.rows.empty()) out.push_back(m);
      return out;
    };
    Push(p);
  }
  // A position of the plugin with this place; a name that is taken by another place gets a
  // number (the plugin finds a routing's ends by name).
  wxString Keep(wxString name, double lat, double lon, const wxString& guid) {
    if (name.empty()) name = W(LatLon(lat, lon));
    const wxString base = name;
    for (int n = 2; n < 100; n++) {
      const RouteMapPosition* same = nullptr;
      for (const auto& p : RouteMap::Positions)
        if (p.Name == name) same = &p;
      if (!same) break;
      if (DistGreatCircle_Plugin(same->lat, same->lon, lat, lon) < 0.01) return name;
      name = base + wxString::Format(" %d", n);
    }
    // With its mark only under the mark's own name: the plugin takes the name over.
    if (!guid.empty() && name == base)
      wr.AddPosition(lat, lon, name, guid);
    else
      wr.AddPosition(lat, lon, name, true);
    return name;
  }
  void Online() {
    const QString q = find->text().trimmed();
    if (q.size() < 2 || searching) return;
    searching = true;
    searchFailed = false;
    searched = q;
    Show();
    const wxLocale* l = wxGetLocale();
    const QString lang = l ? Q(l->GetCanonicalName()).section('_', 0, 0) : QString();
    QPointer<ocpnios_WrSheet> self(this);
    ocpnios_SearchPlaces(q, lang, [self, q](bool ok, std::vector<ocpnios_Place> r) {
      wxLogMessage("ocpnios wr: place search %s, %d found", ok ? "answered" : "failed", int(r.size()));
      if (!self) return;
      self->searching = false;
      if (self->find->text().trimmed() != q) {
        self->searched.clear();
        return self->Show();
      }
      self->searchFailed = !ok;
      // The same harbour as an area and as its points: once.
      self->found.clear();
      for (const ocpnios_Place& x : r) {
        bool known = false;
        for (const ocpnios_Place& y : self->found)
          known = known || (y.name == x.name && (y.detail == x.detail ||
                                                 DistGreatCircle_Plugin(x.lat, x.lon, y.lat, y.lon) < 0.5));
        if (!known) self->found.push_back(x);
      }
      self->Show(0);
    });
  }
  // A position in digits, with the boxes of the rest of the app; first the middle of the chart.
  QPointer<ocpnios_PositionBlock> entry;
  void EnterPosition(Chosen take) {
    if (!entry) entry = new ocpnios_PositionBlock(view);
    entry->hide();
    double lat = 0, lon = 0;
    if (ocpnios_ChartMiddle(&lat, &lon)) entry->Set(lat, lon);
    entry->resized = [this](int) {
      QTimer::singleShot(0, this, [this] {
        if (entry && entry->isVisible()) Show();
      });
    };
    find->clearFocus();
    Page p;
    p.title = T("Enter Position", "Positie invoeren");
    p.right = Page::kAct;
    p.act = Q(ocpnios_DoneText());
    p.run = [this, take] {
      if (!entry) return;
      if (!entry->Valid()) return entry->FocusFault();
      if (QWidget* f = QApplication::focusWidget(); f && f->parentWidget() == entry) f->clearFocus();
      const double lat = entry->Value(0), lon = entry->Value(1);
      take(Keep(W(LatLon(lat, lon)), lat, lon, wxString()), false);
      pages.pop_back();  // and the page to choose on, as after a place on the chart
      Back();
    };
    p.left = [this] {
      if (QWidget* f = QApplication::focusWidget(); f && entry && f->parentWidget() == entry) f->clearFocus();
    };
    p.build = [this] {
      Section s;
      Row r;
      r.kind = wrform::kWidget;
      r.widget = entry;
      r.height = entry->HeightFor(view->width() - 32 - 16) + 20;
      s.rows = {r};
      return std::vector<Section>{s};
    };
    Push(p);
    entry->StartTyping();
  }
  void OnChart(Chosen take) {
    find->clearFocus();
    wr.Hide();
    QPointer<ocpnios_WrSheet> self(this);
    ocpnios_PickOnChart(T("Tap the chart", "Tik op de kaart"), [self, take](bool ok, double lat, double lon) {
      if (!self) return;
      if (ok) {
        wxString name = W(LatLon(lat, lon));
        take(self->Keep(name, lat, lon, wxString()), false);
        self->pages.pop_back();
      }
      self->wr.Show(true);
    });
  }
  // One position: its name and place, and Delete.
  void PositionPage(long id) {
    Page p;
    p.title = T("Position", "Positie");
    p.build = [this, id] {
      std::vector<Section> out;
      for (const auto& x : RouteMap::Positions)
        if (x.ID == id) {
          Section s;
          Row n;
          n.title = Q(x.Name);
          Row l;
          l.title = LatLon(x.lat, x.lon);
          s.rows = {n, l};
          Section a;
          Row f;
          f.kind = wrform::kAction;
          f.symbol = "point.topleft.down.curvedto.point.bottomright.up";
          f.title = T("Routing to Here", "Routering hierheen");
          const wxString name = x.Name;
          f.tap = [this, name] {
            New();
            edit.End = name;
            Show();
          };
          Row j;
          j.kind = wrform::kAction;
          j.symbol = "scope";
          j.title = T("Show on Chart", "Toon op kaart");
          const double la = x.lat, lo = x.lon;
          j.tap = [this, la, lo] {
            JumpToPosition(la, lo, 0.01);
            wr.Hide();
          };
          a.rows = {f, j};
          Section d;
          Row r;
          r.kind = wrform::kAction;
          r.destructive = true;
          r.title = Q(wxGetTranslation("Delete", "opencpn"));
          r.tap = [this, id] {
            pages.clear();
            DeletePosition(id);
          };
          d.rows = {r};
          out = {s, a, d};
        }
      return out;
    };
    Push(p);
  }

  // ---- settings
  Config defaults;
  static wxFileConfig* Conf() {
    wxFileConfig* c = GetOCPNConfigObject();
    if (c) c->SetPath("/PlugIns/WeatherRouting/iOS");
    return c;
  }
  void LoadDefaults() {
    defaults = wr.DefaultConfiguration();
    // Not set by the plugin's defaults, only by its configuration file and dialog.
    defaults.UpwindEfficiency = defaults.DownwindEfficiency = defaults.NightCumulativeEfficiency = 1;
    defaults.UseMotor = false;
    defaults.MotorSpeedThreshold = 2;
    defaults.MotorSpeed = 5;
    defaults.StartType = Config::START_FROM_POSITION;
    defaults.UseCurrentTime = true;
    wxFileConfig* c = Conf();
    if (!c) return;
    for (const Field& f : Fields()) {
      double v = f.get(defaults);
      if (c->Read(f.key, &v)) f.set(defaults, f.step ? std::clamp(v, f.lo, f.hi) : v);
    }
    long l = long(defaults.DeltaTime);
    c->Read("DeltaTime", &l, l);
    if (l >= 60) defaults.DeltaTime = l;
    l = defaults.ClimatologyType;
    c->Read("ClimatologyType", &l, l);
    defaults.ClimatologyType = (Config::ClimatologyDataType)std::clamp<long>(l, 0, 5);
    wxString b;
    if (c->Read("Boat", &b) && wxFileName::FileExists(BoatDir() + b)) defaults.boatFileName = BoatDir() + b;
  }
  void SaveDefaults() {
    wxFileConfig* c = Conf();
    if (!c) return;
    for (const Field& f : Fields()) c->Write(f.key, f.get(defaults));
    c->Write("DeltaTime", long(defaults.DeltaTime));
    c->Write("ClimatologyType", long(defaults.ClimatologyType));
    c->Write("Boat", wxFileName(defaults.boatFileName).GetFullName());
    c->Flush();
  }
  std::vector<Section> FieldRows(Config& c) {
    std::vector<Section> out;
    const bool def = &c == &defaults;
    const std::pair<Group, QString> groups[] = {{kLimits, T("Limits", "Grenzen")},
                                                {kBoat, T("Boat", "Boot")},
                                                {kWeather, T("Weather", "Weer")},
                                                {kCompute, T("Computation", "Berekening")}};
    for (const auto& [g, head] : groups) {
      Section s;
      s.head = head;
      if (g == kBoat && def) {
        Row r;
        r.kind = wrform::kNav;
        r.title = T("Boat", "Boot");
        r.value = BoatName(defaults.boatFileName);
        r.tap = [this] {
          edit = defaults;
          editing = nullptr;
          ChooseBoat();
          pages.back().left = [this] {
            defaults.boatFileName = edit.boatFileName;
            SaveDefaults();
          };
        };
        s.rows.push_back(r);
      }
      if (g == kCompute && def) {
        Row r;
        r.kind = wrform::kNav;
        r.title = T("Time Step", "Tijdstap");
        r.value = Span(c.DeltaTime);
        r.tap = [this] { ChooseStep(defaults); };
        s.rows.push_back(r);
      }
      for (const Field& f : Fields()) {
        if (f.group != g) continue;
        if (QString(f.key).contains("Cyclone") && !RouteMap::ClimatologyCycloneTrackCrossings) continue;
        Row r;
        r.title = T(f.en, f.nl);
        r.enabled = !f.on || f.on(c);
        const Field* fp = &f;
        if (!f.step) {
          r.kind = wrform::kSwitch;
          r.on = f.get(c) != 0;
          r.toggled = [this, &c, fp, def](bool on) {
            fp->set(c, on);
            if (def) SaveDefaults();
            Show();
          };
        } else {
          if (!r.enabled) continue;  // not a grey slider: nothing to set there
          r.kind = wrform::kSlider;
          r.v = f.get(c), r.lo = f.lo, r.hi = f.hi, r.step = f.step, r.fmt = f.fmt;
          r.changed = [this, &c, fp, def](double v) {
            fp->set(c, v);
            if (def) save.start(600, this);
          };
        }
        s.rows.push_back(r);
      }
      if (g == kWeather && RouteMap::ClimatologyData) {
        Row r;
        r.kind = wrform::kNav;
        r.title = T("Climatology", "Klimatologie");
        r.value = Climate(c.ClimatologyType);
        r.tap = [this, &c] { ChooseClimate(c); };
        s.rows.push_back(r);
        s.foot = T("Climatology: the usual wind of the month, where the GRIB ends.",
                   "Klimatologie: de gebruikelijke wind van de maand, waar de GRIB ophoudt.");
      }
      out.push_back(s);
    }
    return out;
  }
  QBasicTimer save;
  static QString Climate(int t) {
    switch (t) {
      case Config::CURRENTS_ONLY: return T("Currents Only", "Alleen stroming");
      case Config::CUMULATIVE_MAP: return T("Cumulative", "Cumulatief");
      case Config::CUMULATIVE_MINUS_CALMS: return T("Cumulative, no Calms", "Cumulatief, zonder windstilte");
      case Config::MOST_LIKELY: return T("Most Likely", "Meest waarschijnlijk");
      case Config::AVERAGE: return Q(ocpnios_TrC("wr", "Average", "Gemiddeld"));
      default: return T("Off", "Uit");
    }
  }
  void ChooseClimate(Config& c) {
    Page p;
    p.title = T("Climatology", "Klimatologie");
    p.right = Page::kChoice;
    p.build = [this, &c] {
      Section s;
      for (int v = 0; v <= 5; v++) {
        Row r;
        r.title = Climate(v);
        r.check = c.ClimatologyType == v;
        r.tap = [this, &c, v] {
          c.ClimatologyType = (Config::ClimatologyDataType)v;
          if (&c == &defaults) SaveDefaults();
          Back();
        };
        s.rows.push_back(r);
      }
      return std::vector<Section>{s};
    };
    Push(p);
  }
  std::vector<Section> Settings() {
    std::vector<Section> out;
    Section n;
    Row note;
    note.kind = wrform::kNote;
    note.title = T("For new routings. An existing routing has its own under Edit > Advanced.",
                   "Voor nieuwe routeringen. Een bestaande heeft ze zelf onder Wijzig > Uitgebreid.");
    n.rows = {note};
    out.push_back(n);
    for (Section& s : FieldRows(defaults)) out.push_back(s);
    Section s;
    s.head = T("On the Chart", "Op de kaart");
    SettingsDialog& d = wr.m_SettingsDialog;
    const std::tuple<const char*, const char*, wxCheckBox*> boxes[] = {
        {N_T("Route to the Cursor", "Route naar de cursor"), d.m_cbDisplayCursorRoute},
        {N_T("All Alternatives", "Alle alternatieven"), d.m_cbAlternatesForAll},
        {N_T("Sail Changes", "Zeilwissels"), d.m_cbMarkAtPolarChange},
        {N_T("Wind Barbs", "Windveren"), d.m_cbDisplayWindBarbs},
        {N_T("Wind on the Route", "Wind op de route"), d.m_cbDisplayApparentWindBarbs},
        {N_T("Comfort Colours", "Comfortkleuren"), d.m_cbDisplayComfort},
        {N_T("Current Arrows", "Stroompijlen"), d.m_cbDisplayCurrent}};
    for (const auto& [en, nl, box] : boxes) {
      Row r;
      r.kind = wrform::kSwitch;
      r.title = T(en, nl);
      r.on = box->GetValue();
      wxCheckBox* b = box;
      r.toggled = [this, b](bool on) {
        b->SetValue(on);
        wr.m_SettingsDialog.SaveSettings();
        wr.UpdateDisplaySettings();
      };
      s.rows.push_back(r);
    }
    out.push_back(s);
    LineRows(out);
    return out;
  }

  // ---- the result
  std::vector<Section> Result() {
    std::vector<Section> out;
    RouteMapOverlay* r = wr.FirstCurrentRouteMap();
    if (!r && wr.m_WeatherRoutes.size() == 1) {
      r = wr.m_WeatherRoutes.front()->routemapoverlay;
      Select(r);
    }
    WeatherRoute* w = r ? Of(r) : nullptr;
    if (!w) {
      Section s;
      Row n;
      n.kind = wrform::kNote;
      n.title = wr.m_WeatherRoutes.empty() ? T("No routings yet", "Nog geen routeringen")
                                           : T("Choose a routing under Routings", "Kies een routering onder Routeringen");
      Row a;
      a.kind = wrform::kAction;
      a.title = T("New Routing", "Nieuwe routering");
      a.symbol = "plus.circle.fill";
      a.tap = [this] { New(); };
      s.rows = {n, a};
      out.push_back(s);
      return out;
    }
    const Config c = r->GetConfiguration();
    int pct = 0;
    QString label;
    const int state = IsWaiting(r) ? int(kWrWaiting) : ocpnios_WrState(Q(w->State), &pct, &label);
    Section top;
    {
      Row n;
      n.kind = wrform::kTwoLine;
      n.title = Name(c);
      n.sub = (c.UseCurrentTime && !r->Finished() ? T("Now", "Nu") : When(c.StartTime)) + QString::fromUtf8("  ·  ") + BoatName(c.boatFileName);
      if (Busy(r) && pct) n.sub += "\n" + label;
      n.state = state;
      n.pct = pct;
      n.menu = [this, r](QPoint at) { RoutingMenu(r, at); };
      top.rows.push_back(n);
    }
    if (Busy(r)) {
      // How far it is stands in the block above and in the ring; here only Stop.
      Row s;
      s.kind = wrform::kAction;
      s.destructive = true;
      s.title = Q(ocpnios_TrC("wr", "Stop", "Stop"));
      s.tap = [this, r] { Stop(r); };
      top.rows.push_back(s);
      out.push_back(top);
      return out;
    }
    if (!r->Finished() || !r->ReachedDestination()) {
      if (r->Finished() || state == kWrFailed) {
        const std::vector<Row> fix = FixRows(r->GetConfiguration().boatFileName);
        Row e;
        e.kind = wrform::kNote;
        e.destructive = true;
        e.title = Why(r, w);
        if (fix.empty()) top.rows.push_back(e);
        else top.rows.insert(top.rows.end(), fix.begin(), fix.end());
      } else {
        Row e;
        e.kind = wrform::kNote;
        e.title = T("Not computed", "Niet berekend");
        top.rows.push_back(e);
      }
      out.push_back(top);
      const bool noGrib = c.UseGrib && (r->GetWeatherForecastStatus() != WEATHER_FORECAST_SUCCESS || !r->GetGribError().empty());
      if (noGrib) {
        out.push_back(GribRow([this, r] { if (Of(r)) ForGrib(r->GetConfiguration()); }, !std::isnan(c.StartLat) && !std::isnan(c.EndLat)));
      }
      Section b;
      Row g;
      g.kind = wrform::kPrimary;
      g.title = Q(ocpnios_TrC("wr", "Compute", "Bereken"));
      g.tap = [this, r] { Compute(r); };
      b.rows = {g};
      out.push_back(b);
      Section a;
      Row ed;
      ed.kind = wrform::kAction;
      ed.title = T("Edit Routing", "Wijzig routering");
      ed.tap = [this, r] { if (Of(r)) Edit(r); };
      a.rows = {ed};
      out.push_back(a);
      return out;
    }
    if (oldPolar.count(r)) {
      top.rows.push_back(Note(T("Computed with the old polar", "Berekend met de oude polair")));
      top.rows.push_back(Act(T("Compute Again", "Bereken opnieuw"), "arrow.clockwise", [this, r] { Compute(r); }));
    }
    out.push_back(top);
    auto info = [](const QString& t, const QString& v) {
      Row x;
      x.title = t;
      x.value = v;
      return x;
    };
    auto I = [r](RouteMapOverlay::RouteInfoType t) { return r->RouteInfo(t); };
    {
      Section s;
      s.rows = {info(T("Arrival", "Aankomst"), When(r->EndTime())),
                info(T("Duration", "Duur"), Span((r->EndTime() - r->StartTime()).GetSeconds().ToDouble())),
                info(T("Distance", "Afstand"), Dist(I(RouteMapOverlay::DISTANCE))),
                info(T("Average Speed", "Gemiddelde snelheid"), Speed(I(RouteMapOverlay::AVGSPEEDGROUND)))};
      out.push_back(s);
    }
    {
      Section s;
      Row g;
      g.kind = wrform::kPrimary;
      const bool done = routed.count(r);
      g.title = done ? T("Route Created", "Route gemaakt") : T("Create Route", "Maak route");
      g.enabled = !done;
      g.tap = [this, r] { MakeRoute(r); };
      s.rows = {g};
      out.push_back(s);
    }
    {
      Section s;
      s.head = T("Wind and Sea", "Wind en zee");
      s.rows = {info(T("Wind, average", "Wind, gemiddeld"), Speed(I(RouteMapOverlay::AVGWIND), 0)),
                info(T("Wind, highest", "Wind, hoogste"), Speed(I(RouteMapOverlay::MAXWIND), 0))};
      // Where the wind comes from: after the GRIB's end the plugin goes on with climatology,
      // the usual wind of the month, which is no forecast.
      bool fromGrib = false, fromClimate = false;
      wxDateTime since;
      for (const PlotData& d : r->GetPlotData(false)) {
        fromGrib = fromGrib || (d.data_mask & DataMask::GRIB_WIND);
        if (!(d.data_mask & DataMask::CLIMATOLOGY_WIND)) continue;
        if (!fromClimate) since = d.time;
        fromClimate = true;
      }
      if (fromGrib || fromClimate)
        s.rows.insert(s.rows.begin(), info(T("Weather Data", "Weergegevens"),
                                           fromGrib && fromClimate ? "GRIB, " + T("climatology", "klimatologie")
                                           : fromGrib ? QString("GRIB") : T("Climatology", "Klimatologie")));
      if (fromGrib && fromClimate)
        s.foot = T("Climatology from", "Klimatologie vanaf") + " " + When(since) + ".";
      else if (fromClimate)
        s.foot = T("No forecast: the usual wind of the month.", "Geen verwachting: de gebruikelijke wind van de maand.");
      // Not in every GRIB: without it the plugin has no number, or a zero. Gusts below the wind are
      // those of the GRIB's part only.
      const double gust = I(RouteMapOverlay::MAXWINDGUST), sea = I(RouteMapOverlay::MAXSWELL), cur = I(RouteMapOverlay::MAXCURRENT);
      if (std::isfinite(gust) && gust > 0 && gust >= I(RouteMapOverlay::MAXWIND)) s.rows.push_back(info(T("Gusts, highest", "Windstoten, hoogste"), Speed(gust, 0)));
      if (std::isfinite(sea) && sea > 0) s.rows.push_back(info(T("Waves, highest", "Golven, hoogste"), Num(sea, 1) + " m"));
      if (std::isfinite(cur) && cur > 0) s.rows.push_back(info(T("Current, highest", "Stroom, hoogste"), Speed(cur)));
      out.push_back(s);
    }
    {
      Section s;
      s.head = T("Sailing", "Zeilen");
      const double ps = I(RouteMapOverlay::PORT_STARBOARD);
      s.rows = {info(T("TWA below 90°", "TWA onder 90°"), Num(I(RouteMapOverlay::PERCENTAGE_UPWIND), 0) + " %"),
                info(T("Port / Starboard", "Bakboord / stuurboord"), Num(ps, 0) + " / " + Num(100 - ps, 0) + " %"),
                info(T("Tacks / Gybes", "Overstag / gijpen"),
                     Num(I(RouteMapOverlay::TACKS), 0) + " / " + Num(I(RouteMapOverlay::JIBES), 0))};
      if (const double n = I(RouteMapOverlay::SAIL_PLAN_CHANGES); n > 0)
        s.rows.push_back(info(T("Sail Changes", "Zeilwissels"), Num(n, 0)));
      out.push_back(s);
    }
    Table(out, r);
    {
      Section s;
      auto act = [](const QString& t, const char* sym, std::function<void()> f) {
        Row x;
        x.kind = wrform::kAction;
        x.title = t;
        x.symbol = sym;
        x.tap = std::move(f);
        return x;
      };
      s.rows = {act(T("Create Simplified Route", "Maak vereenvoudigde route"), "scribble", [this, r] { MakeSimple(r); }),
                act(T("Save as Track", "Bewaar als track"), "record.circle", [this, r] { MakeTrack(r); }),
                act(T("Share GPX", "Deel GPX"), "square.and.arrow.up", [this, r] { ShareGpx(r); }),
                act(T("Weather Table", "Weertabel"), "tablecells", [this, r] { TablePage(r); }),
                act(T("Report", "Rapport"), "doc.text", [this] { ReportPage(); }),
                act(T("Graph", "Grafiek"), "chart.xyaxis.line", [this, r] { GraphPage(r); }),
                act(T("Edit Routing", "Wijzig routering"), "pencil", [this, r] { if (Of(r)) Edit(r); })};
      out.push_back(s);
    }
    return out;
  }
  // Why a routing did not get there, in the words of the plugin.
  static QString Why(RouteMapOverlay* r, WeatherRoute* w) {
    QStringList s;
    const wxString e = r->GetError(), f = r->GetWeatherForecastError(), g = r->GetGribError();
    if (!e.empty()) s << Q(e);
    if (!f.empty()) s << Q(f);
    if (!g.empty() && !s.contains(Q(g))) s << Q(g);
    if (r->GetPolarStatus() != POLAR_SPEED_SUCCESS) s << Q(Polar::GetPolarStatusMessage(r->GetPolarStatus()));
    if (r->LandCrossing()) s << T("Land in the way", "Land in de weg");
    if (s.isEmpty()) s << (w->State.empty() ? T("Destination not reached", "Bestemming niet bereikt") : Q(w->State));
    return s.join('\n');
  }
  // The route in steps of the routing, or longer for a long one.
  void Table(std::vector<Section>& out, RouteMapOverlay* r) {
    std::list<PlotData>& plot = r->GetPlotData(false);
    if (plot.empty()) return;
    const double span = (r->EndTime() - r->StartTime()).GetSeconds().ToDouble();
    double every = 3600;
    for (double s : {3600., 7200., 10800., 21600., 43200., 86400.}) {
      every = s;
      if (span / s <= 40) break;
    }
    Section s;
    s.head = T("On the Way", "Onderweg");
    Row h;
    h.kind = wrform::kCells;
    h.on = true;
    const QString u = Q(getUsrSpeedUnit_Plugin());
    h.cells = {T("Time", "Tijd"), "COG", "SOG", "TWS", "TWA"};
    s.rows.push_back(h);
    s.foot = QString("COG, TWA: °   SOG, TWS: %1").arg(u);
    double next = 0;
    for (const PlotData& d : plot) {
      const double at = (d.time - r->StartTime()).GetSeconds().ToDouble();
      if (at + 1 < next) continue;
      next = at + every;
      const double twa = heading_resolve(d.ctw - d.twdOverWater);
      Row x;
      x.kind = wrform::kCells;
      x.cells = {Q(ocpnios_FormatDateTime(Real(d.time), 'm', false)), Num(positive_degrees(d.cog), 0), Num(toUsrSpeed_Plugin(d.sog), 1),
                 Num(toUsrSpeed_Plugin(d.twsOverWater), 0),
                 Num(std::fabs(twa), 0) + " " + (twa > 0 ? Q(ocpnios_TrC("wr side", "P", "BB")) : Q(ocpnios_TrC("wr side", "S", "SB")))};
      s.rows.push_back(x);
    }
    out.push_back(s);
  }
  // The computed track as points, the destination last.
  struct Pt {
    double lat, lon;
    wxDateTime t;
  };
  static std::vector<Pt> Points(RouteMapOverlay* r) {
    std::vector<Pt> p;
    for (const PlotData& d : r->GetPlotData(false)) p.push_back({d.lat, heading_resolve(d.lon), d.time});
    if (Position* e = r->GetDestination()) p.push_back({e->lat, heading_resolve(e->lon), r->EndTime()});
    return p;
  }
  wxString RouteName(RouteMapOverlay* r) {
    const Config c = r->GetConfiguration();
    return W(Name(c) + "  " + When(r->StartTime()));
  }
  void MakeRoute(RouteMapOverlay* r) {
    if (!Of(r) || !AddRoute(r, Points(r), RouteName(r))) return;
    routed.insert(r);
    Show();
  }
  bool AddRoute(RouteMapOverlay* r, const std::vector<Pt>& pts, const wxString& name) {
    if (pts.size() < 2) return false;
    const Config c = r->GetConfiguration();
    auto route = std::make_unique<PlugIn_Route_Ex>();
    route->m_NameString = name;
    route->m_StartString = W(FromName(c));
    route->m_EndString = c.End;
    route->m_isVisible = true;
    route->m_GUID = GetNewGUID();
    for (size_t i = 0; i < pts.size(); i++) {
      auto* w = new PlugIn_Waypoint_Ex(pts[i].lat, pts[i].lon, "diamond",
                                       i == 0 ? W(FromName(c)) : i + 1 == pts.size() ? c.End : wxString::Format("%03d", int(i)));
      w->m_CreateTime = pts[i].t;
      route->pWaypointList->Append(w);
    }
    AddPlugInRouteEx(route.get());
    route->pWaypointList->DeleteContents(true);
    route->pWaypointList->Clear();
    RequestRefresh(wr.GetParent());
    return true;
  }
  void MakeSimple(RouteMapOverlay* r) {
    if (!Of(r)) return;
    RouteSimplifier s(r);
    SimplificationParams p;
    p.maxDurationPenaltyPercent = 0.05;  // the plugin's own default
    SimplificationResult res = s.Simplify(p);
    if (!res.success) {
      wxMessageBox(W(T("Not simplified", "Niet vereenvoudigd")), _("Weather Routing"), wxOK);
      return;
    }
    // Not the plugin's SaveSimplifiedRoute: that names it "Simplified A to B" in every
    // language. The time of a point is that of the computed point it lies on.
    const std::vector<Pt> all = Points(r);
    std::vector<Pt> pts;
    for (const Position* p : res.simplifiedRoute) {
      const double lo = heading_resolve(p->lon);
      const auto near = std::min_element(all.begin(), all.end(), [&](const Pt& a, const Pt& b) {
        return DistGreatCircle_Plugin(p->lat, lo, a.lat, a.lon) < DistGreatCircle_Plugin(p->lat, lo, b.lat, b.lon);
      });
      if (near != all.end()) pts.push_back({p->lat, lo, near->t});
    }
    if (!AddRoute(r, pts, RouteName(r) + " (" + W(T("simplified", "vereenvoudigd")) + ")")) return;
    wxMessageBox(W(T("Route created", "Route gemaakt")), _("Weather Routing"), wxOK);
  }
  void MakeTrack(RouteMapOverlay* r) {
    if (Of(r) && AddTrack(r)) wxMessageBox(W(T("Track saved", "Track bewaard")), _("Weather Routing"), wxOK);
  }
  bool AddTrack(RouteMapOverlay* r) {
    const Config c = r->GetConfiguration();
    auto track = std::make_unique<PlugIn_Track>();
    track->m_NameString = RouteName(r);
    track->m_StartString = W(FromName(c));
    track->m_EndString = c.End;
    track->m_GUID = GetNewGUID();
    for (const Pt& p : Points(r)) {
      auto* w = new PlugIn_Waypoint(p.lat, p.lon, "circle", "");
      w->m_CreateTime = p.t;
      track->pWaypointList->Append(w);
    }
    AddPlugInTrack(track.get());
    track->pWaypointList->DeleteContents(true);
    track->pWaypointList->Clear();
    RequestRefresh(wr.GetParent());
    return true;
  }
  void ShareGpx(RouteMapOverlay* r) {
    if (!Of(r)) return;
    const Config c = r->GetConfiguration();
    QString g = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"OpenCPN\""
                " xmlns=\"http://www.topografix.com/GPX/1/1\">\n <rte>\n  <name>" +
                Q(RouteName(r)).toHtmlEscaped() + "</name>\n";
    const std::vector<Pt> pts = Points(r);
    for (size_t i = 0; i < pts.size(); i++)
      g += QString("  <rtept lat=\"%1\" lon=\"%2\"><time>%3</time><name>%4</name></rtept>\n")
               .arg(pts[i].lat, 0, 'f', 6).arg(pts[i].lon, 0, 'f', 6)
               .arg(QDateTime::fromSecsSinceEpoch(Epoch(pts[i].t), QTimeZone::utc()).toString(Qt::ISODate))
               .arg((i == 0 ? FromName(c) : i + 1 == pts.size() ? Q(c.End) : QString("%1").arg(i, 3, 10, QChar('0'))).toHtmlEscaped());
    g += " </rte>\n</gpx>\n";
    QString name = FromName(c) + " - " + Q(c.End);
    for (QChar& x : name)
      if (QString("/\\:*?\"<>|").contains(x)) x = '_';
    QFile f(QDir::tempPath() + "/" + name.left(80) + ".gpx");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(g.toUtf8());
    f.close();
    ocpnios_ShareFile(f.fileName().toUtf8().constData());
  }

  // ---- the plugin's other windows: filter, positions at the cursor, report, statistics,
  // table, the look of the lines, a polar and the information. The same data, on pages.
  static Row Info(const QString& t, const QString& v) {
    Row r;
    r.title = t;
    r.value = v.isEmpty() ? QString("---") : v;
    return r;
  }
  static Row Note(const QString& t) {
    Row r;
    r.kind = wrform::kNote;
    r.title = t;
    return r;
  }
  static QString Deg(double v) { return std::isfinite(v) ? Num(positive_degrees(v), 0) + QString::fromUtf8("°") : QString("---"); }
  static QString Side(double a) {  // an angle to the wind, positive with the wind over port
    if (!std::isfinite(a)) return "---";
    return Num(std::fabs(a), 0) + QString::fromUtf8("° ") + (a > 0 ? Q(ocpnios_TrC("wr side", "P", "BB")) : Q(ocpnios_TrC("wr side", "S", "SB")));
  }
  static QString Comfort(double level) {  // RouteMapOverlay::sailingConditionText
    const int l = int(level);
    return l == 1 ? T("Good", "Goed") : l == 2 ? T("Bumpy", "Onrustig") : l == 3 ? T("Difficult", "Zwaar") : QString("---");
  }
  static QString Source(DataMask m) {
    QStringList s;
    const QString wind = T("wind", "wind"), cur = T("current", "stroom"), cl = T("climatology", "klimatologie"), gone = T("GRIB extended", "GRIB verlengd");
    if (m & DataMask::GRIB_WIND) s << "GRIB " + wind;
    if (m & DataMask::CLIMATOLOGY_WIND) s << cl + " " + wind;
    if (m & DataMask::DATA_DEFICIENT_WIND) s << gone + " " + wind;
    if (m & DataMask::GRIB_CURRENT) s << "GRIB " + cur;
    if (m & DataMask::CLIMATOLOGY_CURRENT) s << cl + " " + cur;
    if (m & DataMask::DATA_DEFICIENT_CURRENT) s << gone + " " + cur;
    return s.join(", ");
  }
  static QString PolarOf(const Config& c, int i) {
    return i >= 0 && i < int(c.boat.Polars.size()) ? Q(wxFileName(c.boat.Polars[i].FileName).GetName()).replace('_', ' ') : QString();
  }

  // The place tapped on the chart: the isochrones there, or the route's point nearest to it.
  void CursorPage(bool onRoute) {
    Page p;
    p.title = onRoute ? T("Route Position", "Routepositie") : T("Cursor Position", "Cursorpositie");
    p.live = true;
    p.build = [this, onRoute] {
      RouteMapOverlay* r = wr.FirstCurrentRouteMap();
      Section s;
      if (!r || !Of(r)) {
        s.rows = {Note(T("Choose a routing under Routings", "Kies een routering onder Routeringen"))};
        return std::vector<Section>{s};
      }
      const Config c = r->GetConfiguration();
      s.head = Name(c);
      s.foot = T("Tap the chart to choose a place.", "Tik op de kaart om een plaats te kiezen.");
      if (!onRoute) {
        const Position* at = r->GetLastCursorPosition();
        if (!at) {
          s.rows = {Note(T("Outside the computed area", "Buiten het berekende gebied"))};
          return std::vector<Section>{s};
        }
        s.rows = {Info(T("Time", "Tijd"), When(r->GetLastCursorTime())), Info(T("Position", "Positie"), LatLon(at->lat, heading_resolve(at->lon))),
                  Info(T("Polar", "Polair"), PolarOf(c, at->polar)), Info(T("Sail Changes", "Zeilwissels"), Num(at->SailChanges(), 0)),
                  Info(T("Tacks", "Overstag"), Num(at->tacks, 0)), Info(T("Gybes", "Gijpen"), Num(at->jibes, 0)),
                  Info(T("Sail Plan Changes", "Zeilplanwissels"), Num(at->sail_plan_changes, 0)), Info(T("Weather Data", "Weergegevens"), Source(at->data_mask))};
        return std::vector<Section>{s};
      }
      PlotData d;
      Position* at = r->Finished() ? r->getClosestRoutePositionFromCursor(wr.m_weather_routing_pi.m_cursor_lat, wr.m_weather_routing_pi.m_cursor_lon, d) : nullptr;
      if (!at && !d.time.IsValid()) {
        s.rows = {Note(T("No route near this place", "Geen route bij deze plaats"))};
        return std::vector<Section>{s};
      }
      Section more = PointRows(d, c, at);
      s.rows = {Info(T("Time", "Tijd"), When(d.time)), Info(T("Under Way", "Onderweg"), Span((d.time - r->StartTime()).GetSeconds().ToDouble())),
                Info(T("Position", "Positie"), LatLon(d.lat, heading_resolve(d.lon)))};
      return std::vector<Section>{s, more};
    };
    Push(p);
  }
  // Everything the plugin has for one point of a route; what a GRIB does not hold is left out.
  Section PointRows(const PlotData& d, const Config& c, const Position* at = nullptr) {
    Section s;
    auto add = [&s](bool have, const QString& t, const QString& v) { if (have) s.rows.push_back(Info(t, v)); };
    auto ok = [](double v) { return std::isfinite(v); };
    const double twa = heading_resolve(d.ctw - d.twdOverWater);
    const double aws = Polar::VelocityApparentWind(d.stw, twa, d.twsOverWater), awa = Polar::DirectionApparentWind(aws, d.stw, twa, d.twsOverWater);
    add(d.polar >= 0, T("Polar", "Polair"), PolarOf(c, d.polar));
    add(d.data_mask & DataMask::MOTOR_USED, T("Engine", "Motor"), T("On", "Aan"));
    add(ok(d.stw), "STW", Speed(d.stw));
    add(ok(d.sog), "SOG", Speed(d.sog));
    add(ok(d.ctw), "CTW", Deg(d.ctw));
    add(ok(d.cog), "COG", Deg(d.cog));
    add(ok(d.hdg), "HDG", Deg(d.hdg));
    add(ok(d.twsOverWater), "TWS", Speed(d.twsOverWater));
    add(ok(d.twdOverWater), "TWD", Deg(d.twdOverWater));
    add(ok(twa), "TWA", Side(twa));
    add(ok(aws), "AWS", Speed(aws));
    add(ok(awa), "AWA", Side(awa));
    add(ok(d.VW_GUST) && d.VW_GUST > 0, T("Gusts", "Windstoten"), Speed(d.VW_GUST));
    add(ok(d.currentSpeed) && d.currentSpeed > 0, T("Current", "Stroom"), Speed(d.currentSpeed) + "  " + Deg(d.currentDir));
    add(ok(d.currentSpeed) && d.currentSpeed > 0, T("Current, to the Course", "Stroom, t.o.v. de koers"), Deg(d.currentDir - d.cog));
    add(ok(d.WVHT) && d.WVHT > 0, T("Waves", "Golven"), Num(d.WVHT, 1) + " m");
    add(ok(d.WVDIR) && d.WVDIR >= 0, T("Waves from", "Golven uit"), Deg(d.WVDIR));
    add(ok(d.WVREL), T("Waves, to the Boat", "Golven, t.o.v. de boot"), Deg(d.WVREL));
    add(ok(d.WVPER) && d.WVPER > 0, T("Wave Period", "Golfperiode"), Num(d.WVPER, 1) + " s");
    auto temp = [](double v) { return Num(toUsrTemp_Plugin(v > 150 ? v - 273.15 : v), 1) + " " + Q(getUsrTempUnit_Plugin()); };
    add(ok(d.air_temp), T("Air Temperature", "Luchttemperatuur"), temp(d.air_temp));
    add(ok(d.sea_surface_temp), T("Sea Temperature", "Zeetemperatuur"), temp(d.sea_surface_temp));
    add(ok(d.air_pressure), T("Air Pressure", "Luchtdruk"), Num(d.air_pressure > 2000 ? d.air_pressure / 100 : d.air_pressure, 0) + " hPa");
    add(ok(d.relative_humidity), T("Humidity", "Luchtvochtigheid"), Num(d.relative_humidity, 0) + " %");
    add(ok(d.cloud_cover), T("Clouds", "Bewolking"), Num(d.cloud_cover, 0) + " %");
    add(ok(d.rain_mm_per_hour), T("Rain", "Regen"), Num(d.rain_mm_per_hour, 1) + " mm/h");
    add(ok(d.cape), "CAPE", Num(d.cape, 0) + " J/kg");
    add(ok(d.reflectivity), T("Reflectivity", "Reflectiviteit"), Num(d.reflectivity, 1) + " dBZ");
    add(true, T("Tacks / Gybes", "Overstag / gijpen"), Num(d.tacks, 0) + " / " + Num(d.jibes, 0));
    if (at) add(true, T("Sail Changes", "Zeilwissels"), Num(at->SailChanges(), 0));
    add(true, T("Daylight", "Daglicht"), SunCalculator::GetInstance().GetDayLightStatus(d.lat, heading_resolve(d.lon), d.time) == DayLightStatus::Day ? T("Day", "Dag") : T("Night", "Nacht"));
    add(true, T("Weather Data", "Weergegevens"), Source(d.data_mask));
    return s;
  }
  // The plugin's weather table: every point, and all of one behind it.
  void TablePage(RouteMapOverlay* r) {
    Page p;
    p.title = T("Weather Table", "Weertabel");
    p.build = [this, r] {
      Section s;
      if (!Of(r)) return std::vector<Section>{s};
      const Config c = r->GetConfiguration();
      s.head = Name(c);
      // The point at the time of the GRIB panel has a check mark.
      const wxDateTime grib = wr.m_ConfigurationDialog.m_GribTimelineTime;
      const std::list<PlotData>& plot = r->GetPlotData(false);
      double far = 0;
      int i = 0;
      const PlotData* last = nullptr;
      for (auto it = plot.begin(); it != plot.end(); ++it, ++i) {
        const PlotData& d = *it;
        if (last) far += DistGreatCircle_Plugin(last->lat, last->lon, d.lat, d.lon);
        auto next = std::next(it);
        Row x;
        x.kind = wrform::kTwoLine;
        x.title = QString::number(i + 1) + QString::fromUtf8("  ·  ") + When(d.time) + QString::fromUtf8("  ·  ") + Dist(far);
        x.sub = QString("COG %1  SOG %2  TWS %3  TWA %4").arg(Deg(d.cog), Speed(d.sog), Speed(d.twsOverWater, 0), Side(heading_resolve(d.ctw - d.twdOverWater)));
        x.check = grib.IsValid() && d.time <= grib && next != plot.end() && next->time > grib;
        const PlotData copy = d;
        const double gone = far;
        const QString way = Span((d.time - r->StartTime()).GetSeconds().ToDouble());
        x.tap = [this, copy, c, gone, way] {
          Page q;
          q.title = When(copy.time);
          q.build = [this, copy, c, gone, way] {
            Section a;
            a.rows = {Info(T("Position", "Positie"), LatLon(copy.lat, heading_resolve(copy.lon))), Info(T("Under Way", "Onderweg"), way),
                      Info(T("Distance", "Afstand"), Dist(gone))};
            return std::vector<Section>{a, PointRows(copy, c)};
          };
          Push(q);
        };
        s.rows.push_back(x);
        last = &d;
      }
      if (s.rows.empty()) s.rows = {Note(T("Not computed", "Niet berekend"))};
      return std::vector<Section>{s};
    };
    Push(p);
  }

  void StatisticsPage() {
    Page p;
    p.title = Q(ocpnios_TrC("wr", "Statistics", "Statistieken"));
    p.live = true;
    p.build = [this] {
      RouteMapOverlay* r = wr.FirstCurrentRouteMap();
      int iso = 0, routes = 0, inv = 0, skip = 0, pos = 0;
      if (r && Of(r)) r->GetStatistics(iso, routes, inv, skip, pos);
      Section s;
      if (r && Of(r)) s.head = Name(r->GetConfiguration());
      s.rows = {Info(T("State", "Status"), !r ? T("No routing", "Geen routering") : r->Running() ? T("Computing", "Berekenen") : T("Stopped", "Gestopt")),
                Info(T("Computing Time", "Rekentijd"), Q(wr.m_RunTime.Format())),
                Info(T("Isochrones", "Isochronen"), Num(iso, 0)), Info(T("Routes", "Routes"), Num(routes, 0)),
                Info(T("Inverted Routes", "Omgekeerde routes"), Num(inv, 0)), Info(T("Skipped Positions", "Overgeslagen posities"), Num(skip, 0)),
                Info(T("Positions", "Posities"), Num(pos, 0))};
      return std::vector<Section>{s};
    };
    Push(p);
  }

  // The plugin's report: the routing, and per route the departures compared.
  void ReportPage() {
    Page p;
    p.title = T("Report", "Rapport");
    p.build = [this] {
      std::vector<Section> out;
      auto I = [](RouteMapOverlay* r, RouteMapOverlay::RouteInfoType t) { return r->RouteInfo(t); };
      RouteMapOverlay* r = wr.FirstCurrentRouteMap();
      if (r && Of(r) && r->ReachedDestination()) {
        const Config c = r->GetConfiguration();
        Section s;
        s.head = Name(c);
        const double gc = DistGreatCircle_Plugin(c.StartLat, c.StartLon, c.EndLat, c.EndLon), way = I(r, RouteMapOverlay::DISTANCE);
        const double stw = I(r, RouteMapOverlay::AVGSPEED), sog = I(r, RouteMapOverlay::AVGSPEEDGROUND), ps = I(r, RouteMapOverlay::PORT_STARBOARD);
        s.rows = {Info(T("Boat", "Boot"), BoatName(c.boatFileName)), Info(T("Departure", "Vertrek"), When(r->StartTime())),
                  Info(T("Arrival", "Aankomst"), When(r->EndTime())), Info(T("Duration", "Duur"), Span((r->EndTime() - r->StartTime()).GetSeconds().ToDouble())),
                  Info(T("Distance", "Afstand"), Dist(way)),
                  Info(T("Longer than the Great Circle", "Langer dan de grootcirkel"), Dist(way - gc) + QString("  (%1 %)").arg(Num((way / gc - 1) * 100, 1))),
                  Info(T("Average STW", "Gemiddelde STW"), Speed(stw)), Info(T("Average SOG", "Gemiddelde SOG"), Speed(sog)),
                  Info(T("Wind, average", "Wind, gemiddeld"), Speed(I(r, RouteMapOverlay::AVGWIND))), Info(T("Wind, highest", "Wind, hoogste"), Speed(I(r, RouteMapOverlay::MAXWIND))),
                  Info(T("Waves, average", "Golven, gemiddeld"), std::isfinite(I(r, RouteMapOverlay::AVGSWELL)) ? Num(I(r, RouteMapOverlay::AVGSWELL), 1) + " m" : QString()),
                  Info(T("TWA below 90°", "TWA onder 90°"), Num(I(r, RouteMapOverlay::PERCENTAGE_UPWIND), 1) + " %"),
                  Info(T("Port / Starboard", "Bakboord / stuurboord"), Num(ps, 0) + " / " + Num(100 - ps, 0) + " %"),
                  Info(T("Tacks / Gybes", "Overstag / gijpen"), Num(I(r, RouteMapOverlay::TACKS), 0) + " / " + Num(I(r, RouteMapOverlay::JIBES), 0)),
                  Info(T("Comfort", "Comfort"), Comfort(I(r, RouteMapOverlay::COMFORT)))};
        if (std::fabs(1 - sog / stw) > .03)
          s.rows.push_back(Info(T("Faster or slower by the Current", "Sneller of trager door stroom"), (sog > stw ? "+" : "") + Num((sog / stw - 1) * 100, 1) + " %"));
        out.push_back(s);
      } else {
        Section s;
        s.rows = {Note(r ? T("Destination not reached", "Bestemming niet bereikt") : T("Choose a routing under Routings", "Kies een routering onder Routeringen"))};
        out.push_back(s);
      }
      std::map<QString, std::vector<RouteMapOverlay*>> groups;
      for (WeatherRoute* w : wr.m_WeatherRoutes)
        if (w->routemapoverlay->ReachedDestination()) groups[Name(w->routemapoverlay->GetConfiguration())].push_back(w->routemapoverlay);
      for (auto& [name, list] : groups) {
        std::sort(list.begin(), list.end(), [](RouteMapOverlay* a, RouteMapOverlay* b) { return a->StartTime() < b->StartTime(); });
        auto took = [](RouteMapOverlay* x) { return (x->EndTime() - x->StartTime()).GetSeconds().ToDouble(); };
        RouteMapOverlay* fast = *std::min_element(list.begin(), list.end(), [&](auto* a, auto* b) { return took(a) < took(b); });
        RouteMapOverlay* calm = *std::min_element(list.begin(), list.end(), [&](auto* a, auto* b) { return I(a, RouteMapOverlay::COMFORT) < I(b, RouteMapOverlay::COMFORT); });
        // Departures one after the other with the wind mostly from behind, as periods.
        QStringList down, safe;
        int months[12] = {0}, safes = 0;
        bool cyclones = true;
        for (size_t i = 0; i < list.size(); i++) {
          if (I(list[i], RouteMapOverlay::PERCENTAGE_UPWIND) <= 50) {
            size_t k = i;
            while (k + 1 < list.size() && I(list[k + 1], RouteMapOverlay::PERCENTAGE_UPWIND) <= 50) k++;
            down << (k == i ? When(list[i]->StartTime()) : When(list[i]->StartTime()) + QString::fromUtf8(" – ") + When(list[k]->StartTime()));
            i = k;
          }
        }
        for (RouteMapOverlay* x : list) {
          const int n = x->Cyclones(months);
          if (n < 0) cyclones = false;
          if (n == 0) safe << When(x->StartTime()), safes++;
        }
        QStringList in;
        for (int m = 0; m < 12; m++)
          if (months[m]) in << QLocale(Q(wxGetLocale() ? wxGetLocale()->GetCanonicalName() : wxString("en"))).standaloneMonthName(m + 1, QLocale::ShortFormat);
        Section s;
        s.head = name + QString(" (%1)").arg(list.size());
        s.rows = {Info(T("Fastest", "Snelste"), When(fast->StartTime()) + QString::fromUtf8("  ·  ") + Span(took(fast))),
                  Info(T("Its average STW", "Gemiddelde STW daarvan"), Speed(I(fast, RouteMapOverlay::AVGSPEED))),
                  Info(T("Mostly downwind", "Vooral voor de wind"), down.isEmpty() ? T("None", "Geen") : down.join("\n")),
                  Info(T("Best Comfort", "Beste comfort"), When(calm->StartTime()) + QString::fromUtf8("  ·  ") + Comfort(I(calm, RouteMapOverlay::COMFORT))),
                  Info(T("Cyclones", "Cyclonen"), !cyclones ? T("No climatology", "Geen klimatologie") : in.isEmpty() ? T("None", "Geen") : in.join(", "))};
        if (cyclones)
          s.rows.push_back(Info(T("Safe from Cyclones", "Veilig voor cyclonen"), safes == int(list.size()) ? T("All departures", "Alle vertrektijden") : safe.isEmpty() ? T("None", "Geen") : safe.join(", ")));
        // Long values under their title over more lines.
        for (Row& x : s.rows)
          if (x.value.size() > 34 || x.value.contains('\n')) x.kind = wrform::kTwoLine, x.sub = x.value;
        out.push_back(s);
      }
      return out;
    };
    Push(p);
  }

  // ---- filter, order and what a line of the list shows
  struct Extra {
    const char *key, *en, *nl;
    wxString WeatherRoute::*value;
    int unit;  // 1 speed, 2 m, 3 %
  };
  static const std::vector<Extra>& ExtraFields() {
    static const std::vector<Extra> f = {
        {"Time", N_T("Duration", "Duur"), &WeatherRoute::Time, 0}, {"Distance", N_T("Distance", "Afstand"), &WeatherRoute::Distance, 0},
        {"AvgSpeed", N_T("Average STW", "Gemiddelde STW"), &WeatherRoute::AvgSpeed, 1}, {"MaxSpeed", N_T("Highest STW", "Hoogste STW"), &WeatherRoute::MaxSpeed, 1},
        {"AvgSpeedGround", N_T("Average SOG", "Gemiddelde SOG"), &WeatherRoute::AvgSpeedGround, 1}, {"MaxSpeedGround", N_T("Highest SOG", "Hoogste SOG"), &WeatherRoute::MaxSpeedGround, 1},
        {"AvgWind", N_T("Wind, average", "Wind, gemiddeld"), &WeatherRoute::AvgWind, 1}, {"MaxWind", N_T("Wind, highest", "Wind, hoogste"), &WeatherRoute::MaxWind, 1},
        {"MaxWindGust", N_T("Gusts, highest", "Windstoten, hoogste"), &WeatherRoute::MaxWindGust, 1},
        {"AvgCurrent", N_T("Current, average", "Stroom, gemiddeld"), &WeatherRoute::AvgCurrent, 1}, {"MaxCurrent", N_T("Current, highest", "Stroom, hoogste"), &WeatherRoute::MaxCurrent, 1},
        {"AvgSwell", N_T("Waves, average", "Golven, gemiddeld"), &WeatherRoute::AvgSwell, 2}, {"MaxSwell", N_T("Waves, highest", "Golven, hoogste"), &WeatherRoute::MaxSwell, 2},
        {"UpwindPercentage", N_T("TWA below 90°", "TWA onder 90°"), &WeatherRoute::UpwindPercentage, 0}, {"PortStarboard", N_T("Port / Starboard", "Bakboord / stuurboord"), &WeatherRoute::PortStarboard, 0},
        {"Tacks", N_T("Tacks", "Overstag"), &WeatherRoute::Tacks, 0}, {"Jibes", N_T("Gybes", "Gijpen"), &WeatherRoute::Jibes, 0},
        {"SailPlanChanges", N_T("Sail Changes", "Zeilwissels"), &WeatherRoute::SailPlanChanges, 0}, {"Comfort", N_T("Comfort", "Comfort"), &WeatherRoute::Comfort, 0}};
    return f;
  }
  QString listed;     // keys of the extra fields, ",Time,Distance,"
  int order = 0;      // 0 as added, 1 departure, 2 arrival, 3 duration, 4 distance
  QString Extras(WeatherRoute* w) const {
    QStringList s;
    for (const Extra& e : ExtraFields()) {
      const QString v = Q(w->*e.value).trimmed();
      if (!listed.contains(QString(",%1,").arg(e.key)) || v.isEmpty()) continue;
      s << T(e.en, e.nl) + " " + v + (e.unit == 1 ? " " + Q(getUsrSpeedUnit_Plugin()) : e.unit == 2 ? QString(" m") : QString());
    }
    return s.join(QString::fromUtf8("  ·  "));
  }
  bool Filtering() const {
    for (const wxString& f : wr.m_FilterRoutesDialog.m_Filters)
      if (!f.empty()) return true;
    return false;
  }
  std::vector<WeatherRoute*> Listed() const {
    std::vector<WeatherRoute*> v;
    for (WeatherRoute* w : wr.m_WeatherRoutes)
      if (!w->Filtered || !Filtering()) v.push_back(w);
    auto by = [this](WeatherRoute* w) -> double {
      RouteMapOverlay* r = w->routemapoverlay;
      if (order == 1) return double(Epoch(r->GetConfiguration().StartTime));
      if (!r->ReachedDestination()) return 1e30;  // what is not computed at the end
      return order == 2 ? double(Epoch(r->EndTime())) : order == 3 ? (r->EndTime() - r->StartTime()).GetSeconds().ToDouble() : r->RouteInfo(RouteMapOverlay::DISTANCE);
    };
    if (order) std::stable_sort(v.begin(), v.end(), [&](WeatherRoute* a, WeatherRoute* b) { return by(a) < by(b); });
    return v;
  }
  void ListSettings(bool save) {
    wxFileConfig* c = Conf();
    if (!c) return;
    if (save) {
      c->Write("ListFields", W(listed));
      c->Write("ListOrder", long(order));
      c->Flush();
      return;
    }
    wxString s;
    long l = 0;
    if (c->Read("ListFields", &s)) listed = Q(s);
    if (c->Read("ListOrder", &l)) order = int(std::clamp<long>(l, 0, 4));
  }
  void FilterPage() {
    Page p;
    p.title = T("Filter and Order", "Filter en volgorde");
    p.build = [this] {
      FilterRoutesDialog& d = wr.m_FilterRoutesDialog;
      const QString names[] = {T("From", "Van"), T("Departure", "Vertrek"), T("To", "Naar"), T("Boat", "Boot"), T("State", "Status")};
      Section s;
      s.head = T("Show only", "Toon alleen");
      for (int i = 0; i < FilterRoutesDialog::NUM_FILTERS; i++) {
        Row r;
        r.kind = wrform::kNav;
        r.title = names[i];
        r.value = d.m_Filters[i].empty() ? Q(ocpnios_TrC("wr", "All", "Alle")) : FilterName(i, Q(d.m_Filters[i]));
        const QString n = names[i];
        r.tap = [this, i, n] { FilterText(i, n); };
        s.rows.push_back(r);
      }
      Row z;
      z.kind = wrform::kAction;
      z.title = T("Clear Filter", "Wis filter");
      z.enabled = Filtering();
      z.tap = [this] {
        wxCommandEvent ev;
        wr.m_FilterRoutesDialog.OnResetAll(ev);
        Show();
      };
      s.rows.push_back(z);
      s.foot = QString("%1 / %2").arg(Listed().size()).arg(wr.m_WeatherRoutes.size()) + " " + T("routings shown", "routeringen getoond");
      Section o;
      o.head = T("Order", "Volgorde");
      const QString orders[] = {T("As added", "Zoals toegevoegd"), T("Departure", "Vertrek"), T("Arrival", "Aankomst"), T("Duration", "Duur"), T("Distance", "Afstand")};
      for (int i = 0; i < 5; i++) {
        Row r;
        r.title = orders[i];
        r.check = order == i;
        r.tap = [this, i] {
          order = i;
          ListSettings(true);
          Show();
        };
        o.rows.push_back(r);
      }
      Section f;
      f.head = T("Also in the List", "Ook in de lijst");
      for (const Extra& e : ExtraFields()) {
        Row r;
        r.kind = wrform::kSwitch;
        r.title = T(e.en, e.nl);
        const QString k = QString(",%1,").arg(e.key);
        r.on = listed.contains(k);
        r.toggled = [this, k](bool on) {
          if (on)
            listed = listed.isEmpty() ? k : listed + k.mid(1);
          else
            listed.replace(k, ",");
          ListSettings(true);
        };
        f.rows.push_back(r);
      }
      return std::vector<Section>{s, o, f};
    };
    Push(p);
  }
  // A boat in the filter is the end of its path, "/Boat.xml": shown by its name.
  static QString FilterName(int i, const QString& v) {
    return i == FilterRoutesDialog::BOATFILENAME && v.startsWith('/') ? QFileInfo(v).completeBaseName() : v;
  }
  // One filter: a text, or one of the values there are.
  void FilterText(int i, const QString& name) {
    Page p;
    p.title = name;
    p.search = T("Contains", "Bevat");
    p.right = Page::kChoice;
    p.build = [this, i] {
      FilterRoutesDialog& d = wr.m_FilterRoutesDialog;
      std::set<QString> all;
      for (WeatherRoute* w : wr.m_WeatherRoutes) all.insert(Q(i == 0 ? w->Start : i == 1 ? w->StartTime : i == 2 ? w->End : i == 3 ? "/" + wxFileName(w->BoatFilename).GetFullName() : w->State));
      const QString q = find->text().trimmed();
      auto take = [this, i, &d](const QString& v) {
        d.m_Filters[i] = W(v);
        d.ApplyFilters();
        Back();
      };
      Section s;
      Row a;
      a.title = Q(ocpnios_TrC("wr", "All", "Alle"));
      a.check = d.m_Filters[i].empty();
      a.tap = [take] { take(QString()); };
      s.rows.push_back(a);
      if (!q.isEmpty()) {
        Row b;
        b.kind = wrform::kAction;
        b.title = T("Contains", "Bevat") + QString::fromUtf8(" “") + q + QString::fromUtf8("”");
        b.tap = [take, q] { take(q); };
        s.rows.push_back(b);
      }
      for (const QString& v : all) {
        if (v.isEmpty() || !FilterName(i, v).contains(q, Qt::CaseInsensitive)) continue;
        Row r;
        r.title = FilterName(i, v);
        r.check = Q(d.m_Filters[i]) == v;
        r.tap = [take, v] { take(v); };
        s.rows.push_back(r);
      }
      return std::vector<Section>{s};
    };
    Push(p);
  }

  // ---- the lines on the chart: widths, colours; and the threads
  void LineRows(std::vector<Section>& out) {
    SettingsDialog& d = wr.m_SettingsDialog;
    Section s;
    s.head = T("Lines", "Lijnen");
    const std::tuple<QString, wxSpinCtrl*, int> widths[] = {{T("Route", "Route"), d.m_sRouteThickness, 10},
                                                            {T("Isochrones", "Isochronen"), d.m_sIsoChronThickness, 10},
                                                            {T("Alternatives", "Alternatieven"), d.m_sAlternateRouteThickness, 10},
                                                            {T("Wind on the Route", "Wind op de route"), d.m_sWindBarbsOnRouteThickness, 6}};
    for (const auto& [name, spin, hi] : widths) {
      wxSpinCtrl* c = spin;
      s.rows.push_back(Slide(name, c->GetValue(), 0, hi, 1, "", [this, c](int v) {
        c->SetValue(v);
        wr.m_SettingsDialog.SaveSettings();
        wr.UpdateDisplaySettings();
      }));
    }
    const std::pair<QString, wxColourPickerCtrl*> colours[] = {{T("Colour to the Destination", "Kleur naar de bestemming"), d.m_cpDestinationRoute},
                                                               {T("Colour to the Cursor", "Kleur naar de cursor"), d.m_cpCursorRoute}};
    for (const auto& [name, pick] : colours) {
      Row r;
      r.kind = wrform::kNav;
      r.title = name;
      r.value = ColourName(pick->GetColour());
      wxColourPickerCtrl* c = pick;
      const QString n = name;
      r.tap = [this, n, c] { ColourPage(n, c); };
      s.rows.push_back(r);
    }
    s.foot = T("Width 0: not drawn.", "Dikte 0: niet getekend.");
    out.push_back(s);
    Section t;
    t.rows = {Slide(T("Computed at the same Time", "Tegelijk berekenen"), d.m_sConcurrentThreads->GetValue(), 1, 64, 1, "", [this](int v) {
      wr.m_SettingsDialog.m_sConcurrentThreads->SetValue(v);
      wr.m_SettingsDialog.SaveSettings();
    })};
    out.push_back(t);
  }
  static const std::vector<std::pair<QString, wxColour>>& Colours() {
    static const std::vector<std::pair<QString, wxColour>> c = {
        {Q(ocpnios_TrC("colour", "Magenta", "Magenta")), wxColour(255, 0, 255)}, {Q(ocpnios_TrC("colour", "Purple", "Paars")), wxColour(160, 32, 240)}, {Q(ocpnios_TrC("colour", "Blue", "Blauw")), wxColour(0, 0, 255)},
        {Q(ocpnios_TrC("colour", "Light Blue", "Lichtblauw")), wxColour(0, 170, 255)}, {Q(ocpnios_TrC("colour", "Green", "Groen")), wxColour(0, 170, 0)}, {Q(ocpnios_TrC("colour", "Yellow", "Geel")), wxColour(255, 255, 0)},
        {Q(ocpnios_TrC("colour", "Orange", "Oranje")), wxColour(255, 140, 0)}, {Q(ocpnios_TrC("colour", "Red", "Rood")), wxColour(255, 0, 0)}, {Q(ocpnios_TrC("colour", "White", "Wit")), wxColour(255, 255, 255)}, {Q(ocpnios_TrC("colour", "Black", "Zwart")), wxColour(0, 0, 0)}};
    return c;
  }
  static QString ColourName(const wxColour& c) {
    for (const auto& [n, v] : Colours())
      if (v.Red() == c.Red() && v.Green() == c.Green() && v.Blue() == c.Blue()) return n;
    return Q(c.GetAsString(wxC2S_HTML_SYNTAX));
  }
  void ColourPage(const QString& title, wxColourPickerCtrl* pick) {
    Page p;
    p.title = title;
    p.right = Page::kChoice;
    p.build = [this, pick] {
      Section s;
      for (const auto& [n, v] : Colours()) {
        Row r;
        r.title = n;
        r.symbol = "circle.fill";
        r.tint = QColor(v.Red(), v.Green(), v.Blue());
        r.check = ColourName(pick->GetColour()) == n;
        const wxColour c = v;
        r.tap = [this, pick, c] {
          pick->SetColour(c);
          wr.m_SettingsDialog.SaveSettings();
          wr.UpdateDisplaySettings();
          Back();
        };
        s.rows.push_back(r);
      }
      return std::vector<Section>{s};
    };
    Push(p);
  }

  // ---- one polar of a boat: its best angles, its speeds, its share and place
  // ---- a plot of the plugin on a page: its own window, lent to the page while that is open.
  // It keeps its handlers, so it draws and reads the finger as in the plugin's dialog.
  class Plot : public QWidget {
   public:
    // `reads`: the finger reads the plot; else it scrolls it (the table).
    Plot(wxWindow* w, std::function<void()> touched, bool reads = true)
        : m_w(w), m_q(w->GetHandle()), m_home(m_q->parentWidget()), m_reads(reads) {
      m_q->setParent(this);
      m_q->show();
      m_q->installEventFilter(this);
      auto again = std::move(touched);
      if (again)
        w->Bind(wxEVT_MOTION, [again](wxMouseEvent& e) {
          e.Skip();
          QTimer::singleShot(0, qApp, [again] { again(); });
        });
    }
    // Back before Qt deletes this with its children: the window is the plugin's.
    ~Plot() override {
      if (!m_q) return;
      m_q->removeEventFilter(this);
      m_q->hide();
      m_q->setParent(m_home);
    }
    void Redraw() {
      if (m_q) m_w->Refresh();
    }

   protected:
    // The plugin's window lays it out again, as with another colour scheme: the page's size stays.
    bool eventFilter(QObject* obj, QEvent* ev) override {
      if (obj == m_q && (ev->type() == QEvent::Resize || ev->type() == QEvent::Move) && m_q->geometry() != rect())
        QTimer::singleShot(0, this, [this] { if (m_q) m_q->setGeometry(rect()); });
      return false;
    }
    void resizeEvent(QResizeEvent*) override {
      if (m_q) m_q->setGeometry(rect());
      if (m_reads) setProperty("ocpnios_own_drag", rect());  // touch_ui.cpp
    }

   private:
    wxWindow* m_w;
    QPointer<QWidget> m_q, m_home;
    bool m_reads;
  };
  QPointer<Plot> polarPlot, crossPlot, graphPlot, speedTable;
  Row PlotRow(QPointer<Plot>& plot, wxWindow* w, std::function<void()> touched = {}) {
    if (!plot) {
      plot = new Plot(w, std::move(touched));
      plot->setParent(view);
    }
    plot->Redraw();
    Row r;
    r.kind = wrform::kWidget;
    r.widget = plot;
    // As high as wide, and on a wide or low window no more than what shows at once.
    r.height = std::clamp(std::min(view->width() - 32, area->viewport()->height() * 6 / 10), 220, 620);
    return r;
  }
  static QColor Shade(int i) {
    const wxColour c = ocpnios_WrNightShade(i);
    return QColor(c.Red(), c.Green(), c.Blue());
  }
  static Row Switch(const QString& t, bool on, bool enabled, std::function<void(bool)> f) {
    Row r;
    r.kind = wrform::kSwitch;
    r.title = t;
    r.on = on;
    r.enabled = enabled;
    r.toggled = std::move(f);
    return r;
  }
  static Row Act(const QString& t, const char* symbol, std::function<void()> f, bool enabled = true) {
    Row r;
    r.kind = wrform::kAction;
    r.title = t;
    r.symbol = symbol;
    r.enabled = enabled;
    r.tap = std::move(f);
    return r;
  }
  static Row Nav(const QString& t, const QString& v, std::function<void()> f) {
    Row r;
    r.kind = wrform::kNav;
    r.title = t;
    r.value = v;
    r.tap = std::move(f);
    return r;
  }
  // One of the choices of a control of the plugin, on a page of its own.
  void FromChoice(const QString& title, wxChoice* c, std::function<void()> chosen) {
    Page p;
    p.title = title;
    p.right = Page::kChoice;
    p.build = [this, c, chosen] {
      Section s;
      for (unsigned i = 0; i < c->GetCount(); i++) {
        Row r;
        r.kind = wrform::kTwoLine;
        r.title = Q(c->GetString(i));
        r.check = int(i) == c->GetSelection();
        r.tap = [this, c, chosen, i] {
          c->SetSelection(int(i));
          chosen();
          Back();
        };
        s.rows.push_back(r);
      }
      return std::vector<Section>{s};
    };
    Push(p);
  }
  // A number typed in: empty is NAN. Not a number: nothing changes.
  static void AskNumber(const QString& title, const QString& message, double v, std::function<void(double)> f) {
    ocpnios_AskText(title, message, std::isfinite(v) ? QLocale::system().toString(v, 'g', 5) : QString(), true, "OK",
                    Q(wxGetTranslation("Cancel", "opencpn")), [f](QString t) {
                      t = t.trimmed().replace(',', '.');
                      bool ok = t.isEmpty();
                      const double x = ok ? NAN : t.toDouble(&ok);
                      if (ok) f(x);
                    });
  }
  static void Say(const QString& t) { wxMessageBox(W(t), _("Weather Routing"), wxOK); }

  // ---- a boat's polars in the plugin's editor, which stays hidden
  BoatDialog& Ed() { return wr.m_BoatDialog; }
  bool LoadBoat(const wxString& file, int i) {
    BoatDialog& d = Ed();
    if (d.m_boatpath != file || boatChanged) d.LoadPolar(file);
    boatChanged = false;
    if (i >= int(d.m_Boat.Polars.size())) return false;
    if (d.ocpnios_polar != i) d.m_CursorValid = false;
    d.ocpnios_polar = i;
    return true;
  }
  bool boatChanged = true;  // the file is newer than what the editor holds
  // What was computed with this boat stays, and says that its polar is an old one now.
  std::set<RouteMapOverlay*> oldPolar;
  void BoatSaved(const wxString& file) {
    boatChanged = true;
    for (WeatherRoute* w : wr.m_WeatherRoutes) {
      RouteMapOverlay* r = w->routemapoverlay;
      if (BoatName(r->GetConfiguration().boatFileName) == BoatName(file) && (r->Finished() || Busy(r))) oldPolar.insert(r);
    }
  }

  int vmgWind = 12;
  QString CursorText() {
    BoatDialog& d = Ed();
    if (!d.m_CursorValid) return T("Touch the plot", "Raak de grafiek aan");
    // Beyond the last line the plugin guesses on from the two outer ones, to any number.
    const double tws = d.m_CursorWindSpeed > 0 && d.m_CursorWindSpeed <= 60 ? d.m_CursorWindSpeed : NAN;
    return QString("TWA %1  TWS %2 kn  STW %3 kn  VMG %4 kn")
        .arg(Deg(d.m_CursorWindAngle), std::isfinite(tws) ? Num(tws, 1) : QString("---"), Num(d.m_CursorBoatSpeed, 1), Num(d.m_CursorVMG, 1));
  }
  // How a plot is drawn: the plugin's controls for it, shared by the plot and the crossover chart.
  std::vector<Row> PlotLook(bool variable) {
    BoatDialog& d = Ed();
    Row type;
    type.kind = wrform::kSegment;
    type.cells = {T("Polar", "Polair"), T("Graph", "Grafiek")};
    type.sel = std::max(0, d.m_cPlotType->GetSelection());
    type.pick = [this](int v) {
      Ed().m_cPlotType->SetSelection(v);
      Ed().m_CursorValid = false;
      Show();
    };
    std::vector<Row> rows = {type};
    if (variable)
      rows.push_back(Nav(T("Wind in the Plot", "Wind in de grafiek"), Q(d.m_cPlotVariable->GetStringSelection()),
                         [this] { FromChoice(T("Wind in the Plot", "Wind in de grafiek"), Ed().m_cPlotVariable, [this] { Ed().m_CursorValid = false; }); }));
    rows.push_back(Switch(T("Both Tacks", "Beide boegen"), d.m_cbFullPlot->GetValue(), type.sel == 0, [this](bool on) {
      Ed().m_cbFullPlot->SetValue(on);
      Ed().m_CursorValid = false;
      Show();
    }));
    return rows;
  }
  // ---- one polar: the same window as the Polar plugin's (polar_ios.cpp, Xander 12 Dec 2026:
  // "hetzelfde doen als bij de polar plugin"): Diagram | Table, the wind speeds as chips, a
  // speed typed in its cell, View and File in the title bar. What only Weather Routing has
  // stays: best angles, angles and wind speeds to add or take out, a polar from measurements.
  struct PolarEdit {
    wxString file;
    int i = 0;
    bool table = false;
    bool dirty = false, apparent = true;
    double ws = NAN, wd = NAN, stw = NAN;
    std::vector<PolarMeasurement> measured;
  };
  using EditP = std::shared_ptr<PolarEdit>;
  Polar& Of(const EditP& e) { return Ed().m_Boat.Polars[e->i]; }
  // A wind speed or an angle: with a decimal only when it has one.
  static QString Plain(double v) { return QLocale::system().toString(std::round(v * 10) / 10, 'g', 5); }
  static QString Kn(double v) { return Plain(v) + " kn"; }
  static QString Degrees(double v) { return Plain(v) + QString::fromUtf8("°"); }

  QPointer<QWidget> chips;
  QString chipKey;
  Row ChipRow(const EditP& e) {
    if (!chips) {
      chips = ocpnios_PolarChipRow();
      chips->setParent(view);
      chipKey.clear();
    }
    const Polar& pl = Of(e);
    if (s_plotWind >= int(pl.wind_speeds.size())) s_plotWind = kAllWinds;
    std::vector<std::pair<int, QString>> items{{kAllWinds, Q(ocpnios_TrC("polar wind chip", "All", "Alle"))}};
    for (int k = 0; k < int(pl.wind_speeds.size()); k++) items.emplace_back(k, Kn(pl.wind_speeds[k].tws));
    items.emplace_back(kMaxWind, Q(ocpnios_TrC("polar wind chip", "Max", "Max")));
    QString key = QString::number(s_plotWind) + ":" + QString::number(ocpnios_UiLook());
    for (const auto& x : items) key += "," + x.second;
    if (key != chipKey) {
      chipKey = key;
      ocpnios_PolarSetChips(chips, items, s_plotWind, [this](int k) {
        s_plotWind = k;
        if (k >= 0 && table && speedTable && k < table->GetNumberCols()) table->MakeCellVisible(std::max(0, table->YToRow(0)), k);
        Show();
      });
    }
    Row r;
    r.kind = wrform::kWidget;
    r.widget = chips;
    r.height = 58;
    return r;
  }

  // The table: a wind speed in each column, an angle in each row. A speed of the polar itself in
  // the colour of the text; one the plugin fills in from those around it in grey.
  wxGrid* table = nullptr;
  std::function<void(int, int)> tableTap;
  Row TableRow(const EditP& e) {
    if (!table) {
      table = new wxGrid(&wr, wxID_ANY, wxPoint(0, 0), wxSize(10, 10));
      table->CreateGrid(1, 1);
      table->EnableEditing(false);
      table->DisableDragColSize();
      table->DisableDragRowSize();
      table->DisableOverlaySelection();
      table->SetCellHighlightPenWidth(0);
      table->SetCellHighlightROPenWidth(0);
      table->Bind(wxEVT_GRID_CELL_LEFT_CLICK, [](wxGridEvent&) {});
      table->Bind(wxEVT_GRID_CELL_LEFT_DCLICK, [](wxGridEvent&) {});
      table->Bind(wxEVT_GRID_LABEL_LEFT_CLICK, [](wxGridEvent&) {});
      ocpnios_PolarGridTaps(table, [this](int row, int col) { if (tableTap) tableTap(row, col); });
    }
    const Polar& pl = Of(e);
    const int rows = int(pl.degree_steps.size()), cols = int(pl.wind_speeds.size());
    table->BeginBatch();
    if (int d = rows - table->GetNumberRows()) d > 0 ? table->AppendRows(d) : table->DeleteRows(0, -d);
    if (int d = cols - table->GetNumberCols()) d > 0 ? table->AppendCols(d) : table->DeleteCols(0, -d);
    ocpnios_PolarGridColours(table, true);
    const int px = ocpnios_TextPx(15);
    wxFont f = table->GetFont();
    f.SetPixelSize(wxSize(0, px));
    table->SetDefaultCellFont(f);
    table->SetLabelFont(f.Bold());
    table->SetDefaultRowSize(px + 15, true);
    table->SetDefaultColSize(px * 3 + 6, true);
    table->SetRowLabelSize(px * 3 + 8);
    table->SetColLabelSize(px + 15);
    table->SetDefaultCellAlignment(wxALIGN_CENTRE, wxALIGN_CENTRE);
    const wrform::Look k;
    const wxColour own = table->GetDefaultCellTextColour(), filled(k.grey.red(), k.grey.green(), k.grey.blue());
    for (int c = 0; c < cols; c++) {
      const auto& w = pl.wind_speeds[c];
      table->SetColLabelValue(c, W(Plain(w.tws)));
      for (int r = 0; r < rows; r++) {
        if (!c) table->SetRowLabelValue(r, W(Degrees(pl.degree_steps[r])));
        const double o = r < int(w.orig_speeds.size()) ? w.orig_speeds[r] : NAN, a = r < int(w.speeds.size()) ? w.speeds[r] : NAN;
        table->SetCellValue(r, c, std::isfinite(o) ? W(Num(o, 1)) : std::isfinite(a) ? W(Num(a, 1)) : wxString());
        table->SetCellTextColour(r, c, std::isfinite(o) ? own : filled);
      }
    }
    table->EndBatch();
    tableTap = [this, e](int row, int col) { TableTapped(e, row, col); };
    if (!speedTable) {
      speedTable = new Plot(table, {}, false);
      speedTable->setParent(view);
    }
    Row r;
    r.kind = wrform::kWidget;
    r.widget = speedTable;
    // Scrolls in itself; a small one no higher than its rows.
    r.height = std::min((rows + 1) * (px + 15) + 28, std::clamp(area->viewport()->height() * 62 / 100, 220, 760));
    return r;
  }
  void Changed(const EditP& e) {
    e->dirty = true;
    Ed().m_CursorValid = false;
    Show();
  }
  void TableTapped(const EditP& e, int row, int col) {
    Polar& pl = Of(e);
    if (row < 0 && col < 0) return;
    if (row >= int(pl.degree_steps.size()) || col >= int(pl.wind_speeds.size())) return;
    if (row < 0 || col < 0) {  // the name of a column or a row: it can go
      const bool wind = row < 0;
      if ((wind ? pl.wind_speeds.size() : pl.degree_steps.size()) <= 2) return;
      ocpnios_ShowChoiceSheet(wind ? "TWS " + Kn(pl.wind_speeds[col].tws) : "TWA " + Degrees(pl.degree_steps[row]), QString(),
                              {wind ? T("Delete Wind Speed", "Verwijder windsnelheid") : T("Delete Angle", "Verwijder hoek")}, {true},
                              speedTable, Q(wxGetTranslation("Cancel", "opencpn")), [this, e, wind, row, col](int) {
                                if (wind) Of(e).RemoveWindSpeed(col);
                                else Of(e).RemoveDegreeStep(row);
                                if (wind) s_plotWind = kAllWinds;
                                Changed(e);
                              }, {true});
      return;
    }
    const double own = pl.wind_speeds[col].orig_speeds[row];
    // Two decimals to change; left as it is the polar keeps its full value.
    const QString old = std::isfinite(own) ? QLocale::system().toString(std::round(own * 100) / 100, 'g', 5) : QString();
    ocpnios_PolarAskCell(Degrees(pl.degree_steps[row]), Kn(pl.wind_speeds[col].tws), old, [this, e, row, col](double x) {
      Polar& now = Of(e);
      if (row >= int(now.degree_steps.size()) || col >= int(now.wind_speeds.size())) return;
      now.wind_speeds[col].orig_speeds[row] = x;  // NAN: filled in from the values around it
      now.UpdateSpeeds();
      Changed(e);
    });
  }
  std::weak_ptr<PolarEdit> openPolar;  // the one on the page
  // Returns the file it is in now.
  QString SavePolar(const EditP& e) {
    Polar& pl = Of(e);
    const QString from = Q(pl.FileName), to = Bundled(from) ? OwnName(from) : from;
    if (!pl.Save(W(to))) {
      Say(T("The polar could not be saved", "De polair is niet bewaard"));
      return from;
    }
    e->dirty = false;
    if (to != from) {
      Repoint(from, to);
      for (Page& p : pages)
        if (p.title == PolarName(from)) p.title = PolarName(to);
    }
    ocpnios_WrPolarApi().saved(to);
    return to;
  }
  void RevertPolar(const EditP& e) {
    e->dirty = false;
    boatChanged = true;
  }
  // Max: for each angle the highest speed at any wind speed of the polar.
  static void MaxCurve(wxDC& dc, Polar& pl, int variable, double scale, int cx, int cy, bool full) {
    dc.SetPen(wxPen(ocpnios_UiNight() ? wxColour(255, 255, 255) : ocpnios_UiLook() != kUiLight ? wxColour(255, 130, 120) : wxColour(200, 0, 0), 4));
    bool have = false;
    wxPoint last;
    for (double a = pl.degree_steps.front(); a <= pl.degree_steps.back(); a += 1) {
      double best = NAN, at = a;
      for (const auto& w : pl.wind_speeds) {
        const double v = variable < 2 ? pl.Speed(a, w.tws) : pl.SpeedAtApparentWindSpeed(a, w.tws);
        if (!std::isfinite(v) || (std::isfinite(best) && v <= best)) continue;
        best = v;
        const double tws = variable < 2 ? w.tws : Polar::VelocityTrueWind(w.tws, v, a);
        at = variable % 2 ? Polar::DirectionApparentWind(v, a, tws) : a;
      }
      const wxPoint p(int(cx + scale * best * std::sin(deg2rad(at))), int(cy - scale * best * std::cos(deg2rad(at))));
      if (have && std::isfinite(best)) {
        dc.DrawLine(last, p);
        if (full) dc.DrawLine(2 * cx - last.x, last.y, 2 * cx - p.x, p.y);
      }
      have = std::isfinite(best);
      last = p;
    }
  }
  void LookPage() {
    Page p;
    p.title = Q(ocpnios_TrC("polar", "View", "Weergave"));
    p.right = Page::kChoice;
    p.build = [this]() -> std::vector<Section> {
      Section s;
      s.rows = PlotLook(true);
      return {s};
    };
    Push(p);
  }
  void PolarPage(const wxString& file, int i, bool table_ = false) {
    if (!LoadBoat(file, i)) return;
    auto e = std::make_shared<PolarEdit>();
    e->file = file;
    e->i = i;
    e->table = table_;
    openPolar = e;
    s_plotWind = kAllWinds;
    if (auto* c = qobject_cast<QScrollArea*>(chips.data())) c->horizontalScrollBar()->setValue(0);
    Page p;
    p.title = QFileInfo(BoatPolars(file).value(i)).completeBaseName().replace('_', ' ');
    p.right = Page::kAct;
    p.act = Q(wxGetTranslation("Save", "opencpn"));
    p.can = [e] { return e->dirty; };
    p.actWhenCan = true;
    p.run = [this, e] {
      SavePolar(e);
      Show();
    };
    p.stays = [this, e] {
      if (!e->dirty) return false;
      ocpnios_ShowChoiceSheet(T("The polar has changed", "De polair is gewijzigd"), QString(),
                              {Q(wxGetTranslation("Save", "opencpn")), T("Discard Changes", "Wijzigingen weggooien")}, {false, true},
                              back, Q(wxGetTranslation("Cancel", "opencpn")), [this, e](int k) {
                                if (k == 0) SavePolar(e);
                                else RevertPolar(e);
                                Back();
                              }, {true, true});
      return true;
    };
    p.look = [this] { LookPage(); };
    p.file = [this, e](QPoint at) {
      const int n = int(Ed().m_Boat.Polars.size());
      auto move = [this, e](int which) {
        ChangeBoat(e->file, -1, QString(), -1, 0, which);
        BoatSaved(e->file);
        Back();
      };
      std::vector<Entry> a, b;
      if (e->dirty) a.push_back({Q(wxGetTranslation("Save", "opencpn")), "square.and.arrow.down", [this, e] { SavePolar(e), Show(); }});
      a.push_back({T("Share Polar", "Deel polair"), "square.and.arrow.up", [f = Of(e).FileName] { ocpnios_ShareFile(f.utf8_str().data()); }});
      // Its place among the boat's polars; a change in it is saved or dropped first.
      if (!e->dirty && e->i > 0) b.push_back({T("Move up", "Omhoog"), "arrow.up", [move, e] { move(e->i); }});
      if (!e->dirty && e->i + 1 < n) b.push_back({T("Move down", "Omlaag"), "arrow.down", [move, e] { move(e->i + 1); }});
      Menu({a, b}, at);
    };
    p.build = [this, e]() -> std::vector<Section> {
      if (!LoadBoat(e->file, e->i)) return {};
      BoatDialog& d = Ed();
      Polar& pl = Of(e);
      Section top;
      // The title has little room between the buttons on an iPhone: the whole name here.
      if (view->width() < 500) top.head = QFileInfo(Q(pl.FileName)).completeBaseName().replace('_', ' ');
      Row seg;
      seg.kind = wrform::kSegment;
      seg.cells = {T("Diagram", "Diagram"), T("Table", "Tabel")};
      seg.sel = e->table ? 1 : 0;
      seg.pick = [this, e](int v) {
        e->table = v == 1;
        Show(0);
      };
      // The lines of the graph are angles: no wind speed to choose there.
      const bool graph = d.m_cPlotType->GetSelection() == 1;
      top.rows = {seg};
      if (e->table || !graph) top.rows.push_back(ChipRow(e));
      if (e->table) {
        top.rows.push_back(TableRow(e));
        top.foot = T("Boat speed in kn. Tap a speed to change it, an angle or a wind speed to delete it. Grey: filled in from the values around it.",
                     "Bootsnelheid in kn. Tik op een snelheid om die te wijzigen, op een hoek of windsnelheid om die te verwijderen. Grijs: aangevuld uit de waarden eromheen.");
        Section m;
        m.rows = {Act(T("Add Angle", "Hoek toevoegen"), "plus.circle.fill", [this, e] { AddAngle(e); }),
                  Act(T("Add Wind Speed", "Windsnelheid toevoegen"), "plus.circle.fill", [this, e] { AddWind(e); }),
                  Nav(T("From Measurements", "Uit metingen"), e->measured.empty() ? QString() : QString::number(e->measured.size()),
                      [this, e] { MeasurePage(e); })};
        return {top, m};
      }
      const QString values = T("At the Finger", "Bij de vinger");
      top.rows.push_back(PlotRow(polarPlot, d.m_PlotWindow, [this, values] { view->SetSub(values, CursorText()); }));
      if (!graph) {
        Row c;
        c.kind = wrform::kTwoLine;
        c.title = values;
        c.sub = CursorText();
        top.rows.push_back(c);
      }
      top.foot = graph ? T("A line for each wind angle, against the wind speed at the top. Pink and light blue: the best angles.",
                           "Een lijn per windhoek, tegen de windsnelheid bovenaan. Roze en lichtblauw: de beste hoeken.")
                       : T("A line for each wind speed, from blue (light) to red (strong). Pink and light blue: the best angles.",
                           "Een lijn per windsnelheid, van blauw (zwak) naar rood (sterk). Roze en lichtblauw: de beste hoeken.");
      Section s;
      s.head = T("Best Angles upwind and downwind", "Beste hoeken aan en voor de wind");
      s.rows = {Slide("TWS", vmgWind, 1, 60, 1, " kn", [this](int v) { vmgWind = v, recount.start(400, this); })};
      const SailingVMG v = pl.GetVMGTrueWind(vmgWind);
      auto line = [&](const QString& t, int k) {
        const double w = v.values[k];
        const double sp = std::isfinite(w) ? pl.Speed(w, vmgWind) : NAN;
        Row r;
        r.kind = wrform::kTwoLine;
        r.title = t;
        r.sub = !std::isfinite(w) ? QString("---")
                                  : QString("TWA %1  AWA %2  STW %3  VMG %4")
                                        .arg(Deg(std::fabs(heading_resolve(w))),
                                             Deg(std::fabs(heading_resolve(Polar::DirectionApparentWind(sp, w, vmgWind)))), Num(sp, 1),
                                             Num(std::fabs(sp * std::cos(deg2rad(w))), 1));
        s.rows.push_back(r);
      };
      line(T("Upwind, Starboard Tack", "Aan de wind, over stuurboord"), SailingVMG::STARBOARD_UPWIND);
      line(T("Upwind, Port Tack", "Aan de wind, over bakboord"), SailingVMG::PORT_UPWIND);
      line(T("Downwind, Starboard Tack", "Voor de wind, over stuurboord"), SailingVMG::STARBOARD_DOWNWIND);
      line(T("Downwind, Port Tack", "Voor de wind, over bakboord"), SailingVMG::PORT_DOWNWIND);
      return {top, s};
    };
    Push(p);
  }
  void AddAngle(const EditP& e) {
    AskNumber(T("True Wind Angle", "Ware windhoek"), T("From 0 to 180°", "Van 0 tot 180°"), NAN, [this, e](double v) {
      Polar& x = Of(e);
      if (!(v >= 0 && v <= 180)) return;
      for (double have : x.degree_steps)
        if (std::fabs(have - v) < 0.05) return;
      x.AddDegreeStep(v);
      Changed(e);
    });
  }
  void AddWind(const EditP& e) {
    AskNumber(T("True Wind Speed", "Ware windsnelheid"), "kn", NAN, [this, e](double v) {
      Polar& x = Of(e);
      if (!(v >= 0 && v <= 180)) return;
      for (const auto& have : x.wind_speeds)
        if (std::fabs(have.tws - v) < 0.05) return;
      x.AddWindSpeed(v);
      s_plotWind = kAllWinds;
      Changed(e);
    });
  }

  // Which polar is the fastest at which wind.
  int crossAt = 0;
  void CrossPage(const wxString& file) {
    crossAt = 0;
    if (!Missing(file).empty()) return FixPage(file, T("Crossover Chart", "Crossover-kaart"));
    if (!LoadBoat(file, 0)) return;
    Ed().GenerateCrossOverChart();
    Page p;
    p.title = T("Crossover Chart", "Crossover-kaart");
    p.right = Page::kChoice;
    p.build = [this, file]() -> std::vector<Section> {
      if (!LoadBoat(file, crossAt)) return {};
      BoatDialog& d = Ed();
      Section plot;
      plot.rows = PlotLook(false);
      plot.rows.push_back(PlotRow(crossPlot, d.m_CrossOverChart));
      if (d.m_CrossOverGenerationThread) {
        plot.rows.push_back(Info(T("Computing", "Berekenen"), QString::number(d.m_gCrossOverChart->GetValue()) + " %"));
        recount.start(400, this);
      }
      plot.foot = T("Angle to the wind, and wind speed from 0 to 40 kn. Filled: this polar is the fastest. Dotted: where it can be used.",
                    "Hoek op de wind, en windsnelheid van 0 tot 40 kn. Gevuld: deze polair is de snelste. Stippellijn: waar hij te gebruiken is.");
      Section s;
      s.head = T("Polars", "Polairs");
      const QStringList polars = BoatPolars(file);
      // The plugin's colours, in its order (OnPaintCrossOverChart).
      const QColor colours[] = {Qt::red, QColor(0, 255, 0), Qt::blue, Qt::cyan, Qt::yellow, QColor(255, 0, 255)};
      for (int i = 0; i < polars.size(); i++) {
        Row r;
        r.title = QFileInfo(polars[i]).completeBaseName().replace('_', ' ');
        r.symbol = "square.fill";
        r.tint = ocpnios_UiNight() ? Shade(i % 6 % 4) : colours[i % 6];
        r.check = i == crossAt;
        r.tap = [this, i] {
          crossAt = i;
          Show();
        };
        s.rows.push_back(r);
      }
      Section o;
      const int i = crossAt;
      o.rows = {Slide(T("Sail Change only when faster by", "Pas zeilwissel bij sneller dan"),
                      int(std::lround(d.m_Boat.Polars[i].m_crossoverpercentage * 100)), 0, 100, 1, " %", [this, i](int x) {
                        Ed().m_Boat.Polars[i].m_crossoverpercentage = x / 100.0;
                        overlap.start(500, this);
                      })};
      return {plot, s, o};
    };
    p.left = [this, file] {
      if (overlap.isActive()) SaveOverlap();
    };
    Push(p);
  }
  QBasicTimer overlap;
  void SaveOverlap() {
    overlap.stop();
    BoatDialog& d = Ed();
    const wxString file = d.m_boatpath;
    for (int i = 0; i < int(d.m_Boat.Polars.size()); i++)
      ChangeBoat(file, -1, QString(), i, int(std::lround(d.m_Boat.Polars[i].m_crossoverpercentage * 100)));
    wr.UpdateBoatFilename(file);
    d.GenerateCrossOverChart();
    Show();
  }

  void MeasurePage(const EditP& e) {
    Page p;
    p.title = T("From Measurements", "Uit metingen");
    p.right = Page::kChoice;
    p.build = [this, e]() -> std::vector<Section> {
      Section n;
      n.head = T("New Measurement", "Nieuwe meting");
      Row kind;
      kind.kind = wrform::kSegment;
      kind.cells = {T("Apparent Wind", "Schijnbare wind"), T("True Wind", "Ware wind")};
      kind.sel = e->apparent ? 0 : 1;
      kind.pick = [this, e](int v) {
        e->apparent = v == 0;
        Show();
      };
      auto ask = [this, e](const QString& t, const QString& unit, double PolarEdit::*at, double max) {
        const double v = (*e).*at;
        Row r = Info(t, std::isfinite(v) ? QLocale::system().toString(v, 'g', 5) + unit : QString());
        r.tap = [this, e, t, unit, at, max, v] {
          AskNumber(t, unit.trimmed(), v, [this, e, at, max](double x) {
            if (std::isfinite(x) && (x <= 0 || x > max)) return;
            (*e).*at = x;
            Show();
          });
        };
        return r;
      };
      n.rows = {kind, ask(T("Wind Speed", "Windsnelheid"), " kn", &PolarEdit::ws, 180),
                ask(T("Wind Angle", "Windhoek"), QString::fromUtf8("°"), &PolarEdit::wd, 180),
                ask(T("Boat Speed", "Bootsnelheid"), " kn", &PolarEdit::stw, 100),
                Act(T("Add", "Voeg toe"), "plus.circle.fill", [this, e] {
                  e->measured.emplace_back(e->ws, e->wd, e->stw, e->apparent);
                  e->ws = e->wd = e->stw = NAN;
                  Show();
                }, std::isfinite(e->ws) && std::isfinite(e->wd) && std::isfinite(e->stw))};
      std::vector<Section> out{n};
      if (e->measured.empty()) return out;
      Section l;
      l.head = T("Measurements", "Metingen");
      for (int i = 0; i < int(e->measured.size()); i++) {
        const PolarMeasurement& m = e->measured[i];
        Row r;
        r.kind = wrform::kTwoLine;
        r.title = QString("TWA %1  TWS %2 kn  STW %3 kn").arg(Deg(m.getTWA()), Num(m.getTWS(), 1), Num(m.stw, 1));
        r.sub = QString("AWA %1  AWS %2 kn  ETA %3").arg(Deg(m.awa), Num(m.aws, 1), Num(m.eta, 3));
        r.swipe = {{Q(wxGetTranslation("Delete", "opencpn")), true, [this, e, i] {
                      e->measured.erase(e->measured.begin() + i);
                      Show();
                    }}};
        l.rows.push_back(r);
      }
      l.rows.push_back(Act(T("Remove All", "Verwijder alle"), "trash", [this, e] {
        e->measured.clear();
        Show();
      }));
      out.push_back(l);
      Section g;
      g.rows = {Act(T("Compute Polar from These", "Maak polair hieruit"), "wand.and.stars", [this, e] {
        Polar& pl = Of(e);
        pl.Generate(std::list<PolarMeasurement>(e->measured.begin(), e->measured.end()));
        // The plugin leaves them out of its grid and out of the file where a cell was empty.
        for (auto& w : pl.wind_speeds)
          for (size_t j = 0; j < w.speeds.size() && j < w.orig_speeds.size(); j++)
            if (std::isfinite(w.speeds[j])) w.orig_speeds[j] = w.speeds[j];
        pl.UpdateSpeeds();
        e->dirty = true;
        Back();
      })};
      g.foot = T("Replaces the speeds of this polar with an estimate from the measurements. Nothing is saved yet.",
                 "Vervangt de snelheden van deze polair door een schatting uit de metingen. Er is nog niets bewaard.");
      out.push_back(g);
      return out;
    };
    Push(p);
  }

  // ---- files: polars and boats from elsewhere, new ones, copies
  static QString FreeName(const QString& dir, const QString& name, const QString& ext) {
    QString n = name.trimmed();
    n.replace('/', '-');
    if (n.isEmpty()) return QString();
    QString f = dir + "/" + n + "." + ext;
    for (int i = 2; QFile::exists(f); i++) f = dir + "/" + n + " " + QString::number(i) + "." + ext;
    return f;
  }
  // Polars from Files, as copies in the app: their places there.
  QStringList CopyPolars(bool more) {
    QStringList out;
    wxFileDialog d(&wr, W(T("Add Polar", "Polair toevoegen")), wxString(), wxString(), "*.csv;*.pol;*.txt;*.gz;*.bz2",
                   wxFD_OPEN | (more ? wxFD_MULTIPLE : 0));
    if (d.ShowModal() != wxID_OK) return out;
    wxArrayString paths;
    if (more) d.GetPaths(paths);
    else paths.Add(d.GetPath());
    for (const wxString& path : paths) {
      wxString message;
      Polar polar;
      const bool ok = polar.Open(path, message);
      if (!message.empty() || !ok) Say(message.empty() ? T("Not a polar", "Geen polair") + ": " + Q(wxFileName(path).GetFullName()) : Q(message));
      if (!ok) continue;
      // The app has it already, maybe under another name: no second one (OCI-197).
      if (const QString same = ocpnios_WrPolarApi().same(Q(path)); !same.isEmpty()) {
        out << same;
        continue;
      }
      const QFileInfo f(Q(path));
      const QString to = FreeName(PolarDir(), f.completeBaseName(), f.suffix());
      if (QFile::copy(f.filePath(), to)) out << to;
    }
    return out;
  }
  void PolarsFromFiles(const wxString& file) {
    const QStringList l = CopyPolars(true);
    for (const QString& to : l) ChangeBoat(file, -1, Rel(to));
    if (l.isEmpty()) return;
    BoatSaved(file);
    Back();
  }
  void NewPolar(const wxString& file) {
    ocpnios_AskText(T("New Polar", "Nieuwe polair"), T("Name", "Naam"), QString(), false, "OK", Q(wxGetTranslation("Cancel", "opencpn")),
                    [this, file](QString name) {
                      extern wxString dummy_polar;  // BoatDialog.cpp: what the plugin starts a new one with
                      const QString to = FreeName(PolarDir(), name, "txt");
                      QFile f(to);
                      if (to.isEmpty() || !f.open(QIODevice::WriteOnly)) return;
                      f.write(dummy_polar.utf8_str().data());
                      f.close();
                      ChangeBoat(file, -1, to.mid(PolarDir().size() + 1));
                      BoatSaved(file);
                      Back();
                      PolarPage(file, BoatPolars(file).size() - 1, true);
                    });
  }
  void BoatFromFile() {
    wxFileDialog d(&wr, W(T("Open Boat", "Open boot")), wxString(), wxString(), "*.xml", wxFD_OPEN);
    if (d.ShowModal() != wxID_OK) return;
    const QFileInfo f(Q(d.GetPath()));
    TiXmlDocument doc;
    if (!doc.LoadFile(d.GetPath().utf8_str().data()) || !doc.RootElement() ||
        strcmp(doc.RootElement()->Value(), "OpenCPNWeatherRoutingBoat"))
      return Say(T("Not a boat file", "Geen bootbestand"));
    const QString to = FreeName(Q(BoatDir()).chopped(1), f.completeBaseName(), "xml");
    if (QFile::copy(f.filePath(), to)) TakeBoat(W(to));
  }
  void CopyBoat(const wxString& file) {
    ocpnios_AskText(T("Save Boat as", "Bewaar boot als"), T("Name", "Naam"), BoatName(file), false, "OK",
                    Q(wxGetTranslation("Cancel", "opencpn")), [this, file](QString name) {
                      const QString to = FreeName(Q(BoatDir()).chopped(1), name, "xml");
                      if (to.isEmpty() || !QFile::copy(Q(file), to)) return;
                      edit.boatFileName = W(to);
                      Back();  // the page of the boat it was, and that of the copy in its place
                      BoatPage(edit.boatFileName);
                    });
  }

  // ---- the graph of a routing: the plugin's Plot window
  void GraphPage(RouteMapOverlay* r) {
    if (!Of(r)) return;
    Select(r);
    wr.m_PlotDialog.SetRouteMapOverlay(r);
    Page p;
    p.title = T("Graph", "Grafiek");
    p.build = [this, r]() -> std::vector<Section> {
      PlotDialog& d = wr.m_PlotDialog;
      if (!Of(r)) return {};
      auto redo = [this, r] {
        if (Of(r)) wr.m_PlotDialog.SetRouteMapOverlay(r);
      };
      Section s;
      Row which;
      which.kind = wrform::kSegment;
      which.cells = {T("Route", "Route"), T("Route to Cursor", "Route naar cursor")};
      which.sel = d.m_rbCursorRoute->GetValue() ? 1 : 0;
      which.pick = [this, redo](int v) {
        (v ? wr.m_PlotDialog.m_rbCursorRoute : wr.m_PlotDialog.m_rbCurrentRoute)->SetValue(true);
        redo();
        Show();
      };
      s.rows = {which, PlotRow(graphPlot, d.m_PlotWindow)};
      // The colours of the lines (OnPaintPlot and its FIXUPS).
      const bool dark = ocpnios_UiLook() != kUiLight;
      const QColor colours[] = {dark ? QColor(255, 120, 110) : QColor(200, 0, 0), dark ? QColor(110, 230, 130) : QColor(0, 200, 0),
                                dark ? QColor(130, 180, 255) : QColor(0, 0, 200)};
      wxChoice* v[] = {d.m_cVariable1, d.m_cVariable2, d.m_cVariable3};
      for (int i = 0; i < 3; i++) {
        Row x = Nav(Q(v[i]->GetStringSelection()), QString(), [this, c = v[i], redo] { FromChoice(T("Line in the Graph", "Lijn in de grafiek"), c, redo); });
        x.kind = wrform::kTwoLine;  // a long name over more lines at the larger text sizes
        x.chevron = true;
        x.symbol = "square.fill";
        x.tint = ocpnios_UiNight() ? Shade(i == 0 ? 0 : i == 1 ? 2 : 3) : colours[i];
        s.rows.push_back(x);
      }
      s.foot = T("Touch the graph for the values at that height.", "Raak de grafiek aan voor de waarden op die hoogte.");
      Section z;
      z.rows = {Slide(T("Part of the Trip", "Deel van de reis"), std::max(1, d.m_sScale->GetValue()), 1, 100, 1, " %", [this](int x) {
                  wr.m_PlotDialog.m_sScale->SetValue(x);
                  if (graphPlot) graphPlot->Redraw();
                }),
                Slide(T("Position", "Positie"), d.m_sPosition->GetValue(), 0, 100, 1, " %", [this](int x) {
                  wr.m_PlotDialog.m_sPosition->SetValue(x);
                  if (graphPlot) graphPlot->Redraw();
                })};
      return {s, z};
    };
    Push(p);
  }

  void InfoPage() {
    Page p;
    p.title = T("Information", "Informatie");
    p.build = [] {
      Section s;
      QFile f(Q(GetPluginDataDir("weather_routing_pi")) + "/data/WeatherRoutingInformation.html");
      QString html = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
      QTextDocument doc;
      doc.setHtml(html);
      for (const QString& part : doc.toPlainText().split("\n", Qt::SkipEmptyParts))
        if (!part.trimmed().isEmpty()) s.rows.push_back(Note(part.trimmed()));
      s.foot = QString("Weather Routing %1.%2").arg(PLUGIN_VERSION_MAJOR).arg(PLUGIN_VERSION_MINOR) + QString::fromUtf8("  ·  Sean D'Epagnier  ·  GPL");
      return std::vector<Section>{s};
    };
    Push(p);
  }
  // ---- GRIB
  void AskGrib() {
    s_grib = GribRange();
    SendPluginMessage("GRIB_RANGE_REQUEST", "");  // answered at once (Message below)
  }
  QString GribText(qint64 start) const {
    if (!s_grib.known) return QString();
    if (!s_grib.start) return T("No GRIB open", "Geen GRIB geopend");
    const QString r = "GRIB: " + When(Plugin(s_grib.start)) + QString::fromUtf8(" – ") + When(Plugin(s_grib.end));
    return s_grib.Has(start) ? r : r + QString::fromUtf8("\n") + T("Departure outside the GRIB", "Vertrek buiten de GRIB");
  }
  bool NeedsGrib(bool ends, double a, double b, double c, double d) const {
    if (!edit.UseGrib || !s_grib.known) return false;
    if (!s_grib.start) return true;
    const qint64 start = edit.UseCurrentTime ? QDateTime::currentSecsSinceEpoch() : Epoch(edit.StartTime);
    return !s_grib.Has(start) || (ends && (!s_grib.Covers(a, b) || !s_grib.Covers(c, d)));
  }
  Section GribRow(std::function<void()> f, bool ends) const {
    Section s;
    Row r;
    r.kind = wrform::kAction;
    r.symbol = "icloud.and.arrow.down";
    r.title = T("Download GRIB for This Area", "Download GRIB voor dit gebied");
    r.enabled = ends;
    r.tap = std::move(f);
    s.rows = {r};
    return s;
  }
  // The chart on the area of the routing with room around it, and the GRIB panel's
  // download sheet, which takes the area of the chart.
  void ForGrib(Config c) {
    c.Update();
    if (std::isnan(c.StartLat) || std::isnan(c.EndLat)) return;
    const double lo0 = heading_resolve(c.StartLon), lo1 = lo0 + heading_resolve(c.EndLon - c.StartLon);
    const double pad = std::max({0.5, std::fabs(c.StartLat - c.EndLat) * 0.25, std::fabs(lo1 - lo0) * 0.25});
    wr.Hide();
    ocpnios_GribForView(std::max(-80., std::min(c.StartLat, c.EndLat) - pad), std::min(lo0, lo1) - pad,
                        std::min(80., std::max(c.StartLat, c.EndLat) + pad), std::max(lo0, lo1) + pad);
  }

  // ---- own tests only (wr_progress_ios.cpp, ocpnios_test_wr): "sheet:<what>"
  bool Test(const QString& what) {
    if (what.startsWith("tab:")) {
      tab = what.mid(4).toInt();
      Home();
    } else if (what == "new") New();
    else if (what == "back") Back();
    else if (what.startsWith("land:")) {
      const double la = what.mid(5).section(',', 0, 0).toDouble(), lo = what.section(',', 1, 1).toDouble();
      double a = 0, b = 0;
      const bool sea = NearestSea(la, lo, 0, 3, &a, &b);
      wxLogMessage("ocpnios wr land %f,%f: on land %d, open %d, sea %d %f,%f", la, lo, int(ocpnios_OnLand(la, lo)),
                   int(OpenWater(la, lo, 0, 3)), int(sea), a, b);
    }
    else if (what == "compute-all") {  // each as its own Compute does
      std::vector<RouteMapOverlay*> all;
      for (WeatherRoute* w : wr.m_WeatherRoutes) all.push_back(w->routemapoverlay);
      for (RouteMapOverlay* r : all) Compute(r);
    }
    else if (what == "departures") { if (current) Departures(current); }
    // OCI-206: the boat of the form and its pages; a file pick needs OCPNIOS_TEST_PICK.
    else if (what == "boat-from-file") BoatFromFile();
    else if (what == "boat-page") BoatPage(edit.boatFileName);
    else if (what.startsWith("polar-page:")) PolarPage(edit.boatFileName, what.mid(11).toInt());
    else if (what == "cross-page") CrossPage(edit.boatFileName);
    else if (what == "missing") {
      QStringList m;
      for (int i : Missing(edit.boatFileName)) m << QString::number(i);
      wxLogMessage("ocpnios wr: boat %s, polars %s, missing [%s]", edit.boatFileName.utf8_str().data(),
                   BoatPolars(edit.boatFileName).join(" | ").toUtf8().constData(), m.join(',').toUtf8().constData());
    }
    else if (what.startsWith("routing:")) {  // a new routing with the form's boat between two points: Compute
      const QStringList v = what.mid(8).split(',');
      if (v.size() != 4) return false;
      const wxString boat = edit.boatFileName;
      New();  // the form of a new routing, with the boat chosen before
      edit.boatFileName = boat;
      edit.StartType = Config::START_FROM_POSITION;
      edit.Start = Keep(wxString("Test A"), v[0].toDouble(), v[1].toDouble(), wxString());
      edit.End = Keep(wxString("Test B"), v[2].toDouble(), v[3].toDouble(), wxString());
      editing = nullptr;
      if (edit.DeltaTime <= 0) edit.DeltaTime = 3600;
      if (s_grib.start) {  // at the start of the open GRIB
        edit.UseCurrentTime = false;
        edit.StartTime = Plugin(s_grib.start);
      }
      Save(true);
    }
    else if (what == "duplicate") { if (current) Duplicate(current); }
    else if (what == "advanced") PushAdvanced();
    else if (what.startsWith("find:")) find->setText(what.mid(5));
    else if (what == "search") Online();
    else if (what.startsWith("scroll:")) area->verticalScrollBar()->setValue(what.mid(7).toInt());
    else if (what == "dump") {
      if (QObject* o = QGuiApplication::focusObject()) {
        QInputMethodQueryEvent q(Qt::ImEnabled);
        QCoreApplication::sendEvent(o, &q);
        wxLogMessage("ocpnios wr: focus %s '%s', text %d, keyboard %d", o->metaObject()->className(), W(o->objectName()),
                     int(q.value(Qt::ImEnabled).toBool()), int(QGuiApplication::inputMethod()->isVisible()));
      }
      wxLogMessage("ocpnios wr: %d selected, isochrones %d wide", int(wr.CurrentRouteMaps().size()),
                   wr.m_SettingsDialog.m_sIsoChronThickness->GetValue());
      for (const QString& s : view->Dump()) wxLogMessage("ocpnios wr row: %s", W(QString(s).replace('\n', " / ")));
    } else return false;
    return true;
  }
};

// The sheet, made with the plugin's window (FIXUP at the end of its constructor).
static std::map<WeatherRouting*, ocpnios_WrSheet*> s_sheets;
void ocpnios_WrSheetMake(WeatherRouting* wr) { s_sheets[wr] = new ocpnios_WrSheet(*wr); }
void ocpnios_WrSheetGone(WeatherRouting* wr) { s_sheets.erase(wr); }
void ocpnios_WrSheetShow(WeatherRouting* wr, bool on) {
  auto it = s_sheets.find(wr);
  if (it != s_sheets.end()) it->second->Shown(on);
}

// ---- for the Polar plugin (polar_view_ios.h)
// The folder of polars, with those that came with the app, also before the plugin was ever on;
// the plugin fills it only when it is not there yet (the constructor of WeatherRouting).
static void WrPolarFolder() {
  const QString to = ocpnios_WrSheet::PolarDir(), from = Q(GetPluginDataDir("weather_routing_pi")) + "/data/polars";
  if (QDir(to).exists()) return;
  QDir().mkpath(to);
  for (QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
    const QString f = it.next(), dest = to + f.mid(from.size());
    QDir().mkpath(QFileInfo(dest).path());
    if (QFile::copy(f, dest)) QFile::setPermissions(dest, QFile::permissions(dest) | QFileDevice::WriteOwner);
  }
}
static std::vector<ocpnios_WrPolar> WrPolars() {
  using S = ocpnios_WrSheet;
  QElapsedTimer t;
  t.start();
  WrPolarFolder();
  std::map<QString, std::pair<QStringList, bool>> boats;  // with one of the user's own
  for (const QFileInfo& f : QDir(Q(S::BoatDir())).entryInfoList({"*.xml"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
    const bool own = !S::BundledBoat(f.absoluteFilePath());
    for (const QString& p : S::BoatPolars(W(f.absoluteFilePath()))) {
      auto& [names, yours] = boats[S::Rel(p)];
      if (!names.contains(f.completeBaseName())) names << f.completeBaseName();
      yours = yours || own;
    }
  }
  std::vector<ocpnios_WrPolar> out;
  const auto files = S::AllPolars();
  for (const auto& [name, path] : *files) {
    const auto it = boats.find(S::Rel(path));
    const bool on = it != boats.end();
    out.push_back({path, name, on ? it->second.first : QStringList(), !S::Bundled(path), on && it->second.second});
  }
  std::stable_partition(out.begin(), out.end(), [](const ocpnios_WrPolar& p) { return p.own; });
  wxLogMessage("opencpn-ios: %d polars listed in %lld ms", int(out.size()), (long long)t.elapsed());
  return out;
}
static QString WrPolarBegin(const QString& path) {
  using S = ocpnios_WrSheet;
  QString now = path;
  for (const auto& [wr, s] : s_sheets) {
    const auto e = s->openPolar.lock();
    if (e && e->dirty && s->LoadBoat(e->file, e->i) && S::Rel(Q(s->Of(e).FileName)) == S::Rel(path)) now = s->SavePolar(e);
  }
  if (!S::Bundled(now)) return now;
  const QString own = S::OwnName(now);
  if (!QFile::copy(now, own)) return QString();
  QFile::setPermissions(own, QFile::permissions(own) | QFileDevice::WriteOwner);
  S::Repoint(now, own);
  return own;
}
static void WrPolarSaved(const QString& path) {
  using S = ocpnios_WrSheet;
  for (const wxString& boat : S::BoatsWith(path)) {
    S::ChangeBoat(boat, -1, QString());  // without its crossover areas: those are another now
    for (const auto& [wr, s] : s_sheets) s->BoatSaved(boat);
  }
}
static QString WrNewPolar(const QString& name) {
  using S = ocpnios_WrSheet;
  WrPolarFolder();
  // Free with any ending: two polars "Boat" in the list, one .pol and one .csv, are one too many.
  QString n = name.trimmed();
  n.replace('/', '-');
  if (n.isEmpty()) return QString();
  auto taken = [](const QString& k) {
    for (const char* ext : {".pol", ".csv", ".txt"})
      if (QFile::exists(S::PolarDir() + "/" + k + ext)) return true;
    return false;
  };
  QString k = n;
  for (int i = 2; taken(k); i++) k = n + " " + QString::number(i);
  return S::PolarDir() + "/" + k + ".pol";
}
static QString WrSamePolar(const QString& file) {
  using S = ocpnios_WrSheet;
  auto read = [](const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().toStdString() : std::string();
  };
  PolarTable t;
  const std::string raw = read(file);
  // The text of the table: an export can have other line ends than the file it came from.
  auto plain = [](std::string x) {
    while (!x.empty() && std::isspace(static_cast<unsigned char>(x.back()))) x.pop_back();
    std::string out;
    for (char c : x)
      if (c != '\r') out += c;
    return out;
  };
  const std::string text = plain(t.Parse(raw) ? t.Text() : raw);
  if (text.empty()) return QString();
  QString found;
  int best = 0;
  for (const ocpnios_WrPolar& p : WrPolars()) {
    // The one of a boat first, then an own one, then the one with this name.
    const int rank = 1 + 4 * p.yours + 2 * p.own + (p.name.compare(S::PolarName(file), Qt::CaseInsensitive) == 0);
    if (rank <= best || std::llabs(QFileInfo(p.path).size() - qint64(raw.size())) > 400) continue;
    const std::string other = read(p.path);
    PolarTable o;
    if (other != raw && plain(o.Parse(other) ? o.Text() : other) != text) continue;
    found = p.path;
    best = rank;
  }
  return found;
}
static std::vector<ocpnios_WrBoat> WrBoats() {
  using S = ocpnios_WrSheet;
  // Asked every second while the Polar window is open: read again only when a file changed.
  static QString key;
  static std::vector<ocpnios_WrBoat> all;
  QString now;
  const QFileInfoList files = QDir(Q(S::BoatDir())).entryInfoList({"*.xml"}, QDir::Files, QDir::Name | QDir::IgnoreCase);
  for (const QFileInfo& f : files) now += f.fileName() + "/" + QString::number(f.lastModified().toMSecsSinceEpoch()) + "/" + QString::number(f.size()) + ";";
  if (now == key) return all;
  key = now;
  all.clear();
  for (const QFileInfo& f : files) {
    const QString path = f.absoluteFilePath();
    QStringList polars;
    for (const QString& p : S::BoatPolars(W(path))) polars << S::PolarDir() + "/" + S::Rel(p);
    all.push_back({path, f.completeBaseName(), !S::BundledBoat(path), polars});
  }
  return all;
}
static void WrUsePolar(const QString& boat, const QString& polar, const QString& instead) {
  using S = ocpnios_WrSheet;
  if (instead.isEmpty()) {
    S::ChangeBoat(W(boat), -1, S::Rel(polar));
  } else {
    TiXmlDocument doc;
    if (!doc.LoadFile(boat.toUtf8().constData()) || !doc.RootElement()) return;
    for (TiXmlElement* e = doc.RootElement()->FirstChildElement("Polar"); e; e = e->NextSiblingElement("Polar"))
      if (const char* f = e->Attribute("FileName"); f && S::Rel(QString::fromUtf8(f)) == S::Rel(instead)) {
        e->SetAttribute("FileName", S::Rel(polar).toUtf8().constData());
        break;
      }
    S::SaveDoc(doc, W(boat));
    S::ChangeBoat(W(boat), -1, QString());  // without its crossover areas: those are another now
  }
  for (const auto& [wr, s] : s_sheets) s->BoatSaved(W(boat));
}
static const bool s_polarApi =
    (ocpnios_WrPolarApi() = {WrPolars, WrPolarBegin, WrPolarSaved, WrNewPolar, WrSamePolar, WrBoats, WrUsePolar}, true);

// For the plugin's plots (FIXUPS in PlotDialog.cpp and BoatDialog.cpp).
bool ocpnios_WrDark() { return ocpnios_UiLook() != kUiLight; }
bool ocpnios_WrNight() { return ocpnios_UiNight(); }

// The plugin's plot (BoatDialog.cpp): the line of the chosen wind speed bright and thick over
// the others, dimmed, as in the Polar plugin (ocpnios_PolarCurvePen).
wxPen ocpnios_WrCurvePen(int wind, const wxColour& c, int width) {
  if (s_plotWind == kAllWinds) return wxPen(c, width);
  if (wind == s_plotWind) return wxPen(ocpnios_WrNight() ? wxColour(255, 255, 255) : c, 4);
  const int b = ocpnios_WrDark() ? 0x1c : 0xff;
  auto mix = [b](int v) { return (v + 3 * b) / 4; };
  return wxPen(wxColour(mix(c.Red()), mix(c.Green()), mix(c.Blue())), 1);
}
void ocpnios_WrMaxCurve(wxDC& dc, Polar& pl, int variable, double scale, int cx, int cy, bool full) {
  if (s_plotWind == kMaxWind) ocpnios_WrSheet::MaxCurve(dc, pl, variable, scale, cx, cy, full);
}

// The sheet's routing as the plugin's selected ones; false without a sheet.
bool ocpnios_WrCurrent(WeatherRouting* wr, std::list<RouteMapOverlay*>& out) {
  auto it = s_sheets.find(wr);
  if (it == s_sheets.end()) return false;
  RouteMapOverlay* r = it->second->current;
  if (r && it->second->Of(r)) out.push_back(r);
  return true;
}

// "GRIB_RANGE" from grib_pi (FIXUP in weather_routing_pi::SetPluginMessage).
void ocpnios_WrGribRange(const wxString& body) {
  s_grib = GribRange();
  s_grib.known = true;
  const QStringList v = Q(body).split(',');
  if (v.size() != 6) return;
  s_grib.start = v[0].toLongLong();
  s_grib.end = v[1].toLongLong();
  s_grib.latMin = v[2].toDouble();
  s_grib.latMax = v[3].toDouble();
  s_grib.lonMin = v[4].toDouble();
  s_grib.lonMax = v[5].toDouble();
}

#endif  // __OCPN__IOS__
