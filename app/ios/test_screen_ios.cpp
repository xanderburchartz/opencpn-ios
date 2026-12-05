// Own tests only: env OCPNIOS_TEST_SCREEN=<name> opens a screen after start, so that a
// script can make the visual set of a build without tapping (29 Nov
// 2026). Without the variable nothing here runs. Names (docs/visuele-controle.md):
//   instellingen                        Settings, top level
//   instellingen/<subject>[/<page>]     a subject or a page under it, by a fixed key
//   plugins                             Settings > Plugins
//   verbindingen/editor                 a new connection in the connection editor
//   plugin:<file>                       a plugin's window ("plugin:weather_routing_pi")
//   wr, climatology                     Weather Routing, Climatology
//   over                                About OpenCPN
//   routebeheer                         the Route & Mark Manager
//   routebeheer/menu                    the same with its "..." menu open
//   weergaveopties                      the sheet of the layers button (bottom right)
//   aislijst                            the AIS target list
//   contextmenu                         the chart's menu (long press) in the middle
//   getij                               the tide window of the nearest tide station
//   popover/escape                      the same popover, then VoiceOver's escape on its
//                                       window: in the log whether it closed it
//   popover/modal                       a small dialog as popover from a toolbar button,
//                                       shown, hidden, then with ShowModal, with a text field
//                                       (iPad: a popover with Done)
//   eigenschappen/<markering|route|track>[/<page>]
//                                       the properties of a mark, a route or a track (the
//                                       route and track made in memory only, not saved),
//                                       on the notebook page with that number (0 = first)
//   datums                              no screen: the ETA texts of the status box, in the
//                                       log
//   actie:<name>                        an action with a filled test config: its result
//                                       (test_actions_ios.cpp)
// With OCPNIOS_TEST_DUMP=1 as well, the widgets of the open window go to the log
// ("ocpnios dump: ..."), with their place and size.
// The screen opens when the chart is there and no loading window is open, a few seconds
// after start. In the log: "ocpnios test screen: <name> opened" or "... not found".
// Several screens per start (tester, 29 Nov 2026: the start took two thirds of the time):
// OCPNIOS_TEST_SCREEN="a;b;c" opens a, logs "opened", and waits for the script to create
// Documents/ocpnios_test_next (after its screenshot). Then it deletes that file, closes the
// screen, logs "ocpnios test screen: a closed" once the chart is free again (or "a not
// closed" after 20 s), and opens b. After the last one: "ocpnios test screen: done".
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#include "gl_headers.h"  // Must come before anything using GL stuff

#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <typeinfo>
#include <vector>

#include <QAbstractScrollArea>
#include <QApplication>
#include <QScrollBar>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QInputMethod>
#include <QProgressBar>
#include <QScreen>
#include <QPointer>
#include <QFile>
#include <QPushButton>
#include <QFontMetrics>
#include <QMainWindow>
#include <QMouseEvent>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <wx/bookctrl.h>
#include <wx/button.h>
#include <wx/datetime.h>
#include <wx/dialog.h>
#include <wx/html/htmlwin.h>
#include <wx/hyperlink.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/log.h>
#include <wx/string.h>
#include <wx/weakref.h>

#include "chcanv.h"
#include "model/idents.h"  // ID_SETTINGS, ID_ROUTEMANAGER
#include "model/route.h"
#include "gui_lib.h"  // OCPNMessageBox
#include "model/hyperlink.h"
#include "model/route_point.h"
#include "model/routeman.h"  // pRouteList
#include "model/track.h"     // g_TrackList
#include "ocpn_frame.h"
#include "options.h"
#include "tcmgr.h"

bool ocpnios_TestToolbar(const wxString& what);         // toolbar_ios.cpp
bool ocpnios_TestSettingsPath(const wxString& path);    // options_ios.cpp
void ocpnios_TestChartOptions();                        // map_controls_ios.cpp
#include "ios_datetime.h"  // ocpnios_FormatEta, ocpnios_TimeIsUtc
wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
bool ocpnios_DismissIosMenu();                          // context_menu_ios.mm
void ocpnios_SetPopoverAnchor(QWidget* button);         // window_fit.cpp
extern TCMgr* ptcmgr;
// The actions of the visual set with a filled config (test_actions_ios.cpp).
bool ocpnios_TestAction(const wxString& name, std::function<void(bool)> log,
                        std::function<void(const wxString&, std::function<void()>)> openSettings);
extern options* g_options;

bool ocpnios_TestPopoverEscape();  // popover_ios.mm

