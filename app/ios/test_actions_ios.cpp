// Own tests only: the actions of the visual set with a filled test config
// (scripts/visuele-set-acties.txt, scripts/testconfig-gevuld/). OCPNIOS_TEST_SCREEN
// "actie:<name>" does what a user's taps would do and logs "opened" (test_screen_ios.cpp)
// once the result or the message is on screen. Without the variable nothing here runs; the
// actions also need OCPNIOS_TEST_CONFIG=1 (the filled config), as they change routes,
// connections and plugins.
//   catalogus-openen          Download Charts, "Testwater binnen" (or OCPNIOS_TEST_CATALOGUE):
//                             its charts
//   catalogus-niet-bijgewerkt Download Charts, "Testwater kust" (not fetched yet): the app
//                             fetches it as it opens; its charts or the message
//   catalogus-bijwerken       "Testwater kust", then "Update Catalog": result or message
//   catalogus-oud-bijwerken   "Testwater oude installatie" (old container, 404): the message
//   catalogus-toevoegen       "Add new catalogue": the form
//   catalogus-map             the same form, page "Custom", "Select a different directory":
//                             the system's folder picker (OCI-123); logs when it was asked
//   kaart-downloaden          "Testwater binnen", the first chart not up to date: after the
//                             download, the result or the message
//   kaart-downloaden-gereed   the same in the catalogue OCPNIOS_TEST_CATALOGUE (default
//                             "Testwater binnen"), then Done: the chart once the chart
//                             database update is over (logs "Done after download")
//   knopuitleg                the tooltip of the first toolbar button, as when a pointer stays on it (OCI-98)
//   enc-voorbereiden          prepares all ENC charts, as after a chart database update; logs when done
//   centreren                 jumps as "Centre view on position" does (MyFrame::JumpToPosition),
//                             far to the N, S, E, W and diagonally at 52 N and at the equator,
//                             and one short jump; logs the centre 0.3 s and 2 s after each jump
//                             and how far it is from the target (OCI-204); the last two as the
//                             Route & Mark Manager centres a mark
//   kaartdb-herbouwen         rebuilds the chart database OCPNIOS_TEST_REPEAT times (default 20),
//                             each time while the previous rebuild still reads charts, so the old
//                             database is deleted under its worker threads (OCI-216); logs
//                             whether it was busy each time and "opened" when the app is still there
//   kaartdb-afsluiten         rebuilds the chart database and quits the app after
//                             OCPNIOS_TEST_DELAY_MS (default 500), as iOS does when the app is
//                             swiped away; logs whether the database was still reading (OCI-216)
//   route-aanmaken            New route, two points tapped: the chart while making it
//   route-aangemaakt          the same, finished: the Route Manager with the new route
//   route-actief              the same, finished and activated: the chart with the route box
//   route-deactiveren         route-actief, then after 8 s Deactivate as in the route box's sheet:
//                             the chart without the route and its line (OCI-122)
//   route-afronden-in-vraag   the same, unfinished; a tap on its first point asks "Use nearby
//                             waypoint?", and while it is open the route is finished (as the
//                             chart menu's End Route can do, opened by the long press that
//                             asked). Answered with Yes; logs "opened" when the app is still
//                             there (TestFlight crash of 13.1.1, opencpn-ios issue 7).
//   route-afronden-in-gcvraag the same, but the tap is on a free spot and the leg is made a Great
//                             Circle one (as the rubber band does for a long leg), so the question
//                             is the Great Circle one; answered No. Logs the number of waypoints
//                             before and after: the new point must not stay behind.
//   lang-zonder-menu          the chart's right button down is eaten (no menu on a long press);
//                             logs the chart centre every 2 s, for a long press and drag by hand
//   route-gcvraag-klaar       the same route and Great Circle leg, then nothing: logs a free spot in
//                             screen points, for a long press there by hand (simulator), which asks
//                             the Great Circle question and opens the chart menu.
//   verbinding-toevoegen      Connections, a new TCP connection 127.0.0.1:20110, Done: the list
//   plugin-uit, plugin-aan    Settings > Plugins: Dashboard off, or off and on again
//   ais-doelinfo              the AIS target list, the first target, Target info
//   polar-laden               Polar, Load: the file in OCPNIOS_TEST_POLAR (Documents/polar.csv)
//   tactics-polar-laden       Tactics settings, Performance Parameters, Load: the same file
//   tactics-snel              the quick screen of the Tactics panel, left open
//   tactics-rij, tactics-kolom Tactics' settings (its quick screen with one panel), Layout Row or
//                             Column, Done: the panel as it is drawn then (OCI-117)
//   plugin-voorkeuren         the preferences of the plugin with the name in OCPNIOS_TEST_PLUGIN
//   plugins-ronde             Settings > Plugins: every plugin that is off is switched on, then
//                             what it opened (new windows) and whether it has a toolbar button
//                             are logged, and it is switched off again (OCI-127)
//   plugin-aan-sluiten        Settings > Plugins: OCPNIOS_TEST_PLUGIN switched on, Settings closed
//                             with Done: the chart then, new windows and toolbar logged (OCI-127)
//                             (OCPNIOS_TEST_PLUGIN_OFF=1: switched off)
//   panelen-tactics-dashboard Tactics' panel, then the Dashboard's, with their toolbar buttons:
//                             the chart with both, their windows logged (OCI-83). With
//                             OCPNIOS_TEST_MAAN=1 then the toolbar's colour scheme button;
//                             with OCPNIOS_TEST_PREFS=1 the Dashboard's preferences, Cancel
//                             (=ok: OK, which applies them). OCPNIOS_TEST_PANEL_PRESS=1: a
//                             long press on the Dashboard's panel, the window it opens logged.
//   instellingen-meten        Settings opened from the toolbar and closed, five times (Done three
//                             times, then Cancel twice): per time the milliseconds of the tap itself,
//                             until Settings is painted, of Done/Cancel itself and until the chart is
//                             painted again (OCI-124)
//   instellingen-schaal       the same five times with Done only, logging the chart scale before and
//                             after each; first the scale 1:OCPNIOS_TEST_SCALE when set (OCI-208)
//   kaartgroep                over the middle of the first chart at 1:OCPNIOS_TEST_SCALE (default
//                             1:500000): adds a group with its directory and one with another
//                             directory, switches to each for 4 s and back as the chart menu does,
//                             logging the scale and reference chart (OCI-208)
//   grib-openen, grib-kapot   the GRIB panel, Documents/GRIB/noordzee_gfs.grb2 or kapot.grb2
//   grib-ophalen              the same file, then "Get forecast..."
//                             (the panel names a broken file in its title; no message)
//   radar-emulator            the radar button, then transmit: radar_pi's own emulator. Not a
//                             user's tap (OCPNIOS_TEST_NOT_A_TAP): no real radar is woken or
//                             switched on; the emulator sends nothing.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#include "gl_headers.h"  // Must come before anything using GL stuff

#include <malloc/malloc.h>

#include <algorithm>
#include <cstdlib>
#include <CoreFoundation/CoreFoundation.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <QAbstractButton>
#include <QElapsedTimer>
#include <QEvent>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QEventLoop>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QHelpEvent>
#include <QTimer>
#include <QWidget>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/radiobut.h>
#include <wx/stdpaths.h>
#include <wx/textctrl.h>
#include <wx/toplevel.h>
#include <wx/weakref.h>
#include <wx/translation.h>

#include "ais_target_list_dlg.h"
#include "chartdb.h"
#include "options.h"
#include "chcanv.h"
#include "send_to_gps_dlg.h"  // naar-gps
#include "gl_chart_canvas.h"  // glChartCanvas (instellingen-meten)
#include "connection_edit.h"
#include "model/geodesic.h"  // centreren
#include "model/idents.h"  // ID_ROUTE, ID_ROUTEMANAGER
#include "model/plugin_loader.h"  // PluginLoader
#include "model/route.h"
#include "model/route_point.h"
#include "model/routeman.h"  // g_pRouteMan, pRouteList
#include "model/own_ship.h"  // gLat, gLon
#include "model/select.h"
#include "ocpn_frame.h"
#include "ocpn_platform.h"  // g_Platform
#include "pluginmanager.h"  // g_pi_manager
#include "toolbar_ios.h"   // ocpnios_ToolbarPlugins (plugins-ronde)

wxString ocpnios_DoneText();  // ios_tr.cpp

bool ocpnios_TestToolbar(const wxString& what);              // toolbar_ios.cpp
bool ocpnios_TestOpenCatalogue(const wxString& name);         // chartdldr_ios.cpp
bool ocpnios_TestChartsShown();                               // chartdldr_ios.cpp
bool ocpnios_TestDownloading();                               // chartdldr_ios.cpp
bool ocpnios_TestPress(bool add);                             // chartdldr_ios.cpp
bool ocpnios_TestDownloadFirst();                             // chartdldr_ios.cpp
void ocpnios_TestRouteBoxDeactivate();                        // status_panel.cpp
bool ocpnios_TestQuickLayout(int style);                      // dashboard_prefs_ios.cpp
void ocpnios_TestLongPress(QWidget* target, const QPointF& global);  // pinch_zoom.cpp

void ocpnios_NoteTap();  // window_fit.cpp
void ocpnios_TestRouteFigures(const char* when);  // status_panel.cpp

namespace {

using Done = std::function<void(bool)>;
using OpenSettingsFn = std::function<void(const wxString&, std::function<void()>)>;

// Try f every half second until it says done, at most n times.
void Retry(int n, std::function<bool()> f, Done done) {
  if (f()) return done(true);
  if (n <= 0) return done(false);
  QTimer::singleShot(500, qApp, [n, f, done]() { Retry(n - 1, f, done); });
}

// A modal window (a message, a form) is open.
QWidget* ModalUp() {
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible() && top->isModal()) return top;
  return nullptr;
}

// A wx window by its name, in any open window.
wxWindow* FindNamed(const wxString& name) {
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible()) continue;
    if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(top))
      if (wxWindow* f = w->FindWindow(name)) return f;
  }
  return nullptr;
}

