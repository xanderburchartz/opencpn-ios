// iOS parts of the OpenCPN main frame (gui/src/ocpn_frame.cpp) and of MyApp
// (gui/src/ocpn_app.cpp): resize handling during rotation, colours of menu bar and
// status bar per colour scheme, end of startup. Members of
// MyFrame are declared in gui/include/gui/ocpn_frame.h; the free functions are
// declared at their call sites. They live here so that the core files only carry
// the hooks that call them. Built once MyFrame declares IosOnSize
// (app/CMakeLists.txt).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <wx/wx.h>
#include <wx/aui/aui.h>
#include <wx/filename.h>

#include <QtWidgets/QWidget>
#include <QApplication>
#include <QGuiApplication>
#include <QTimer>

#include <vector>

#include "model/gui_vars.h"  // g_compass_scalefactor
#include "model/safe_mode.h"
#include "model/ais_state_vars.h"  // alarm sound files
#include "model/config_vars.h"     // g_SART_sound_file, gWorldMapLocation
#include "ocpn_platform.h"         // g_Platform
#include "chcanv.h"          // ChartCanvas, g_canvasArray, global_color_scheme
#include "compass.h"
#include "font_mgr.h"     // object query text colour
#include "ocpn_gl_options.h"  // g_GLOptions
#include "navutil.h"         // pConfig
#include "routemanagerdialog.h"  // pRouteManagerDialog
#include "ocpn_frame.h"
#include "toolbar.h"         // g_MainToolbar
#include "color_scheme.h"    // OcpnIosApplyUiColors (app/ios/color_scheme.mm)

#ifdef __OCPN__IOS__
void ocpnios_HideStartupBusy();  // app/ios/startup_busy.mm
void ocpnios_StatusPanelInit();  // app/ios/status_panel.cpp
void ocpnios_ToolbarInit();      // app/ios/toolbar_ios.cpp
void ocpnios_MapControlsInit();  // app/ios/map_controls_ios.cpp
void ocpnios_DefaultInternalGps();  // app/ios/internal_gps.mm
wxString ocpnios_MapToContainer(const wxString& path);  // app/ios/plugins_ios.cpp
void ocpnios_RememberContainer();                      // app/ios/plugins_ios.cpp
void ocpnios_CoreOverlaysOff();  // app/ios/map_controls_ios.cpp

// iOS: menu bar, status bar and iOS status bar follow the color scheme, using
// the UI colors from the OpenCPN color table (DILG1 background, UITX1 text).
// Day: light grey with black text, as before (the status bar sits at the bottom
// near the home indicator, where it is black).
// iOS installs every app update (and every TestFlight build) in a new folder, so
// settings that point into the app bundle point to a folder that no longer exists.
// Tide/current data is mapped when the config is read (ocpnios_MapBundleDataPath,
// plugins_ios.cpp); the alarm sounds and the basemap were not: after an update the AIS,
// DSC, SART and anchor alarm sound files pointed to the old bundle (simulator config,
// 26 Nov 2026). Point them into the current bundle again, once, before any alarm plays.
static wxString ocpnios_Rebase(const wxString &path, const wxString &appRoot) {
  // Already in the current bundle, or not in a bundle. An old bundle path can still
  // exist on a Mac (App Translocation) without being usable: rebase it anyway.
  if (path.empty() || appRoot.empty() || path.StartsWith(appRoot)) return path;
  const int i = path.Find(".app/");
  if (i == wxNOT_FOUND) return path;
  const wxString moved = appRoot + path.Mid(i + 5);
  return (wxFileExists(moved) || wxDirExists(moved)) ? moved : path;
}

static void ocpnios_RebaseBundlePaths() {
  static bool done = false;
  if (done || !g_Platform) return;
  done = true;
  const wxString shared = g_Platform->GetSharedDataDir();
  const int i = shared.Find(".app/");
  if (i == wxNOT_FOUND) return;
  const wxString appRoot = shared.Left(i + 5);
  for (wxString *s : {&g_AIS_sound_file, &g_DSC_sound_file, &g_SART_sound_file,
                      &g_anchorwatch_sound_file, &g_sAIS_Alert_Sound_File,
                      &gWorldMapLocation})
    *s = ocpnios_Rebase(*s, appRoot);
}

