// iOS status display (HIG review 26 Nov 2026, round 2): own ship values as an iOS-style
// bar at the bottom ("Bar") or as a rounded, translucent box on the chart ("Floating"),
// in the day/dusk/night colours. Replaces the content of the desktop status bar; the
// fields come from what OpenCPN itself knows (no NMEA parsing here). The user picks the
// style and the fields in Options > User Interface > Status Bar (ocpnios_BuildStatusPage).
// "Show status bar" in Options still switches the whole display on or off.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <functional>
#include <cmath>
#include <vector>

#include <wx/wx.h>
#include <wx/radiobut.h>
#include <wx/scrolwin.h>

#include <QApplication>
#include <QGridLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QMouseEvent>

#include "model/config_vars.h"  // g_bShowStatusBar, g_bShowTrue, g_bShowMag
#include "model/navutil_base.h"  // toSDMM, toUsrSpeed, toUsrDistance, toMagnetic
#include "model/own_ship.h"      // gLat, gLon, gSog, gCog, gHdt
#include "model/routeman.h"      // g_pRouteMan
#include "model/route.h"         // Route, RoutePoint
#include "concanv.h"             // ConsoleCanvas (hidden; the route box replaces it)
#include "navutil.h"             // pConfig
#include "chcanv.h"
#include "ocpn_frame.h"           // gFrame
#include "gui_lib.h"              // OCPNMessageBox
#include "model/navobj_db.h"      // NavObj_dB
#include "model/select.h"         // pSelect
#include "viewport.h"            // global_color_scheme
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_Accent

#ifdef __OCPN__IOS__

void ocpnios_ChartBarTick();  // app/ios/chart_bar_ios.cpp
int ocpnios_OverlayInsetLeft(wxWindow* canvas, int top, int bottom);  // window_fit.cpp
QRect ocpnios_ToolbarRect();  // toolbar_ios.cpp
int ocpnios_ChartBarGapPt();  // map_controls_ios.cpp
int ocpnios_BarStyle();        // toolbar_ios.cpp
int ocpnios_TouchEnds();       // pinch_zoom.cpp
std::vector<QRect> ocpnios_OverlayObstacles();  // map_controls_ios.cpp
QRect ocpnios_SlidePlace(QWidget* w, const char* key, bool swipe, const QRect& inPlace,
                         const QRect& area, std::function<void()> refresh);  // overlay_slide.cpp
bool ocpnios_SlideDragEnd(QWidget* w, const QPoint& fingerInMainWindow);  // overlay_slide.cpp
void ocpnios_SlideTouched(QWidget* w);  // overlay_slide.cpp
void ocpnios_SlideGone(QWidget* w);     // overlay_slide.cpp
void ocpnios_SlideIn(QWidget* w);       // overlay_slide.cpp

QRect ocpnios_OverlayArea(QWidget* mw, const QRect& area);  // window_fit.cpp
void ocpnios_GlassBehind(QWidget* w, int radius);  // glass_layer.mm
bool ocpnios_HasGlass(QWidget* w);                 // glass_layer.mm
wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp

#include "ios_datetime.h"  // ocpnios_FormatEta, ocpnios_TimeZoneName

#include "ocpn_aui_manager.h"
#include "field_sheet_ios.h"
#ifdef OCPNIOS_OCPN_MASTER
#include "observable/evtvar.h"
using obs::ObservableListener;
using obs::ObservedEvt;
#else
#include "observable_evt.h"
#include "observable_evtvar.h"
#endif
void ocpnios_FloatPluginPanes(wxAuiManager* mgr);  // aui_panes_ios.cpp

namespace {

enum Field { kSog, kCog, kHdg, kPos, kWpt, kDest, kEta, kTtd, kFieldCount };
// Fields of the route box (not in the status box's settings).
enum RouteField { kXte = 100, kBrg, kVmg, kRng, kTtg };
const char* const kFieldKeys[kFieldCount] = {"sog", "cog", "hdg", "pos", "wpt", "dest", "eta", "ttd"};
const int kRouteFields[] = {kXte, kBrg, kVmg, kRng, kTtg};
const char* const kRouteKeys[] = {"xte", "brg", "vmg", "rng", "ttg"};
const char* const kConfigPath = "/Settings/iOS";

// The app has no translation catalogue of its own; Dutch and English are enough for
// these few strings.
wxString Tr(const char* en, const char* nl) { return ocpnios_Tr(en, nl); }

struct Config {
  int style = 1;          // 0 = bar, 1 = floating box (default since 26 nov 2026)
  // The fields in their order (B-19: the order is set in the Status Box sheet); default
  // SOG and COG.
  std::vector<int> fields = {kSog, kCog};
  // Where the user dragged the box, as a fraction of the free room (0 = left/top,
  // 1 = right/bottom), so it keeps its corner after rotating. -1: the default corner,
  // bottom left.
  double fx = -1, fy = -1;
};

Config ReadConfig() {
  Config c;
  if (!pConfig) return c;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kConfigPath);
  // Default a floating box in the bottom left corner (Xander 26 nov 2026: "het nieuwe
  // SOG/COG scherm default graag ook als zwevend veld").
  long style = 1;
  pConfig->Read("StatusStyle", &style, 1L);
  c.style = style == 0 ? 0 : 1;
  // Once: the bar was the default until 26 nov 2026 and was written as soon as the
  // page was used, so a stored "bar" is mostly not a choice. From now on the style is
  // only written with StatusStyleSet.
  long set = 0;
  pConfig->Read("StatusStyleSet", &set, 0L);
  if (!set) c.style = 1;
  pConfig->Read("StatusBoxX", &c.fx, -1.0);
  pConfig->Read("StatusBoxY", &c.fy, -1.0);
  wxString f;
  if (pConfig->Read("StatusFields", &f)) {
    // In the stored order (before B-19 always in the order of kFieldKeys).
    c.fields.clear();
    for (const wxString& key : wxSplit(f, ','))
      for (int i = 0; i < kFieldCount; i++)
        if (key == kFieldKeys[i] &&
            std::find(c.fields.begin(), c.fields.end(), i) == c.fields.end())
          c.fields.push_back(i);
  }
  pConfig->SetPath(old);
  return c;
}

void WriteConfig(const Config& c) {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kConfigPath);
  pConfig->Write("StatusStyle", (long)c.style);
  pConfig->Write("StatusStyleSet", 1L);
  pConfig->Write("StatusBoxX", c.fx);
  pConfig->Write("StatusBoxY", c.fy);
  wxString f;
  for (int i : c.fields)
    if (i >= 0 && i < kFieldCount) f += (f.empty() ? "" : ",") + wxString(kFieldKeys[i]);
  pConfig->Write("StatusFields", f);
  pConfig->SetPath(old);
  pConfig->Flush();
}

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

QString Course(double deg) {
  if (std::isnan(deg)) return QString::fromUtf8("---°");
  QString s;
  if (g_bShowTrue || !g_bShowMag)
    s = QString::asprintf("%03d°", (int)std::lround(deg) % 360);
  if (g_bShowMag) {
    if (!s.isEmpty()) s += "  ";
    s += QString::asprintf("%03d°M", (int)std::lround(toMagnetic(deg)) % 360);
  }
  return s;
}

// Caption (small, grey) above the value (large).
QString Caption(int f) {
  switch (f) {
    case kSog: return "SOG";
    case kCog: return "COG";
    case kHdg: return "HDG";
    case kPos: return Q(Tr("Position", "Positie"));
    case kDest: return Q(Tr("To destination", "Tot bestemming"));
    case kTtd: return Q(Tr("Time to destination", "Tijd tot bestemming"));
    // The zone of the time below it, as chosen in Settings > Units (review 2).
    case kEta: {
      const wxString zone = ocpnios_TimeZoneName();
      return zone.empty() ? QString("ETA") : "ETA (" + Q(zone) + ")";
    }
    case kXte: return "XTE";
    case kBrg: return "BRG";
    case kVmg: return "VMG";
    case kRng: return "RNG";
    case kTtg: return "TTG";
    default: return Q(Tr("Waypoint", "Waypoint"));
  }
}

}  // namespace

// autopilot_route_pi: the route it follows, and the waypoint it steers to when it steers to
// one ("" when it steers to a point on the route ahead of the boat, its default); patch
// 0005 of that plugin (OCI-126).
bool (*ocpnios_apr_route_ids)(char* route, char* waypoint, int size) = nullptr;