template <class T>
T* FindOfType(wxWindow* root) {
  if (!root) return nullptr;
  if (auto* t = dynamic_cast<T*>(root)) return t;
  for (wxWindow* c : root->GetChildren())
    if (T* t = FindOfType<T>(c)) return t;
  return nullptr;
}
template <class T>
T* FindOpen() {
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible())
      if (T* t = FindOfType<T>(wxWindow::QtRetrieveWindowPointer(top))) return t;
  return nullptr;
}

// After `ms`, from a timer of the system's run loop, as a tap comes in: code that runs inside a
// Qt timer or a posted event keeps the other Qt timers waiting in a nested loop (wxYield).
void Later(int ms, std::function<void()> f) {
  CFRunLoopTimerRef t = CFRunLoopTimerCreateWithHandler(
      nullptr, CFAbsoluteTimeGetCurrent() + ms / 1000.0, 0, 0, 0, ^(CFRunLoopTimerRef) { f(); });
  CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopCommonModes);
  CFRelease(t);
}

void Press(wxButton* b) {
  if (!b) return;
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
}

// A wx button in an open window by its (translated) label.
wxButton* ButtonLabelled(const wxString& label, const wxString& domain = wxEmptyString) {
  const wxString want = domain.empty() ? wxGetTranslation(label) : wxGetTranslation(label, domain);
  std::function<wxButton*(wxWindow*)> walk = [&](wxWindow* w) -> wxButton* {
    if (!w) return nullptr;
    if (auto* b = dynamic_cast<wxButton*>(w))
      if (b->IsShown() && (b->GetLabel() == want || b->GetLabel() == label)) return b;
    for (wxWindow* c : w->GetChildren())
      if (wxButton* b = walk(c)) return b;
    return nullptr;
  };
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible())
      if (wxButton* b = walk(wxWindow::QtRetrieveWindowPointer(top))) return b;
  return nullptr;
}

// After f's result is on screen: a second for it to settle, then the log.

void Settle(Done log, bool ok) {
  QTimer::singleShot(1000, qApp, [log, ok]() { log(ok); });
}

void Catalogue(const wxString& name, OpenSettingsFn open, Done then) {
  open("kaarten-getij/downloaden", [name, then]() {
    Retry(20, [name]() { return ocpnios_TestOpenCatalogue(name); },
          [then](bool ok) {
            if (!ok) return then(false);
            // Its charts, or a message (fetching failed).
            Retry(60, []() { return ModalUp() || (ocpnios_TestChartsShown() && !ocpnios_TestDownloading()); },
                  then);
          });
  });
}

// Two taps on the chart, as making a route takes them.
void TapChart(ChartCanvas* cc, const wxPoint& at) {
  wxMouseEvent down(wxEVT_LEFT_DOWN);
  down.SetPosition(at);
  down.SetEventObject(cc);
  down.SetLeftDown(true);
  wxMouseEvent up(wxEVT_LEFT_UP);
  up.SetPosition(at);
  up.SetEventObject(cc);
  // Qt moves the pointer to a touch before the press. The chart bar takes the first event
  // outside it (Piano::MouseEvent, "leaving"): without the move that was the press.
  wxMouseEvent move(wxEVT_MOTION);
  move.SetPosition(at);
  move.SetEventObject(cc);
  cc->GetEventHandler()->ProcessEvent(move);
  cc->GetEventHandler()->ProcessEvent(down);
  cc->GetEventHandler()->ProcessEvent(up);
}

// The routes an earlier run of these hooks made: removed first, so that the list and the
// chart show one test route (test config only: OCPNIOS_TEST_SCREEN).
const char* kTestRoute = "Testroute actie";
void RemoveTestRoutes() {
  if (!pRouteList || !g_pRouteMan) return;
  std::vector<Route*> old;
  for (Route* r : *pRouteList)
    if (r && r->m_RouteNameString == kTestRoute) old.push_back(r);
  // Their points as well: they stay behind as loose marks otherwise (after a delete, or
  // from a route left unfinished).
  std::vector<RoutePoint*> pts;
  for (Route* r : old)
    for (RoutePoint* rp : *r->pRoutePointList) pts.push_back(rp);
  for (Route* r : old) g_pRouteMan->DeleteRoute(r);
  if (pWayPointMan && pWayPointMan->GetWaypointList())
    for (RoutePoint* rp : pts) {
      bool still = false;
      for (RoutePoint* w : *pWayPointMan->GetWaypointList()) still = still || w == rp;
      if (!still) continue;
      wxArrayPtrVoid* in = g_pRouteMan->GetRouteArrayContaining(rp);
      const bool used = in && in->GetCount() > 0;
      delete in;
      if (!used) pWayPointMan->DestroyWaypoint(rp);
    }
}

// Two places on the chart without a route point or mark within 80 px: a tap there makes
// a new point (near one OpenCPN asks "use nearby route point?", a native alert).
std::vector<wxPoint> FreePlaces(ChartCanvas* cc) {
  std::vector<wxPoint> used;
  if (pWayPointMan && pWayPointMan->GetWaypointList())
    for (RoutePoint* rp : *pWayPointMan->GetWaypointList()) {
      wxPoint p;
      // GetCanvasPointPix gives physical pixels; the taps are logical ones.
      const double s = std::max(1.0, cc->GetContentScaleFactor());
      if (rp && cc->GetCanvasPointPix(rp->m_lat, rp->m_lon, &p))
        used.push_back(wxPoint(int(p.x / s), int(p.y / s)));
    }
  const wxSize sz = cc->GetClientSize();
  // OpenCPN asks within its select radius (GetSelectRadiusPix, large on a touch screen).
  const int r = std::max(80, int(g_Platform->GetSelectRadiusPix()) + 20);
  std::vector<wxPoint> free;
  for (int gy = 2; gy <= 8 && free.size() < 2; gy++)
    for (int gx = 2; gx <= 8 && free.size() < 2; gx++) {
      const wxPoint c(sz.x * gx / 10, sz.y * gy / 10);
      bool near = false;
      for (const wxPoint& u : used)
        if ((u.x - c.x) * (u.x - c.x) + (u.y - c.y) * (u.y - c.y) < r * r) near = true;
      for (const wxPoint& f : free)
        if ((f.x - c.x) * (f.x - c.x) + (f.y - c.y) * (f.y - c.y) < 2 * r * r) near = true;
      if (!near) free.push_back(c);
    }
  return free;
}

void MakeRoute(Done then) {
  RemoveTestRoutes();
  ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
  if (!cc || !ocpnios_TestToolbar(wxString::Format("id:%d", ID_ROUTE))) return then(false);
  wxWeakRef<ChartCanvas> wc(cc);
  QTimer::singleShot(800, qApp, [wc, then]() {
    if (!wc) return then(false);
    // The toolbar's route button did not start one here: what that button does.
    if (wc->m_routeState == 0) wc->StartRoute();
    const std::vector<wxPoint> at = FreePlaces(wc.get());
    if (at.size() < 2) return then(false);
    TapChart(wc.get(), at[0]);
    // Named at once: the next run removes it by that name, also when this run is stopped
    // before the route is finished.
    if (wc->m_pMouseRoute) wc->m_pMouseRoute->m_RouteNameString = kTestRoute;
    QTimer::singleShot(600, qApp, [wc, at, then]() {
      if (!wc) return then(false);
      TapChart(wc.get(), at[1]);
      QTimer::singleShot(600, qApp, [wc, then]() {
        then(wc && wc->m_routeState > 1 && wc->m_pMouseRoute);
      });
    });
  });
}

void OpenGribFile(const wxString& file, Done log) {
  const wxString path = wxStandardPaths::Get().GetDocumentsDir() + "/GRIB/" + file;
  if (!ocpnios_TestToolbar("grib_pi")) return log(false);
  Retry(
      20,
      [path]() {
        // The panel's "open file" button (grib_pi GRIBUICtrlBarBase, ID_BTNOPENFILE 1010).
        for (QWidget* top : QApplication::topLevelWidgets()) {
          if (!top->isVisible()) continue;
          wxWindow* w = wxWindow::QtRetrieveWindowPointer(top);
          if (wxWindow* b = w ? w->FindWindow(1010) : nullptr) {
            setenv("OCPNIOS_TEST_PICK", path.utf8_str().data(), 1);
            wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
            ev.SetEventObject(b);
            wxWeakRef<wxWindow> wb(b);
            wxTheApp->CallAfter([wb, ev]() mutable {
              if (wb) wb->GetEventHandler()->ProcessEvent(ev);
            });
            return true;
          }
        }
        return false;
      },
      [log](bool ok) {
        if (!ok) return log(false);
        // The panel shows the file, or "no valid GRIB file" in its title (no message window):
        // four seconds for it to load.
        QTimer::singleShot(4000, qApp, [log]() {
          unsetenv("OCPNIOS_TEST_PICK");  // not taken (no picker shown): not for a later pick
          log(true);
        });
      });
}

// The switch of a plugin's row in Settings > Plugins (plugin_rows_ios.cpp names it by the
// plugin's common name), the first whose name contains `part`.
wxCheckBox* PluginSwitch(const wxString& part) {
  const QString want = QString::fromUtf8(part.utf8_str().data());
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible()) continue;
    for (QWidget* q : top->findChildren<QWidget*>()) {
      const QString n = q->property("ocpnios_plugin_switch").toString();
      if (n.isEmpty() || !n.contains(want, Qt::CaseInsensitive) || !q->isVisible()) continue;
      if (auto* cb = dynamic_cast<wxCheckBox*>(wxWindow::QtRetrieveWindowPointer(q))) return cb;
    }
  }
  return nullptr;
}

void TogglePlugin(const wxString& part, bool on, Done then) {
  Retry(
      10, [part]() { return PluginSwitch(part) != nullptr; },
      [part, on, then](bool ok) {
        wxCheckBox* sw = ok ? PluginSwitch(part) : nullptr;
        if (!sw) return then(false);
        if (sw->GetValue() == on) return then(true);
        sw->SetValue(on);
        wxCommandEvent ev(wxEVT_CHECKBOX, sw->GetId());
        ev.SetEventObject(sw);
        ev.SetInt(on ? 1 : 0);
        sw->GetEventHandler()->ProcessEvent(ev);
        QTimer::singleShot(1500, qApp, [then]() { then(true); });
      });
}