// Menu bar, status bar, sheets, alerts and the iOS status bar in the look of the
// interface: Day follows the system's light or dark mode, Dusk and Night are always
// dark (the interface is never bright at night). The chart keeps OpenCPN's scheme.
static void ocpnios_ApplyUiLook(wxFrame *frame) {
  if (!frame || !frame->GetHandle()) return;
  const bool day = global_color_scheme == GLOBAL_COLOR_SCHEME_DAY ||
                   global_color_scheme == GLOBAL_COLOR_SCHEME_RGB;
  const bool night = global_color_scheme == GLOBAL_COLOR_SCHEME_NIGHT;
  const bool sysDark = day && ocpnios_SystemDark();
  const int look = !day ? (night ? kUiNight : kUiDusk) : (sysDark ? kUiDark : kUiLight);
  if (qApp->property("ocpnios_look").toInt() != look || !qApp->property("ocpnios_look").isValid())
    wxLogMessage("iOS interface look %d (0 light, 1 dark, 2 dusk, 3 night)", look);
  qApp->setProperty("ocpnios_look", look);
  // Dusk and night: near black like the toolbar, with dimmed text. DILG1 from the
  // color table gave mid grey (dusk ~#6e6e6e, night ~#4f4f4f), lighter than the
  // chart and the toolbar. Dark mode: iOS's dark background with white text.
  wxColour bg = look == kUiLight  ? wxColour(235, 235, 235)
                : look == kUiDark ? wxColour(28, 28, 30)
                : night           ? wxColour(0, 0, 0)
                                  : wxColour(20, 20, 22);
  wxColour fg = look == kUiLight  ? wxColour(0, 0, 0)
                : look == kUiDark ? wxColour(255, 255, 255)
                : night           ? wxColour(90, 90, 90)
                                  : wxColour(141, 141, 147);
  OcpnIosApplyUiColors(frame->GetHandle(), bg.Red(), bg.Green(), bg.Blue(),
                       fg.Red(), fg.Green(), fg.Blue(), look != kUiLight);

  // Object query: OpenCPN writes its text in the "ObjectQuery" font colour (black) on
  // the window, which is dark here in dark mode, dusk and night: the text was
  // invisible. A colour that is one of these defaults follows the look; a colour the
  // user picked stays.
  const wxColour text[] = {wxColour(0, 0, 0), wxColour(255, 255, 255),
                           wxColour(200, 200, 204), wxColour(170, 70, 70)};
  const wxString el = _("ObjectQuery");
  const wxColour now = FontMgr::Get().GetFontColor(el);
  for (const wxColour &c : text)
    if (now == c) {
      FontMgr::Get().SetFontColor(el, text[look]);
      break;
    }
}

// Follow the system while the app runs: Settings, Control Center or the automatic
// switch at sunset change it without telling the app's (overridden) windows.
static void ocpnios_WatchSystemLook() {
  static QTimer *timer = nullptr;
  if (timer) return;
  timer = new QTimer(qApp);
  QObject::connect(timer, &QTimer::timeout, qApp, []() {
    static int last = -1;
    const int now = ocpnios_SystemDark() ? 1 : 0;
    if (now == last) return;
    const bool first = last < 0;
    last = now;
    if (!first && gFrame) ocpnios_ApplyUiLook(gFrame);
  });
  timer->start(1000);
}

// Settings with one good value on iOS; their switches are gone from Options
// (options_ios.cpp, Xander's review of 27 Nov 2026). Set again with every scheme
// change, so an old config or a plugin cannot leave them off.
static void ocpnios_FixedSettings() {
  g_bsmoothpanzoom = true;   // smooth panning and zooming
  g_btenhertz = true;        // own ship and chart at 10 Hz
  g_btouch = true;           // touchscreen interface
  g_config_display_size_manual = false;  // screen size from the system
  g_enable_root_menu_debug = false;      // no Debug in the chart menu
  g_bskew_comp = true;  // skewed raster charts always north up (ronde 8, Xander)
  // Deleting a route or track from the chart menu always asks, with Delete in red (Xander,
  // 28 Nov 2026: the switch "Confirm deletion" adds nothing on iOS). The Route Manager
  // always asks anyway; one mark from the chart menu goes without a question, as on the
  // desktop.
  g_bConfirmObjectDelete = true;
  g_bopengl = true;
  // Compression only once, before OpenGL starts: OpenCPN then turns it off by itself
  // when the GPU has no format it can use (SetupCompression). Switched on again after
  // that, the texture cache would compress to a format the GPU does not have.
  static bool first = true;
  if (first) {
    first = false;
    g_GLOptions.m_bTextureCompression = true;
    g_GLOptions.m_bTextureCompressionCaching = true;
  }
  g_GLOptions.m_GLPolygonSmoothing = true;
  g_GLOptions.m_GLLineSmoothing = true;
  g_GLOptions.m_bUseAcceleratedPanning = true;
}