// Own tests and route_gui.cpp: the route autopilot_route_pi follows. OpenCPN itself has no
// active route then (routeman.cpp, g_bPluginHandleAutopilotRoute).
Route* ocpnios_FollowedRoute(wxString* waypoint = nullptr) {
  if (!ocpnios_apr_route_ids || !g_pRouteMan || g_pRouteMan->GetpActiveRoute()) return nullptr;
  char r[128] = "", w[128] = "";
  if (!ocpnios_apr_route_ids(r, w, sizeof r) || !*r) return nullptr;
  if (waypoint) *waypoint = wxString::FromUTF8(w);
  return g_pRouteMan->FindRouteByGUID(wxString::FromUTF8(r));
}

// For the chart (route_gui.cpp): drawn in the colour of an active route.
// Asked for every route at every draw: only its own id is compared.
bool ocpnios_RouteIsFollowed(const Route* r) {
  if (!r || !ocpnios_apr_route_ids || !g_pRouteMan || g_pRouteMan->GetpActiveRoute()) return false;
  char id[128] = "", w[128] = "";
  return ocpnios_apr_route_ids(id, w, sizeof id) && *id && r->m_GUID == wxString::FromUTF8(id);
}

namespace {

// The next waypoint on the followed route and the distances from the boat, worked out here:
// the plugin's own range goes to the point it steers to, 100 m ahead by default, and its
// next waypoint is not always set.
struct Followed {
  bool ok = false;
  double rng = NAN, brg = NAN;  // to the next waypoint
  double total = NAN;           // to the end of the route
  wxString name;
};

Followed FollowedNow() {
  Followed f;
  wxString steersTo;
  Route* rt = ocpnios_FollowedRoute(&steersTo);
  if (!rt || std::isnan(gLat) || std::isnan(gLon)) return f;
  std::vector<RoutePoint*> pts(rt->pRoutePointList->begin(), rt->pRoutePointList->end());
  if (pts.size() < 2) return f;
  size_t next = 0;
  for (size_t i = 0; i < pts.size(); i++)
    if (!steersTo.empty() && pts[i]->m_GUID == steersTo) next = i;
  if (steersTo.empty()) {
    // The leg closest to the boat, the later one when two are as close (at a waypoint), as
    // the plugin does. On a plane around the boat, in miles.
    const double cosLat = std::cos(gLat * M_PI / 180.0);
    auto x = [cosLat](const RoutePoint* p) {
      return std::remainder(p->m_lon - gLon, 360.0) * 60.0 * cosLat;
    };
    auto y = [](const RoutePoint* p) { return (p->m_lat - gLat) * 60.0; };
    double best = INFINITY;
    for (size_t i = 1; i < pts.size(); i++) {
      const double ax = x(pts[i - 1]), ay = y(pts[i - 1]);
      const double dx = x(pts[i]) - ax, dy = y(pts[i]) - ay;
      const double len2 = dx * dx + dy * dy;
      const double t = len2 > 0 ? -(ax * dx + ay * dy) / len2 : 0;
      const double c = std::clamp(t, 0.0, 1.0);
      const double d = std::hypot(ax + c * dx, ay + c * dy);
      if (d > best + 1e-6) continue;
      best = d;
      // Still before the start of the route: the first waypoint comes first.
      next = i == 1 && t < 0 && d > pts[0]->GetWaypointArrivalRadius() ? 0 : i;
    }
  }
  DistanceBearingMercator(pts[next]->m_lat, pts[next]->m_lon, gLat, gLon, &f.brg, &f.rng);
  f.total = f.rng;
  for (size_t i = next + 1; i < pts.size(); i++) {
    double leg = 0;
    DistanceBearingMercator(pts[i]->m_lat, pts[i]->m_lon, pts[i - 1]->m_lat, pts[i - 1]->m_lon,
                            nullptr, &leg);
    f.total += leg;
  }
  f.name = pts[next]->GetName();
  f.ok = true;
  return f;
}

// Distance still to go on the active route, NaN without one.
double RemainingRoute() {
  if (const Followed f = FollowedNow(); f.ok) return f.total;
  if (!g_pRouteMan || !g_pRouteMan->GetpActivePoint() || !g_pRouteMan->GetpActiveRoute())
    return NAN;
  double total = g_pRouteMan->GetCurrentRngToActivePoint();
  Route* rt = g_pRouteMan->GetpActiveRoute();
  bool after = false;
  for (RoutePoint* rp : *rt->pRoutePointList) {
    if (after) total += rp->m_seg_len;
    if (rp == rt->m_pRouteActivePoint) after = true;
  }
  return total;
}

// autopilot_route_pi takes over an activated route (routeman.cpp, g_bPluginHandleAutopilotRoute):
// the core then has no active route. The plugin gives its figures through these (patch
// 0003 of autopilot_route_pi), so the route box shows them in its own style (OCI-79).
bool (*ocpnios_apr_route_info)(double* bearing, double* xte, double* rng) = nullptr;
void (*ocpnios_apr_deactivate)() = nullptr;

// The route to the active waypoint: the core's, else the plugin's.
struct RouteNow {
  bool ok = false;
  double rng = NAN, brg = NAN, xte = NAN;  // xte: negative is left
  double toWpt = NAN;                      // bearing to the waypoint of rng (VMG, TTG)
};

RouteNow CurrentRoute() {
  RouteNow r;
  if (g_pRouteMan && g_pRouteMan->GetpActivePoint()) {
    r.ok = true;
    r.rng = g_pRouteMan->GetCurrentRngToActivePoint();
    r.brg = g_pRouteMan->GetCurrentBrgToActivePoint();
    const double xte = g_pRouteMan->GetCurrentXTEToActivePoint();
    r.xte = g_pRouteMan->GetXTEDir() < 0 ? -xte : xte;
    r.toWpt = r.brg;
  } else if (ocpnios_apr_route_info) {
    // Bearing and cross track error: what the plugin steers by. The range to the next
    // waypoint, not to its steering point (OCI-126, Xander's choice A).
    r.ok = ocpnios_apr_route_info(&r.brg, &r.xte, &r.rng);
    r.toWpt = r.brg;
    if (const Followed f = FollowedNow(); r.ok && f.ok) {
      r.rng = f.rng;
      r.toWpt = f.brg;
    }
  }
  return r;
}

bool PluginRouteActive() {
  double b, x, r;
  return !(g_pRouteMan && g_pRouteMan->GetpActiveRoute()) && ocpnios_apr_route_info &&
         ocpnios_apr_route_info(&b, &x, &r);
}

// Deactivate from the route box: OpenCPN's active route (also one the plugin follows, as
// with Navigate To Here), else the plugin's own (OCI-79).
void Place();
void DeactivateRoute() {
  if (g_pRouteMan && g_pRouteMan->GetpActiveRoute())
    g_pRouteMan->DeactivateRoute();
  else if (ocpnios_apr_deactivate)
    ocpnios_apr_deactivate();
  // The temporary route of Navigate To Here goes with it (OCI-122, Xander's choice A).
  // OpenCPN deletes it only on arrival, and with autopilot_route_pi following it, not
  // even then: it stayed on the chart as an ordinary route. Only routes OpenCPN marks
  // as temporary (delete on arrival).
  if (g_pRouteMan && pRouteList) {
    std::vector<Route*> temporary;
    for (Route* r : *pRouteList)
      if (r && r->m_bDeleteOnArrival && !r->m_bIsInLayer && !r->m_bIsBeingEdited)
        temporary.push_back(r);
    for (Route* r : temporary) g_pRouteMan->DeleteRoute(r);
    if (!temporary.empty() && gFrame)
      if (ChartCanvas* cc = gFrame->GetPrimaryCanvas()) cc->Refresh(false);
  }
  Place();
}

QString Value(int f) {
  switch (f) {
    case kSog:
      if (std::isnan(gSog)) return "---";
      return QString::asprintf("%.1f ", toUsrSpeed(gSog)) + Q(getUsrSpeedUnit());
    case kCog:
      // As the desktop status bar: COG only above 0.05 kn.
      return (!std::isnan(gSog) && gSog > 0.05) ? Course(gCog) : QString::fromUtf8("---°");
    case kHdg:
      return Course(gHdt);
    case kPos:
      if (std::isnan(gLat) || std::isnan(gLon)) return "---";
      return Q(toSDMM(1, gLat, false)) + "\n" + Q(toSDMM(2, gLon, false));
    // Route box: as OpenCPN's route console (concanv.cpp), to the active waypoint.
    case kXte:
    case kBrg:
    case kVmg:
    case kRng:
    case kTtg: {
      const RouteNow now = CurrentRoute();
      if (!now.ok) return "---";
      const double rng = now.rng;
      const double brg = now.brg;
      const bool moving = !std::isnan(gCog) && !std::isnan(gSog);
      const double vmg = moving ? gSog * std::cos((now.toWpt - gCog) * M_PI / 180.0) : NAN;
      if (f == kXte) {
        const double xte = std::fabs(now.xte);
        const char* side = now.xte < 0 ? "L" : "R";
        return QString::asprintf("%.2f ", toUsrDistance(xte)) + Q(getUsrDistanceUnit()) +
               (xte > 0.0 ? QString(" ") + side : QString());
      }
      if (f == kBrg) return Course(brg);
      if (f == kVmg)
        return std::isnan(vmg) ? QString("---")
                               : QString::asprintf("%.1f ", toUsrSpeed(vmg)) + Q(getUsrSpeedUnit());
      if (f == kRng)
        return QString::asprintf(rng < 10.0 ? "%.2f " : "%.1f ", toUsrDistance(rng)) +
               Q(getUsrDistanceUnit());
      if (std::isnan(vmg) || vmg <= 0.0) return "--:--";
      const long sec = std::lround(rng / vmg * 3600.0);
      return QString::asprintf("%ld:%02ld:%02ld", sec / 3600, (sec / 60) % 60, sec % 60);
    }
    case kDest:
    case kTtd:
    case kEta: {
      // As OpenCPN's route console (concanv.cpp): the distance to the active waypoint
      // plus the legs after it; ETA from that distance at SOG.
      const double total = RemainingRoute();
      if (std::isnan(total)) return f == kDest ? "---" : "--:--";
      if (f == kDest)
        return QString::asprintf(total < 10.0 ? "%.2f " : "%.1f ", toUsrDistance(total)) +
               Q(getUsrDistanceUnit());
      // Lying still (as COG above): no time.
      if (std::isnan(gSog) || gSog <= 0.05) return "--:--";
      const double sec = total / gSog * 3600.0;
      if (f == kTtd) {
        const long s = std::lround(sec);
        return QString::asprintf("%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
      }
      wxDateTime eta = wxDateTime::Now().Add(wxTimeSpan::Seconds((wxLongLong)sec));
      // In the order and form of the iOS region, the zone in the caption (Caption).
      return Q(ocpnios_FormatEta(eta));
    }
    default: {
      if (const Followed fo = FollowedNow(); fo.ok)
        return QString::asprintf("%.1f ", toUsrDistance(fo.rng)) + Q(getUsrDistanceUnit()) +
               "  " + Course(fo.brg);
      if (!g_pRouteMan || !g_pRouteMan->GetpActivePoint()) return "---";
      const double rng = g_pRouteMan->GetCurrentRngToActivePoint();
      const double brg = g_pRouteMan->GetCurrentBrgToActivePoint();
      return QString::asprintf("%.1f ", toUsrDistance(rng)) + Q(getUsrDistanceUnit()) +
             "  " + Course(brg);
    }
  }
}

struct Colors {
  QColor bg, value, caption;
};

Colors SchemeColors(bool floating) {
  switch (ocpnios_UiLook()) {
    case kUiDark:
      // Floating: on the same dark glass as by day with the dark bars (glass_layer.mm).
      if (floating) return {QColor(40, 40, 42, 225), QColor(255, 255, 255), QColor(222, 222, 228)};
      return {QColor(28, 28, 30), QColor(255, 255, 255), QColor(152, 152, 159)};
    case kUiNight:
      return {floating ? QColor(0, 0, 0, 180) : QColor(0, 0, 0), QColor(170, 70, 70),
              QColor(110, 45, 45)};
    case kUiDusk:  // red only, as at night but brighter
      return {floating ? QColor(20, 12, 12, 180) : QColor(20, 12, 12), QColor(208, 96, 96),
              QColor(140, 60, 60)};
    default:
      // The floating boxes in the colour of the toolbar and the other bars (Xander,
      // build 11): dark, or white with the light bar style.
      if (floating && ocpnios_BarStyle() == 0)
        // Caption lighter on the glass, which lets the light chart through (iOS
        // secondary label on dark glass).
        return {QColor(40, 40, 42, 225), QColor(255, 255, 255), QColor(222, 222, 228)};
      return {floating ? QColor(255, 255, 255, 235) : QColor(242, 242, 247), QColor(0, 0, 0),
              QColor(110, 110, 115)};
  }
}

class StatusPanel : public QWidget {
 public:
  explicit StatusPanel(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);  // taps go to the chart
    m_grid = new QGridLayout(this);
  }

  // `header`: a short line above the fields (the route box: "Autopilot" while
  // autopilot_route_pi follows the route, OCI-126); empty for none.
  void Rebuild(const std::vector<int>& fields, bool floating, int columns,
               const QString& header = QString()) {
    m_floating = floating;
    m_fields = fields;
    // Start from scratch: the bar style puts each pair in a box widget, the floating
    // style puts the labels straight into the grid.
    m_values.clear();
    m_captions.clear();
    qDeleteAll(findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly));
    delete m_grid;
    m_grid = new QGridLayout(this);
    m_grid->setContentsMargins(floating ? 14 : 16, floating ? 8 : 4, floating ? 14 : 16,
                               floating ? 10 : 4);
    m_grid->setHorizontalSpacing(floating ? 20 : 24);
    m_grid->setVerticalSpacing(floating ? 6 : 0);
    const Colors col = SchemeColors(floating);
    const QString capStyle = QString("color: %1; font-size: %2px;")
                                 .arg(col.caption.name())
                                 .arg(floating ? 12 : 11);
    const QString valStyle = QString("color: %1; font-size: %2px; font-weight: 600;")
                                 .arg(col.value.name())
                                 .arg(floating ? 28 : 17);
    int n = 0;
    const int top = header.isEmpty() ? 0 : 1;
    if (top) {
      auto* h = new QLabel(header, this);
      h->setStyleSheet(QString("color: %1; font-size: %2px; font-weight: 700;")
                           .arg(col.value.name())
                           .arg(floating ? 13 : 11));
      m_grid->addWidget(h, 0, 0, 1, columns);
    }
    for (int f : m_fields) {
      auto* cap = new QLabel(Caption(f), this);
      auto* val = new QLabel(this);
      cap->setStyleSheet(capStyle);
      val->setStyleSheet(f == kPos ? valStyle + QString("font-size: %1px;").arg(floating ? 17 : 13)
                                   : valStyle);
      const int row = top + (n / columns) * 2, colIx = n % columns;
      if (floating) {
        m_grid->addWidget(cap, row, colIx);
        m_grid->addWidget(val, row + 1, colIx);
      } else {
        // Bar: caption and value next to each other, one line.
        auto* box = new QWidget(this);
        auto* h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(6);
        cap->setParent(box);
        val->setParent(box);
        h->addWidget(cap, 0, Qt::AlignVCenter);
        h->addWidget(val, 0, Qt::AlignVCenter);
        h->addStretch(1);  // pair stays together on the left of its column
        // The position is long: on a narrow bar it gets a row of its own.
        const bool wide = f == kPos && columns < kFieldCount;
        if (wide && n % columns) n += columns - n % columns;
        if (wide)
          m_grid->addWidget(box, top + n / columns, 0, 1, columns);
        else
          m_grid->addWidget(box, top + n / columns, n % columns);
        if (wide) n += columns - 1;
      }
      m_captions.push_back(cap);
      m_values.push_back(val);
      n++;
    }
    if (!floating) m_grid->setColumnStretch(std::min(n, columns), 1);
    m_bg = col.bg;
    // Widgets created after the panel was shown stay hidden until shown explicitly
    // (a rebuild after a colour scheme change gave an empty box).
    for (QWidget* c : findChildren<QWidget*>()) c->show();
    Update();
  }