// A button by its label in an open window whose title is `title`, also when hidden (the
// Polar window keeps Load in its "..." menu, polar_ios.cpp).
wxButton* ButtonIn(const wxString& title, const wxString& label) {
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible()) continue;
    auto* tl = dynamic_cast<wxTopLevelWindow*>(wxWindow::QtRetrieveWindowPointer(top));
    if (!tl || !tl->GetTitle().Contains(title)) continue;
    std::function<wxButton*(wxWindow*)> walk = [&](wxWindow* w) -> wxButton* {
      if (auto* b = dynamic_cast<wxButton*>(w))
        if (b->GetLabel().Contains(label)) return b;
      for (wxWindow* c : w->GetChildren())
        if (wxButton* b = walk(c)) return b;
      return nullptr;
    };
    if (wxButton* b = walk(tl)) return b;
  }
  return nullptr;
}

// Load a polar file the way a tap on Load does: the picker's choice is the path in
// OCPNIOS_TEST_POLAR (default Documents/polar.csv), which goes through the picker's own
// handling of a chosen file (file_picker.mm).
void PolarLoad(const wxString& title, const wxString& label, Done log) {
  const char* e = std::getenv("OCPNIOS_TEST_POLAR");
  const wxString path =
      e ? wxString::FromUTF8(e) : wxStandardPaths::Get().GetDocumentsDir() + "/polar.csv";
  Retry(
      20, [title, label]() { return ButtonIn(title, label) != nullptr; },
      [title, label, path, log](bool ok) {
        if (!ok) return log(false);
        wxWeakRef<wxButton> wb(ButtonIn(title, label));
        setenv("OCPNIOS_TEST_PICK", path.utf8_str().data(), 1);
        wxLogMessage("ocpnios test: %s > %s, pick %s", title, label, path);
        // After this callback, as a tap: Load may wait in a modal loop of its own.
        wxTheApp->CallAfter([wb]() {
          wxWindow* top = wb ? wxGetTopLevelParent(wb.get()) : nullptr;
          if (wb) Press(wb.get());
          wxLogMessage("ocpnios test: load returned");
          // What the window shows as the file now (Tactics: its polar file field).
          std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
            if (auto* t = dynamic_cast<wxTextCtrl*>(w))
              if (t->GetValue().Lower().EndsWith(".csv") || t->GetValue().Lower().EndsWith(".pol"))
                wxLogMessage("ocpnios test: field shows %s", t->GetValue());
            for (wxWindow* c : w->GetChildren()) walk(c);
          };
          if (top) walk(top);
        });
        QTimer::singleShot(4000, qApp, [log]() {
          unsetenv("OCPNIOS_TEST_PICK");
          log(true);
        });
      });
}

// The time since `clock` when `w` is next painted (OCI-124), once; -1 after 5 s without.
class FirstPaint : public QObject {
 public:
  FirstPaint(QWidget* w, std::shared_ptr<QElapsedTimer> clock, std::function<void(qint64)> then)
      : QObject(w), clock_(clock), then_(then) {
    w->installEventFilter(this);
    QTimer::singleShot(5000, this, [this]() { Report(-1); });
  }
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() == QEvent::Paint || e->type() == QEvent::UpdateRequest) Report(clock_->elapsed());
    return false;
  }

 private:
  void Report(qint64 ms) {
    if (done_) return;
    done_ = true;
    auto then = then_;
    deleteLater();
    then(ms);
  }
  std::shared_ptr<QElapsedTimer> clock_;
  std::function<void(qint64)> then_;
  bool done_ = false;
};

// The time since `clock` when Settings is shown, checked at every free moment; -1 after 10 s.
void WhenShown(std::shared_ptr<QElapsedTimer> clock, int tries, std::function<void(qint64)> then) {
  if (g_options && g_options->IsShown()) return then(clock->elapsed());
  if (clock->elapsed() > 10000) return then(-1);
  QTimer::singleShot(0, qApp, [clock, tries, then]() { WhenShown(clock, tries + 1, then); });
}

// One opening and closing of Settings for instellingen-meten, then the next (n left).
void MeasureSettings(int i, int n, Done log, bool doneOnly = false) {
  if (i >= n) return log(true);
  QTimer::singleShot(2500, qApp, [i, n, log, doneOnly]() {
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    // The toolbar posts the tap as an event (toolbar_ios.cpp Activate): the time until
    // Settings is shown is the work of opening it.
    ocpnios_NoteTap();
    ocpnios_TestToolbar(wxString::Format("id:%d", ID_SETTINGS));
    WhenShown(clock, 0, [i, n, log, clock, doneOnly](qint64 tapMs) {
    QWidget* sw = g_options ? static_cast<QWidget*>(g_options->GetHandle()) : nullptr;
    if (tapMs < 0 || !sw) {
      wxLogMessage("ocpnios test: instellingen-meten %d: Settings did not open", i + 1);
      return log(false);
    }
    new FirstPaint(sw, clock, [i, n, log, tapMs, doneOnly](qint64 paintMs) {
      QTimer::singleShot(1500, qApp, [i, n, log, tapMs, paintMs, doneOnly]() {
        // Cancel when the header has one (it is "Back" on a section page), otherwise Done.
        const bool cancel = !doneOnly && i >= 3 && ButtonLabelled("Cancel") != nullptr;
        wxButton* b = cancel ? ButtonLabelled("Cancel") : ButtonLabelled(ocpnios_DoneText());
        if (!b) {
          wxLogMessage("ocpnios test: instellingen-meten %d: no %s button", i + 1,
                       cancel ? "Cancel" : "Done");
          return log(false);
        }
        ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
        const double before = cc ? cc->GetVPScale() : 0;
        // The chart is drawn by its GL canvas when there is one.
        wxWindow* chart = cc && cc->GetglCanvas() ? static_cast<wxWindow*>(cc->GetglCanvas())
                                                  : static_cast<wxWindow*>(cc);
        QWidget* cw = chart ? static_cast<QWidget*>(chart->GetHandle()) : nullptr;
        auto clock2 = std::make_shared<QElapsedTimer>();
        clock2->start();
        ocpnios_NoteTap();
        Press(b);
        // Done lets the sheet go down first and does its work after that.
        while (g_options && g_options->IsShown() && clock2->elapsed() < 10000)
          QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        const qint64 closeMs = clock2->elapsed();
        auto report = [i, n, log, tapMs, paintMs, closeMs, cancel, doneOnly, before](qint64 freeMs,
                                                                                  qint64 chartMs) {
          ChartCanvas* c = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
          if (c && before > 0)
            wxLogMessage("ocpnios test: instellingen-schaal %d: scale 1:%.0f before, 1:%.0f after, %+.3f %%",
                         i + 1, c->GetCanvasScaleFactor() / before,
                         c->GetCanvasScaleFactor() / c->GetVPScale(),
                         (c->GetVPScale() / before - 1) * 100);
          wxLogMessage(
              "ocpnios test: instellingen-meten %d open tap %lld ms, painted %lld ms; %s %lld ms, "
              "free %lld ms, chart painted %lld ms",
              i + 1, (long long)tapMs, (long long)paintMs, cancel ? "Cancel" : "Done",
              (long long)closeMs, (long long)freeMs, (long long)chartMs);
          MeasureSettings(i + 1, n, log, doneOnly);
        };
        auto freeMs = std::make_shared<qint64>(-1);
        QTimer::singleShot(0, qApp, [clock2, freeMs]() { *freeMs = clock2->elapsed(); });
        if (!cw) return report(*freeMs, -1);
        new FirstPaint(cw, clock2, [report, freeMs](qint64 chartMs) {
          // The free moment comes before the paint; wait for it when the paint came first.
          QTimer::singleShot(0, qApp, [report, freeMs, chartMs]() { report(*freeMs, chartMs); });
        });
      });
    });
    });
  });
}

}  // namespace