namespace {

// With OCPNIOS_TEST_DUMP set as well: the visible widgets of the open windows with their
// place on screen, in the log, to measure a layout instead of guessing it from a picture.
void Dump() {
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible()) continue;
    // Dialogs and floating panes (the AIS list, Dashboard: a QMainWindow of their own),
    // not the main window.
    if (top->windowType() != Qt::Dialog &&
        !(qobject_cast<QMainWindow*>(top) && !(gFrame && top == gFrame->GetHandle())))
      continue;
    wxLogMessage("ocpnios dump: window %s %d,%d %dx%d sheet %d", top->metaObject()->className(),
                 top->x(), top->y(), top->width(), top->height(),
                 top->property("ocpnios_sheet").toInt());
    for (QWidget* w : top->findChildren<QWidget*>()) {
      if (!w->isVisible() || w->width() < 2) continue;
      const QPoint p = w->mapTo(top, QPoint(0, 0));
      QString text = w->property("text").toString().left(40);
      if (auto* sa = qobject_cast<QAbstractScrollArea*>(w))
        text = QString("scroll v %1 h %2 kinetic %3 flat %4 fill %5 bg %6")
                   .arg(sa->verticalScrollBar() ? sa->verticalScrollBar()->maximum() : -1)
                   .arg(sa->horizontalScrollBar() ? sa->horizontalScrollBar()->maximum() : -1)
                   .arg(sa->viewport()->property("ocpnios_kinetic").toBool())
                   .arg(sa->viewport()->property("ocpnios_flat").toBool())
                   .arg(sa->viewport()->autoFillBackground())
                   .arg(sa->viewport()->palette().color(sa->viewport()->backgroundRole()).name(QColor::HexArgb));
      text.replace('\n', ' ');
      wxLogMessage("ocpnios dump: %s %d,%d %dx%d [%s]", w->metaObject()->className(), p.x(),
                   p.y(), w->width(), w->height(), wxString::FromUTF8(text.toUtf8().constData()));
    }
  }
}

// What comes after a screen has opened (or was not found): in a series, waiting for the
// script's sign and closing it.
std::function<void(const wxString&)> g_afterOpen;

void Log(const wxString& name, bool ok) {
  wxLogMessage("ocpnios test screen: %s %s", name, ok ? "opened" : "not found");
  if (const char* d = std::getenv("OCPNIOS_TEST_DUMP"); ok && d && std::string(d) == "1")
    QTimer::singleShot(2000, qApp, [] { Dump(); });
  // Taken out first: the function may set the next one, and must not destroy itself (its
  // captures) while it runs.
  if (auto after = std::move(g_afterOpen)) {
    g_afterOpen = nullptr;
    after(name);
  }
}

// Try f every half second until it says done, at most n times.
void Retry(int n, std::function<bool()> f, std::function<void(bool)> done) {
  if (f()) {
    done(true);
    return;
  }
  if (n <= 0) {
    done(false);
    return;
  }
  QTimer::singleShot(500, qApp, [n, f, done]() { Retry(n - 1, f, done); });
}

// A wx button in an open window, by its name.
wxButton* FindButton(const wxString& name) {
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible()) continue;
    if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(top))
      if (auto* b = dynamic_cast<wxButton*>(w->FindWindow(name))) return b;
  }
  return nullptr;
}

// A loading window is up: a window with a progress bar, lower than half the screen
// (Climatology's cache, shown as an iOS alert). Not any progress bar: the GRIB window has
// one of its own and "opened" came only after the time-out.
bool IsLoadingWindow(QWidget* top) {
  if (!top->isVisible() || top->findChildren<QProgressBar*>().isEmpty()) return false;
  const QScreen* sc = top->screen();
  return sc && top->height() < sc->availableGeometry().height() / 2;
}

bool Loading() {
  for (QWidget* top : QApplication::topLevelWidgets())
    if (IsLoadingWindow(top)) return true;
  return false;
}

// No field with the focus and no keyboard: a search field that got the focus kept the
// keyboard over the next screens (Route Manager, 29 Nov).
void DropKeyboard() {
  if (QWidget* f = QApplication::focusWidget()) f->clearFocus();
  if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
}

// After the chart's menu the hook opened on an iPad: its right click without a finger
// brought the keyboard up with the menu (no text field had the focus, none in UIKit
// either). Not with a real long press (iPhone and iPad, 29 Nov 2026), so only here, for
// the screen set.
void HideKeyboardSoon() {
  for (int ms : {300, 800})
    QTimer::singleShot(ms, qApp, [] {
      if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
    });
}

bool PluginWindowUp();  // below: a window of the screen, not a loading window

void OpenPlugin(const wxString& name, const wxString& tool) {
  if (!ocpnios_TestToolbar(tool)) return Log(name, false);
  // The loading window can come a few seconds after the button (Climatology's cache): one
  // second without it and the plugin's window up; a pane docked in the main window has no
  // window of its own, so six seconds without loading also count.
  auto calm = std::make_shared<int>(0);
  Retry(
      240,
      [calm] {
        *calm = Loading() ? 0 : *calm + 1;
        return (*calm >= 2 && PluginWindowUp()) || *calm >= 12;
      },
      [name](bool) { Log(name, true); });
}