  void Update() {
    for (size_t i = 0; i < m_fields.size(); i++) {
      QString v = Value(m_fields[i]);
      if (!m_floating && m_fields[i] == kPos) v.replace("\n", "  ");
      // In the box the waypoint's distance and bearing go under each other: side by side
      // the box grew over the scale at the bottom right (iPhone).
      if (m_floating && m_fields[i] == kWpt) v.replace("  ", "\n");
      if (m_values[i]->text() != v) m_values[i]->setText(v);
      // The caption can change too (ETA with or without UTC after a change in Settings).
      if (i < m_captions.size() && m_captions[i]) {
        const QString c = Caption(m_fields[i]);
        if (m_captions[i]->text() != c) m_captions[i]->setText(c);
      }
    }
  }

  bool Empty() const { return m_fields.empty(); }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if (ocpnios_HasGlass(this) && m_floating) return;  // the glass below is the background
    p.setBrush(m_bg);
    if (m_floating)
      p.drawRoundedRect(rect(), 14, 14);
    else
      p.fillRect(rect(), m_bg);
  }

 private:
  QGridLayout* m_grid;
  std::vector<int> m_fields;
  std::vector<QLabel*> m_values, m_captions;
  QColor m_bg;
  bool m_floating = false;
};

QPointer<StatusPanel> s_panel;
void Place();