// From test_screen_ios.cpp: true when `name` is an action of this file. log(ok) logs
// "opened" or "not found"; openSettings(path, then) opens a Settings page as the
// "instellingen/<path>" screens do and calls then once it is there.
bool ocpnios_TestAction(const wxString& name, Done log, OpenSettingsFn openSettings) {
  // Only with the filled test config (OCPNIOS_TEST_CONFIG=1 beside OCPNIOS_TEST_SCREEN): the
  // actions change routes, connections and plugins, never on a device with real data.
  if (!std::getenv("OCPNIOS_TEST_CONFIG") || std::string(std::getenv("OCPNIOS_TEST_CONFIG")) != "1") {
    wxLogMessage("ocpnios test screen: actie:%s needs OCPNIOS_TEST_CONFIG=1", name);
    log(false);
    return true;
  }
  if (name == "catalogus-openen") {
    const char* c = std::getenv("OCPNIOS_TEST_CATALOGUE");
    Catalogue(c ? wxString::FromUTF8(c) : wxString("Testwater binnen"), openSettings,
              [log](bool ok) { Settle(log, ok); });
  } else if (name == "catalogus-niet-bijgewerkt") {
    Catalogue("Testwater kust", openSettings, [log](bool ok) { Settle(log, ok); });
  } else if (name == "catalogus-bijwerken") {
    Catalogue("Testwater kust", openSettings, [log](bool ok) {
      if (!ok || ModalUp() || !ocpnios_TestPress(false)) return Settle(log, ok);
      // The plugin fetches again: its message, or the charts once it is done.
      QTimer::singleShot(1000, qApp, [log]() {
        Retry(60, []() { return ModalUp() || (ocpnios_TestChartsShown() && !ocpnios_TestDownloading()); },
              [log](bool ok2) { Settle(log, ok2); });
      });
    });
  } else if (name == "catalogus-oud-bijwerken") {
    openSettings("kaarten-getij/downloaden", [log]() {
      Retry(20, []() { return ocpnios_TestOpenCatalogue("Testwater oude installatie"); },
            [log](bool ok) {
              if (!ok) return log(false);
              Retry(40, []() { return ModalUp() != nullptr; }, [log](bool ok2) { Settle(log, ok2); });
            });
    });
  } else if (name == "catalogus-toevoegen") {
    openSettings("kaarten-getij/downloaden", [log]() {
      Retry(20, []() { return ocpnios_TestPress(true); }, [log](bool ok) {
        if (!ok) return log(false);
        Retry(20, []() { return ModalUp() != nullptr; }, [log](bool ok2) { Settle(log, ok2); });
      });
    });
  } else if (name == "catalogus-map") {
    openSettings("kaarten-getij/downloaden", [log]() {
      Retry(20, []() { return ocpnios_TestPress(true); }, [log](bool ok) {
        if (!ok) return log(false);
        Retry(20, []() { return ModalUp() != nullptr; }, [log](bool ok2) {
          if (!ok2) return log(false);
          // The form's notebook to "Custom", then its folder button, posted so the
          // picker's own wait does not hold up this test.
          wxDialog* dlg = nullptr;
          for (wxWindow* w : wxTopLevelWindows)
            if (auto* d = dynamic_cast<wxDialog*>(w); d && d->IsShown() && d->IsModal()) dlg = d;
          wxNotebook* nb = nullptr;
          wxButton* dirButton = nullptr;
          const wxString want = wxGetTranslation("Select a different directory");
          std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
            for (wxWindow* c : w->GetChildren()) {
              if (auto* n = dynamic_cast<wxNotebook*>(c); n && !nb) nb = n;
              if (auto* b = dynamic_cast<wxButton*>(c); b && b->GetLabel() == want) dirButton = b;
              walk(c);
            }
          };
          if (dlg) walk(dlg);
          wxLogMessage("ocpnios test: catalogus-map dialog %d notebook %d button %d", dlg != nullptr,
                       nb != nullptr, dirButton != nullptr);
          if (!nb || !dirButton) return log(false);
          nb->SetSelection(1);
          QTimer::singleShot(1000, qApp, [dirButton, log]() {
            wxCommandEvent ev(wxEVT_BUTTON, dirButton->GetId());
            ev.SetEventObject(dirButton);
            wxPostEvent(dirButton, ev);
            wxLogMessage("ocpnios test: catalogus-map folder button pressed");
            Settle(log, true);
          });
        });
      });
    });
  } else if (name == "kaart-downloaden") {
    Catalogue("Testwater binnen", openSettings, [log](bool ok) {
      if (!ok || ModalUp() || !ocpnios_TestDownloadFirst()) return log(false);
      // The download runs in the plugin's own loop; done when it is over or a message is up.
      QTimer::singleShot(1000, qApp, [log]() {
        Retry(240, []() { return ModalUp() || !ocpnios_TestDownloading(); },
              [log](bool ok2) { Settle(log, ok2); });
      });
    });
  } else if (name == "kaart-downloaden-gereed") {
    const char* c = std::getenv("OCPNIOS_TEST_CATALOGUE");
    const wxString cat = c ? wxString::FromUTF8(c) : wxString("Testwater binnen");
    Catalogue(cat, openSettings, [log](bool ok) {
      if (!ok || ModalUp() || !ocpnios_TestDownloadFirst()) {
        wxLogMessage("ocpnios test: catalogue %d, modal %d", int(ok), int(ModalUp() != nullptr));
        return log(false);
      }
      QTimer::singleShot(1000, qApp, [log]() {
        Retry(480, []() { return ModalUp() || !ocpnios_TestDownloading(); }, [log](bool ok2) {
          if (!ok2 || ModalUp() || !g_options || !g_options->m_OKButton) return log(false);
          wxLogMessage("ocpnios test: Done after download");
          wxWeakRef<wxButton> ok(g_options->m_OKButton);
          wxTheApp->CallAfter([ok]() { if (ok) Press(ok.get()); });
          // The update runs on after Done; over once the chart database is no longer busy.
          QTimer::singleShot(1000, qApp, [log]() {
            Retry(240, []() { return ChartData && !ChartData->IsBusy() && !ModalUp(); },
                  [log](bool ok3) { Settle(log, ok3); });
          });
        });
      });
    });
  } else if (name == "knopuitleg") {
    QWidget* b = nullptr;
    for (QWidget* t : QApplication::topLevelWidgets())
      for (QWidget* w : t->findChildren<QWidget*>())
        if (!b && w->isVisible() && !w->toolTip().isEmpty() && w->width() < 80) b = w;
    if (!b) return log(false), true;
    const QPoint at = b->rect().center();
    QHelpEvent ev(QEvent::ToolTip, at, b->mapToGlobal(at));
    QApplication::sendEvent(b, &ev);
    QTimer::singleShot(700, qApp, [log, want = b->toolTip()] {
      bool ok = false;
      for (QWidget* t : QApplication::topLevelWidgets())
        if (auto* l = qobject_cast<QLabel*>(t); l && l->isVisible() && t->inherits("QTipLabel")) {
          ok = true;
          const QPalette p = l->palette();
          wxLogMessage("ocpnios test: tooltip '%s' want '%s' %dx%d hint %dx%d text %s window %s opacity %.2f font %d sheet '%s' at %d,%d",
                       l->text().toUtf8().constData(), want.toUtf8().constData(), l->width(), l->height(),
                       l->sizeHint().width(), l->sizeHint().height(),
                       p.color(QPalette::ToolTipText).name(QColor::HexArgb).toUtf8().constData(),
                       p.color(QPalette::ToolTipBase).name(QColor::HexArgb).toUtf8().constData(),
                       l->windowOpacity(), l->font().pixelSize(), l->styleSheet().toUtf8().constData(), l->x(), l->y());
        }
      log(ok);
    });
  } else if (name == "enc-voorbereiden") {
    extern void ParseAllENC(wxWindow * parent);
    QTimer::singleShot(3000, qApp, [log] {
      ParseAllENC(gFrame);
      log(true);
    });
  } else if (name == "centreren") {
    struct Jump { const char* what; double lat0, lon0, dlat, dlon; bool mark = false; };
    // Far: more than half a canvas width at a canvas of about 20 km wide.
    static const Jump kJumps[] = {
        {"52N far N", 52, 3.5, 0.75, 0},     {"52N far S", 52, 3.5, -0.75, 0},
        {"52N far E", 52, 3.5, 0, 1.2},      {"52N far W", 52, 3.5, 0, -1.2},
        {"52N far NE", 52, 3.5, 0.5, 0.8},   {"52N far SW", 52, 3.5, -0.5, -0.8},
        {"52N far NNW", 52, 3.5, 0.7, -0.2}, {"0N far N", 0, 3.5, 0.75, 0},
        {"0N far S", 0, 3.5, -0.75, 0},      {"0N far E", 0, 3.5, 0, 0.75},
        {"0N far W", 0, 3.5, 0, -0.75},      {"0N far NE", 0, 3.5, 0.5, 0.5},
        {"52N short N", 52, 3.5, 0.02, 0},   {"60N far N", 60, 5, 0.75, 0},
        // As the Route & Mark Manager and the route and track windows centre a mark.
        {"52N far N (mark)", 52, 3.5, 0.75, 0, true}, {"0N far E (mark)", 0, 3.5, 0, 0.75, true}};
    const int n = sizeof(kJumps) / sizeof(kJumps[0]);
    auto step = std::make_shared<std::function<void(int)>>();
    *step = [log, step, n](int k) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (!cc || k == n) {
        auto done = log;  // the closure, and its copy of log, goes with *step
        *step = nullptr;
        done(cc != nullptr);
        return;
      }
      const Jump& j = kJumps[k];
      const double ppm = cc->GetCanvasWidth() / 20000.;
      cc->SetViewPoint(j.lat0, j.lon0, ppm, 0, cc->GetVPRotation());
      cc->ReloadVP();
      QTimer::singleShot(500, qApp, [k, j, ppm, step] {
        ChartCanvas* cc = gFrame->GetPrimaryCanvas();
        const double lat = j.lat0 + j.dlat, lon = j.lon0 + j.dlon;
        if (j.mark)
          gFrame->JumpToPosition(lat, lon);
        else
          gFrame->JumpToPosition(cc, lat, lon, ppm);
        QTimer::singleShot(300, qApp, [cc, k, j, lat, lon, step] {
          double d0;
          Geodesic::GreatCircleDistBear(cc->GetVP().clon, cc->GetVP().clat, lon, lat, &d0);
          QTimer::singleShot(1700, qApp, [cc, k, j, lat, lon, d0, step] {
            double d;
            Geodesic::GreatCircleDistBear(cc->GetVP().clon, cc->GetVP().clat, lon, lat, &d);
            wxLogMessage("ocpnios test: centreren %s: target %.4f %.4f, centre %.5f %.5f, "
                         "off %.0f m (after 0.3 s %.0f m), canvas %d px, %.0f m wide",
                         j.what, lat, lon, cc->GetVP().clat, cc->GetVP().clon, d, d0,
                         cc->GetCanvasWidth(), cc->GetCanvasWidth() / cc->GetVPScale());
            (*step)(k + 1);
          });
        });
      });
    };
    QTimer::singleShot(3000, qApp, [step] { (*step)(0); });
  } else if (name == "kaartdb-herbouwen" || name == "kaartdb-afsluiten") {
    const bool quit = name == "kaartdb-afsluiten";
    const char* r = std::getenv("OCPNIOS_TEST_REPEAT");
    const char* d = std::getenv("OCPNIOS_TEST_DELAY_MS");
    const int rounds = quit ? 1 : (r ? std::max(1, atoi(r)) : 20);
    const int delay = d ? std::max(0, atoi(d)) : 500;
    auto round = std::make_shared<std::function<void(int)>>();
    *round = [log, quit, rounds, delay, round](int k) {
      if (k == rounds) {
        QTimer::singleShot(3000, qApp, [log, round] {
          wxLogMessage("ocpnios test: kaartdb rounds done, busy %d", ChartData && ChartData->IsBusy());
          *round = nullptr;
          log(true);
        });
        return;
      }
      MyFrame::StartRebuildChartDatabase();
      // Vary the moment: early in the reading, in the middle and near its end.
      static const int kWait[] = {50, 150, 300, 600, 1000};
      const int wait = quit ? delay : kWait[k % 5];
      QTimer::singleShot(wait, qApp, [quit, k, wait, round] {
        wxLogMessage("ocpnios test: kaartdb round %d after %d ms, busy %d", k + 1, wait,
                     ChartData && ChartData->IsBusy());
        if (quit) {
          extern void ocpnios_TestTerminate();
          ocpnios_TestTerminate();
          return;
        }
        (*round)(k + 1);
      });
    };
    QTimer::singleShot(3000, qApp, [round] { (*round)(0); });
  } else if (name == "route-aanmaken") {
    MakeRoute([log](bool ok) { Settle(log, ok); });
  } else if (name == "route-aangemaakt") {
    MakeRoute([log](bool ok) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (!ok || !cc) return log(false);
      cc->FinishRoute();
      ocpnios_TestToolbar(wxString::Format("id:%d", ID_ROUTEMANAGER));
      Settle(log, true);
    });
  } else if (name == "route-actief") {
    // A route made as by hand, then activated (the route box shows for an active route).
    MakeRoute([log](bool ok) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (!ok || !cc || !g_pRouteMan || !pRouteList || pRouteList->empty()) return log(false);
      cc->FinishRoute();  // deletes a route of one point
      Route* r = pRouteList->empty() ? nullptr : pRouteList->back();
      Settle(log, r && g_pRouteMan->ActivateRoute(r));
    });
  } else if (name == "route-volgen") {
    // A route through the points of OCPNIOS_TEST_ROUTE="lat,lon;lat,lon;..." activated, in
    // memory only; the figures of the boxes in the log every 5 s (OCI-126). The script ends
    // it with Documents/ocpnios_test_deactivate: Deactivate as the route box does.
    const char* e = std::getenv("OCPNIOS_TEST_ROUTE");
    if (!e || !pRouteList || !g_pRouteMan) {
      log(false);
      return true;
    }
    RemoveTestRoutes();
    auto* r = new Route();
    r->m_RouteNameString = kTestRoute;
    int n = 0;
    for (const wxString& pt : wxSplit(wxString::FromUTF8(e), ';', '\0')) {
      const wxArrayString ll = wxSplit(pt, ',', '\0');
      double lat, lon;
      if (ll.size() != 2 || !ll[0].ToCDouble(&lat) || !ll[1].ToCDouble(&lon)) continue;
      r->AddPoint(new RoutePoint(lat, lon, "diamond", wxString::Format("P%d", ++n)));
    }
    if (std::getenv("OCPNIOS_TEST_TEMPROUTE")) r->m_bDeleteOnArrival = true;
    pRouteList->push_back(r);
    if (pSelect) {  // a long press finds it, as any route
      pSelect->AddAllSelectableRoutePoints(r);
      pSelect->AddAllSelectableRouteSegments(r);
    }
    const bool ok = n > 1 && g_pRouteMan->ActivateRoute(r);
    const QString off = QDir::homePath() + "/Documents/ocpnios_test_deactivate";
    QFile::remove(off);
    auto* t = new QTimer(qApp);
    QObject::connect(t, &QTimer::timeout, qApp, [off]() {
      if (QFile::exists(off) && QFile::remove(off)) ocpnios_TestRouteBoxDeactivate();
      ocpnios_TestRouteFigures("now");
    });
    t->start(5000);
    Settle(log, ok);
  } else if (name == "naar-gps") {
    // Send to GPS (OCI-102): a route of three points (OCPNIOS_TEST_WPT=1: a waypoint) to
    // OCPNIOS_TEST_SENDTO="TCP:127.0.0.1:17611"; Send tapped at once, OCPNIOS_TEST_TWICE=1:
    // again after 0.3 s, OCPNIOS_TEST_CANCEL=<ms>: Cancel after that. In the log when which
    // window is up and the longest time without reaction.
    const char* to = std::getenv("OCPNIOS_TEST_SENDTO");
    if (!to) {
      log(false);
      return true;
    }
    g_uploadConnection = wxString::FromUTF8(to);
    auto* r = new Route();
    r->m_RouteNameString = kTestRoute;
    for (int i = 0; i < 3; i++)
      r->AddPoint(new RoutePoint(52.3 + i * 0.01, 5.0 + i * 0.02, "diamond", wxString::Format("G%d", i + 1)));
    auto clock = std::make_shared<QElapsedTimer>();
    auto last = std::make_shared<qint64>(0), worst = std::make_shared<qint64>(0);
    auto up = std::make_shared<QString>();
    auto* beat = new QTimer(qApp);
    QObject::connect(beat, &QTimer::timeout, qApp, [clock, last, worst, up]() {
      if (!clock->isValid()) return;
      const qint64 now = clock->elapsed();
      *worst = std::max(*worst, now - *last);
      *last = now;
      QWidget* m = ModalUp();
      const QString t = m ? m->windowTitle() + "/" + QString::fromLatin1(m->metaObject()->className()) : "none";
      if (t == *up) return;
      *up = t;
      wxLogMessage("ocpnios test: naar-gps %lld ms: window '%s', longest block %lld ms", (long long)now,
                   t.toUtf8().constData(), (long long)*worst);
      *worst = 0;
      for (QLabel* l : m ? m->findChildren<QLabel*>() : QList<QLabel*>())
        if (l->isVisible()) wxLogMessage("ocpnios test: naar-gps text '%s'", l->text().toUtf8().constData());
      if (wxLog* g = wxLog::GetActiveTarget()) g->Flush();
    });
    beat->start(10);
    auto press = [](const char* label) {
      // Cancel is in the sheet's header; the dialog's own button is hidden.
      QWidget* m = ModalUp();
      auto* q = m && QString(label) == "Cancel" ? m->findChild<QPushButton*>("ocpnios_sheet_cancel") : nullptr;
      wxButton* b = ButtonLabelled(label, "opencpn");
      if (q) q->click();
      else if (b) Press(b);
      wxLogMessage("ocpnios test: naar-gps pressed %s (%s)", label, q || b ? "found" : "not found");
    };
    Later(1500, [clock, press]() {
      clock->start();
      press("Send");
      wxLogMessage("ocpnios test: naar-gps Send returned after %lld ms", (long long)clock->elapsed());
    });
    if (std::getenv("OCPNIOS_TEST_TWICE")) Later(1800, [press]() { press("Send"); });
    if (const char* c = std::getenv("OCPNIOS_TEST_CANCEL"))
      Later(1500 + atoi(c), [press]() { press("Cancel"); });
    Later(50, [r, clock]() {
      SendToGpsDlg dlg;
      if (std::getenv("OCPNIOS_TEST_WPT")) dlg.SetWaypoint(r->GetPoint(1));
      else dlg.SetRoute(r);
      dlg.Create(nullptr, -1, _("Send to GPS") + "...", "");
      dlg.ShowModal();
      wxLogMessage("ocpnios test: naar-gps dialog closed, %lld ms", (long long)clock->elapsed());
      if (wxLog* g = wxLog::GetActiveTarget()) g->Flush();
    });
    log(true);
  } else if (name == "route-deactiveren") {
    // The same, then Deactivate as the route box's sheet does (OCI-122): no line to the
    // next point stays behind, also with autopilot_route_pi following the route.
    MakeRoute([log](bool ok) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (!ok || !cc || !g_pRouteMan || !pRouteList || pRouteList->empty()) return log(false);
      cc->FinishRoute();  // deletes a route of one point
      Route* r = pRouteList->empty() ? nullptr : pRouteList->back();
      // OCPNIOS_TEST_TEMPROUTE=1: marked temporary, as Navigate To Here does (OCI-122).
      if (r && std::getenv("OCPNIOS_TEST_TEMPROUTE")) r->m_bDeleteOnArrival = true;
      if (!r || !g_pRouteMan->ActivateRoute(r)) return log(false);
      QTimer::singleShot(8000, qApp, [log]() {
        wxLogMessage("ocpnios test: route-deactiveren routes before %d", (int)pRouteList->size());
        ocpnios_TestRouteBoxDeactivate();
        wxLogMessage("ocpnios test: route-deactiveren routes after %d", (int)pRouteList->size());
        wxLogMessage("ocpnios test: route-deactiveren active route %s",
                     g_pRouteMan && g_pRouteMan->GetpActiveRoute() ? "still there" : "none");
        Settle(log, !(g_pRouteMan && g_pRouteMan->GetpActiveRoute()));
      });
    });
  } else if (name == "lang-zonder-menu") {
    // A long press where no menu opens (the right button down is eaten here, as an overlay
    // or a plugin can do): moving the finger afterwards must still pan the chart. Logs the
    // chart centre every 2 s for a minute, for a long press and drag by hand (simulator).
    ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
    if (!cc) {
      log(false);
      return true;
    }
    std::function<void(wxWindow*)> eat = [&eat](wxWindow* w) {
      w->Bind(wxEVT_RIGHT_DOWN, [](wxMouseEvent&) {
        wxLogMessage("ocpnios test: lang-zonder-menu right down eaten");
      });
      for (wxWindow* c : w->GetChildren()) eat(c);
    };
    eat(cc);
    auto* t = new QTimer(qApp);
    auto n = std::make_shared<int>(0);
    QObject::connect(t, &QTimer::timeout, qApp, [t, n]() {
      ChartCanvas* c = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (c)
        wxLogMessage("ocpnios test: lang-zonder-menu centre %.4f %.4f", c->GetVP().clat,
                     c->GetVP().clon);
      if (++*n >= 30) t->deleteLater();
    });
    t->start(2000);
    log(true);
  } else if (name == "route-gcvraag-klaar") {
    MakeRoute([log](bool ok) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (!ok || !cc || !cc->m_pMouseRoute) return log(false);
      const std::vector<wxPoint> free = FreePlaces(cc);
      if (free.empty() || !cc->GetHandle()) return log(false);
      cc->m_pMouseRoute->m_NextLegGreatCircle = true;
      cc->m_prev_rlat = 60.0;
      cc->m_prev_rlon = -40.0;
      const QPoint g = cc->GetHandle()->mapToGlobal(QPoint(free[0].x, free[0].y));
      wxLogMessage("ocpnios test: route-gcvraag-klaar free spot %d,%d (screen points)", g.x(), g.y());
      log(true);
    });
  } else if (name == "route-afronden-in-gcvraag") {
    MakeRoute([log](bool ok) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      if (!ok || !cc || !cc->m_pMouseRoute) return log(false);
      const std::vector<wxPoint> free = FreePlaces(cc);
      if (free.empty()) return log(false);
      // A long leg from far away: the next tap asks about Great Circle points.
      cc->m_pMouseRoute->m_NextLegGreatCircle = true;
      cc->m_prev_rlat = 60.0;
      cc->m_prev_rlon = -40.0;
      const size_t before = pWayPointMan->GetWaypointList()->size();
      // The points there were; the one the tap makes is looked up while the question is open.
      auto old = std::make_shared<std::set<RoutePoint*>>(pWayPointMan->GetWaypointList()->begin(),
                                                          pWayPointMan->GetWaypointList()->end());
      auto made = std::make_shared<RoutePoint*>(nullptr);
      auto seen = std::make_shared<int>(0);
      Retry(20, [seen, old, made]() {
        QWidget* m = ModalUp();
        if (!m) return false;
        if (!*made)
          for (RoutePoint* rp : *pWayPointMan->GetWaypointList())
            if (!old->count(rp)) *made = rp;
        ChartCanvas* c = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
        QString text;
        for (QLabel* l : m->findChildren<QLabel*>()) text += l->text().left(40) + " ";
        wxLogMessage("ocpnios test: route-afronden-in-gcvraag question up, routeState %d: %s",
                     c ? c->m_routeState : -1, text.toUtf8().constData());
        if (++*seen == 1 && c) c->FinishRoute();
        if (*seen < 3) return false;
        const QString no = QString::fromUtf8(wxGetTranslation("No").utf8_str().data());
        for (QAbstractButton* b : m->findChildren<QAbstractButton*>()) {
          QString t = b->text();
          t.remove('&');
          if (t == "No" || t == no) {
            QPointer<QAbstractButton> pb(b);
            QTimer::singleShot(0, qApp, [pb]() { if (pb) pb->click(); });
            wxLogMessage("ocpnios test: route-afronden-in-gcvraag answered No");
            break;
          }
        }
        return false;
      }, [](bool) {});
      wxWeakRef<ChartCanvas> wc(cc);
      TapChart(cc, free[0]);  // returns after the answer
      const size_t after = pWayPointMan->GetWaypointList()->size();
      // Freed: the allocator no longer knows the block (0), unless it was handed out again.
      const size_t left = *made ? malloc_size(*made) : 1;
      wxLogMessage("ocpnios test: route-afronden-in-gcvraag done, routeState %d, waypoints %d -> "
                   "%d, new point %p, malloc_size %d",
                   wc ? wc->m_routeState : -1, int(before), int(after), (void*)*made, int(left));
      Settle(log, wc && wc->m_routeState == 0 && after == before && left == 0);
    });
  } else if (name == "route-afronden-in-vraag") {
    MakeRoute([log](bool ok) {
      ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
      RoutePoint* first = ok && cc && cc->m_pMouseRoute ? cc->m_pMouseRoute->GetPoint(1) : nullptr;
      wxPoint p;
      if (!first || !cc->GetCanvasPointPix(first->m_lat, first->m_lon, &p)) return log(false);
      const double s = std::max(1.0, cc->GetContentScaleFactor());
      const wxPoint at(int(p.x / s), int(p.y / s));
      // The question, once it is up: Yes in the dialog behind the alert, as the alert does.
      // After it, the same for any further question (append a route?), for ten seconds.
      auto seen = std::make_shared<int>(0);
      Retry(20, [seen]() {
        QWidget* m = ModalUp();
        if (!m) return false;
        ChartCanvas* c = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
        wxLogMessage("ocpnios test: route-afronden-in-vraag question up, routeState %d",
                     c ? c->m_routeState : -1);
        // The route finished while the first question is open, the answer a second later.
        if (++*seen == 1 && c) c->FinishRoute();
        if (*seen < 3) return false;
        const QString yes = QString::fromUtf8(wxGetTranslation("Yes").utf8_str().data());
        for (QAbstractButton* b : m->findChildren<QAbstractButton*>()) {
          QString t = b->text();
          t.remove('&');
          if (t == "Yes" || t == yes) {
            QPointer<QAbstractButton> pb(b);
            QTimer::singleShot(0, qApp, [pb]() { if (pb) pb->click(); });
            wxLogMessage("ocpnios test: route-afronden-in-vraag answered Yes");
            break;
          }
        }
        return false;
      }, [](bool) {});
      wxWeakRef<ChartCanvas> wc(cc);
      TapChart(cc, at);  // returns after the answers
      wxLogMessage("ocpnios test: route-afronden-in-vraag done, routeState %d",
                   wc ? wc->m_routeState : -1);
      Settle(log, wc && wc->m_routeState == 0);
    });
  } else if (name == "verbinding-toevoegen") {
    openSettings("verbindingen", [log]() {
      Retry(
          10,
          []() {
            auto* b = dynamic_cast<wxButton*>(FindNamed("ocpnios_add_connection"));
            if (!b) return false;
            Press(b);
            return true;
          },
          [log](bool ok) {
            if (!ok) return log(false);
            Retry(
                10, []() { return FindOpen<ConnectionEditDialog>() != nullptr; },
                [log](bool ok2) {
                  ConnectionEditDialog* d = FindOpen<ConnectionEditDialog>();
                  if (!ok2 || !d) return log(false);
                  auto click = [](wxRadioButton* rb) {
                    if (!rb) return;
                    rb->SetValue(true);
                    wxCommandEvent ev(wxEVT_RADIOBUTTON, rb->GetId());
                    ev.SetEventObject(rb);
                    ev.SetInt(1);
                    rb->GetEventHandler()->ProcessEvent(ev);
                  };
                  click(d->m_rbTypeNet);
                  click(d->m_rbNetProtoTCP);
                  if (d->m_tNetAddress) d->m_tNetAddress->SetValue("127.0.0.1");
                  if (d->m_tNetPort) d->m_tNetPort->SetValue("20110");
                  // The editor's own Done (wxID_OK, connections_ios.cpp IosAddNavButtons).
                  wxWeakRef<ConnectionEditDialog> wd(d);
                  QTimer::singleShot(500, qApp, [log, wd]() {
                    // Later: OpenCPN may answer with a modal warning, which waits.
                    if (wd)
                      if (auto* ok = dynamic_cast<wxButton*>(wd->FindWindow(wxID_OK))) {
                        wxWeakRef<wxButton> wok(ok);
                        wxTheApp->CallAfter([wok]() { if (wok) Press(wok.get()); });
                      }
                    // The list again, or OpenCPN's message (a connection that exists already).
                    Retry(10, []() {
                      // Done hides the editor; it may stay as a window of Settings.
                      ConnectionEditDialog* e = FindOpen<ConnectionEditDialog>();
                      if (!e || !e->IsShown()) return true;
                      // A message over the editor (the editor's own sheet is modal too).
                      for (QWidget* top : QApplication::topLevelWidgets())
                        if (top->isVisible() && top->isModal() &&
                            !FindOfType<ConnectionEditDialog>(wxWindow::QtRetrieveWindowPointer(top)))
                          return true;
                      return false;
                    },
                          [log](bool ok3) { Settle(log, ok3); });
                  });
                });
          });
    });
  } else if (name == "plugin-uit" || name == "plugin-aan") {
    const bool on = name == "plugin-aan";
    openSettings("plugins", [log, on]() {
      // Off first: "aan" shows it being switched on again.
      TogglePlugin("dashboard", false, [log, on](bool ok) {
        if (!ok || !on) return Settle(log, ok);
        TogglePlugin("dashboard", true, [log](bool ok2) { Settle(log, ok2); });
      });
    });
  } else if (name == "ais-doelinfo") {
    ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
    if (!cc) return log(false), true;
    cc->ShowAISTargetList();
    // The test source sends its targets every few seconds after the connection is up.
    Retry(
        90,
        []() {
          if (g_pAISTargetList) g_pAISTargetList->UpdateAISTargetList();
          return g_pAISTargetList && g_pAISTargetList->m_pListCtrlAISTargets &&
                 g_pAISTargetList->m_pListCtrlAISTargets->GetItemCount() > 0;
        },
        [log](bool ok) {
          if (!ok) return log(false);
          wxListCtrl* lc = g_pAISTargetList->m_pListCtrlAISTargets;
          lc->SetItemState(0, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                           wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
          wxListEvent sel(wxEVT_LIST_ITEM_SELECTED, lc->GetId());
          sel.SetEventObject(lc);
          sel.m_itemIndex = 0;
          lc->GetEventHandler()->ProcessEvent(sel);
          QTimer::singleShot(500, qApp, [log]() {
            wxButton* info = ButtonLabelled("Target info");
            if (!info) return log(false);
            Press(info);
            Settle(log, true);
          });
        });
  } else if (name == "alle-pictogrammen") {
    // Every waypoint icon as a loose mark named after it, in a grid north-east of the own
    // ship, in memory only (OCI-182: all icons at night in one view).
    if (!pWayPointMan || !pSelect) return log(false), true;
    const int n = pWayPointMan->GetNumIcons();
    const double step = 0.0025;
    for (int i = 0; i < n; i++) {
      const wxString* key = pWayPointMan->GetIconKey(i);
      if (!key) continue;
      const double lat = gLat + step * (1 + i / 6), lon = gLon + step * 1.6 * (i % 6);
      auto* wp = new RoutePoint(lat, lon, *key, *key, wxEmptyString);
      wp->m_bIsolatedMark = true;
      pSelect->AddSelectableRoutePoint(lat, lon, wp);
    }
    if (gFrame && gFrame->GetPrimaryCanvas()) gFrame->GetPrimaryCanvas()->Refresh(false);
    Settle(log, n > 0);
  } else if (name == "tactics-merkpunt") {
    // Tactics' "Set Tactics Mark" from the chart menu, three times, 1 s apart (review of
    // 6e2079e: each time the previous mark is freed). In the log: the TacticsWP marks.
    PlugInMenuItemContainer* item = nullptr;
    if (g_pi_manager) {
      ArrayOfPlugInMenuItems& a = g_pi_manager->GetPluginContextMenuItemArray();
      for (unsigned i = 0; i < a.GetCount(); i++)
        if (a[i]->m_pplugin && a[i]->pmenu_item &&
            a[i]->pmenu_item->GetItemLabelText().Contains("Tactics Mark"))
          item = a[i];
    }
    if (!item) return log(false), true;
    opencpn_plugin* plugin = item->m_pplugin;
    const int id = item->id;
    auto count = []() {
      int n = 0;
      if (pWayPointMan && pWayPointMan->GetWaypointList())
        for (RoutePoint* w : *pWayPointMan->GetWaypointList())
          if (w->m_GUID == "TacticsWP") n++;
      return n;
    };
    for (int k = 0; k < 3; k++)
      QTimer::singleShot(1000 * k, qApp, [plugin, id, k, count]() {
        plugin->OnContextMenuItemCallback(id);
        wxLogMessage("ocpnios test: tactics mark %d set, TacticsWP marks %d", k + 1, count());
      });
    QTimer::singleShot(3500, qApp, [log]() { log(true); });
  } else if (name == "polar-laden") {
    // Polar (toolbar), then Load from its "..." menu.
    if (!ocpnios_TestToolbar("polar_pi")) return log(false), true;
    PolarLoad(wxGetTranslation("Polar Diagram", "opencpn-polar_pi"),
              wxGetTranslation("Load", "opencpn-polar_pi"), log);
  } else if (name == "tactics-polar-laden") {
    // Tactics' settings (Settings > Plugins > Tactics), Performance Parameters > Load.
    opencpn_plugin* tactics = nullptr;
    if (const ArrayOfPlugIns* arr = PluginLoader::GetInstance()->GetPlugInArray())
      for (unsigned k = 0; k < arr->GetCount(); k++)
        if ((*arr)[k]->m_pplugin && (*arr)[k]->m_common_name.Lower().Contains("tactics"))
          tactics = (*arr)[k]->m_pplugin;
    if (!tactics) return log(false), true;
    wxTheApp->CallAfter([tactics]() { tactics->ShowPreferencesDialog(GetOCPNCanvasWindow()); });
    PolarLoad("Tactics", wxGetTranslation("Load", "opencpn-tactics_pi"), log);
  } else if (name == "tactics-snel") {
    // The quick screen of the Tactics panel, left open (OCI-80).
    opencpn_plugin* tactics = nullptr;
    if (const ArrayOfPlugIns* arr = PluginLoader::GetInstance()->GetPlugInArray())
      for (unsigned k = 0; k < arr->GetCount(); k++)
        if ((*arr)[k]->m_pplugin && (*arr)[k]->m_common_name.Lower().Contains("tactics"))
          tactics = (*arr)[k]->m_pplugin;
    if (!tactics) return log(false), true;
    wxTheApp->CallAfter([tactics]() { tactics->ShowPreferencesDialog(GetOCPNCanvasWindow()); });
    // OCPNIOS_TEST_PREFS=1: the preferences' own checkboxes for current, wind barb and polar
    // tapped, then Done.
    const bool prefs = std::getenv("OCPNIOS_TEST_PREFS") != nullptr;
    QTimer::singleShot(4000, qApp, [log, prefs]() {
      if (!prefs) return log(true);
      std::set<wxWindow*> done;  // a dialog is also found as the child of its parent
      std::function<void(wxWindow*)> flip = [&flip, &done](wxWindow* w) {
        auto* cb = dynamic_cast<wxCheckBox*>(w);
        if (cb && done.insert(cb).second && cb->GetLabel().Contains("on Chart")) {
          wxLogMessage("ocpnios test: '%s' was %d", cb->GetLabel(), cb->GetValue() ? 1 : 0);
          cb->SetValue(!cb->GetValue());
        }
        for (wxWindow* c : w->GetChildren()) flip(c);
      };
      for (wxWindow* w : wxTopLevelWindows)
        if (w->IsShown()) flip(w);
      log(ocpnios_TestQuickLayout(0));
    });
  } else if (name == "plugin-voorkeuren") {
    const char* want = std::getenv("OCPNIOS_TEST_PLUGIN");
    opencpn_plugin* pi = nullptr;
    if (const ArrayOfPlugIns* arr = PluginLoader::GetInstance()->GetPlugInArray())
      for (unsigned k = 0; want && k < arr->GetCount(); k++)
        if ((*arr)[k]->m_pplugin && (*arr)[k]->m_common_name == want) pi = (*arr)[k]->m_pplugin;
    if (!pi) return log(false), true;
    wxTheApp->CallAfter([pi]() { pi->ShowPreferencesDialog(GetOCPNCanvasWindow()); });
    QTimer::singleShot(3000, qApp, [log]() { log(true); });
  } else if (name == "tactics-rij" || name == "tactics-kolom") {
    // OCPNIOS_TEST_PLUGIN=dashboard: the same for another panel plugin (OCI-236).
    const char* other = std::getenv("OCPNIOS_TEST_PLUGIN");
    const wxString want = other ? wxString(other).Lower() : wxString("tactics");
    opencpn_plugin* tactics = nullptr;
    if (const ArrayOfPlugIns* arr = PluginLoader::GetInstance()->GetPlugInArray())
      for (unsigned k = 0; k < arr->GetCount(); k++)
        if ((*arr)[k]->m_pplugin && (*arr)[k]->m_common_name.Lower().Contains(want))
          tactics = (*arr)[k]->m_pplugin;
    if (!tactics) return log(false), true;
    const int style = name == "tactics-rij" ? 1 : 0;
    // OCPNIOS_TEST_TACTICS_TOOL=1: first the panel shown with its toolbar button.
    const bool tool = std::getenv("OCPNIOS_TEST_TACTICS_TOOL") != nullptr;
    if (tool) wxLogMessage("ocpnios test: tactics tool %d", ocpnios_TestToolbar((want + "_pi").ToStdString().c_str()) ? 1 : 0);
    // OCPNIOS_TEST_DELAY=<ms>: that much later, e.g. once position data come in.
    const int later = std::getenv("OCPNIOS_TEST_DELAY") ? std::atoi(std::getenv("OCPNIOS_TEST_DELAY")) : 0;
    QTimer::singleShot(later + (tool ? 5000 : 0), qApp, [tactics]() {
      wxTheApp->CallAfter([tactics]() { tactics->ShowPreferencesDialog(GetOCPNCanvasWindow()); });
    });
    QTimer::singleShot(later + (tool ? 9000 : 4000), qApp, [log, style]() {
      const bool ok = ocpnios_TestQuickLayout(style);
      wxLogMessage("ocpnios test: tactics layout %d %s", style, ok ? "done" : "no quick screen");
      QTimer::singleShot(3000, qApp, [log, ok]() { log(ok); });
    });
  } else if (name == "panelen-tactics-dashboard") {
    // Tactics' panel, then the Dashboard's, with their toolbar buttons; their places logged.
    wxLogMessage("ocpnios test: tactics tool %d", ocpnios_TestToolbar("tactics_pi") ? 1 : 0);
    QTimer::singleShot(3000, qApp, []() {
      wxLogMessage("ocpnios test: dashboard tool %d", ocpnios_TestToolbar("dashboard_pi") ? 1 : 0);
    });
    // OCPNIOS_TEST_MAAN=1: then the colour scheme button of the toolbar, as a tap (B-79).
    const bool maan = std::getenv("OCPNIOS_TEST_MAAN") != nullptr;
    if (maan)
      QTimer::singleShot(6000, qApp, []() {
        wxLogMessage("ocpnios test: scheme tool %d", ocpnios_TestToolbar("id:1564") ? 1 : 0);
      });
    // OCPNIOS_TEST_PREFS=1: then the Dashboard's preferences, closed with Cancel (OCI-106).
    const bool prefs = std::getenv("OCPNIOS_TEST_PREFS") != nullptr;
    if (prefs) {
      QTimer::singleShot(6000, qApp, []() {
        opencpn_plugin* dash = nullptr;
        if (const ArrayOfPlugIns* arr = PluginLoader::GetInstance()->GetPlugInArray())
          for (unsigned k = 0; k < arr->GetCount(); k++)
            if ((*arr)[k]->m_pplugin && (*arr)[k]->m_common_name.Lower() == "dashboard")
              dash = (*arr)[k]->m_pplugin;
        wxLogMessage("ocpnios test: dashboard prefs %d", dash ? 1 : 0);
        if (dash)
          wxTheApp->CallAfter([dash]() { dash->ShowPreferencesDialog(GetOCPNCanvasWindow()); });
      });
      QTimer::singleShot(10000, qApp, []() {
        // OCPNIOS_TEST_PREFS=ok: its OK button (Done) instead, which applies the settings.
        const bool ok = std::string(std::getenv("OCPNIOS_TEST_PREFS")) == "ok";
        QWidget* up = ModalUp();
        auto* d = up ? dynamic_cast<wxDialog*>(wxWindow::QtRetrieveWindowPointer(up)) : nullptr;
        auto* b = d ? dynamic_cast<wxButton*>(d->FindWindow(ok ? wxID_OK : wxID_CANCEL)) : nullptr;
        wxLogMessage("ocpnios test: prefs %s %d %d", ok ? "ok" : "cancel", d ? 1 : 0, b ? 1 : 0);
        if (b) Press(b);
        else if (d) d->EndModal(wxID_CANCEL);
      });
    }
    // OCPNIOS_TEST_PANEL_PRESS=1: then a long press in the middle of the Dashboard's panel,
    // which opens its preferences (B-20); logs the window that is then up (OCI-101).
    const bool press = std::getenv("OCPNIOS_TEST_PANEL_PRESS") != nullptr;
    if (press) {
      QTimer::singleShot(6000, qApp, []() {
        for (QWidget* top : QApplication::topLevelWidgets())
          if (top->isVisible() && top->windowTitle() == "Dashboard") {
            const QPoint g = top->mapToGlobal(top->rect().center());
            QWidget* w = QApplication::widgetAt(g);
            wxLogMessage("ocpnios test: panel press %d,%d %d", g.x(), g.y(), w ? 1 : 0);
            if (w) ocpnios_TestLongPress(w, QPointF(g));
          }
      });
      QTimer::singleShot(9000, qApp, []() {
        QWidget* m = ModalUp();
        wxLogMessage("ocpnios test: after panel press '%s'",
                     m ? m->windowTitle().toUtf8().constData() : "(none)");
        if (auto* d = dynamic_cast<wxDialog*>(wxWindow::QtRetrieveWindowPointer(m)))
          d->EndModal(wxID_CANCEL);
      });
    }
    QTimer::singleShot(prefs || press ? 13000 : maan ? 9000 : 6000, qApp, [log]() {
      for (QWidget* top : QApplication::topLevelWidgets())
        if (top->isVisible())
          wxLogMessage("ocpnios test: window '%s' %s %d,%d %dx%d",
                       top->windowTitle().toUtf8().constData(),
                       top->metaObject()->className(), top->x(), top->y(), top->width(),
                       top->height());
      log(true);
    });
  } else if (name == "plugins-ronde") {
    openSettings("plugins", [log]() {
      QTimer::singleShot(1500, qApp, [log]() {
        // The switches of the plugins that are off, by their names.
        auto names = std::make_shared<std::vector<QString>>();
        for (QWidget* top : QApplication::topLevelWidgets()) {
          if (!top->isVisible()) continue;
          for (QWidget* q : top->findChildren<QWidget*>()) {
            const QString n = q->property("ocpnios_plugin_switch").toString();
            auto* cb = dynamic_cast<wxCheckBox*>(wxWindow::QtRetrieveWindowPointer(q));
            if (!n.isEmpty() && cb && !cb->GetValue() &&
                std::find(names->begin(), names->end(), n) == names->end())
              names->push_back(n);
          }
        }
        wxLogMessage("ocpnios test: plugins-ronde %d plugins off", (int)names->size());
        auto next = std::make_shared<std::function<void(size_t)>>();
        *next = [names, next, log](size_t i) {
          if (i >= names->size()) return log(true);
          const QString n = (*names)[i];
          const wxString part = wxString::FromUTF8(n.toUtf8().constData());
          auto before = std::make_shared<std::vector<QWidget*>>();
          for (QWidget* top : QApplication::topLevelWidgets())
            if (top->isVisible()) before->push_back(top);
          const size_t tools0 = ocpnios_ToolbarPlugins().size();
          TogglePlugin(part, true, [names, next, n, part, before, tools0, i](bool ok) {
            QTimer::singleShot(3000, qApp, [names, next, n, part, before, tools0, i, ok]() {
              QStringList opened;
              for (QWidget* top : QApplication::topLevelWidgets())
                if (top->isVisible() &&
                    std::find(before->begin(), before->end(), top) == before->end())
                  opened << (top->windowTitle().isEmpty() ? QString(top->metaObject()->className())
                                                          : top->windowTitle());
              const size_t tools1 = ocpnios_ToolbarPlugins().size();
              wxLogMessage("ocpnios test: plugins-ronde '%s' on %d, toolbar %d -> %d, opened [%s]",
                           part, ok ? 1 : 0, (int)tools0, (int)tools1,
                           wxString::FromUTF8(opened.join(", ").toUtf8().constData()));
              TogglePlugin(part, false, [next, i](bool) {
                QTimer::singleShot(1000, qApp, [next, i]() { (*next)(i + 1); });
              });
            });
          });
        };
        (*next)(0);
      });
    });
  } else if (name == "plugin-aan-sluiten") {
    // OCPNIOS_TEST_PLUGIN (part of a plugin's name): switched on in Settings > Plugins, Settings
    // closed with Done; 4 s later the new windows and the toolbar's plugins are logged (OCI-127).
    const char* p = std::getenv("OCPNIOS_TEST_PLUGIN");
    if (!p || !*p) return log(false), true;
    const wxString part = wxString::FromUTF8(p);
    auto before = std::make_shared<std::vector<QWidget*>>();
    for (QWidget* top : QApplication::topLevelWidgets())
      if (top->isVisible()) before->push_back(top);
    openSettings("plugins", [log, part, before]() {
      // OCPNIOS_TEST_PLUGIN_OFF=1: switched off instead.
      const bool on = !std::getenv("OCPNIOS_TEST_PLUGIN_OFF");
      TogglePlugin(part, on, [log, part, before](bool ok) {
        if (!ok) return log(false);
        Press(ButtonLabelled(ocpnios_DoneText()));
        QTimer::singleShot(4000, qApp, [log, part, before]() {
          QStringList opened;
          for (QWidget* top : QApplication::topLevelWidgets())
            if (top->isVisible() &&
                std::find(before->begin(), before->end(), top) == before->end())
              opened << (top->windowTitle().isEmpty() ? QString(top->metaObject()->className())
                                                      : top->windowTitle());
          QStringList tools;
          for (const auto& t : ocpnios_ToolbarPlugins())
            tools << QString::fromUtf8(t.key.utf8_str().data()) + "=" + t.label;
          wxLogMessage("ocpnios test: plugin-aan-sluiten '%s' opened [%s] toolbar [%s]", part,
                       wxString::FromUTF8(opened.join(", ").toUtf8().constData()),
                       wxString::FromUTF8(tools.join(", ").toUtf8().constData()));
          log(true);
        });
      });
    });
  } else if (name == "instellingen-meten") {
    MeasureSettings(0, 5, log);
  } else if (name == "kaartgroep") {
    ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
    if (!cc || !ChartData || !g_pGroupArray || ChartData->GetChartTableEntries() < 2)
      return log(false), true;
    // Chart A, and chart B from another directory.
    const int a = 0;
    const wxString dirA = wxPathOnly(ChartData->GetDBChartFileName(a));
    int b = -1;
    for (int i = 1; i < ChartData->GetChartTableEntries() && b < 0; i++)
      if (wxPathOnly(ChartData->GetDBChartFileName(i)) != dirA) b = i;
    if (b < 0) return log(false), true;
    const wxString dirB = wxPathOnly(ChartData->GetDBChartFileName(b));
    for (const wxString& dir : {dirA, dirB}) {
      auto* group = new ChartGroup;
      group->m_group_name = dir.AfterLast('/');
      ChartGroupElement element{dir};
      group->m_element_array.push_back(std::move(element));
      g_pGroupArray->Add(group);
    }
    ChartData->ApplyGroupArray(g_pGroupArray);
    const int groupA = (int)g_pGroupArray->GetCount() - 1, groupB = groupA + 1;
    // Over the middle of chart A, zoomed out to 1:OCPNIOS_TEST_SCALE (default 1:500000).
    const ChartTableEntry& e = ChartData->GetChartTableEntry(a);
    const double lat = (e.GetLatMax() + e.GetLatMin()) / 2, lon = (e.GetLonMax() + e.GetLonMin()) / 2;
    const char* v = std::getenv("OCPNIOS_TEST_SCALE");
    const double start = v && std::atof(v) > 0 ? std::atof(v) : 500000;
    gFrame->JumpToPosition(cc, lat, lon, cc->GetCanvasScaleFactor() / start);
    auto state = [cc](const char* what) {
      const int ref = cc->GetQuiltReferenceChartIndex();
      wxLogMessage("ocpnios test: kaartgroep %s: 1:%.0f, reference chart %d (1:%d)", what,
                   cc->GetCanvasScaleFactor() / cc->GetVPScale(), ref,
                   ref >= 0 ? ChartData->GetDBChartScale(ref) : 0);
    };
    wxLogMessage("ocpnios test: kaartgroep A %s (chart %d, 1:%d), B %s (chart %d, 1:%d)",
                 dirA.AfterLast('/'), a, ChartData->GetDBChartScale(a), dirB.AfterLast('/'), b,
                 ChartData->GetDBChartScale(b));
    // As the chart menu does (canvas_menu.cpp): SetGroupIndex, then redraw.
    auto to = [cc](int index) {
      cc->SetGroupIndex(index);
      cc->InvalidateGL();
      cc->Refresh(false);
    };
    QTimer::singleShot(2000, qApp, [=]() {
      state("start, all charts");
      to(groupA);
      state("group A");
      QTimer::singleShot(4000, qApp, [=]() {
        to(groupB);
        state("group B");
        QTimer::singleShot(4000, qApp, [=]() {
          to(0);
          state("all charts again");
          log(true);
        });
      });
    });
  } else if (name == "instellingen-schaal") {
    ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
    if (const char* v = std::getenv("OCPNIOS_TEST_SCALE"); v && cc && std::atof(v) > 0) {
      cc->SetVPScale(cc->GetCanvasScaleFactor() / std::atof(v));
      wxLogMessage("ocpnios test: instellingen-schaal start at 1:%.0f",
                   cc->GetCanvasScaleFactor() / cc->GetVPScale());
    }
    MeasureSettings(0, 5, log, true);
  } else if (name == "grib-openen") {
    OpenGribFile("noordzee_gfs.grb2", log);
  } else if (name == "grib-ophalen") {
    // "Get forecast..." from the GRIB panel (ID_BTNREQUEST 1012), after a file is open.
    OpenGribFile("noordzee_gfs.grb2", [log](bool ok) {
      if (!ok) return log(false);
      for (QWidget* top : QApplication::topLevelWidgets()) {
        if (!top->isVisible()) continue;
        wxWindow* w = wxWindow::QtRetrieveWindowPointer(top);
        if (wxWindow* b = w ? w->FindWindow(1012) : nullptr) {
          wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
          ev.SetEventObject(b);
          b->GetEventHandler()->ProcessEvent(ev);
          return log(true);
        }
      }
      log(false);
    });
  } else if (name == "grib-kapot") {
    OpenGribFile("kapot.grb2", log);
  } else if (name == "radar-emulator") {
    // Not a user's tap: radar_pi gets no permission to send (radar_pi 0006).
    setenv("OCPNIOS_TEST_NOT_A_TAP", "1", 1);
    if (!ocpnios_TestToolbar("radar_pi")) return log(false), true;
    // The power button of the emulator's controls (its label is the state: Standby).
    Retry(
        20,
        []() {
          // "Start/stop radar" with the state under it ("Standby").
          const wxString state = wxGetTranslation("Standby", "opencpn-radar_pi");
          wxButton* p = nullptr;
          std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
            if (!w || p) return;
            if (auto* b = dynamic_cast<wxButton*>(w))
              if (b->IsShown() && b->GetLabel().Contains("\n") && b->GetLabel().AfterLast('\n') == state)
                p = b;
            for (wxWindow* c : w->GetChildren()) walk(c);
          };
          for (QWidget* top : QApplication::topLevelWidgets())
            if (top->isVisible()) walk(wxWindow::QtRetrieveWindowPointer(top));
          if (!p) return false;
          Press(p);
          return true;
        },
        [log](bool ok) {
          // The image builds up for a few seconds.
          QTimer::singleShot(5000, qApp, [log, ok]() { log(ok); });
        });
  } else {
    return false;
  }
  return true;
}