void OpenSettings(const wxString& name, const wxString& path, std::function<void()> then = {}) {
  ocpnios_TestToolbar(wxString::Format("id:%d", ID_SETTINGS));
  Retry(
      20, [path]() { return ocpnios_TestSettingsPath(path); },
      [name, then](bool ok) {
        if (ok && then) then();
        else Log(name, ok);
      });
}

// OCPNIOS_TEST_LONGLINK=1: a link with a long text, as from a GPX file (a sheet must not
// grow wider than a small iPhone, review 13.1 B3). Null without it.
Hyperlink* LongLink() {
  const char* ll = std::getenv("OCPNIOS_TEST_LONGLINK");
  if (!ll || std::string(ll) != "1") return nullptr;
  auto* h = new Hyperlink;
  h->DescrText = "https://www.example.org/harbours/netherlands/waddenzee/terschelling/"
                 "west-terschelling-jachthaven-informatie-en-tarieven-2026.html";
  h->Link = h->DescrText;
  return h;
}

// The HTML window shown in `w`, searched depth first.
wxHtmlWindow* VisibleHtml(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    auto* h = dynamic_cast<wxHtmlWindow*>(c);
    if (h && h->IsShownOnScreen()) return h;
    if (wxHtmlWindow* r = VisibleHtml(c)) return r;
  }
  return nullptr;
}