// New desktop field labels (wx recreates them when the field count changes) would
// show for up to a second until the next Place(); hide them as soon as they appear.
class FieldHider : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject*, QEvent* ev) override {
    // ChildAdded: new label; LayoutRequest: wx showed its labels again (after rotating).
    // Place() changes nothing when all is in order, so this does not loop.
    if (ev->type() == QEvent::ChildAdded || ev->type() == QEvent::LayoutRequest) {
      static bool pending = false;
      if (!pending) {
        pending = true;
        QTimer::singleShot(0, qApp, []() {
          pending = false;
          Place();
        });
      }
    }
    return false;
  }
};
QTimer* s_timer = nullptr;
Config s_config;
bool s_loaded = false;  // s_config read from the config file
int s_builtScheme = -1;
int s_builtColumns = -1;
int s_builtStyle = -1;

QMainWindow* MainWindow() {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  return top ? qobject_cast<QMainWindow*>(top->GetHandle()) : nullptr;
}

QStatusBar* StatusBarOf(QMainWindow* mw) {
  return mw ? mw->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
}

// Place (and if needed rebuild) the panel for the current settings. Called once a
// second and after a settings change; cheap when nothing changed.
// Room for the top left corner of the floating box: 8 pt from the chart's edges, at the
// left clear of the island (as the toolbar), at the bottom on the line of the zoom bar.
QRect FreeRoom(QMainWindow* mw, const QRect& area, const QSize& sz) {
  int left = area.left() + 8;
  if (gFrame)
    if (ChartCanvas* cc = gFrame->GetPrimaryCanvas())
      if (QWidget* cw = cc->GetHandle()) {
        const QPoint p = cw->mapFrom(mw, QPoint(area.left(), area.bottom() - sz.height()));
        left = area.left() + std::max(8, ocpnios_OverlayInsetLeft(cc, p.y(), p.y() + sz.height()));
      }
  const int right = area.right() - 8 - sz.width();
  const int top = area.top() + 8;
  // Above the chart bar while it shows: the box covered its keys (Xander: MBTiles was
  // hard to switch on, build 11).
  const int bottom = area.bottom() - ocpnios_ChartBarGapPt() - sz.height();
  // Clear of the toolbar when it reaches down to the box's line (landscape: the toolbar
  // runs the full height and the box lay over it, simulator 26 nov 2026). In portrait
  // the toolbar ends above the box and the box keeps the corner.
  const QRect tb = ocpnios_ToolbarRect();
  if (tb.isValid()) {
    const QRect tbLocal(mw->mapFromGlobal(tb.topLeft()), tb.size());
    if (tbLocal.bottom() + 8 > bottom) left = std::max(left, tbLocal.right() + 8);
  }
  return QRect(QPoint(left, top), QPoint(std::max(left, right), std::max(top, bottom)));
}

// The nearest place for a box of `want`'s size inside `room` (top left corners) that
// keeps 8 pt from every rectangle in `obstacles`; `want` itself when it is free, or when
// there is no free place at all. The boxes opened over each other and over the compass
// box (build 11, 3a and 3d).
QRect AvoidObstacles(const QRect& want, const QRect& room, const std::vector<QRect>& obstacles) {
  auto free = [&](const QRect& r) {
    for (const QRect& o : obstacles)
      if (o.isValid() && r.intersects(o.adjusted(-8, -8, 8, 8))) return false;
    return true;
  };
  if (free(want)) return want;
  QRect best;
  long bestD = -1;
  const int step = 8;
  for (int y = room.top(); y <= room.bottom(); y += step)
    for (int x = room.left(); x <= room.right(); x += step) {
      const QRect r(QPoint(x, y), want.size());
      if (!free(r)) continue;
      const long dx = x - want.x(), dy = y - want.y();
      const long d = dx * dx + dy * dy;
      if (bestD < 0 || d < bestD) {
        bestD = d;
        best = r;
      }
    }
  return bestD < 0 ? want : best;
}

// Dragging the floating box with a finger (Xander 26 nov 2026: "zwevend worden zodat de
// gebruiker zelf kan bepalen waar hij komt"). A touch that moves less than 8 pt is no
// drag. On release the place is stored as a fraction of the free room.
struct DragState {
  bool pressed = false, active = false;
  QPoint start, origin;
};
DragState s_drag;       // status box
DragState s_routeDrag;  // route box

// Drags a box; on release its place goes to *fx/*fy (fractions of the free room) and
// `save` stores it. A press held for half a second without moving calls `longPress`
// (B-19: the box's sheet); `canDrag` false (the status bar) leaves only that.
class BoxDrag : public QObject {
 public:
  BoxDrag(QObject* parent, DragState* st, double* fx, double* fy, std::function<void()> save,
          std::function<void()> longPress, std::function<bool()> canDrag)
      : QObject(parent),
        m_st(st),
        m_fx(fx),
        m_fy(fy),
        m_save(std::move(save)),
        m_longPress(std::move(longPress)),
        m_canDrag(std::move(canDrag)) {
    m_long.setSingleShot(true);
    m_long.setInterval(500);
    QObject::connect(&m_long, &QTimer::timeout, this, [this]() {
      if (m_st->active) return;
      if (m_touchEnds != ocpnios_TouchEnds()) {  // the finger is gone, without a release
        *m_st = DragState();
        return;
      }
      m_longFired = true;
      *m_st = DragState();
      // The sheet waits in ShowModal: from the event loop, not inside the timer.
      if (m_longPress) QTimer::singleShot(0, qApp, m_longPress);
    });
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* box = qobject_cast<QWidget*>(obj);
    if (!box) return false;
    const auto t = ev->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::MouseMove &&
        t != QEvent::MouseButtonRelease)
      return false;
    auto* me = static_cast<QMouseEvent*>(ev);
    const QPoint g = me->globalPosition().toPoint();
    DragState& d0 = *m_st;
    if (t == QEvent::MouseButtonPress) {
      d0.pressed = true;
      d0.active = false;
      d0.start = g;
      d0.origin = box->pos();
      m_longFired = false;
      m_touchEnds = ocpnios_TouchEnds();
      m_long.start();
      if (CanDrag()) ocpnios_SlideTouched(box);
      return true;
    }
    if (m_longFired) {
      // The long press opened the sheet: the rest of this touch is no drag.
      if (t == QEvent::MouseButtonRelease) m_longFired = false;
      return true;
    }
    if (t == QEvent::MouseButtonRelease) m_long.stop();
    if (t == QEvent::MouseMove && (g - d0.start).manhattanLength() >= 8) m_long.stop();
    if (!d0.pressed) return false;
    if (!CanDrag()) {
      if (t == QEvent::MouseButtonRelease) d0 = DragState();
      return true;
    }
    QMainWindow* mw = MainWindow();
    if (!mw) return false;
    QWidget* central = mw->centralWidget();
    const QRect area = ocpnios_OverlayArea(mw, central ? central->geometry() : mw->rect());
    const QRect room = FreeRoom(mw, area, box->size());
    if (t == QEvent::MouseMove) {
      const QPoint d = g - d0.start;
      if (!d0.active && d.manhattanLength() < 8) return true;
      d0.active = true;
      const QPoint p = d0.origin + d;
      box->move(std::clamp(p.x(), room.left(), room.right()),
                std::clamp(p.y(), room.top(), room.bottom()));
      return true;
    }
    // Release
    const bool was = d0.active;
    const QPoint origin = d0.origin;
    d0 = DragState();
    // Let go with the finger at an edge of the chart: the box goes away there, with a
    // tab to bring it back (overlay_slide.cpp, build 11). Its place stays as it was.
    if (was && ocpnios_SlideDragEnd(box, mw->mapFromGlobal(g))) {
      box->move(origin);
      QTimer::singleShot(0, qApp, []() { Place(); });
      return true;
    }
    if (was) {
      *m_fx = room.width() > 0 ? double(box->x() - room.left()) / room.width() : 0.0;
      *m_fy = room.height() > 0 ? double(box->y() - room.top()) / room.height() : 1.0;
      m_save();
      QTimer::singleShot(0, qApp, []() { Place(); });  // the tabs make room at once
    }
    return true;
  }

 private:
  bool CanDrag() const { return !m_canDrag || m_canDrag(); }

  DragState* m_st;
  double *m_fx, *m_fy;
  std::function<void()> m_save;
  std::function<void()> m_longPress;
  std::function<bool()> m_canDrag;
  QTimer m_long;
  bool m_longFired = false;
  int m_touchEnds = 0;  // at the press
};