// Chart downloader: new catalogues go to OpenCPN's chart folder "Kaarten" in the app's
// documents (Files: On My iPad > OpenCPN > Kaarten) instead of "Charts" next to it
// (Xander, 27 Nov 2026). Only while the user has not chosen a folder; catalogues keep
// their own folder, so charts already downloaded stay where they are and stay listed.
bool ocpnios_NewInstall();  // data_safety.mm

static void ocpnios_NewInstallDefaults() {
  static bool done = false;
  if (done || !pConfig || !g_Platform) return;
  done = true;
  const wxString old = pConfig->GetPath();
  // A new installation starts with the chart downloader on, as OpenCPN does on the
  // desktop (OCPNPlatform::SetDefaultOptions); every other plugin, o-charts too, stays
  // off (Xander, 28 Nov 2026). An existing installation keeps its choice. This runs
  // from the first colour scheme, before OpenCPN loads its plugins.
  if (ocpnios_NewInstall()) {
    pConfig->SetPath("/PlugIns/libchartdldr_pi.dylib");
    if (!pConfig->HasEntry("bEnabled")) pConfig->Write("bEnabled", true);
    // Times in the device's local time instead of OpenCPN's default UTC (Xander,
    // 29 Nov 2026); Settings > Units can still switch to UTC. Before anything formats
    // a time: notifications and the MOB label follow this setting.
    g_datetime_format = "Local Time";
    pConfig->SetPath("/Settings");
    pConfig->Write("DateTimeFormat", g_datetime_format);
  }
  pConfig->SetPath("/Settings/ChartDnldr");
  // The app's container gets a new path with every install: the base folder and the
  // catalogues' folders under the old container point nowhere, and a catalogue could
  // not be opened ("Directory ... can't be created"). Map each path in these settings
  // onto the current container, as the chart folders (ocpnios_MapToContainer,
  // plugins_ios.cpp). ChartSources is "name|url|dir|name|url|dir|...".
  // ChartSources first: before the own container is saved, BaseChartDir (still the old
  // path) tells which earlier container was the app's own (ocpnios_MapToContainer).
  for (const char* key : {"ChartSources", "BaseChartDir"}) {
    wxString v;
    if (!pConfig->Read(key, &v) || v.empty()) continue;
    wxArrayString parts = wxSplit(v, '|', '\0');
    bool changed = false;
    for (wxString& part : parts) {
      if (!part.StartsWith("/")) continue;  // names and URLs
      const wxString mapped = ocpnios_MapToContainer(part);
      if (mapped != part) {
        part = mapped;
        changed = true;
      }
    }
    if (changed) pConfig->Write(key, wxJoin(parts, '|', '\0'));
  }
  ocpnios_RememberContainer();  // after the mapping: this container is the own one
  if (!pConfig->HasEntry("BaseChartDir")) {
    wxFileName dir(g_Platform->GetWritableDocumentsDir(), wxEmptyString);
    dir.AppendDir("Kaarten");
    if (!dir.DirExists()) dir.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    pConfig->Write("BaseChartDir", dir.GetPath());
  }
  pConfig->SetPath(old);
}

double ocpnios_ScreenPointsPerMM();  // display_mm.mm
const char *ocpnios_ModelName();     // display_mm.mm

// The real screen width from the model's pixel density (display_mm.mm) instead of
// Qt's guess, so the chart scale and symbol sizes are true; again after rotating,
// because OpenCPN divides the current width in pixels by this width.
static void ocpnios_ApplyScreenMM() {
  if (!g_Platform) return;
  // From the width OpenCPN itself divides by (getDisplaySize), so its pixels per mm
  // come out right also while that width still lags behind a rotation.
  const double ppmm = ocpnios_ScreenPointsPerMM();
  const int width = g_Platform->getDisplaySize().x;
  if (ppmm <= 0 || width <= 0) return;
  const double mm = width / ppmm;
  if (fabs(mm - g_display_size_mm) < 0.05) return;
  wxLogMessage("iOS: screen width %.1f mm (%s, was %.1f mm)", mm, ocpnios_ModelName(),
               g_display_size_mm);
  g_display_size_mm = mm;
  g_Platform->SetDisplaySizeMM(g_current_monitor, mm);
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++)
    if (ChartCanvas *cc = g_canvasArray.Item(i)) cc->SetDisplaySizeMM(mm);
}