void Open(const wxString& name) {
  ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
  if (name == "instellingen") return OpenSettings(name, "");
  if (name.StartsWith("instellingen/")) return OpenSettings(name, name.Mid(13));
  if (name == "plugins") return OpenSettings(name, "plugins");
  if (name == "verbindingen/editor")
    return OpenSettings(name, "verbindingen", [name]() {
      Retry(
          10,
          [] {
            wxButton* b = FindButton("ocpnios_add_connection");
            if (!b) return false;
            wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
            ev.SetEventObject(b);
            b->GetEventHandler()->ProcessEvent(ev);
            return true;
          },
          [name](bool ok) { Log(name, ok); });
    });
  // The list of alarm sounds, as from the first "Sound" row in Alerts and Sounds: the
  // log says which sound it marks (file_picker.mm).
  if (name == "geluid/kies")
    return OpenSettings(name, "meldingen", [name]() {
      Retry(
          10,
          [] {
            wxWindow* b = g_options ? g_options->FindWindow(9341) : nullptr;
            if (!b || !b->IsShownOnScreen()) return false;
            QTimer::singleShot(0, qApp, [] {
              wxWindow* w = g_options ? g_options->FindWindow(9341) : nullptr;
              if (!w) return;
              wxCommandEvent ev(wxEVT_BUTTON, w->GetId());
              ev.SetEventObject(w);
              w->GetEventHandler()->ProcessEvent(ev);
            });
            return true;
          },
          [name](bool ok) { Log(name, ok); });
    });
  if (name.StartsWith("actie:") &&
      ocpnios_TestAction(
          name.Mid(6), [name](bool ok) { Log(name, ok); },
          [name](const wxString& path, std::function<void()> then) { OpenSettings(name, path, then); }))
    return;
  if (name.StartsWith("plugin:")) return OpenPlugin(name, name.Mid(7));
  // A question as OpenCPN asks it (OCPNMessageBox) and a plain wxMessageDialog: both
  // are to show as an iOS alert. After the event loop, as they are modal.
  if (name == "melding/vraag" || name == "melding/dialoog") {
    const bool question = name == "melding/vraag";
    QTimer::singleShot(300, qApp, [name, question]() {
      Log(name, true);
      if (question)
        OCPNMessageBox(gFrame, _("Are you sure you want to delete this route?"),
                       _("OpenCPN Route Delete"), wxYES_NO);
      else
        wxMessageDialog(gFrame, "Test message", "Test", wxOK).ShowModal();
    });
    return;
  }
  // A short dialog with an HTML page and OK, as o-charts' "Show Chart Info"
  // (o-charts_pi.cpp, its HTML message dialog): to be a sheet, not an alert.
  if (name == "melding/html") {
    QTimer::singleShot(300, qApp, [name]() {
      Log(name, true);
      wxDialog dlg(gFrame, wxID_ANY, "Chart Info");
      auto* sz = new wxBoxSizer(wxVERTICAL);
      auto* html = new wxHtmlWindow(&dlg, wxID_ANY, wxDefaultPosition, wxSize(300, 120),
                                    wxHW_SCROLLBAR_AUTO | wxHW_NO_SELECTION);
      html->SetPage("<p><b>No charts installed.</b></p><p>Test chart information.</p>");
      sz->Add(html, 1, wxEXPAND);
      if (wxSizer* b = dlg.CreateSeparatedButtonSizer(wxOK)) sz->Add(b, 0, wxEXPAND | wxALL, 5);
      dlg.SetSizerAndFit(sz);
      dlg.ShowModal();
    });
    return;
  }
  if (name == "over" || name == "over/scroll") {  // About OpenCPN, as from its toolbar button
    if (!ocpnios_TestToolbar(wxString::Format("id:%d", ID_ABOUT))) return Log(name, false);
    // Opened only when the About window is there (review 13.1, B8).
    QTimer::singleShot(1500, qApp, [name]() {
      wxWindow* about = nullptr;
      for (wxWindow* w : wxTopLevelWindows)
        if (w->IsShown() && std::string(typeid(*w).name()).find("AboutFrame") != std::string::npos)
          about = w;
      // over/scroll: its page scrolled down by 600 pixels, as a finger would (wx patch
      // 0004: the scroll rate is not wxHTML_SCROLL_STEP).
      if (about && name == "over/scroll") {
        // The licence: a long page (its link in the About sheet).
        std::function<wxHyperlinkCtrl*(wxWindow*)> link = [&](wxWindow* w) -> wxHyperlinkCtrl* {
          for (wxWindow* c : w->GetChildren()) {
            auto* l = dynamic_cast<wxHyperlinkCtrl*>(c);
            if (l && l->GetLabel().Lower().Contains("licen")) return l;  // License, Licentie
            if (wxHyperlinkCtrl* r = link(c)) return r;
          }
          return nullptr;
        };
        // The scroll first: the licence opens as a modal sheet, which waits here.
        QTimer::singleShot(1500, qApp, [] {
          wxHtmlWindow* h = nullptr;
          for (wxWindow* w : wxTopLevelWindows)
            if (!h && w->IsShown()) h = VisibleHtml(w);
          if (!h) {
            wxLogMessage("ocpnios test: about html not found");
            return;
          }
          // In pixels, as touch_ui.cpp sets it when a finger scrolls (PixelScrollUnits).
          h->SetScrollRate(0, 1);
          int ux, uy, x, y;
          h->GetScrollPixelsPerUnit(&ux, &uy);
          h->Scroll(-1, 600 / (uy > 0 ? uy : 1));
          h->GetViewStart(&x, &y);
          wxLogMessage("ocpnios test: about html unit %d, view start %d", uy, y);
        });
        if (wxHyperlinkCtrl* l = link(about)) {
          wxWeakRef<wxHyperlinkCtrl> wl(l);
          QTimer::singleShot(0, qApp, [wl]() {
            if (!wl) return;
            wxHyperlinkEvent ev(wl.get(), wl->GetId(), wl->GetURL());
            wl->GetEventHandler()->ProcessEvent(ev);
          });
        }
      }
      Log(name, about != nullptr);
    });
    return;
  }
  if (name == "wr") return OpenPlugin(name, "weather_routing_pi");
  if (name == "climatology") return OpenPlugin(name, "climatology_pi");
  if (name == "routebeheer")
    return Log(name, ocpnios_TestToolbar(wxString::Format("id:%d", ID_ROUTEMANAGER)));
  if (name == "routebeheer/menu") {
    ocpnios_TestToolbar(wxString::Format("id:%d", ID_ROUTEMANAGER));
    Retry(
        10,
        [name] {
          wxButton* b = FindButton("ocpnios_rm_more");
          if (!b) return false;
          // The menu waits in exec() until it closes: "opened" first, the menu after it
          // (tester, 29 Nov: no "opened" while the menu was up).
          Log(name, true);
          wxWeakRef<wxButton> wb(b);
          QTimer::singleShot(0, qApp, [wb]() {
            if (!wb) return;
            wxCommandEvent ev(wxEVT_BUTTON, wb->GetId());
            ev.SetEventObject(wb.get());
            wb->GetEventHandler()->ProcessEvent(ev);
          });
          return true;
        },
        [name](bool ok) {
          if (!ok) Log(name, false);
        });
    return;
  }
  if (name == "popover/modal" || name == "popover/escape") {
    // ShowModal waits until the dialog closes: "opened" first.
    Log(name, true);
    const bool escape = name == "popover/escape";
    QTimer::singleShot(0, qApp, [escape] {
      if (!gFrame) return;
      // The first button of the toolbar is the anchor, as a tap on it would be.
      for (QToolButton* b : gFrame->GetHandle()->findChildren<QToolButton*>())
        if (b->isVisible() && b->property("ocpnios_toolid").isValid()) {
          ocpnios_SetPopoverAnchor(b);
          break;
        }
      wxDialog dlg(gFrame, wxID_ANY, "Modal");
      auto* sz = new wxBoxSizer(wxVERTICAL);
      sz->Add(new wxStaticText(&dlg, wxID_ANY, "A small modal dialog"), 0, wxALL, 12);
      sz->Add(new wxTextCtrl(&dlg, wxID_ANY, ""), 0, wxEXPAND | wxLEFT | wxRIGHT, 12);
      sz->Add(dlg.CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 12);
      dlg.SetSizerAndFit(sz);
      // A popover by its own choice (popovers are opt-in), first shown plainly and hidden,
      // then modal: the second showing must bring Done back (review 2 of the popovers, B2).
      if (dlg.GetHandle()) dlg.GetHandle()->setProperty("ocpnios_popover", true);
      dlg.Show();
      dlg.Hide();
      if (escape)
        QTimer::singleShot(1500, qApp, [] {
          wxLogMessage("ocpnios test: popover escape handled %d",
                       ocpnios_TestPopoverEscape() ? 1 : 0);
        });
      const int r = dlg.ShowModal();
      if (escape) wxLogMessage("ocpnios test: popover closed, return %d (ok %d)", r, wxID_OK);
    });
    return;
  }
  if (name == "weergaveopties") {
    ocpnios_TestChartOptions();
    return Log(name, true);
  }
  if (name == "aislijst" && cc) {
    cc->ShowAISTargetList();
    return Log(name, true);
  }
  if (name == "contextmenu" && cc) {
    // As a long press does (iOS: a right click on the chart).
    const wxSize sz = cc->GetClientSize();
    wxMouseEvent down(wxEVT_RIGHT_DOWN);
    down.SetPosition(wxPoint(sz.x / 2, sz.y / 2));
    down.SetEventObject(cc);
    wxMouseEvent up(wxEVT_RIGHT_UP);
    up.SetPosition(down.GetPosition());
    up.SetEventObject(cc);
    // The menu waits in exec() until it closes: "opened" first, the menu after it.
    Log(name, true);
    wxWeakRef<ChartCanvas> wc(cc);
    QTimer::singleShot(0, qApp, [wc, down, up]() mutable {
      if (!wc) return;
      HideKeyboardSoon();
      wc->GetEventHandler()->ProcessEvent(down);
      wc->GetEventHandler()->ProcessEvent(up);
    });
    return;
  }
  if (name == "datums") {
    // The ETA of the status box (status_panel.cpp) 2 hours, 30 hours and 10 days ahead,
    // with its width in the font of the floating box's values, beside that of "--:--".
    QFont f = QApplication::font();
    f.setPixelSize(28);  // the floating box's values (status_panel.cpp, valStyle)
    f.setWeight(QFont::DemiBold);
    const QFontMetrics fm(f);
    for (int hours : {2, 30, 240}) {
      const wxString t = ocpnios_FormatEta(wxDateTime::Now().Add(wxTimeSpan::Hours(hours)));
      wxLogMessage("ocpnios datums: +%dh [%s] %d px (--:-- %d px), utc %d", hours, t,
                   fm.horizontalAdvance(QString::fromUtf8(t.utf8_str().data())),
                   fm.horizontalAdvance("--:--"), ocpnios_TimeIsUtc() ? 1 : 0);
    }
    // The forms the core's date hook asks for (datetime_hook_ios.cpp, tide window), in
    // winter and in summer, beside the core's own zone name (%Z).
    const wxDateTime now = wxDateTime::Now();
    const wxDateTime summer(1, wxDateTime::Jul, now.GetYear(), 12, 0, 0);
    for (const wxDateTime& d : {now, summer})
      wxLogMessage("ocpnios datums: local+zone [%s] (%%Z %s) utc+zone [%s] utc-zone [%s] day [%s]",
                   ocpnios_FormatDateTime(d, 'b', true, "Local Time", 1), d.Format("%Z"),
                   ocpnios_FormatDateTime(d, 'b', false, "UTC", 1),
                   ocpnios_FormatDateTime(d, 't', false, "UTC", 0),
                   ocpnios_FormatDate(d.GetYear(), d.GetMonth() + 1, d.GetDay(), 2));
    // The catalogue looked for once per set and language, not per text (review 3).
    const int before = ocpnios_CatalogueTries();
    for (int k = 0; k < 100; k++) ocpnios_Tr("Light", "Licht");
    wxLogMessage("ocpnios datums: catalogue tries %d, after 100 texts %d", before,
                 ocpnios_CatalogueTries());
    return Log(name, true);
  }
  if (name.StartsWith("eigenschappen/") && cc) {
    // Only with the test config (OCPNIOS_TEST_CONFIG=1): it adds a mark, a route and a
    // track to the running app, in memory only.
    const char* tc = std::getenv("OCPNIOS_TEST_CONFIG");
    if (!tc || std::string(tc) != "1") return Log(name, false);
    const wxString what = name.Mid(14).BeforeFirst('/');
    long page = 0;
    name.Mid(14).AfterFirst('/').ToLong(&page);
    const double lat = cc->GetVP().clat, lon = cc->GetVP().clon;
    if (what == "markering") {
      auto* rp = new RoutePoint(lat, lon, "triangle", "Test mark");
      // OCPNIOS_TEST_LONGLINK=1: a link with a long text, as from a GPX file (a sheet must
      // not grow wider than a small iPhone, review 13.1 B3).
      if (Hyperlink* h = LongLink()) rp->m_HyperlinkList->push_back(h);
      cc->ShowMarkPropertiesDialog(rp);
    } else if (what == "route" && pRouteList) {
      auto* r = new Route();
      r->m_RouteNameString = "Test route";
      r->AddPoint(new RoutePoint(lat, lon, "diamond", "A"));
      r->AddPoint(new RoutePoint(lat + 0.1, lon + 0.1, "diamond", "B"));
      if (Hyperlink* h = LongLink()) r->m_HyperlinkList->push_back(h);
      pRouteList->push_back(r);
      cc->ShowRoutePropertiesDialog(_("Route Properties"), r);
    } else if (what == "track") {
      auto* t = new Track();
      t->SetName("Test track");
      t->AddPoint(new TrackPoint(lat, lon, wxDateTime::Now()));
      t->AddPoint(new TrackPoint(lat + 0.1, lon + 0.1, wxDateTime::Now()));
      if (Hyperlink* h = LongLink()) t->m_TrackHyperlinkList->push_back(h);
      g_TrackList.push_back(t);
      cc->ShowTrackPropertiesDialog(t);
    } else {
      return Log(name, false);
    }
    // The notebook page asked for, once the dialog is laid out; in the properties
    // dialog itself, not another open window.
    const char* cls = what == "markering" ? "MarkInfo" : what == "route" ? "RouteProp" : "TrackProp";
    QTimer::singleShot(1500, qApp, [name, page, cls]() {
      bool done = false;
      for (wxWindow* top : wxTopLevelWindows) {
        if (!top->IsShown() || done) continue;
        if (std::string(typeid(*top).name()).find(cls) == std::string::npos) continue;
        std::function<void(wxWindow*)> find = [&](wxWindow* w) {
          for (wxWindow* c : w->GetChildren()) {
            if (done || c->IsTopLevel()) continue;
            if (auto* nb = dynamic_cast<wxBookCtrlBase*>(c)) {
              if (page < (long)nb->GetPageCount()) nb->SetSelection(page);
              done = true;
            } else {
              find(c);
            }
          }
        };
        find(top);
      }
      Log(name, done);
    });
    return;
  }
  if (name == "getij" && cc && ptcmgr) {
    // The tide station ('T') nearest to the middle of the chart.
    const double lat = cc->GetVP().clat, lon = cc->GetVP().clon;
    const IDX_entry* best = nullptr;
    double bestD = 1e12;
    for (int i = 1; i <= ptcmgr->Get_max_IDX(); i++) {
      const IDX_entry* e = ptcmgr->GetIDX_entry(i);
      if (!e || e->IDX_type != 'T') continue;
      const double dy = e->IDX_lat - lat, dx = (e->IDX_lon - lon) * std::cos(lat * M_PI / 180);
      const double d = dx * dx + dy * dy;
      if (d < bestD) {
        bestD = d;
        best = e;
      }
    }
    if (best) {
      const wxSize sz = cc->GetClientSize();
      cc->DrawTCWindow(sz.x / 2, sz.y / 2, (void*)best);
    }
    return Log(name, best != nullptr);
  }
  Log(name, false);
}