void ShowStatusSheet();
void ShowRouteSheet();

// ---- route box --------------------------------------------------------------------
// OpenCPN's route console (XTE, BRG, VMG, RNG, TTG; green on black, fixed at the right)
// as a floating box like the status box: same look per colour scheme and light/dark, to
// be dragged, its place kept (Xander, 27 Nov 2026). The console itself stays hidden.
QPointer<StatusPanel> s_route;
double s_routeFx = -1, s_routeFy = -1;
// The route box's fields in their order (B-19: set in the Route Box sheet).
std::vector<int> s_routeFields(std::begin(kRouteFields), std::end(kRouteFields));
bool s_routeLoaded = false;
int s_routeBuilt = -1;

// ---- autopilot_route_pi and the route it follows (OCI-157) ----

// Sailed the other way, the route does not end at once too: the leg closest to the boat is
// not the last one with the boat past its end. As the plugin looks for it (on a plane around
// the boat, in miles; the later leg when two are as close).
bool ReverseHelps(const Route* rt) {
  if (std::isnan(gLat) || std::isnan(gLon)) return false;
  std::vector<RoutePoint*> pts(rt->pRoutePointList->rbegin(), rt->pRoutePointList->rend());
  if (pts.size() < 2) return false;
  const double cosLat = std::cos(gLat * M_PI / 180.0);
  auto x = [cosLat](const RoutePoint* p) {
    return std::remainder(p->m_lon - gLon, 360.0) * 60.0 * cosLat;
  };
  auto y = [](const RoutePoint* p) { return (p->m_lat - gLat) * 60.0; };
  double best = INFINITY;
  bool pastEnd = false;
  for (size_t i = 1; i < pts.size(); i++) {
    const double ax = x(pts[i - 1]), ay = y(pts[i - 1]);
    const double dx = x(pts[i]) - ax, dy = y(pts[i]) - ay;
    const double len2 = dx * dx + dy * dy;
    const double t = len2 > 0 ? -(ax * dx + ay * dy) / len2 : 0;
    const double c = std::clamp(t, 0.0, 1.0);
    const double d = std::hypot(ax + c * dx, ay + c * dy);
    if (d > best + 1e-6) continue;
    best = d;
    pastEnd = i + 1 == pts.size() && t >= 1;
  }
  return !pastEnd;
}

// Reverse as the route menu does (canvas_menu.cpp, ID_RT_MENU_REVERSE), then activate.
void ReverseAndActivate(const wxString& guid) {
  Route* rt = g_pRouteMan ? g_pRouteMan->FindRouteByGUID(guid) : nullptr;
  if (!rt || rt->m_bIsInLayer) return;
  const int answer = OCPNMessageBox(gFrame, g_pRouteMan->GetRouteReverseMessage(),
                                    wxGetTranslation("Rename Waypoints?"), wxYES_NO | wxCANCEL);
  if (answer == wxID_CANCEL) return;
  rt = g_pRouteMan->FindRouteByGUID(guid);  // the question let the app go on
  if (!rt) return;
  pSelect->DeleteAllSelectableRouteSegments(rt);
  rt->Reverse(answer == wxID_YES);
  pSelect->AddAllSelectableRouteSegments(rt);
  NavObj_dB::GetInstance().UpdateRoute(rt);
  if (g_pRouteMan->GetpActiveRoute()) g_pRouteMan->DeactivateRoute();
  g_pRouteMan->ActivateRoute(rt, g_pRouteMan->FindBestActivatePoint(rt, gLat, gLon, gCog, gSog));
  if (gFrame) gFrame->RefreshAllCanvas();
}

// The plugin ended the route by itself. A route the user deactivates gives no message.
void RouteEnded(const wxString& guid, bool arrived) {
  Route* rt = g_pRouteMan ? g_pRouteMan->FindRouteByGUID(guid) : nullptr;
  auto* box = new QMessageBox(gFrame ? gFrame->GetHandle() : nullptr);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->setWindowTitle("Autopilot Route");
  QPushButton* reverse = nullptr;
  if (arrived) {
    box->setText(Q(Tr("Route completed", "Route voltooid")));
  } else if (!bGPSValid) {
    box->setText(Q(Tr("Autopilot Route does not follow this route: no position.",
                      "Autopilot Route volgt deze route niet: geen positie.")));
  } else {
    const QString why = Q(Tr("Autopilot Route does not follow this route: you are past its end.",
                             "Autopilot Route volgt deze route niet: je ligt voorbij het eindpunt."));
    if (rt && !rt->m_bIsInLayer && !rt->m_bDeleteOnArrival && ReverseHelps(rt)) {
      box->setText(why + ' ' + Q(Tr("Reverse the route or choose another one.",
                                    "Draai de route om of kies een andere.")));
      reverse = box->addButton(Q(Tr("Reverse", "Omdraaien")), QMessageBox::ActionRole);
    } else {
      box->setText(why + ' ' + Q(Tr("Choose another route.", "Kies een andere route.")));
    }
  }
  QPushButton* ok = box->addButton(QMessageBox::Ok);
  box->setDefaultButton(ok);
  box->setEscapeButton(ok);
  if (reverse)
    QObject::connect(reverse, &QPushButton::clicked, qApp, [guid]() {
      // After the alert is gone: the question is an alert too.
      QTimer::singleShot(400, qApp, [guid]() { ReverseAndActivate(guid); });
    });
  wxLogMessage("ocpnios: Autopilot Route ended route %s: %s", guid,
               arrived ? "completed" : "not followed");
  box->open();
}

// The plugin is switched on while OpenCPN has an active route: the plugin takes it over.
// Deactivated first, so OpenCPN's own output to the autopilot stops before the plugin's starts.
void HandOverRoute() {
  Route* rt = g_pRouteMan ? g_pRouteMan->GetpActiveRoute() : nullptr;
  if (!rt || !ocpnios_apr_route_info || !g_bPluginHandleAutopilotRoute) return;
  wxLogMessage("ocpnios: Autopilot Route takes over route %s", rt->m_GUID);
  g_pRouteMan->DeactivateRoute();
  g_pRouteMan->ActivateRoute(rt);
  Place();
}

void SaveRoutePlace() {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kConfigPath);
  pConfig->Write("RouteBoxX", s_routeFx);
  pConfig->Write("RouteBoxY", s_routeFy);
  pConfig->SetPath(old);
  pConfig->Flush();
}

// A route is activated, from any menu or list: OpenCPN tells its plugins so, also when
// autopilot_route_pi takes the route over or follows it already.
bool s_routeActivated = false;
wxDEFINE_EVENT(EVT_IOS_ROUTE_MSG, ObservedEvt);
void WatchActivation() {
  static bool done = false;
  if (done || !g_pRouteMan) return;
  done = true;
  static wxEvtHandler handler;
  static ObservableListener listener;
  handler.Bind(EVT_IOS_ROUTE_MSG, [](ObservedEvt& ev) {
    if (ev.GetString() == "OCPN_RTE_ACTIVATED") s_routeActivated = true;
    if (ev.GetString() == "OCPN_RTE_DEACTIVATED") s_routeActivated = false;
  });
  listener.Listen(g_pRouteMan->json_msg, &handler, EVT_IOS_ROUTE_MSG);
}