void ocpnios_ApplySchemeColors(wxFrame *frame) {
  ocpnios_RebaseBundlePaths();
  ocpnios_ApplyScreenMM();
  ocpnios_NewInstallDefaults();
  ocpnios_FixedSettings();
  if (!frame || !frame->GetHandle()) return;
  // The style sheet below makes Qt lay out every window again, also a hidden Route &
  // Mark Manager. Its mark list can still point at the mark icon list that
  // ReloadAllIcons just deleted (Options › Done after a chart display change:
  // ProcessOptionsDialog, S52_CHANGED), which crashed in wxQtListModel::data (TestFlight
  // build 9). Attach the current list first.
  if (pRouteManagerDialog) pRouteManagerDialog->UpdateWptListCtrl();
  ocpnios_ApplyUiLook(frame);
  ocpnios_WatchSystemLook();
  // OpenCPN's zoom bar and compass off before the first chart is drawn (iOS versions in
  // map_controls_ios.cpp).
  ocpnios_CoreOverlaysOff();
  // The iOS status display as soon as the status bar exists, so the desktop status
  // line does not show during startup (it did for ~3 s until ocpnios_OnStartupDone).
  ocpnios_StatusPanelInit();
}

// iOS: called from MyFrame::OnSize instead of ODoSetSize().
void MyFrame::IosOnSize() {
  // iOS: after rotation 5 size events with the same size arrived (5 x ODoSetSize
  // in 1.2 s, 80-350 ms each); all that time the screen was half black. Skip a
  // repeat with the same size.
  static wxSize s_last(-1, -1);
  const wxSize now = GetClientSize();
  if (now == s_last) return;
  s_last = now;
  ocpnios_ApplyScreenMM();  // portrait and landscape have another width
  // First resize only the chart (fast), so no half-black screen remains; the full
  // relayout (status bar, toolbar, plugins, ~240 ms) runs once afterwards.
  // Intermediate sizes during rotation (e.g. 440x881) are merged this way.
  SetCanvasSizes(now);
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++)
    if (g_canvasArray.Item(i)) g_canvasArray.Item(i)->Refresh(false);
  static bool s_pending = false;
  if (!s_pending) {
    s_pending = true;
    CallAfter([this]() {
      s_pending = false;
      ODoSetSize();
      ocpnios_ApplyScreenMM();  // the display width has caught up with the rotation now
    });
  }
}

// iOS: the Retina factor of chart and compass depends on g_bopengl.
// Recompute it after switching (via OnSize and SetScaleFactor), otherwise
// zoom jumps and oversized text without OpenGL. Called from ProcessOptionsDialog.
void MyFrame::IosRescaleCanvases() {
  ocpnios_CoreOverlaysOff();  // Options may have set g_bShowCompassWin again
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++) {
    ChartCanvas *gcc = g_canvasArray.Item(i);
    if (!gcc) continue;
    wxSizeEvent sev(gcc->GetSize(), gcc->GetId());
    sev.SetEventObject(gcc);
    gcc->GetEventHandler()->ProcessEvent(sev);
    if (gcc->GetCompass())
      gcc->GetCompass()->SetScaleFactor(g_compass_scalefactor);
    gcc->ReloadVP();
  }
}

// iOS: place the overlays on the chart again (zoom bar, compass, chart bar, toolbar).
// Called from ApplySafeArea (app/ios/window_fit.cpp) after the safe area or the
// orientation changed. After rotating back to portrait the zoom bar stayed in the
// middle of the screen (Xander, TestFlight build 5): on the device the new safe area
// can arrive after the resize, and MyFrame::IosOnSize skips a repeated size event with
// the same size, so nothing placed the bars again. Only while the app is active:
// resizing the GL canvas in the background crashes in Qt (crash report build 5).
void ocpnios_RelayoutOverlays() {
  if (!gFrame || !qGuiApp) return;
  if (QGuiApplication::applicationState() != Qt::ApplicationActive) {
    // Rotated while in the background: place the bars once the app is active again.
    static bool waiting = false;
    if (!waiting) {
      waiting = true;
      auto *conn = new QMetaObject::Connection;
      *conn = QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp,
                               [conn](Qt::ApplicationState st) {
                                 if (st != Qt::ApplicationActive) return;
                                 QObject::disconnect(*conn);
                                 delete conn;
                                 waiting = false;
                                 ocpnios_RelayoutOverlays();
                               });
    }
    return;
  }
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++) {
    ChartCanvas *cc = g_canvasArray.Item(i);
    if (!cc) continue;
    cc->SetMUIBarPosition();
    cc->FormatPianoKeys();
    if (cc->GetCompass()) cc->UpdateGPSCompassStatusBox(true);
    cc->Refresh(false);
  }
  if (g_MainToolbar) {
    g_MainToolbar->SetDefaultPosition();
    g_MainToolbar->Realize();
  }
}