// The chart is there and no window above it (welcome, loading, a message).
bool Ready() {
  if (!gFrame || !gFrame->GetPrimaryCanvas()) return false;
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible() && top->isWindow() && top->windowType() == Qt::Dialog) return false;
  return true;
}

// The top-level windows open once the app has started (toolbar, boxes on the chart): what
// else is open belongs to the screen of the test.
std::set<QWidget*> g_baseline;

void TakeBaseline() {
  g_baseline.clear();
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible()) g_baseline.insert(top);
}

std::vector<QWidget*> Extra() {
  std::vector<QWidget*> out;
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible() && !g_baseline.count(top)) out.push_back(top);
  return out;
}

bool PluginWindowUp() {
  for (QWidget* top : Extra())
    if (!IsLoadingWindow(top)) return true;
  return false;
}

// The chart free again: no window of a screen, no iOS menu.
bool Clear() { return Ready() && Extra().empty(); }

// Close what a screen opened: the iOS menu, the windows that were not there at start; a
// plugin's pane docked in the main window by its toolbar button again.
void CloseScreen(const wxString& name, bool again = false) {
  ocpnios_DismissIosMenu();
  DropKeyboard();
  const std::vector<QWidget*> found = Extra();
  // Guarded: closing one window can delete others with it (Weather Routing and its own
  // dialogs; a plain pointer then crashed the app).
  std::vector<QPointer<QWidget>> extra(found.begin(), found.end());
  options* settings = g_options && g_options->IsShown() ? g_options : nullptr;
  for (const QPointer<QWidget>& top : extra) {
    if (!top || !top->isVisible()) continue;
    wxWindow* w = wxWindow::QtRetrieveWindowPointer(top);
    // Settings itself with Done, as by hand: Close() on it crashed the app (SIGSEGV).
    if (settings && w == settings) continue;
    // A sheet with its Done, as by hand (the layers sheet ignored Close()); a popover
    // (iPad) has it hidden: a tap beside it does the same (window_fit.cpp).
    if (auto* d = top->findChild<QPushButton*>("ocpnios_sheet_done");
        d && (d->isVisible() || top->property("ocpnios_sheet").toInt() == 5))
      d->click();
    else if (w)
      w->Close();
    else
      top->close();
  }
  if (settings && settings->m_OKButton) {
    wxCommandEvent done(wxEVT_BUTTON, settings->m_OKButton->GetId());
    done.SetEventObject(settings->m_OKButton);
    settings->m_OKButton->GetEventHandler()->ProcessEvent(done);
  }
  const bool plugin = name.StartsWith("plugin:") || name == "wr" || name == "climatology";
  // Only the first time: pressed again while the pane was still going it opened again and
  // the app crashed (Polar, 29 Nov).
  if (plugin && found.empty() && !again) {
    const wxString tool = name == "wr"            ? wxString("weather_routing_pi")
                          : name == "climatology" ? wxString("climatology_pi")
                                                  : name.Mid(7);
    ocpnios_TestToolbar(tool);
  }
}