void PlaceRouteBox(QMainWindow* mw, const QRect& area) {
  if (!s_routeLoaded && pConfig) {
    s_routeLoaded = true;
    const wxString old = pConfig->GetPath();
    pConfig->SetPath(kConfigPath);
    pConfig->Read("RouteBoxX", &s_routeFx, -1.0);
    pConfig->Read("RouteBoxY", &s_routeFy, -1.0);
    wxString f;
    if (pConfig->Read("RouteFields", &f)) {
      std::vector<int> fields;
      for (const wxString& key : wxSplit(f, ','))
        for (size_t i = 0; i < std::size(kRouteKeys); i++)
          if (key == kRouteKeys[i] &&
              std::find(fields.begin(), fields.end(), kRouteFields[i]) == fields.end())
            fields.push_back(kRouteFields[i]);
      if (!fields.empty()) s_routeFields = fields;
    }
    pConfig->SetPath(old);
  }
  const bool active = (g_pRouteMan && g_pRouteMan->GetpActiveRoute() &&
                       g_pRouteMan->GetpActivePoint()) ||
                      PluginRouteActive();
  WatchActivation();
  if (!active) {
    if (s_route) {
      s_route->hide();
      ocpnios_SlideGone(s_route);
    }
    return;
  }
  if (!s_route) s_route = new StatusPanel(mw);
  const int columns = area.width() < 600 ? 2 : 3;
  // "Autopilot" above the values while autopilot_route_pi follows the route: OpenCPN
  // itself has no active route then and draws it as an ordinary one (OCI-126).
  const bool byPlugin = PluginRouteActive();
  const int built =
      (byPlugin ? 1000 : 0) + ocpnios_UiLook() * 100 + ocpnios_BarStyle() * 10 + columns;
  if (s_routeBuilt != built) {
    s_route->Rebuild(s_routeFields, true, columns,
                     byPlugin ? Q(ocpnios_TrC("fieldsheet", "Autopilot", "Autopilot")) : QString());
    s_routeBuilt = built;
  } else {
    s_route->Update();
  }
  s_route->layout()->activate();
  s_route->adjustSize();
  const QSize sz = s_route->sizeHint();
  if (!s_routeDrag.active) {
    // Default: top right, under the compass box.
    const QRect room = FreeRoom(mw, area, sz);
    const double fx = s_routeFx < 0 ? 1.0 : std::clamp(s_routeFx, 0.0, 1.0);
    const double fy = s_routeFy < 0 ? 0.12 : std::clamp(s_routeFy, 0.0, 1.0);
    const QRect want(room.left() + (int)std::lround(fx * room.width()),
                     room.top() + (int)std::lround(fy * room.height()), sz.width(), sz.height());
    std::vector<QRect> obstacles = ocpnios_OverlayObstacles();
    if (s_panel && s_panel->isVisible() && s_panel->parentWidget() == mw)
      obstacles.push_back(s_panel->geometry());
    s_route->setGeometry(ocpnios_SlidePlace(s_route, "RouteBox", false,
                                            AvoidObstacles(want, room, obstacles), area,
                                            []() { Place(); }));
  }
  // Activated just now: the box comes back when it was put away, else nothing on the screen
  // told that the route is active (OCI-158).
  if (s_routeActivated) {
    s_routeActivated = false;
    QTimer::singleShot(0, s_route, []() { ocpnios_SlideIn(s_route); });
  }
  if (s_route->testAttribute(Qt::WA_TransparentForMouseEvents))
    s_route->setAttribute(Qt::WA_TransparentForMouseEvents, false);
  if (!s_route->property("ocpnios_dragfilter").toBool()) {
    s_route->setProperty("ocpnios_dragfilter", true);
    s_route->installEventFilter(new BoxDrag(s_route, &s_routeDrag, &s_routeFx, &s_routeFy,
                                            SaveRoutePlace, ShowRouteSheet, nullptr));
  }
  for (QWidget* c : s_route->findChildren<QWidget*>())
    if (!c->testAttribute(Qt::WA_TransparentForMouseEvents))
      c->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  s_route->show();
  s_route->raise();
}

// OpenCPN's console out of sight as soon as it shows (and while it is shown).
class ConsoleHider : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() == QEvent::Show && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w);
      if (ww && (dynamic_cast<ConsoleCanvasWin*>(ww) || dynamic_cast<ConsoleCanvasFrame*>(ww))) {
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        QPointer<QWidget> pw(w);
        QTimer::singleShot(0, qApp, [pw]() { if (pw) pw->hide(); });
      }
    }
    return false;
  }
};

void Place() {
  QMainWindow* mw = MainWindow();
  if (!mw) return;
  // The route box after the status box: it keeps clear of it.
  struct RouteAfter {
    QMainWindow* mw;
    ~RouteAfter() {
      QWidget* central = mw->centralWidget();
      PlaceRouteBox(mw, ocpnios_OverlayArea(mw, central ? central->geometry() : mw->rect()));
    }
  } routeAfter{mw};
  QStatusBar* sb = StatusBarOf(mw);
  const bool floating = s_config.style == 1;
  const bool wanted = g_bShowStatusBar && !s_config.fields.empty();
  if (!s_panel) {
    s_panel = new StatusPanel(mw);
    ocpnios_GlassBehind(s_panel, 14);  // glass_layer.mm
  }

  QWidget* central = mw->centralWidget();
  const QRect area = ocpnios_OverlayArea(mw, central ? central->geometry() : mw->rect());
  // iPhone portrait: at most 2 (box) or 3 (bar) fields per row, the rest below.
  const int columns = floating ? (area.width() < 600 ? 2 : 3) : (area.width() < 600 ? 3 : kFieldCount);
  if (s_builtScheme != ocpnios_UiLook() * 10 + ocpnios_BarStyle() || s_builtColumns != columns ||
      s_builtStyle != s_config.style) {
    s_panel->Rebuild(s_config.fields, floating, columns);
    s_builtScheme = ocpnios_UiLook() * 10 + ocpnios_BarStyle();
    s_builtColumns = columns;
    s_builtStyle = s_config.style;
  } else {
    s_panel->Update();
  }

  if (!wanted || !sb) {
    s_panel->hide();
    return;
  }
  if (!floating) {
    // The bar takes the finger too, for the long press (B-19); it lies below the chart,
    // so no tap on the chart is lost. It is not dragged (BoxDrag's canDrag).
    if (s_panel->testAttribute(Qt::WA_TransparentForMouseEvents))
      s_panel->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    if (!s_panel->property("ocpnios_dragfilter").toBool()) {
      s_panel->setProperty("ocpnios_dragfilter", true);
      s_panel->installEventFilter(new BoxDrag(s_panel, &s_drag, &s_config.fx, &s_config.fy,
                                              [] { WriteConfig(s_config); }, ShowStatusSheet,
                                              [] { return s_config.style == 1; }));
    }
    for (QWidget* c : s_panel->findChildren<QWidget*>())
      if (!c->testAttribute(Qt::WA_TransparentForMouseEvents))
        c->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    // Bar: our row inside the status bar, the desktop fields hidden. wx creates new
    // field labels when the field count changes, so hide them on every pass.
    if (s_panel->parentWidget() != sb) {
      s_panel->setParent(sb);
      sb->addWidget(s_panel, 1);
    }
    for (QWidget* c : sb->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
      if (c != s_panel && c->isVisible()) c->hide();
    if (!sb->property("ocpnios_statusfilter").toBool()) {
      sb->setProperty("ocpnios_statusfilter", true);
      sb->installEventFilter(new FieldHider(sb));
    }
    const Colors col = SchemeColors(false);
    const QString sheet = QString("QStatusBar { background-color: %1; border: none; }"
                                  " QStatusBar::item { border: none; }")
                              .arg(col.bg.name());
    if (sb->styleSheet() != sheet) sb->setStyleSheet(sheet);
    const int h = std::max(30, s_panel->sizeHint().height());
    if (sb->minimumHeight() != h) sb->setMinimumHeight(h);
    if (!sb->isVisible()) sb->show();
    s_panel->show();
    return;
  }
  // Floating box: the desktop status bar goes; the box sits on the chart, bottom left
  // above the scale bar and the chart bar.
  if (s_panel->parentWidget() != mw) {
    sb->removeWidget(s_panel);
    s_panel->setParent(mw);
  }
  if (sb->isVisible()) sb->hide();
  s_panel->layout()->activate();
  s_panel->adjustSize();
  const QSize sz = s_panel->sizeHint();
  if (!s_drag.active) {
    const QRect room = FreeRoom(mw, area, sz);
    const double fx = s_config.fx < 0 ? 0.0 : std::clamp(s_config.fx, 0.0, 1.0);
    const double fy = s_config.fy < 0 ? 1.0 : std::clamp(s_config.fy, 0.0, 1.0);
    const int x = room.left() + (int)std::lround(fx * room.width());
    const int y = room.top() + (int)std::lround(fy * room.height());
    s_panel->setGeometry(ocpnios_SlidePlace(
        s_panel, "StatusBox", false,
        AvoidObstacles(QRect(x, y, sz.width(), sz.height()), room, ocpnios_OverlayObstacles()),
        area, []() { Place(); }));
  }
  // The box takes the finger itself (to be dragged); as a bar it lets taps through.
  if (s_panel->testAttribute(Qt::WA_TransparentForMouseEvents))
    s_panel->setAttribute(Qt::WA_TransparentForMouseEvents, false);
  if (!s_panel->property("ocpnios_dragfilter").toBool()) {
    s_panel->setProperty("ocpnios_dragfilter", true);
    s_panel->installEventFilter(new BoxDrag(s_panel, &s_drag, &s_config.fx, &s_config.fy,
                                            [] { WriteConfig(s_config); }, ShowStatusSheet,
                                            [] { return s_config.style == 1; }));
  }
  // Labels let the finger through to the box, so it can be dragged anywhere on it.
  for (QWidget* c : s_panel->findChildren<QWidget*>())
    if (!c->testAttribute(Qt::WA_TransparentForMouseEvents))
      c->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  s_panel->show();
  s_panel->raise();
}

// ---- sheets (B-19) ------------------------------------------------------------------
// A long press on the status box or bar opens "Status Box", on the route box "Route Box"
// (Xander 8 Dec 2026: "dan hebben we een statusblok en een routeblok ... voor beiden een
// eigen pagina"). Changes apply at once.
// A context of its own in the catalogue, as the sheet's own words (field_sheet_ios.cpp).
wxString FieldName(int f) {
  switch (f) {
    case kPos: return ocpnios_TrC("fieldsheet", "Position", "Positie");
    case kWpt: return ocpnios_TrC("fieldsheet", "Next Waypoint", "Volgend waypoint");
    case kDest: return ocpnios_TrC("fieldsheet", "To Destination", "Tot bestemming");
    case kEta: return "ETA";
    case kTtd: return ocpnios_TrC("fieldsheet", "Time to Destination", "Tijd tot bestemming");
    default: return wxString::FromUTF8(Caption(f).toUtf8().constData());
  }
}

void ShowStatusSheet() {
  ocpnios_FieldSheet spec;
  spec.title = ocpnios_TrC("fieldsheet", "Status Box", "Statusblok");
  for (int i = 0; i < kFieldCount; i++) spec.all.push_back({i, FieldName(i)});
  spec.shown = s_config.fields;
  spec.styles = {ocpnios_TrC("fieldsheet", "Floating Box", "Zwevend blok"),
                 ocpnios_TrC("fieldsheet", "Bar at Bottom", "Balk onderaan")};
  spec.style = s_config.style == 1 ? 0 : 1;
  spec.changed = [](const std::vector<int>& shown, int style) {
    s_config.fields = shown;
    s_config.style = style == 0 ? 1 : 0;
    WriteConfig(s_config);
    s_builtStyle = -1;  // rebuild
    Place();
  };
  ocpnios_ShowFieldSheet(spec);
}

void SaveRouteFields() {
  if (!pConfig) return;
  wxString f;
  for (int id : s_routeFields)
    for (size_t i = 0; i < std::size(kRouteFields); i++)
      if (kRouteFields[i] == id) f += (f.empty() ? "" : ",") + wxString(kRouteKeys[i]);
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kConfigPath);
  pConfig->Write("RouteFields", f);
  pConfig->SetPath(old);
  pConfig->Flush();
}