// iOS: screen rectangle of the main toolbar, so a floating plugin window
// (mayara_pi, see app/cmake/ios-plugins.cmake) can leave it reachable. Empty
// when there is no toolbar.
wxRect ocpnios_ToolbarScreenRect() {
  if (!g_MainToolbar || !g_MainToolbar->IsToolbarShown()) return wxRect();
  ChartCanvas *cc = g_canvasArray.GetCount() ? g_canvasArray.Item(0) : nullptr;
  if (!cc) return wxRect();
  wxRect r = g_MainToolbar->GetToolbarRect();
  r.SetPosition(cc->ClientToScreen(r.GetPosition()));
  wxLogDebug("ocpnios: toolbar rect %d,%d %dx%d", r.x, r.y, r.width, r.height);
  return r;
}

// iOS: end of startup, called from the last step of MyFrame::OnInitTimer.
void ocpnios_DataSafetyBackground();
void ocpnios_SystemFontsForInterface();      // options_ios.cpp
void ocpnios_ApplyChartTextSize(int value);  // options_ios.cpp
void ocpnios_DataSafetyReport();

void ocpnios_TrEnsure();         // ios_tr.cpp
void ocpnios_TestScreenStart();  // test_screen_ios.cpp, only with OCPNIOS_TEST_SCREEN
void ocpnios_CrashReportStart();  // crash_report.mm: actions, and the report after a crash
void ocpnios_OnStartupDone() {
  ocpnios_TrEnsure();  // the iOS layer's catalogue, also for its _() texts
  ocpnios_CrashReportStart();
  ocpnios_TestScreenStart();
  // iOS: iOS never quits an app cleanly (it is suspended and later killed), so
  // the safe mode check file remained and every start offered "Safe Restart".
  // Startup succeeded here: clean up.
#ifdef OCPNIOS_OCPN_MASTER
  safe_mode::MarkStartAsOk();
#else
  safe_mode::clear_check();
#endif
  ocpnios_HideStartupBusy();
  // Interface in the system font, chart text from its one slider (options_ios.cpp).
  ocpnios_SystemFontsForInterface();
  ocpnios_ApplyChartTextSize(g_ENCTextScaleFactor);
  ocpnios_StatusPanelInit();  // status bar / floating box in iOS style
  ocpnios_ToolbarInit();      // iOS toolbar in place of OpenCPN's own
  ocpnios_MapControlsInit();  // iOS zoom bar and compass box
  ocpnios_DefaultInternalGps();  // device GPS when there is no connection yet
  ocpnios_DataSafetyReport();    // data_safety.mm: what the start check did
  // iOS: iOS never quits the app cleanly (swipe away = hard kill), so OpenCPN
  // never wrote its settings to disk: an enabled plugin or a chosen pilot type
  // was lost after a restart. Save on every transition to the background, as
  // on exit.
  {
    static bool connected = false;
    if (!connected && qGuiApp) {
      connected = true;
      QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp,
                       [](Qt::ApplicationState st) {
                         if (st == Qt::ApplicationActive || !pConfig) return;
                         pConfig->UpdateSettings();
                         pConfig->Flush();
                         ocpnios_DataSafetyBackground();  // data_safety.mm
                         wxLogMessage("iOS: settings saved (background)");
                         wxLog::FlushActive();
                       });
    }
  }
  // iOS: a hard kill without a trip to the background (a crash, or the app
  // ended from Xcode) lost the zoom and the chart position since the app last
  // went to the background. Save the chart view once it has settled after a
  // change. While following the ship the view keeps moving and is not saved
  // each time; the position comes from the GPS after a restart anyway.
  {
    static QTimer *view_timer = nullptr;
    if (!view_timer && qGuiApp) {
      view_timer = new QTimer(qGuiApp);
      QObject::connect(view_timer, &QTimer::timeout, qGuiApp, [] {
        struct View {
          double lat = 0, lon = 0, scale = 0;
          bool operator==(const View &o) const {
            return lat == o.lat && lon == o.lon && scale == o.scale;
          }
        };
        static std::vector<View> seen, saved;
        const unsigned n = g_canvasArray.GetCount();
        if (!pConfig || n == 0) return;
        std::vector<View> now(n);
        for (unsigned i = 0; i < n; i++)
          if (ChartCanvas *cc = g_canvasArray.Item(i))
            now[i] = {cc->GetVP().clat, cc->GetVP().clon, cc->GetVPScale()};
        const bool settled = now == seen;
        seen = now;
        if (saved.empty()) {
          saved = now;  // as read at start-up
          return;
        }
        if (!settled || now == saved) return;
        saved = now;
        pConfig->SaveCanvasConfigs();
        pConfig->Flush();
      });
      view_timer->start(2000);
    }
  }
}

#endif