const QString kNext = QDir::homePath() + "/Documents/ocpnios_test_next";

void RunSeries(std::shared_ptr<std::vector<wxString>> names, size_t i);

// After screen i opened: wait for the script's sign, close it, then the next one.
void AwaitNext(std::shared_ptr<std::vector<wxString>> names, size_t i) {
  if (!QFile::exists(kNext)) {
    QTimer::singleShot(500, qApp, [names, i]() { AwaitNext(names, i); });
    return;
  }
  QFile::remove(kNext);
  const wxString name = (*names)[i];
  CloseScreen(name);
  auto clearFor = std::make_shared<int>(0);
  auto tries = std::make_shared<int>(0);
  auto step = std::make_shared<std::function<void()>>();
  *step = [names, i, name, clearFor, tries, step]() {
    ++*tries;
    *clearFor = Clear() ? *clearFor + 1 : 0;
    if (*tries == 10) CloseScreen(name, true);  // once more: a window that came up late
    if (*clearFor < 2 && *tries < 40) {
      QTimer::singleShot(500, qApp, [step]() { (*step)(); });
      return;
    }
    wxLogMessage("ocpnios test screen: %s %s", name, *clearFor >= 2 ? "closed" : "not closed");
    RunSeries(names, i + 1);
  };
  QTimer::singleShot(500, qApp, [step]() { (*step)(); });
}

