// Own tests only: the actions of the visual set with a filled test config
// (scripts/visuele-set-acties.txt, scripts/testconfig-gevuld/). OCPNIOS_TEST_SCREEN
// "actie:<name>" does what a user's taps would do and logs "opened" (test_screen_ios.cpp)
// once the result or the message is on screen. Without the variable nothing here runs; the
// actions also need OCPNIOS_TEST_CONFIG=1 (the filled config), as they change routes,
// connections and plugins.
//   catalogus-openen          Download Charts, "Testwater binnen": its charts
//   catalogus-niet-bijgewerkt Download Charts, "Testwater kust" (not fetched yet): the app
//                             fetches it as it opens; its charts or the message
//   catalogus-bijwerken       "Testwater kust", then "Update Catalog": result or message
//   catalogus-oud-bijwerken   "Testwater oude installatie" (old container, 404): the message
//   catalogus-toevoegen       "Add new catalogue": the form
//   kaart-downloaden          "Testwater binnen", the first chart not up to date: after the
//                             download, the result or the message
//   kaart-downloaden-gereed   the same in the catalogue OCPNIOS_TEST_CATALOGUE (default
//                             "Testwater binnen"), then Done: the chart once the chart
//                             database update is over (logs "Done after download")
//   route-aanmaken            New route, two points tapped: the chart while making it
//   route-aangemaakt          the same, finished: the Route Manager with the new route
//   route-actief              the same, finished and activated: the chart with the route box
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
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/listctrl.h>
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
#include "connection_edit.h"
#include "model/idents.h"  // ID_ROUTE, ID_ROUTEMANAGER
#include "model/plugin_loader.h"  // PluginLoader
#include "model/route.h"
#include "model/route_point.h"
#include "model/routeman.h"  // g_pRouteMan, pRouteList
#include "ocpn_frame.h"
#include "ocpn_platform.h"  // g_Platform
#include "pluginmanager.h"  // g_pi_manager

bool ocpnios_TestToolbar(const wxString& what);              // toolbar_ios.cpp
bool ocpnios_TestOpenCatalogue(const wxString& name);         // chartdldr_ios.cpp
bool ocpnios_TestChartsShown();                               // chartdldr_ios.cpp
bool ocpnios_TestDownloading();                               // chartdldr_ios.cpp
bool ocpnios_TestPress(bool add);                             // chartdldr_ios.cpp
bool ocpnios_TestDownloadFirst();                             // chartdldr_ios.cpp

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
    Catalogue("Testwater binnen", openSettings, [log](bool ok) { Settle(log, ok); });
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
      cc->FinishRoute();
      Route* r = pRouteList->back();
      Settle(log, r && g_pRouteMan->ActivateRoute(r));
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