void ShowRouteSheet() {
  ocpnios_FieldSheet spec;
  spec.title = ocpnios_TrC("fieldsheet", "Route Box", "Routeblok");
  for (int id : kRouteFields) spec.all.push_back({id, FieldName(id)});
  spec.shown = s_routeFields;
  spec.changed = [](const std::vector<int>& shown, int) {
    s_routeFields = shown;
    SaveRouteFields();
    s_routeBuilt = -1;  // rebuild
    Place();
  };
  // Deactivate the route from here, as the plugin's console did (OCI-79).
  if (PluginRouteActive() || (g_pRouteMan && g_pRouteMan->GetpActiveRoute())) {
    ocpnios_FieldAction stop;
    stop.label = ocpnios_TrC("fieldsheet", "Deactivate", "Deactiveren");
    stop.destructive = true;
    stop.run = []() {
      // Close this sheet first: the route box goes away with the route.
      for (wxWindow* w : wxTopLevelWindows)
        if (auto* d = dynamic_cast<wxDialog*>(w); d && d->IsModal()) d->EndModal(wxID_OK);
      DeactivateRoute();
    };
    spec.actions.push_back(stop);
  }
  ocpnios_ShowFieldSheet(spec);
}

}  // namespace

// The floating status box on screen (global coordinates), or an empty rect: an iPad panel
// card keeps clear of it (window_fit.cpp, B-12).
QRect ocpnios_StatusBoxRect() {
  if (!s_panel || !s_panel->isVisible() || s_config.style != 1) return QRect();
  return QRect(s_panel->mapToGlobal(QPoint(0, 0)), s_panel->size());
}

// Start the status display (from ocpnios_OnStartupDone, app/ios/frame_ios.cpp).
void ocpnios_StatusPanelInit() {
  if (s_timer) return;
  if (!s_loaded) s_config = ReadConfig();
  s_loaded = true;
  qApp->installEventFilter(new ConsoleHider(qApp));
  s_timer = new QTimer(qApp);
  s_timer->setInterval(1000);
  QObject::connect(s_timer, &QTimer::timeout, qApp, []() {
    Place();
    ocpnios_ChartBarTick();  // app/ios/chart_bar_ios.cpp
    // A plugin pane added again (Tactics after Preferences or Vertical/Horizontal) is
    // dockable again, and a double tap on its title docked it over the toolbar (B-21):
    // floating and not dockable again within a second. Cheap when nothing changed.
    ocpnios_FloatPluginPanes(g_pauimgr);  // aui_panes_ios.cpp
  });
  s_timer->start();
  // Not directly: this can run while OpenCPN is building the status bar (resize in
  // progress, see MyFrame::ODoSetSize).
  QTimer::singleShot(0, qApp, []() { Place(); });
}

// Place the status display again right away (after rotating, map_controls_ios.cpp).
void ocpnios_StatusPanelRelayout() {
  if (s_timer) Place();
}

// Options > User Interface > Status Bar: style and fields, applied at once (iOS style,
// no Apply needed). Built into an empty page from options::IosApplyLook.
// Settings > Screen is one page (Xander, 28 Nov 2026): the status display is a section
// of it (options_ios.cpp, IosScreenForm). "Style" as a row of the form, the fields as a
// card of their own.
void ocpnios_StatusStyleRow(wxWindow* page, wxSizer* into) {
  // OpenCPN builds the Options dialog during startup, before ocpnios_StatusPanelInit.
  if (!s_loaded) s_config = ReadConfig();
  s_loaded = true;
  // One row: the label on the left, the segments on the right.
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  into->Add(row, 0, wxEXPAND | wxALL, 4);
  row->Add(new wxStaticText(page, wxID_ANY, Tr("Style", "Vorm")), 1, wxALIGN_CENTER_VERTICAL);
  // Two radio buttons side by side: fit_width turns them into an iOS segmented control.
  auto* seg = new wxBoxSizer(wxHORIZONTAL);
  auto* barBtn = new wxRadioButton(page, wxID_ANY, Tr("Bar", "Balk"), wxDefaultPosition,
                                   wxDefaultSize, wxRB_GROUP);
  auto* boxBtn = new wxRadioButton(page, wxID_ANY, Tr("Floating box", "Zwevend vak"));
  (s_config.style == 1 ? boxBtn : barBtn)->SetValue(true);
  seg->Add(barBtn, 0, wxALIGN_CENTER_VERTICAL);
  seg->Add(boxBtn, 0, wxALIGN_CENTER_VERTICAL);
  row->Add(seg, 0, wxALIGN_CENTER_VERTICAL);
  auto apply = [boxBtn](wxCommandEvent& e) {
    e.Skip();
    s_config.style = boxBtn->GetValue() ? 1 : 0;
    WriteConfig(s_config);
    s_builtStyle = -1;  // rebuild
    Place();
  };
  barBtn->Bind(wxEVT_RADIOBUTTON, apply);
  boxBtn->Bind(wxEVT_RADIOBUTTON, apply);
}