void RunSeries(std::shared_ptr<std::vector<wxString>> names, size_t i) {
  if (i >= names->size()) {
    g_afterOpen = nullptr;
    wxLogMessage("ocpnios test screen: done");
    return;
  }
  g_afterOpen = [names, i](const wxString&) { AwaitNext(names, i); };  // once (Log)
  Open((*names)[i]);
}

}  // namespace

// Called once the app has started (frame_ios.cpp, ocpnios_OnStartupDone). Not a Qt startup
// function: that runs inside the QApplication constructor, before the event dispatcher exists,
// and crashed the app on start.
void ocpnios_TestRotate(bool landscape);  // app_window.mm
extern int ocpnios_wr_ticks;               // wr_progress_ios.cpp
extern qint64 ocpnios_wr_tick_ns;          // wr_progress_ios.cpp

void ocpnios_TestScreenStart() {
  static bool started = false;
  if (started) return;
  started = true;
  const char* env = std::getenv("OCPNIOS_TEST_SCREEN");
  if (!env || !*env) return;
  const wxString name = wxString::FromUTF8(env);
  auto names = std::make_shared<std::vector<wxString>>();
  for (const wxString& n : wxSplit(name, ';', '\0'))
    if (!n.Strip(wxString::both).empty()) names->push_back(n.Strip(wxString::both));
  QFile::remove(kNext);  // a sign left from an earlier run
  // A colour scheme while a screen is open (30 Nov 2026, HTML pages after a switch): the
  // script writes 1 (day), 2 (dusk) or 3 (night) into Documents/ocpnios_test_scheme; light
  // and dark in day follow the simulator's appearance.
  {
    const QString schemeFile = QDir::homePath() + "/Documents/ocpnios_test_scheme";
    QFile::remove(schemeFile);
    auto* poll = new QTimer(qApp);
    poll->setInterval(500);
    QObject::connect(poll, &QTimer::timeout, qApp, [schemeFile]() {
      QFile f(schemeFile);
      if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
      const int cs = QString::fromUtf8(f.readAll()).trimmed().toInt();
      f.close();
      QFile::remove(schemeFile);
      if (!gFrame || cs < 1 || cs > 3) return;
      gFrame->SetAndApplyColorScheme(static_cast<ColorScheme>(cs));
      wxLogMessage("ocpnios test scheme: %d", cs);
    });
    poll->start();
  }
  // A drag with one finger, as a finger moves (panels, the grabber): the script writes
  // "x1,y1,x2,y2" in points into Documents/ocpnios_test_drag. Press at the first point,
  // 30 moves one frame (16 ms) apart through the event loop, release at the second. Logs
  // the longest and mean time the app took per move and the Weather Routing ticks meanwhile.
  {
    const QString dragFile = QDir::homePath() + "/Documents/ocpnios_test_drag";
    QFile::remove(dragFile);
    auto* poll = new QTimer(qApp);
    poll->setInterval(500);
    QObject::connect(poll, &QTimer::timeout, qApp, [dragFile]() {
      QFile f(dragFile);
      if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
      const QStringList v = QString::fromUtf8(f.readAll()).trimmed().split(',');
      f.close();
      QFile::remove(dragFile);
      if (v.size() != 4) return;
      const QPoint a(v[0].toInt(), v[1].toInt()), b(v[2].toInt(), v[3].toInt());
      QPointer<QWidget> hit = QApplication::widgetAt(a);
      if (!hit) return;
      auto send = [hit](QEvent::Type t, QPoint at, Qt::MouseButtons buttons) {
        if (!hit) return;
        QMouseEvent ev(t, hit->mapFromGlobal(QPointF(at)), QPointF(at), Qt::LeftButton, buttons,
                       Qt::NoModifier);
        QApplication::sendEvent(hit, &ev);
      };
      struct Drag { int step = 0; qint64 maxNs = 0, sumNs = 0, tickNs0 = 0; int ticks0 = 0; };
      auto d = std::make_shared<Drag>();
      d->ticks0 = ocpnios_wr_ticks;
      d->tickNs0 = ocpnios_wr_tick_ns;
      send(QEvent::MouseButtonPress, a, Qt::LeftButton);
      auto* t = new QTimer(qApp);
      t->setInterval(16);
      QObject::connect(t, &QTimer::timeout, qApp, [t, d, a, b, hit, send]() {
        constexpr int kSteps = 30;
        if (++d->step <= kSteps) {
          QElapsedTimer el;
          el.start();
          send(QEvent::MouseMove, a + (b - a) * d->step / kSteps, Qt::LeftButton);
          QCoreApplication::processEvents();  // the layout and paint of this frame
          const qint64 ns = el.nsecsElapsed();
          d->maxNs = std::max(d->maxNs, ns);
          d->sumNs += ns;
          return;
        }
        t->stop();
        t->deleteLater();
        send(QEvent::MouseButtonRelease, b, Qt::NoButton);
        QWidget* top = hit ? hit->window() : nullptr;
        wxLogMessage("ocpnios test drag: (%d,%d) to (%d,%d), window at y %d height %d, per move "
                     "max %.1f ms mean %.1f ms, wr ticks %d taking %.1f ms",
                     a.x(), a.y(), b.x(), b.y(), top ? top->y() : -1, top ? top->height() : -1,
                     d->maxNs / 1e6, d->sumNs / 1e6 / kSteps, ocpnios_wr_ticks - d->ticks0,
                     (ocpnios_wr_tick_ns - d->tickNs0) / 1e6);
      });
      t->start();
    });
    poll->start();
  }
  // A turn of the device (panels on a phone and an iPad): "l" landscape, "p" portrait in
  // Documents/ocpnios_test_rotate. On an iPad only with a test copy of the app with
  // UIRequiresFullScreen (in its windowing modes iPadOS refuses the turn).
  {
    const QString rotateFile = QDir::homePath() + "/Documents/ocpnios_test_rotate";
    QFile::remove(rotateFile);
    auto* poll = new QTimer(qApp);
    poll->setInterval(500);
    QObject::connect(poll, &QTimer::timeout, qApp, [rotateFile]() {
      QFile f(rotateFile);
      if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
      const QString v = QString::fromUtf8(f.readAll()).trimmed();
      f.close();
      QFile::remove(rotateFile);
      ocpnios_TestRotate(v == "l");
      wxLogMessage("ocpnios test rotate: %s", v.toUtf8().constData());
    });
    poll->start();
  }
  // Every second; three seconds after the chart is first ready, as after a start by hand.
  auto* tries = new int(0);
  auto* readyFor = new int(0);
  auto* timer = new QTimer(qApp);
  timer->setInterval(1000);
  QObject::connect(timer, &QTimer::timeout, qApp, [timer, tries, readyFor, name, names]() {
    ++*tries;
    *readyFor = Ready() ? *readyFor + 1 : 0;
    if (*readyFor < 3 && *tries < 600) return;
    timer->stop();
    timer->deleteLater();
    if (*readyFor < 3) return Log(name, false);
    TakeBaseline();
    if (names->size() > 1) RunSeries(names, 0);
    else Open(name);
  });
  timer->start();
}
