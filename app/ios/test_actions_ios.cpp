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
//   route-aanmaken            New route, two points tapped: the chart while making it
//   route-aangemaakt          the same, finished: the Route Manager with the new route
//   route-actief              the same, finished and activated: the chart with the route box
//   verbinding-toevoegen      Connections, a new TCP connection 127.0.0.1:20110, Done: the list
//   plugin-uit, plugin-aan    Settings > Plugins: Dashboard off, or off and on again
//   ais-doelinfo              the AIS target list, the first target, Target info
//   grib-openen, grib-kapot   the GRIB panel, Documents/GRIB/noordzee_gfs.grb2 or kapot.grb2
//                             (the panel names a broken file in its title; no message)
//   radar-emulator            the radar button, then transmit: radar_pi's own emulator. Not a
//                             user's tap (OCPNIOS_TEST_NOT_A_TAP): no real radar is woken or
//                             switched on; the emulator sends nothing.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <QApplication>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/listctrl.h>
#include <wx/radiobut.h>
#include <wx/stdpaths.h>
#include <wx/textctrl.h>
#include <wx/translation.h>

#include "ais_target_list_dlg.h"
#include "chcanv.h"
#include "connection_edit.h"
#include "model/idents.h"  // ID_ROUTE, ID_ROUTEMANAGER
#include "model/route.h"
#include "model/route_point.h"
#include "model/routeman.h"  // g_pRouteMan, pRouteList
#include "ocpn_frame.h"
#include "ocpn_platform.h"  // g_Platform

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
                      if (FindOpen<ConnectionEditDialog>() == nullptr) return true;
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
  } else if (name == "grib-openen") {
    OpenGribFile("noordzee_gfs.grb2", log);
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