wxStaticBoxSizer* ocpnios_StatusFieldsCard(wxWindow* page) {
  if (!s_loaded) s_config = ReadConfig();
  s_loaded = true;
  auto* box = new wxStaticBoxSizer(wxVERTICAL, page, Tr("Status bar fields", "Velden statusbalk"));
  const wxString names[kFieldCount] = {
      Tr("Speed over ground (SOG)", "Snelheid over grond (SOG)"),
      Tr("Course over ground (COG)", "Koers over grond (COG)"),
      Tr("Heading (HDG)", "Koers (HDG)"),
      Tr("Position", "Positie"),
      Tr("Next waypoint: distance and bearing", "Volgend waypoint: afstand en peiling"),
      Tr("Distance to destination", "Afstand tot bestemming"),
      Tr("ETA at destination", "ETA bestemming")};
  std::vector<wxCheckBox*> checks;
  for (int i = 0; i < kFieldCount; i++) {
    auto* cb = new wxCheckBox(box->GetStaticBox(), wxID_ANY, names[i]);
    cb->SetValue(std::find(s_config.fields.begin(), s_config.fields.end(), i) !=
                 s_config.fields.end());
    box->Add(cb, 0, wxEXPAND | wxALL, 6);
    checks.push_back(cb);
  }
  auto apply = [checks](wxCommandEvent& e) {
    e.Skip();
    // The order stays (Status Box sheet, B-19): a field switched on goes at the end.
    std::vector<int> fields;
    for (int i : s_config.fields)
      if (i >= 0 && i < kFieldCount && checks[i]->GetValue()) fields.push_back(i);
    for (int i = 0; i < kFieldCount; i++)
      if (checks[i]->GetValue() && std::find(fields.begin(), fields.end(), i) == fields.end())
        fields.push_back(i);
    s_config.fields = fields;
    WriteConfig(s_config);
    s_builtStyle = -1;  // rebuild
    Place();
  };
  for (wxCheckBox* cb : checks) cb->Bind(wxEVT_CHECKBOX, apply);
  return box;
}

// Own tests only (test_screen_ios.cpp): the sheet a long press on the status box opens.
void ocpnios_TestStatusSheet() { ShowStatusSheet(); }

wxString ocpnios_StatusPageTitle() { return Tr("Status Bar", "Statusbalk"); }

// A plugin label at the left edge of the chart (the GRIB message bar, GribOverlayFactory
// DrawMessageWindow) would sit under the status box when that box is low on the left,
// as it is on an iPad. Returns the label's top in canvas points: as asked, or moved up
// until it clears the floating boxes and panels.
int ocpnios_CanvasLabelTop(wxWindow* canvas, int top, int width, int height) {
  QMainWindow* mw = MainWindow();
  QWidget* cw = canvas ? canvas->GetHandle() : nullptr;
  if (!mw || !cw || width <= 0 || height <= 0) return top;
  std::vector<QRect> boxes;
  for (QWidget* w : {(QWidget*)s_panel.data(), (QWidget*)s_route.data()})
    if (w && w->isVisible()) boxes.push_back(QRect(w->mapToGlobal(QPoint(0, 0)), w->size()));
  for (const QRect& o : ocpnios_OverlayObstacles())
    boxes.push_back(QRect(mw->mapToGlobal(o.topLeft()), o.size()));
  // Narrow panels over the chart, such as the GRIB panel itself on an iPad. A sheet as
  // wide as the chart (the same panel on an iPhone) covers the label as before.
  for (QWidget* win : QApplication::topLevelWidgets()) {
    if (win == mw || !win->isVisible() || win->isMinimized()) continue;
    const Qt::WindowType type = win->windowType();
    if (type == Qt::Popup || type == Qt::ToolTip) continue;
    if (win->frameGeometry().width() * 10 >= cw->width() * 9) continue;
    boxes.push_back(win->frameGeometry());
  }
  const QPoint origin = cw->mapToGlobal(QPoint(0, 0));
  constexpr int kGap = 6;
  QRect r(origin.x(), origin.y() + top, width, height);
  for (size_t pass = 0; pass <= boxes.size(); pass++) {
    bool moved = false;
    for (const QRect& b : boxes) {
      if (!r.intersects(b)) continue;
      r.moveBottom(b.top() - kGap - 1);
      moved = true;
    }
    if (!moved) break;
  }
  return std::max(0, r.top() - origin.y());
}


// autopilot_route_pi hands its active route to the route box (patch 0003 of that plugin,
// OCI-79); nullptrs when it is unloaded.
extern "C" void ocpnios_RegisterPluginRoute(bool (*info)(double*, double*, double*),
                                            void (*deactivate)()) {
  ocpnios_apr_route_info = info;
  ocpnios_apr_deactivate = deactivate;
  if (info) QTimer::singleShot(0, qApp, []() { HandOverRoute(); });  // after its Init
}
// The plugin ended the route itself (patch 0006 of that plugin, OCI-157). Called from within
// the plugin's work: the message comes after it.
extern "C" void ocpnios_PluginRouteEnded(const char* route, bool arrived) {
  const wxString guid = wxString::FromUTF8(route);
  QTimer::singleShot(0, qApp, [guid, arrived]() { RouteEnded(guid, arrived); });
}
// The route and waypoint it follows (patch 0005 of that plugin, OCI-126).
extern "C" void ocpnios_RegisterPluginRouteIds(bool (*ids)(char*, char*, int)) {
  ocpnios_apr_route_ids = ids;
}

#endif  // __OCPN__IOS__

// Own tests only (test_actions_ios.cpp, route-volgen): what the boxes show for the route, with
// the position, to check the figures.
void ocpnios_TestRouteFigures(const char* when) {
  const Followed f = FollowedNow();
  auto u = [](int field) { return Value(field).toUtf8(); };
  wxLogMessage("ocpnios test: route figures %s: lat %.6f lon %.6f sog %.3f cog %.1f | followed %d "
               "next '%s' rng %.5f total %.5f | BRG %s XTE %s VMG %s RNG %s TTG %s DEST %s TTD %s "
               "ETA %s",
               when, gLat, gLon, gSog, gCog, ocpnios_FollowedRoute() ? 1 : 0, f.name, f.rng,
               f.total, u(kBrg).constData(), u(kXte).constData(), u(kVmg).constData(),
               u(kRng).constData(), u(kTtg).constData(), u(kDest).constData(), u(kTtd).constData(),
               u(kEta).constData());
}

// Deactivate in the menu of a route that autopilot_route_pi follows (canvas_menu.cpp,
// routemanagerdialog.cpp): as the route box does.
void ocpnios_DeactivateRoute() { DeactivateRoute(); }

// Own tests only (test_actions_ios.cpp): Deactivate in the route box's sheet (OCI-122).
void ocpnios_TestRouteBoxDeactivate() {
  auto state = [](const char* when) {
    double b, x, r;
    const bool plugin = ocpnios_apr_route_info && ocpnios_apr_route_info(&b, &x, &r);
    wxLogMessage("ocpnios test: route box %s: OpenCPN route %s, plugin route %s", when,
                 g_pRouteMan && g_pRouteMan->GetpActiveRoute() ? "active" : "none",
                 plugin ? "followed" : "none");
  };
  state("before Deactivate");
  DeactivateRoute();
  // The plugin hears of it by message: look again a moment later.
  QTimer::singleShot(2000, qApp, [state]() { state("2 s after Deactivate"); });
}

// The bearing and range of the route box to the next waypoint, for Tactics while the boat sends
// no RMB (tactics_pi, OCI-164): its polar on the chart waited for one with a route active here.
bool ocpnios_OwnRouteBearing(double* brg, double* rng, wxString* to) {
  const RouteNow r = CurrentRoute();
  if (!r.ok || !std::isfinite(r.toWpt) || !std::isfinite(r.rng)) return false;
  *brg = r.toWpt;
  *rng = r.rng;
  *to = wxString();
  if (g_pRouteMan && g_pRouteMan->GetpActivePoint()) *to = g_pRouteMan->GetpActivePoint()->GetName();
  else if (const Followed f = FollowedNow(); f.ok) *to = f.name;
  return true;
}
