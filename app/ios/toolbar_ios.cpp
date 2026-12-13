// iOS toolbar (HIG review 26 Nov 2026, round 2; route A, no core change).
//
// OpenCPN's own toolbar is drawn into the chart; on iOS it looked like a desktop app
// (mixed icon styles, a collapse button). This file hides that toolbar with the switch
// plugins also use (g_disable_main_toolbar: no drawing, no taps) and shows an iOS
// toolbar in its place: SF Symbols, 44 pt buttons, "More" when not everything fits,
// swipe left to hide with a handle at the edge to bring it back, optional auto-hide.
//
// The buttons mirror OpenCPN's (hidden) toolbar: same ids, same order, same on/off
// state. A tap sends the same wx tool event the OpenCPN toolbar sends, so every action
// and every plugin works through the normal OpenCPN route. Which built-in buttons
// exist is still OpenCPN's GlobalToolbarConfig (same meaning as on the desktop);
// plugin buttons the user switched off are kept in /Settings/iOS/ToolbarHiddenTools.
// Plugins (B-22, Xander 8 Dec 2026): the first few plugins in the user's order are on the
// bar ("Direct visible", 3 by default: Dashboard, GRIB and Weather Routing), the others are
// behind "•••". Order and count are set on the Toolbar page (toolbar_edit_ios.cpp), reached
// by a long press on the toolbar or from Settings > Plugins. Which plugins are there at
// all is Settings > Plugins (on or off).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include <wx/wx.h>
#include <wx/scrolwin.h>

#include <QAction>
#include <QApplication>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QTimer>
#include <QToolButton>
#include <QAbstractButton>
#include <QWheelEvent>

#include "model/svg_utils.h"  // LoadSVG
#include "model/config_vars.h"  // g_toolbarConfig, g_bPermanentMOBIcon
#include "model/gui_vars.h"     // g_disable_main_toolbar
#include "model/idents.h"       // ID_SETTINGS, ID_MOB, ...

wxString ocpnios_SettingsWord();  // options_ios.cpp
#include "chcanv.h"
#include "navutil.h"  // pConfig
#include "ocpn_frame.h"
#include "pluginmanager.h"
#include "model/plugin_loader.h"
#include "toolbar.h"  // g_MainToolbar
#include "styles.h"   // g_StyleManager
#include "viewport.h"  // global_color_scheme
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_Accent
#include "toolbar_ios.h"   // ocpnios_ToolbarPlugin

#ifdef __OCPN__IOS__

int ocpnios_BarStyle();  // below
int ocpnios_TouchEnds();  // pinch_zoom.cpp
void ocpnios_GlassBehind(QWidget* w, int radius);  // glass_layer.mm
bool ocpnios_HasGlass(QWidget* w);                 // glass_layer.mm
void ocpnios_GlassRestyleAll();                    // glass_layer.mm
QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm
void ocpnios_ShowActionSheet(QMenu* menu, QWidget* anchor, const QString& cancel);  // action_sheet.mm
int ocpnios_OverlayInsetLeft(wxWindow* canvas, int top, int bottom);  // window_fit.cpp
void ocpnios_ForgetPage(wxWindow* root);  // fit_width.cpp
void ocpnios_ForgetSizer(wxWindow* host, wxSizer* root);  // fit_width.cpp

void ocpnios_HudUntilWindow();  // window_fit.cpp
// The button a window opens from (window_fit.cpp: a small one is a popover there).
void ocpnios_SetPopoverAnchor(QWidget* button);
void ocpnios_HudIfNoWindow();   // window_fit.cpp

QRect ocpnios_OverlayArea(QWidget* mw, const QRect& area);  // window_fit.cpp
int ocpnios_TabSlotTop(const QRect& area, int barCentreY);  // overlay_slide.cpp
int ocpnios_SideTabInset(const QRect& area, bool right);      // overlay_slide.cpp
int ocpnios_ToolbarTabTop(const QRect& area);                 // overlay_slide.cpp
wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp

namespace {

// OpenCPN's toolbar stays hidden from the start: set before any chart is drawn
// (dynamic initialisation runs before main), so it is never visible, also not at
// startup, after rotating or after a colour scheme change.
struct HideCoreToolbar {
  HideCoreToolbar() { g_disable_main_toolbar = true; }
} s_hideCoreToolbar;

const char* const kPath = "/Settings/iOS";

wxString Tr(const char* en, const char* nl) { return ocpnios_Tr(en, nl); }
QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

// ---- settings ------------------------------------------------------------------

std::set<wxString> s_hidden;  // keys of plugin buttons switched off
// Auto-hide is OpenCPN's own setting (Options > User Interface: "Hide toolbar after
// ... seconds"), so there is one setting, also on the desktop. Options > Toolbar shows it
// as Always / Automatically.
#define s_autoHide g_bAutoHideToolbar
wxCheckBox* s_autoHideCB = nullptr;  // "Hide toolbar after" in Options > User Interface
int AutoHideMs() { return std::max(1, g_nAutoHideToolbar) * 1000; }
int s_menuHold = 0;  // context menus open (ocpnios_ToolbarMenuHold)
bool s_loaded = false;
bool s_startOut = false;  // toolbar away at the start (LoadSettings)
bool s_hintTab = false;   // first start of a new installation: move the tab once
bool s_tabMoving = false;  // the hint is running: Place leaves the tab alone
void SaveOut(bool out);
// Plugins on the bar (B-22): how many directly, and their order by plugin key (the part
// of a tool key before "#"). A plugin not in the order comes after those that are.
int s_direct = 3;
std::vector<wxString> s_order;
int s_layoutGen = 0;  // changes when count or order change: the bar is built again

}  // namespace

// A new installation: no iOS toolbar settings yet when the app first asked. Kept for the
// whole run, as the first start writes those settings (here and in overlay_slide.cpp:
// every bar starts put away, Xander 30 Nov 2026: "alles standaard bij een nieuwe
// installatie ... weggeklapt").
bool ocpnios_FreshInstall() {
  static int fresh = -1;
  if (fresh < 0 && pConfig) {
    const wxString old = pConfig->GetPath();
    pConfig->SetPath(kPath);
    fresh = pConfig->HasEntry("ToolbarDefaults") ? 0 : 1;
    if (fresh == 1) {
      // Every bar on the chart away from the first run, each to its own side (status box
      // left, the others right), also a bar that first shows later (the route box with
      // the first active route; review of 13.1, wegklappen B1). overlay_slide.cpp reads
      // these.
      for (const char* k : {"CompassBox", "ZoomBar", "StatusBox", "RouteBox"}) {
        const wxString key(k);
        if (pConfig->HasEntry(key + "Out")) continue;
        pConfig->Write(key + "Out", 1L);
        pConfig->Write(key + "Edge", key == "StatusBox" ? 0L : 1L);  // left 0, right 1
      }
      pConfig->Flush();
    }
    pConfig->SetPath(old);
  }
  return fresh == 1;
}

namespace {

void LoadSettings() {
  if (s_loaded || !pConfig) return;
  ocpnios_FreshInstall();  // before anything below writes the settings
  s_loaded = true;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kPath);
  wxString hidden;
  pConfig->Read("ToolbarHiddenTools", &hidden);
  for (const wxString& k : wxSplit(hidden, '|'))
    if (!k.empty()) s_hidden.insert(k);
  // Up to 14.0.1223 the Dashboard went by its translated name here (OCI-187).
  for (const char* n : {"Instrumentenpaneel", "Instrumentos", "Tableau de bord", "Instrumente", "Instrumentpanel", "Strumenti"})
    if (s_hidden.erase("owner:" + wxString::FromUTF8(n))) s_hidden.insert("owner:Dashboard");
  // Toolbar away or shown at the start: the last state the user left it in. A new
  // installation (no iOS toolbar settings yet) starts with it away and the tab showing,
  // so a new user sees at once that it slides (Xander, 27 Nov 2026). An installation
  // from before this keeps the toolbar shown.
  long out = -1;
  pConfig->Read("ToolbarOut", &out, -1L);
  if (out < 0) {
    const bool fresh = ocpnios_FreshInstall();
    out = fresh ? 1 : 0;
    s_hintTab = fresh;
    pConfig->Write("ToolbarOut", out);
    pConfig->Flush();
  }
  s_startOut = out == 1;
  long direct = 3;
  pConfig->Read("ToolbarDirect", &direct, 3L);
  s_direct = std::max(0L, std::min(direct, 50L));
  wxString order;
  pConfig->Read("ToolbarOrder", &order);
  s_order.clear();
  for (const wxString& k : wxSplit(order, '|'))
    if (!k.empty()) s_order.push_back(k);
  pConfig->SetPath(old);
}

// The state the user left the toolbar in (a swipe away, a tap on the tab); auto-hide
// does not count.
void SaveOut(bool out) {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kPath);
  long cur = -1;
  pConfig->Read("ToolbarOut", &cur, -1L);
  if (cur != (out ? 1 : 0)) {
    pConfig->Write("ToolbarOut", out ? 1L : 0L);
    pConfig->Flush();
  }
  pConfig->SetPath(old);
}

void SaveSettings() {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kPath);
  wxString hidden;
  for (const wxString& k : s_hidden) hidden += (hidden.empty() ? "" : "|") + k;
  pConfig->Write("ToolbarHiddenTools", hidden);
  pConfig->SetPath("/Settings");
  pConfig->Write("AutoHideToolbar", g_bAutoHideToolbar);
  pConfig->SetPath(old);
  pConfig->Flush();
}

void SaveLayout() {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kPath);
  pConfig->Write("ToolbarDirect", (long)s_direct);
  pConfig->Write("ToolbarOrder", wxJoin(s_order, '|'));
  pConfig->SetPath(old);
  pConfig->Flush();
}

// ---- tools ---------------------------------------------------------------------

struct Tool {
  int id = 0;
  wxString key;       // stable name for the settings (plugin: common name + number)
  QString label;      // tool tip of OpenCPN, used in "More" and in Options
  const char* symbol = nullptr;  // only for the iOS controls ("More")
  QImage image;       // OpenCPN's own icon of the tool (core and plugins)
  qint64 imageKey = 0;  // changes when OpenCPN redraws the icon (colour scheme)
  bool toggle = false;
  bool on = false;
  bool plugin = false;
  wxString owner;     // plugin: its common name (Options > Plugins)
};

ocpnToolBarSimple* CoreToolbar() {
  return g_MainToolbar ? g_MainToolbar->GetToolbar() : nullptr;
}

// OCI-113: OpenCPN finds the style icon of a plugin button by the plugin's common name,
// which is translated (Dashboard is "Instrumentenpaneel" in Dutch). The style only knows
// the English name, so in another language the button fell back to the puzzle
// (default_pi). Style tool names of the plugins we ship, by plugin file.
const char* StyleToolName(const wxString& file) {
  static const char* map[][2] = {
      {"dashboard_pi", "Dashboard"}, {"grib_pi", "GRIB"}, {"vdr_pi", "VDR"}};
  for (auto& m : map)
    if (file.Contains(m[0])) return m[1];
  return nullptr;
}

// Whether an image is OpenCPN's puzzle icon for plugins without an icon of their own,
// scaled to the button as the core does.
bool IsPuzzleIcon(const QImage& img, ocpnStyle::Style* style) {
  if (img.isNull() || !style) return false;
  wxImage p = style->GetIcon("default_pi").ConvertToImage();
  if (!p.IsOk()) return false;
  if (p.GetWidth() != img.width() || p.GetHeight() != img.height())
    p = p.Scale(img.width(), img.height(), wxIMAGE_QUALITY_HIGH);
  wxBitmap b(p);
  if (!b.IsOk() || !b.GetHandle()) return false;
  return b.GetHandle()->toImage().convertToFormat(QImage::Format_ARGB32) ==
         img.convertToFormat(QImage::Format_ARGB32);
}

// The buttons of OpenCPN's toolbar, in its order, without the collapse button (☰).
std::vector<Tool> CoreTools(bool includeHidden) {
  std::vector<Tool> out;
  ocpnToolBarSimple* tb = CoreToolbar();
  if (!tb) return out;
  std::vector<PlugInToolbarToolContainer*> ptools;
  if (g_pi_manager) {
    ArrayOfPlugInToolbarTools& a = g_pi_manager->GetPluginToolbarToolArray();
    for (unsigned i = 0; i < a.GetCount(); i++) ptools.push_back(a[i]);
  }
  for (auto node = tb->m_tools.GetFirst(); node; node = node->GetNext()) {
    wxToolBarToolBase* t = node->GetData();
    if (!t || t->GetId() == ID_MASTERTOGGLE) continue;
    Tool tool;
    tool.id = t->GetId();
    tool.label = Q(tb->GetToolShortHelp(tool.id));
    // A tooltip in quotes ("'Watchdog'" in watchdog_pi's Dutch catalogue) is a name in a
    // menu and a list: without the quotes.
    if (tool.label.size() > 2 && (tool.label.front() == '\'' || tool.label.front() == '"') &&
        tool.label.back() == tool.label.front())
      tool.label = tool.label.mid(1, tool.label.size() - 2);
    // iOS says Settings (options_ios.cpp, ronde 9).
    if (tool.id == ID_SETTINGS) tool.label = Q(ocpnios_SettingsWord());
    tool.toggle = t->CanBeToggled();
    tool.on = tool.toggle && tb->GetToolState(tool.id);
    // OpenCPN's own icon, recognisable for its users (Xander, 26 nov 2026: "de
    // icoontjes wil ik toch wel van OpenCPN houden"). OpenCPN redraws these for the
    // dusk and night schemes.
    const wxBitmap bmp = t->GetNormalBitmap();
    if (bmp.IsOk() && bmp.GetHandle()) {
      tool.image = bmp.GetHandle()->toImage();
      tool.imageKey = bmp.GetHandle()->cacheKey();
    }
    tool.key = wxString::Format("id%d", tool.id);
    for (PlugInToolbarToolContainer* p : ptools) {
      if (p->id != tool.id || !p->m_pplugin) continue;
      tool.plugin = true;
      int index = 0;
      for (PlugInToolbarToolContainer* q : ptools) {
        if (q == p) break;
        if (q->m_pplugin == p->m_pplugin) index++;
      }
      const wxString name = p->m_pplugin->GetCommonName();
      tool.owner = name;
      // Key from the plugin's file name: the common name is translated
      // (Dashboard is "Instrumentenpaneel" in Dutch).
      wxString file = name;
      if (const ArrayOfPlugIns* arr = PluginLoader::GetInstance()->GetPlugInArray())
        for (unsigned k = 0; k < arr->GetCount(); k++)
          if ((*arr)[k]->m_pplugin == p->m_pplugin && !(*arr)[k]->m_plugin_filename.empty())
            file = (*arr)[k]->m_plugin_filename;
      tool.key = wxString::Format("%s#%d", file, index);
      if (tool.label.isEmpty()) tool.label = Q(name);
      if (tool.image.isNull() && p->bitmap_day && p->bitmap_day->IsOk() &&
          p->bitmap_day->GetHandle())
        tool.image = p->bitmap_day->GetHandle()->toImage();
      // OCI-127: OpenCPN puts a light grey square under a plugin's SVG icon
      // (Style::BuildPluginIcon); one with a transparent edge is shown without it.
      const wxString& svg =
          tool.on && !p->pluginToggledIconSVG.empty() ? p->pluginToggledIconSVG : p->pluginNormalIconSVG;
      if (!svg.empty() && !tool.image.isNull()) {
        const wxBitmap sb = LoadSVG(svg, tool.image.width(), tool.image.height());
        if (sb.IsOk() && sb.GetHandle()) {
          const QImage own = sb.GetHandle()->toImage();
          const int w = own.width() - 1, h = own.height() - 1;
          if (qAlpha(own.pixel(0, 0)) < 16 && qAlpha(own.pixel(w, 0)) < 16 &&
              qAlpha(own.pixel(0, h)) < 16 && qAlpha(own.pixel(w, h)) < 16)
            tool.image = own;
        }
      }
      // OCI-113: style icon by the untranslated name, and a log line for every
      // plugin button that still shows the puzzle (scripts/visueel checks for it).
      ocpnStyle::Style* style =
          g_StyleManager ? g_StyleManager->GetCurrentStyle() : nullptr;
      if (style && !style->NativeToolIconExists(name)) {
        const char* sname = StyleToolName(file);
        // OCPNIOS_TEST_PUZZLE=1 skips this, to check that the log line below fires.
        if (sname && style->NativeToolIconExists(sname) && !getenv("OCPNIOS_TEST_PUZZLE")) {
          const int w = tool.image.isNull() ? 0 : tool.image.width();
          const int h = tool.image.isNull() ? 0 : tool.image.height();
          wxBitmap sb = style->GetToolIcon(sname, tool.on ? TOOLICON_TOGGLED : TOOLICON_NORMAL,
                                           false, w, h);
          if (sb.IsOk() && sb.GetHandle() && sb.GetDepth() > 1)
            tool.image = sb.GetHandle()->toImage();
        }
        static std::set<wxString> logged;
        if (IsPuzzleIcon(tool.image, style) && logged.insert(tool.key).second)
          wxLogMessage("ocpnios toolbar: plugin %s has no icon (shows the puzzle)", tool.key);
      }
    }
    if (!includeHidden && tool.plugin &&
        (s_hidden.count(tool.key) || s_hidden.count("owner:" + tool.owner)))
      continue;
    out.push_back(tool);
  }
  return out;
}

wxString PluginKey(const Tool& t) { return t.key.BeforeFirst('#'); }

// Without an order of the user's: Dashboard, GRIB and Weather Routing first (Xander,
// 8 Dec 2026), then the others in the order of OpenCPN's toolbar.
int DefaultRank(const wxString& key) {
  const char* first[] = {"dashboard_pi", "grib_pi", "weather_routing_pi"};
  for (int i = 0; i < 3; i++)
    if (key.Contains(first[i])) return i;
  return 3;
}

struct PluginGroup {
  wxString key;
  std::vector<Tool> tools;
};

// The plugins with buttons, in the user's order.
std::vector<PluginGroup> OrderedPlugins(const std::vector<Tool>& tools) {
  std::vector<PluginGroup> groups;
  for (const Tool& t : tools) {
    if (!t.plugin) continue;
    const wxString k = PluginKey(t);
    auto it = std::find_if(groups.begin(), groups.end(),
                           [&](const PluginGroup& g) { return g.key == k; });
    if (it == groups.end()) groups.push_back({k, {t}});
    else it->tools.push_back(t);
  }
  auto rank = [](const wxString& k) {
    for (size_t i = 0; i < s_order.size(); i++)
      if (s_order[i] == k) return (int)i;
    return 1000 + DefaultRank(k);
  };
  std::stable_sort(groups.begin(), groups.end(), [&](const PluginGroup& a, const PluginGroup& b) {
    return rank(a.key) < rank(b.key);
  });
  return groups;
}

void AnchorTool(int id);  // below
}  // namespace
void ocpnios_CrumbTool(int id, const char* label);  // crash_report.mm
namespace {

// Same steps as a tap on OpenCPN's toolbar (ocpnToolBarSimple::OnMouseEvent).
void Activate(int id) {
  ocpnToolBarSimple* tb = CoreToolbar();
  if (!tb || !gFrame) return;
  opencpn_plugin_113* plugin = nullptr;
  if (g_pi_manager) {
    ArrayOfPlugInToolbarTools& a = g_pi_manager->GetPluginToolbarToolArray();
    for (unsigned i = 0; i < a.GetCount(); i++)
      if (a[i]->id == id) plugin = dynamic_cast<opencpn_plugin_113*>(a[i]->m_pplugin);
  }
  // A plugin's window may become a popover at its button; the app's own tools (zoom,
  // settings, route) set no anchor (review 2 of the popovers, K3).
  ocpnios_CrumbTool(id, tb->GetToolShortHelp(id).utf8_str().data());
  if (plugin) AnchorTool(id);
  if (plugin) plugin->OnToolbarToolDownCallback(id);
  wxCommandEvent ev(wxEVT_COMMAND_TOOL_CLICKED, id);
  wxToolBarToolBase* t = tb->FindById(id);
  if (t && t->CanBeToggled()) {
    const bool on = !tb->GetToolState(id);
    tb->ToggleTool(id, on);
    ev.SetInt(on);
    ev.SetExtraLong(on);
  }
  gFrame->GetEventHandler()->AddPendingEvent(ev);
  if (plugin) plugin->OnToolbarToolUpCallback(id);
}

// ---- look ----------------------------------------------------------------------

struct Look {
  QColor bar, icon, pressed, mob;
  // A button that is on: a filled rounded square with a dark icon (Xander, 12 Dec 2026).
  QColor on, onIcon;
};
int s_barStyle = -1;  // 0 dark bars (default), 1 light; /Settings/iOS/BarStyle
// Light keeps the dark grey bar: OpenCPN's toolbar icons are drawn for a dark
// background. Dark mode: iOS's dark material, a shade deeper.
Look CurrentLook() {
  switch (ocpnios_UiLook()) {
    case kUiNight:
      return {QColor(0, 0, 0, 230), QColor(150, 60, 60), QColor(60, 20, 20), QColor(150, 60, 60),
              QColor(110, 42, 42), QColor(0, 0, 0)};
    case kUiDusk:
      // Dusk as night, a little brighter: only red (design review 28 Nov 2026).
      return {QColor(20, 12, 12, 230), QColor(208, 96, 96), QColor(80, 30, 30),
              QColor(208, 96, 96), QColor(160, 72, 72), QColor(20, 12, 12)};
    case kUiDark:
      return {QColor(22, 22, 24, 235), QColor(255, 255, 255), QColor(72, 72, 74),
              QColor(255, 69, 58), QColor(240, 240, 243), QColor(40, 40, 44)};
    default:
      // Light bars (Settings > Display > Toolbar) only in the light look; in dark mode,
      // dusk and night they stay dark so light and dark do not clash.
      if (ocpnios_BarStyle() == 1)
        return {QColor(255, 255, 255, 235), QColor(0, 0, 0), QColor(209, 209, 214),
                QColor(255, 59, 48), QColor(72, 72, 76), QColor(255, 255, 255)};
      return {QColor(40, 40, 42, 225), QColor(255, 255, 255), QColor(110, 110, 116),
              QColor(255, 69, 58), QColor(240, 240, 243), QColor(40, 40, 44)};
  }
}

constexpr int kIcon = 32;  // OpenCPN icon inside the 44 pt button

// Plugin icons come with the dark square of OpenCPN's toolbar style behind them; on
// this bar that showed as a box around each plugin icon. When all four corners have
// the same dark, opaque colour, that colour becomes transparent. A plugin's own light
// background (part of its design) stays, unless the button is on (`light`): OpenCPN puts
// a light grey square behind that one (OCI-143).
QImage WithoutStyleSquare(const QImage& in, bool light) {
  QImage img = in.convertToFormat(QImage::Format_ARGB32);
  const int w = img.width(), h = img.height();
  if (w < 8 || h < 8) return img;
  // The square may have rounded corners: look at the whole edge, one pixel inside.
  std::vector<QRgb> edge;
  for (int x = 1; x < w - 1; ++x) {
    edge.push_back(img.pixel(x, 1));
    edge.push_back(img.pixel(x, h - 2));
  }
  for (int y = 1; y < h - 1; ++y) {
    edge.push_back(img.pixel(1, y));
    edge.push_back(img.pixel(w - 2, y));
  }
  auto near = [](QRgb p, QRgb c) {
    return qAlpha(p) > 200 && std::abs(qRed(p) - qRed(c)) <= 6 &&
           std::abs(qGreen(p) - qGreen(c)) <= 6 && std::abs(qBlue(p) - qBlue(c)) <= 6;
  };
  QRgb best = 0;
  size_t bestCount = 0;
  for (size_t i = 0; i < edge.size(); i += 7) {
    if (qAlpha(edge[i]) < 250 || (!light && qGray(edge[i]) > 90)) continue;
    size_t n = 0;
    for (QRgb p : edge) n += near(p, edge[i]);
    if (n > bestCount) bestCount = n, best = edge[i];
  }
  if (bestCount * 20 < edge.size() * 7) return img;  // no square around this icon
  for (int y = 0; y < h; ++y) {
    auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
    for (int x = 0; x < w; ++x)
      if (near(line[x], best)) line[x] = qRgba(0, 0, 0, 0);
  }
  return img;
}

QPixmap ToolPixmap(const Tool& t, const QColor& c, bool on) {
  if (!t.image.isNull()) {
    // OpenCPN's icon as it is, sharp at the screen's pixel density.
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    const int px = std::lround(kIcon * dpr);
    QImage img = WithoutStyleSquare(t.image, t.on).scaled(px, px, Qt::KeepAspectRatio,
                                                    Qt::SmoothTransformation);
    // The grey of OpenCPN's icons in the colour of the other bars' symbols (`c`: white on
    // a dark bar, black on a light one, the dimmed colours at dusk and night), as bright
    // as the zoom bar and the compass box (Xander, 28 Nov 2026: the toolbar was greyer).
    // The brightest grey becomes the full colour, the rest in proportion; coloured parts
    // (a plugin's logo, the red MOB) stay, dimmed at dusk and night.
    const int look = ocpnios_UiLook();
    img = img.convertToFormat(QImage::Format_ARGB32);
    auto isGrey = [](QRgb v) {
      const int hi = std::max({qRed(v), qGreen(v), qBlue(v)});
      const int lo = std::min({qRed(v), qGreen(v), qBlue(v)});
      return hi - lo <= 48;
    };
    int top = 1;
    for (int y = 0; y < img.height(); y++) {
      const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
      for (int x = 0; x < img.width(); x++)
        if (qAlpha(row[x]) > 128 && isGrey(row[x])) top = std::max(top, qGray(row[x]));
    }
    for (int y = 0; y < img.height(); y++) {
      QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
      for (int x = 0; x < img.width(); x++) {
        const QRgb v = row[x];
        if (qAlpha(v) == 0) continue;
        // On the dimmed red of a button that is on, all of the icon is dark.
        if (isGrey(v) || (on && (look == kUiDusk || look == kUiNight))) {
          const int a = std::min(255, qAlpha(v) * std::min(255, qGray(v) * 255 / top) / 255);
          row[x] = qRgba(c.red(), c.green(), c.blue(), a);
        } else if (look == kUiDusk) {
          const int l = qGray(v);  // brightness as red, as at night but brighter
          row[x] = qRgba(l * 208 / 255, l * 96 / 255, l * 96 / 255, qAlpha(v));
        } else if (look == kUiNight) {
          const int l = qGray(v);  // brightness as dimmed red, like the other night symbols
          row[x] = qRgba(l * 150 / 255, l * 60 / 255, l * 60 / 255, qAlpha(v));
        }
      }
    }
    img.setDevicePixelRatio(dpr);
    return QPixmap::fromImage(img);
  }
  QImage img = t.symbol ? ocpnios_SymbolImage(t.symbol, 21) : QImage();
  if (img.isNull()) img = ocpnios_SymbolImage("puzzlepiece.extension", 21);
  img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  const qreal dpr = img.devicePixelRatio();
  QPainter p(&img);
  p.setCompositionMode(QPainter::CompositionMode_SourceIn);
  p.fillRect(img.rect(), c);
  p.end();
  img.setDevicePixelRatio(dpr);
  return QPixmap::fromImage(img);
}

// With `onColour` also an icon for the button when it is on.
QIcon MakeIcon(const Tool& t, const QColor& c, const QColor& onColour = QColor()) {
  QIcon icon;
  icon.addPixmap(ToolPixmap(t, c, false), QIcon::Normal, QIcon::Off);
  if (onColour.isValid()) icon.addPixmap(ToolPixmap(t, onColour, true), QIcon::Normal, QIcon::On);
  return icon;
}

constexpr int kButton = 44;  // HIG minimum tap target
constexpr int kPad = 4;

class Handle;

class IosToolbar : public QWidget {
 public:
  explicit IosToolbar(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_NoMousePropagation);
    m_hideTimer.setSingleShot(true);
    QObject::connect(&m_hideTimer, &QTimer::timeout, this, [this]() {
      // Not while a context menu is open: the tap that closes it does not reach the chart,
      // and the toolbar stayed away (28 Nov 2026). Again when the menu has gone.
      if (s_menuHold > 0) {
        m_hideTimer.start(AutoHideMs());
        return;
      }
      SlideOut();
      m_autoOut = true;
    });
    // A long press on the toolbar: "Customise Toolbar…" (B-22; only here and in Settings >
    // Plugins, Xander 8 Dec 2026).
    m_longTimer.setSingleShot(true);
    QObject::connect(&m_longTimer, &QTimer::timeout, this, [this]() { LongPress(); });
    installEventFilter(this);
  }
  void LongPress();

  // Rebuild the buttons when OpenCPN's toolbar, the settings or the colours changed;
  // otherwise only update the on/off state.
  void Sync(const QRect& area);
  void SlideOut();
  void SlideIn();
  bool IsOut() const { return m_out; }
  bool AutoOut() const { return m_autoOut; }
  void Touched() {
    if (s_autoHide) {
      m_hideTimer.start(AutoHideMs());
    } else {
      m_hideTimer.stop();
      // Auto-hide switched off while the toolbar was hidden by it: back. A toolbar the
      // user swiped away stays away.
      if (m_out && m_autoOut) SlideIn();
    }
  }
  QPointer<Handle> handle;

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if (ocpnios_HasGlass(this)) return;  // the glass below is the background
    p.setBrush(m_look.bar);
    p.drawRoundedRect(rect(), 12, 12);
  }
  bool eventFilter(QObject* obj, QEvent* ev) override;
  void wheelEvent(QWheelEvent* ev) override {
    // Two fingers on a trackpad sideways (iPad with trackpad, iPad app on a Mac).
    m_wheelX += ev->pixelDelta().x() ? ev->pixelDelta().x() : ev->angleDelta().x() / 4;
    if (std::abs(m_wheelX) > 40) {
      m_wheelX = 0;
      SlideOut();
      SaveOut(true);
    }
    ev->accept();
  }

 public:
  // At the start: away without the slide.
  void SetOutNow() {
    m_out = true;
    m_autoOut = false;
  }

 private:
  void Place(const QRect& area);
  std::vector<Tool> m_tools;
  std::vector<QToolButton*> m_buttons;
  QString m_signature;
  QRect m_area;
  Look m_look;
  bool m_out = false;
  QPoint m_pressAt;
  bool m_swiping = false;
  int m_wheelX = 0;
  int m_inset = 8;
  int m_tabX = 0;  // the tab's x while the toolbar is away
  bool m_autoOut = false;  // hidden by auto-hide, not by a swipe
  QTimer m_hideTimer;
  QTimer m_longTimer;
  bool m_longFired = false;
  int m_touchEnds = 0;  // at the press
  QPointer<QObject> m_longObj;
  QPointer<QPropertyAnimation> m_anim;
};

// Small tab at the left edge while the toolbar is away: tap or swipe right (or two
// fingers sideways on a trackpad) brings it back.
class Handle : public QToolButton {
 public:
  Handle(QWidget* parent, IosToolbar* bar) : QToolButton(parent), m_bar(bar) {
    setAttribute(Qt::WA_NoMousePropagation);
    resize(44, 64);  // 44 pt wide to tap; the visible tab is the left 22 pt
    // A button, so VoiceOver (and the accessibility API) can bring the toolbar back.
    setAccessibleName(Q(Tr("Show toolbar", "Werkbalk tonen")));
    setToolTip(accessibleName());
    // After the tap has been handled: hiding the tab while Qt still delivers its touch
    // left Qt holding the touch, and no tap reached the app any more (simulator,
    // 26 Nov 2026).
    QObject::connect(this, &QToolButton::clicked, this, [this]() {
      QPointer<IosToolbar> bar(m_bar);
      QTimer::singleShot(0, this, [bar]() { if (bar) bar->SlideIn(); });
    });
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Look l = CurrentLook();
    p.setPen(Qt::NoPen);
    p.setBrush(l.bar);
    p.drawRoundedRect(QRect(-12, 0, 22 + 12, height()), 10, 10);
    p.setPen(QPen(l.icon, 3, Qt::SolidLine, Qt::RoundCap));
    const int x = 10;
    p.drawLine(x, height() / 2 - 12, x, height() / 2 + 12);
  }
  void wheelEvent(QWheelEvent* ev) override {
    m_wheelX += ev->pixelDelta().x() ? ev->pixelDelta().x() : ev->angleDelta().x() / 4;
    if (std::abs(m_wheelX) > 40) {
      m_wheelX = 0;
      if (m_bar) m_bar->SlideIn();
    }
    ev->accept();
  }
  // Swipe right on the tab: same as a tap.
  void mouseMoveEvent(QMouseEvent* ev) override {
    if (ev->position().x() > 30 && m_bar) {
      QPointer<IosToolbar> bar(m_bar);
      QTimer::singleShot(0, this, [bar]() { if (bar) bar->SlideIn(); });
    }
    QToolButton::mouseMoveEvent(ev);
  }

 private:
  QPointer<IosToolbar> m_bar;
  int m_wheelX = 0;
};

void IosToolbar::Sync(const QRect& area) {
  LoadSettings();
  std::vector<Tool> tools = CoreTools(false);
  QString sig = QString::number(ocpnios_UiLook() * 10 + ocpnios_BarStyle()) + "|" +
                QString::number(area.height()) + "|" + QString::number(s_layoutGen) + "|";
  for (const Tool& t : tools)
    sig += QString::number(t.id) + ":" + QString::number(t.imageKey) + ",";
  if (sig != m_signature) {
    m_signature = sig;
    m_tools = tools;
    m_look = CurrentLook();
    for (QToolButton* b : m_buttons) b->deleteLater();
    m_buttons.clear();
    // How many fit: the chart height minus margins and room for the scale bar.
    const int avail = std::max(kButton, area.height() - 16 - 70);
    const int fit = std::max(1, (avail - 2 * kPad) / kButton);
    const QString style =
        QString("QToolButton { border: none; border-radius: 9px; background: transparent; }"
                " QToolButton:pressed { background: %1; }"
                " QToolButton:checked { background: %2; }")
            .arg(m_look.pressed.name(QColor::HexArgb), m_look.on.name(QColor::HexArgb));
    auto addButton = [&](const QIcon& icon, const QString& tip) {
      auto* b = new QToolButton(this);
      b->setIcon(icon);
      b->setIconSize(QSize(kIcon, kIcon));
      b->setFixedSize(kButton, kButton);
      b->setToolTip(tip);
      b->setAccessibleName(tip);
      b->setStyleSheet(style);
      b->installEventFilter(this);
      b->show();
      m_buttons.push_back(b);
      return b;
    };
    // MOB always last and always visible, also when the rest goes into "More".
    // OpenCPN's own buttons first, then the plugins the user put on the bar; the other
    // plugins behind "•••" (B-22). What does not fit goes there too, from the end.
    std::vector<Tool> visible, rest;
    const Tool* mob = nullptr;
    for (const Tool& t : m_tools)
      if (t.id == ID_MOB) mob = &t;
    for (const Tool& t : m_tools)
      if (t.id != ID_MOB && !t.plugin) visible.push_back(t);
    const std::vector<PluginGroup> groups = OrderedPlugins(m_tools);
    for (size_t g = 0; g < groups.size(); g++)
      for (const Tool& t : groups[g].tools) ((int)g < s_direct ? visible : rest).push_back(t);
    const int room = std::max(0, fit - (mob ? 1 : 0));
    if ((int)visible.size() + (rest.empty() ? 0 : 1) > room) {
      const int keep = std::max(0, room - 1);
      rest.insert(rest.begin(), visible.begin() + std::min<size_t>(keep, visible.size()), visible.end());
      visible.resize(std::min<size_t>(keep, visible.size()));
    }
    for (const Tool& t : visible) {
      QToolButton* b = addButton(MakeIcon(t, m_look.icon, m_look.onIcon), t.label);
      b->setCheckable(t.toggle);
      b->setChecked(t.on);
      const int id = t.id;
      QObject::connect(b, &QToolButton::clicked, this, [this, id]() {
        Touched();
        ocpnios_HudUntilWindow();  // a window may take a moment to appear (window_fit.cpp)
        Activate(id);
        ocpnios_HudIfNoWindow();
      });
    }
    if (!rest.empty()) {
      Tool m;
      m.symbol = "ellipsis";
      QToolButton* b = addButton(MakeIcon(m, m_look.icon), Q(Tr("More", "Meer")));
      b->setProperty("ocpnios_more", true);
      QObject::connect(b, &QToolButton::clicked, this, [this, rest, b]() {
        Touched();
        // A menu beside the button with the plugins' own icons (context_menu_ios.mm shows
        // it as an iOS menu).
        auto* menu = new QMenu(b);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        // At dusk and at night the icon in red, as on the bar: the plugin's own icon for
        // those schemes is dark red on black and hardly visible in the menu.
        const int look = ocpnios_UiLook();
        const bool red = look == kUiNight || look == kUiDusk;
        for (const Tool& t : rest) {
          QAction* a = menu->addAction(t.label);
          if (red) a->setIcon(MakeIcon(t, m_look.icon));
          else if (!t.image.isNull()) a->setIcon(QIcon(QPixmap::fromImage(t.image)));
          a->setCheckable(t.toggle);
          a->setChecked(t.toggle && CoreToolbar() && CoreToolbar()->GetToolState(t.id));
          const int id = t.id;
          QObject::connect(a, &QAction::triggered, menu, [id]() {
            ocpnios_HudUntilWindow();
            Activate(id);
            ocpnios_HudIfNoWindow();
          });
        }
        menu->popup(b->mapToGlobal(QPoint(b->width() + 4, 0)));
      });
    }
    if (mob) {
      QToolButton* b = addButton(MakeIcon(*mob, mob->image.isNull() ? m_look.mob : m_look.icon), mob->label);
      QObject::connect(b, &QToolButton::clicked, this, [this]() {
        Touched();
        Activate(ID_MOB);
      });
    }
    // Remember which button belongs to which tool for the state updates below.
    for (size_t i = 0; i < visible.size(); i++) m_buttons[i]->setProperty("ocpnios_toolid", visible[i].id);
    update();
  } else {
    // Only the on/off state (Track, plugin windows).
    ocpnToolBarSimple* tb = CoreToolbar();
    for (QToolButton* b : m_buttons) {
      const QVariant id = b->property("ocpnios_toolid");
      if (tb && id.isValid() && b->isCheckable()) {
        const bool on = tb->GetToolState(id.toInt());
        if (b->isChecked() != on) b->setChecked(on);
      }
    }
  }
  Place(area);
}

void IosToolbar::Place(const QRect& area) {
  const int n = (int)m_buttons.size();
  const QSize sz(kButton + 2 * kPad, n * kButton + 2 * kPad);
  for (int i = 0; i < n; i++) m_buttons[i]->move(kPad, kPad + i * kButton);
  const int top = area.top() + 8;
  // Clear of the camera island and the rounded corners (landscape), as OpenCPN's own
  // toolbar was (window_fit.cpp).
  int inset = 0;
  if (gFrame && gFrame->GetPrimaryCanvas() && parentWidget()) {
    wxWindow* canvas = gFrame->GetPrimaryCanvas();
    if (QWidget* cw = canvas->GetHandle()) {
      const QPoint p = cw->mapFrom(parentWidget(), QPoint(area.left(), top));
      inset = ocpnios_OverlayInsetLeft(canvas, p.y(), p.y() + sz.height());
    }
  }
  m_inset = std::max(8, inset);
  const int left = area.left() + m_inset;
  if (size() != sz) resize(sz);
  if (!m_anim || m_anim->state() != QAbstractAnimation::Running) {
    move(m_out ? area.left() - sz.width() - 4 : left, top);
  }
  m_area = area;
  if (handle && !s_tabMoving) {
    // Never hidden, only moved off screen while the toolbar is shown: a hidden tab that
    // had just been tapped kept the next tap near it (on the Options button) and the tap
    // was lost (simulator, 26 Nov 2026).
    // The upper tab place, level with the other bars' tabs (OCI-99, overlay_slide.cpp).
    // Kept in as the other tabs on this side, not by the toolbar's height (that runs past
    // the camera island in landscape and put the tab 55 pt in).
    const int ty = ocpnios_ToolbarTabTop(area);
    m_tabX = area.left() + ocpnios_SideTabInset(area, false);
    handle->move(m_out ? m_tabX : -1000, ty);
    if (!handle->isVisible()) handle->show();
    if (m_out) handle->raise();
  }
  setVisible(true);
  raise();
}

void IosToolbar::SlideOut() {
  if (m_out) return;
  m_out = true;
  m_autoOut = false;
  m_hideTimer.stop();
  auto* a = new QPropertyAnimation(this, "pos", this);
  a->setDuration(220);
  a->setEndValue(QPoint(m_area.left() - width() - 4, pos().y()));
  a->start(QAbstractAnimation::DeleteWhenStopped);
  m_anim = a;
  if (handle) {
    handle->move(m_tabX, handle->y());
    handle->raise();
  }
}

void IosToolbar::SlideIn() {
  if (!m_out) return;
  m_out = false;
  m_autoOut = false;
  if (handle) handle->move(-1000, handle->y());
  SaveOut(false);
  auto* a = new QPropertyAnimation(this, "pos", this);
  a->setDuration(220);
  a->setEndValue(QPoint(m_area.left() + m_inset, pos().y()));
  a->start(QAbstractAnimation::DeleteWhenStopped);
  m_anim = a;
  Touched();
}

// Swipe left on the toolbar: away. The press goes on to the button; a swipe cancels it
// (release far outside, as PanelDrag in window_fit.cpp does).
bool IosToolbar::eventFilter(QObject* obj, QEvent* ev) {
  const auto t = ev->type();
  if (t == QEvent::Wheel) {
    wheelEvent(static_cast<QWheelEvent*>(ev));
    return true;
  }
  if (t != QEvent::MouseButtonPress && t != QEvent::MouseMove && t != QEvent::MouseButtonRelease)
    return false;
  auto* me = static_cast<QMouseEvent*>(ev);
  const QPoint gp = me->globalPosition().toPoint();
  if (t == QEvent::MouseButtonPress) {
    m_pressAt = gp;
    m_swiping = false;
    m_longFired = false;
    m_longObj = obj;
    m_touchEnds = ocpnios_TouchEnds();
    m_longTimer.start(500);
    Touched();
    return false;
  }
  if (m_longFired) {
    // The long press opened its menu: the release is not a tap on the button.
    if (t == QEvent::MouseButtonRelease) m_longFired = false;
    return true;
  }
  if (t == QEvent::MouseButtonRelease) m_longTimer.stop();
  if (t == QEvent::MouseMove && (gp - m_pressAt).manhattanLength() > 10) m_longTimer.stop();
  if (t == QEvent::MouseMove && !m_swiping) {
    const QPoint d = gp - m_pressAt;
    if (d.x() < -30 && std::abs(d.x()) > std::abs(d.y())) {
      m_swiping = true;
      QPointF far(-100000, -100000);
      QMouseEvent rel(QEvent::MouseButtonRelease, far, far, Qt::LeftButton, Qt::NoButton,
                      Qt::NoModifier);
      QCoreApplication::sendEvent(obj, &rel);
      if (auto* b = qobject_cast<QAbstractButton*>(obj)) b->setDown(false);
      SlideOut();
      SaveOut(true);
      return true;
    }
  }
  return m_swiping;
}

QPointer<IosToolbar> s_bar;

void IosToolbar::LongPress() {
  if (m_swiping || m_out) return;
  if (m_touchEnds != ocpnios_TouchEnds()) {  // the finger is gone, without a release
    if (auto* b = qobject_cast<QAbstractButton*>(m_longObj.data())) b->setDown(false);
    return;
  }
  m_longFired = true;
  // The button under the finger is not pressed any more.
  if (auto* b = qobject_cast<QAbstractButton*>(m_longObj.data())) b->setDown(false);
  auto* menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  QAction* a = menu->addAction(Q(Tr("Customise Toolbar…", "Werkbalk aanpassen…")));
  // The sheet waits in ShowModal: after the menu has gone, from the event loop.
  QObject::connect(a, &QAction::triggered, this, [this]() {
    QTimer::singleShot(0, this, []() { ocpnios_ShowToolbarEditor(); });
  });
  menu->popup(m_pressAt);
}

// The tool's button, or "More" when the tool is in its menu: a window the tool opens is
// anchored there (a popover on an iPad points at it). Also for the test hook, which
// activates a tool without a tap.
void AnchorTool(int id) {
  if (!s_bar) return;
  QWidget* at = nullptr;
  for (QToolButton* b : s_bar->findChildren<QToolButton*>()) {
    if (!b->isVisible()) continue;
    if (b->property("ocpnios_toolid").toInt() == id) at = b;
    else if (!at && b->property("ocpnios_more").toBool()) at = b;
  }
  if (at) ocpnios_SetPopoverAnchor(at);
}
QTimer* s_timer = nullptr;

QMainWindow* MainWindow() {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  return top ? qobject_cast<QMainWindow*>(top->GetHandle()) : nullptr;
}

// Auto-hide: a tap on the chart brings the toolbar back.
class ChartTap : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() == QEvent::MouseButtonPress && s_bar && s_autoHide && obj->isWidgetType()) {
      QWidget* w = static_cast<QWidget*>(obj);
      if (w->window() == MainWindow() && !s_bar->isAncestorOf(w) && w != s_bar &&
          !(s_bar->handle && (w == s_bar->handle))) {
        if (s_bar->IsOut()) s_bar->SlideIn();
        else s_bar->Touched();
      }
    }
    return false;
  }
};

// GlobalToolbarConfig to disk at once: OpenCPN only writes it on exit or when the app
// goes to the background, and iOS may end the app before that.
void SaveToolbarConfig() {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath("/Settings");
  pConfig->Write("GlobalToolbarConfig", g_toolbarConfig);
  pConfig->SetPath(old);
  pConfig->Flush();
}

// First start with this toolbar: Print and Help off by default; they can be switched
// on in Options > Toolbar. Same characters of GlobalToolbarConfig as on the desktop.
// Once OpenCPN's toolbar exists (it is built after the end of startup).
void ApplyDefaultsOnce() {
  // Auto-hide delay: OpenCPN's default of 2 s is for a mouse; on a touch screen the
  // toolbar was gone before the next tap (simulator, 26 Nov 2026). 5 s once, after that
  // the user's value from Options > User Interface.
  static bool delayChecked = false;
  if (!delayChecked && pConfig) {
    delayChecked = true;
    const wxString old = pConfig->GetPath();
    pConfig->SetPath(kPath);
    long d = 0;
    pConfig->Read("ToolbarAutoHideDelaySet", &d, 0L);
    if (!d) {
      pConfig->Write("ToolbarAutoHideDelaySet", 1L);
      if (g_nAutoHideToolbar <= 2) g_nAutoHideToolbar = 5;
      pConfig->SetPath("/Settings");
      pConfig->Write("AutoHideToolbarSecs", (long)g_nAutoHideToolbar);
      pConfig->Flush();
    }
    pConfig->SetPath(old);
  }
  static bool checked = false;
  if (checked || !pConfig || !g_MainToolbar || !g_MainToolbar->m_FloatingToolbarConfigMenu)
    return;
  checked = true;
  ocpnios_FreshInstall();  // asked before ToolbarDefaults is written
  const wxString old = pConfig->GetPath();
  pConfig->SetPath(kPath);
  long done = 0;
  pConfig->Read("ToolbarDefaults", &done, 0L);
  if (done) {
    pConfig->SetPath(old);
    return;
  }
  pConfig->Write("ToolbarDefaults", 1L);
  pConfig->SetPath(old);
  wxMenu* m = g_MainToolbar->m_FloatingToolbarConfigMenu;
  for (int id : {ID_PRINT, ID_ABOUT}) {
    size_t pos = 0;
    if (m->FindChildItem(id + 100, &pos)) {
      while (g_toolbarConfig.Len() <= pos) g_toolbarConfig += 'X';
      g_toolbarConfig.SetChar(pos, '.');
    }
  }
  SaveToolbarConfig();
  g_MainToolbar->SetToolConfigString(g_toolbarConfig);
  if (gFrame) gFrame->RequestNewMasterToolbar(true);
}

void Tick() {
  QMainWindow* mw = MainWindow();
  if (!mw || !g_MainToolbar) return;
  g_disable_main_toolbar = true;  // a plugin could have switched it back on
  ApplyDefaultsOnce();
  if (!g_MainToolbar) return;
  // OpenCPN's hidden toolbar must not fade itself (that collapses it to the ☰ and
  // changes its tool list); auto-hide is done by the iOS toolbar.
  g_MainToolbar->SetAutoHide(false);
  // Without OpenGL OpenCPN draws its toolbar through DrawDC, which does not look at
  // g_disable_main_toolbar: keep it below the screen (also with OpenGL, so a switch
  // between the two shows nothing).
  if (g_MainToolbar->GetToolbarPosition().y < 50000) {
    g_MainToolbar->SetULDockPosition(wxPoint(-1, 100000));
    g_MainToolbar->SetDefaultPosition();
  }
  if (!s_bar) {
    s_bar = new IosToolbar(mw);
    ocpnios_GlassBehind(s_bar, 12);  // glass_layer.mm
    s_bar->handle = new Handle(mw, s_bar);
    s_bar->handle->move(-1000, 0);
    qApp->installEventFilter(new ChartTap(qApp));
    if (s_startOut) s_bar->SetOutNow();
    else s_bar->Touched();
  }
  QWidget* central = mw->centralWidget();
  s_bar->Sync(ocpnios_OverlayArea(mw, central ? central->geometry() : mw->rect()));
  // First start of a new installation: once no window is in front of the chart (licence,
  // safe start), the tab moves out and back once, so it is seen (no text).
  if (s_hintTab && s_bar->IsOut() && s_bar->handle && !qApp->activeModalWidget() &&
      mw->isActiveWindow()) {
    static int calm = 0;
    if (++calm < 3) return;  // ~1 s after the chart is free
    s_hintTab = false;
    QToolButton* h = s_bar->handle;
    const QPoint p = h->pos();
    s_tabMoving = true;
    auto* a = new QPropertyAnimation(h, "pos", h);
    a->setDuration(900);
    a->setStartValue(p);
    a->setKeyValueAt(0.25, p + QPoint(18, 0));
    a->setKeyValueAt(0.5, p);
    a->setKeyValueAt(0.75, p + QPoint(10, 0));
    a->setEndValue(p);
    a->setEasingCurve(QEasingCurve::InOutQuad);
    QObject::connect(a, &QAbstractAnimation::finished, qApp, []() { s_tabMoving = false; });
    a->start(QAbstractAnimation::DeleteWhenStopped);
  }
}

}  // namespace

// Start (from ocpnios_OnStartupDone, frame_ios.cpp).
void ocpnios_ToolbarInit() {
  if (s_timer) return;
  LoadSettings();
  // MOB is always on the toolbar (Xander, 26 Nov 2026).
  g_bPermanentMOBIcon = true;
  s_timer = new QTimer(qApp);
  s_timer->setInterval(500);
  QObject::connect(s_timer, &QTimer::timeout, qApp, []() { Tick(); });
  s_timer->start();
  Tick();
}

// The toolbar's tab while the toolbar is away (global coordinates), else empty: the tabs
// of the other bars keep clear of it (overlay_slide.cpp).
QRect ocpnios_ToolbarTabRect() {
  if (!s_bar || !s_bar->handle || !s_bar->handle->isVisible()) return QRect();
  return QRect(s_bar->handle->mapToGlobal(QPoint(0, 0)), s_bar->handle->size());
}

// Where the toolbar is on the screen (global points), empty when hidden; for placing a
// floating panel next to it (window_fit.cpp).
QRect ocpnios_ToolbarRect() {
  if (!s_bar || !s_bar->isVisible() || s_bar->IsOut()) return QRect();
  return QRect(s_bar->mapToGlobal(QPoint(0, 0)), s_bar->size());
}

// Press a toolbar button as a tap does (open_in_ios.cpp: the GRIB panel for a shared file).
// "id:<n>" is OpenCPN's tool id (ID_SETTINGS ...); otherwise the start of a plugin's file
// name ("weather_routing_pi", "climatology_pi"), its first button. False: no such button.
bool ocpnios_PressToolbarButton(const wxString& what) {
  if (what.StartsWith("id:")) {
    long id = 0;
    if (!what.Mid(3).ToLong(&id)) return false;
    Activate((int)id);
    return true;
  }
  for (const Tool& t : CoreTools(true))
    if (t.plugin) {
      wxString file = t.key.BeforeFirst('#');
      file = file.AfterLast('/').BeforeFirst('.');
      if (file.StartsWith("lib")) file = file.Mid(3);
      if (file.StartsWith(what) && t.key.EndsWith("#0")) {
        Activate(t.id);
        return true;
      }
    }
  return false;
}

// Own tests (test_screen_ios.cpp, test_actions_ios.cpp, env OCPNIOS_TEST_SCREEN).
bool ocpnios_TestToolbar(const wxString& what) { return ocpnios_PressToolbarButton(what); }

// Place the toolbar again right away (after rotating, map_controls_ios.cpp).
void ocpnios_ToolbarRelayout() {
  if (s_timer) Tick();
}

// ---- plugins on the bar (B-22) ------------------------------------------------------

std::vector<ocpnios_ToolbarPlugin> ocpnios_ToolbarPlugins() {
  LoadSettings();
  std::vector<ocpnios_ToolbarPlugin> out;
  // At dusk and at night the icon as the bar shows it, in red: OpenCPN's own icon for those
  // schemes is dark red on black and was hardly visible on the page.
  const int look = ocpnios_UiLook();
  const bool red = look == kUiNight || look == kUiDusk;
  for (const PluginGroup& g : OrderedPlugins(CoreTools(false))) {
    if (g.tools.empty()) continue;
    const Tool& t = g.tools.front();
    QImage image = t.image;
    if (red) {
      const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
      const int px = std::lround(kIcon * dpr);
      const QImage shown = MakeIcon(t, CurrentLook().icon).pixmap(px, px).toImage();
      if (!shown.isNull()) image = shown;
    }
    out.push_back({g.key, t.label, image});
  }
  return out;
}

int ocpnios_ToolbarDirect() {
  LoadSettings();
  return s_direct;
}

void ocpnios_SetToolbarLayout(const std::vector<wxString>& order, int direct) {
  LoadSettings();
  s_order = order;
  s_direct = std::max(0, direct);
  s_layoutGen++;
  SaveLayout();
  Tick();  // the bar at once
}

// ---- Options > Toolbar -----------------------------------------------------------

wxString ocpnios_ToolbarPageTitle() { return Tr("Toolbar", "Werkbalk"); }

// Settings > Screen is one page (Xander, 28 Nov 2026): the toolbar is a section of it
// (options_ios.cpp, IosScreenForm). These build its rows on that page; the card of
// buttons is made again each time Screen opens, since Settings is built during startup,
// before OpenCPN's toolbar and the plugin buttons exist.
namespace {
wxWindow* s_host = nullptr;          // the Screen page
wxBoxSizer* s_buttonsHolder = nullptr;  // holds the card of buttons
void BuildButtonsCard(wxWindow* page, wxSizer* into);
}  // namespace

// "Show toolbar: Always | Automatically" (radio buttons side by side become a segmented
// control, fit_width.cpp). The seconds field is enabled with "Automatically".
void ocpnios_ToolbarModeRow(wxWindow* page, wxSizer* into, wxWindow* secs) {
  LoadSettings();
  // One row: the label on the left, the segments on the right.
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  into->Add(row, 0, wxEXPAND | wxALL, 4);
  row->Add(new wxStaticText(page, wxID_ANY, Tr("Show", "Tonen")), 1, wxALIGN_CENTER_VERTICAL);
  auto* seg = new wxBoxSizer(wxHORIZONTAL);
  auto* always = new wxRadioButton(page, wxID_ANY, ocpnios_TrC("toolbar", "Always", "Altijd"),
                                   wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
  auto* autoHide = new wxRadioButton(page, wxID_ANY, Tr("Automatically", "Automatisch"));
  (s_autoHide ? autoHide : always)->SetValue(true);
  seg->Add(always, 0, wxALIGN_CENTER_VERTICAL);
  seg->Add(autoHide, 0, wxALIGN_CENTER_VERTICAL);
  row->Add(seg, 0, wxALIGN_CENTER_VERTICAL);
  if (secs) secs->Enable(s_autoHide);
  wxWeakRef<wxWindow> secsRef(secs);
  auto onMode = [autoHide, secsRef](wxCommandEvent& e) {
    e.Skip();
    s_autoHide = autoHide->GetValue();
    // OpenCPN's own switch (hidden) is what Done reads.
    if (s_autoHideCB) s_autoHideCB->SetValue(s_autoHide);
    if (secsRef) secsRef->Enable(s_autoHide);
    SaveSettings();
    if (s_bar) s_bar->Touched();
  };
  always->Bind(wxEVT_RADIOBUTTON, onMode);
  autoHide->Bind(wxEVT_RADIOBUTTON, onMode);
}

void ocpnios_SetBarStyle(int style);  // below

// "Bars: Dark | Light", the style of all bars and boxes on the chart.
void ocpnios_ToolbarBarsRow(wxWindow* page, wxSizer* into) {
  // One row: the label on the left, the segments on the right.
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  into->Add(row, 0, wxEXPAND | wxALL, 4);
  row->Add(new wxStaticText(page, wxID_ANY, Tr("Bars", "Balken")), 1, wxALIGN_CENTER_VERTICAL);
  auto* styleSeg = new wxBoxSizer(wxHORIZONTAL);
  auto* darkBars = new wxRadioButton(page, wxID_ANY, Tr("Dark", "Donker"), wxDefaultPosition,
                                     wxDefaultSize, wxRB_GROUP);
  auto* lightBars = new wxRadioButton(page, wxID_ANY, ocpnios_TrC("toolbar", "Light", "Licht"));
  (ocpnios_BarStyle() == 1 ? lightBars : darkBars)->SetValue(true);
  styleSeg->Add(darkBars, 0, wxALIGN_CENTER_VERTICAL);
  styleSeg->Add(lightBars, 0, wxALIGN_CENTER_VERTICAL);
  row->Add(styleSeg, 0, wxALIGN_CENTER_VERTICAL);
  auto onStyle = [lightBars](wxCommandEvent& e) {
    e.Skip();
    ocpnios_SetBarStyle(lightBars->GetValue() ? 1 : 0);
  };
  darkBars->Bind(wxEVT_RADIOBUTTON, onStyle);
  lightBars->Bind(wxEVT_RADIOBUTTON, onStyle);
}

// The card "Buttons", in a holder of its own so it can be made again.
void ocpnios_ToolbarButtonsCard(wxWindow* page, wxSizer* into, int border) {
  s_host = page;
  s_buttonsHolder = new wxBoxSizer(wxVERTICAL);
  into->Add(s_buttonsHolder, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, border);
  page->Bind(wxEVT_DESTROY, [page](wxWindowDestroyEvent& e) {
    e.Skip();
    if (e.GetEventObject() == page) {
      s_host = nullptr;
      s_buttonsHolder = nullptr;
    }
  });
  BuildButtonsCard(page, s_buttonsHolder);
}

// Fill the card again when the Screen page is opened (options_ios.cpp).
void ocpnios_RefreshToolbarPage(wxWindow* shownPage) {
  if (!s_host || !s_buttonsHolder || !shownPage) return;
  bool inside = false;
  for (wxWindow* w = s_host; w; w = w->GetParent())
    if (w == shownPage) inside = true;
  if (!inside) return;
  // fit_width.cpp: what points into the card goes; the rest of the page keeps its layout
  // (forgetting the whole page cut the language value short).
  ocpnios_ForgetSizer(s_host, s_buttonsHolder);
  s_buttonsHolder->Clear(true);
  BuildButtonsCard(s_host, s_buttonsHolder);
  s_host->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(s_host)) sw->FitInside();
}

namespace {
void BuildButtonsCard(wxWindow* page, wxSizer* into) {
  // Built-in buttons: GlobalToolbarConfig. All buttons of OpenCPN's config menu, also
  // the ones switched off now.
  auto* box = new wxStaticBoxSizer(wxVERTICAL, page, Tr("Toolbar buttons", "Werkbalkknoppen"));
  box->GetStaticBox()->Lower();
  if (g_MainToolbar && g_MainToolbar->m_FloatingToolbarConfigMenu) {
    wxMenu* m = g_MainToolbar->m_FloatingToolbarConfigMenu;
    for (size_t pos = 0; pos < m->GetMenuItemCount(); pos++) {
      wxMenuItem* item = m->FindItemByPosition(pos);
      if (!item) continue;
      const int id = item->GetId() - 100;
      // MOB is always on the bar: no switch (Xander, 27 Nov 2026).
      if (id == ID_MOB) continue;
      // The menu's own text: a "&" in a name ("Routen & Waypoint Manager", German) is a
      // mnemonic in a menu, and GetItemLabelText drops it. Without the shortcut; the "&"
      // doubled so that the check box shows it.
      wxString label = id == ID_SETTINGS ? ocpnios_SettingsWord()
                                         : item->GetItemLabel().BeforeFirst('\t');
      label.Replace("&", "&&");
      auto* cb = new wxCheckBox(box->GetStaticBox(), wxID_ANY, label);
      cb->SetValue(item->IsChecked());
      box->Add(cb, 0, wxEXPAND | wxALL, 6);
      cb->Bind(wxEVT_CHECKBOX, [pos](wxCommandEvent& e) {
        e.Skip();
        while (g_toolbarConfig.Len() <= pos) g_toolbarConfig += 'X';
        g_toolbarConfig.SetChar(pos, e.IsChecked() ? 'X' : '.');
        SaveToolbarConfig();
        if (g_MainToolbar) g_MainToolbar->SetToolConfigString(g_toolbarConfig);
        if (gFrame) gFrame->RequestNewMasterToolbar(true);
      });
    }
  }
  into->Add(box, 0, wxEXPAND);
  // Plugin buttons: a switch "Toolbar button" in each plugin's row of Options >
  // Plugins (plugin_list_ios.cpp, Xander 27 Nov 2026).
}

}  // namespace

// Options > Plugins (plugin_list_ios.cpp): the toolbar buttons of one plugin, by its
// common name. Shown or not is the iOS key per button (ToolbarHiddenTools); one switch
// for all buttons of the plugin.
bool ocpnios_PluginHasToolbarButton(const wxString& commonName) {
  for (const Tool& t : CoreTools(true))
    if (t.plugin && t.owner == commonName) return true;
  return false;
}
bool ocpnios_PluginToolbarShown(const wxString& commonName) {
  LoadSettings();
  if (s_hidden.count("owner:" + commonName)) return false;
  bool any = false, shown = false;
  for (const Tool& t : CoreTools(true))
    if (t.plugin && t.owner == commonName) {
      any = true;
      shown |= !s_hidden.count(t.key);
    }
  return !any || shown;
}
// Per plugin ("owner:<common name>"), so it also holds for a plugin whose button
// appears only after Options closes (just switched on).
// A context menu opens (on) or goes (off): the toolbar does not hide meanwhile, and
// when the menu has gone its time starts again (or it comes back if it was hidden
// automatically just before).
void ocpnios_SlidesMenuEnded();  // overlay_slide.cpp
bool ocpnios_ToolbarMenuHeld() { return s_menuHold > 0; }
void ocpnios_ToolbarMenuHold(bool on) {
  s_menuHold = on ? s_menuHold + 1 : std::max(0, s_menuHold - 1);
  if (on || s_menuHold > 0 || !s_autoHide) return;
  ocpnios_SlidesMenuEnded();
  if (!s_bar) return;
  if (s_bar->IsOut()) {
    if (s_bar->AutoOut()) s_bar->SlideIn();
  } else {
    s_bar->Touched();
  }
}

void ocpnios_SetPluginToolbarShown(const wxString& commonName, bool shown) {
  LoadSettings();
  for (const Tool& t : CoreTools(true))
    if (t.plugin && t.owner == commonName) s_hidden.erase(t.key);
  if (shown) s_hidden.erase("owner:" + commonName);
  else s_hidden.insert("owner:" + commonName);
  SaveSettings();
  if (s_bar) Tick();
}

// Options > User Interface: "Hide toolbar after ... seconds" is the same setting as
// Options > Toolbar > Automatically (options_ios.cpp registers it). Live both ways.
void ocpnios_SetAutoHideCheckbox(wxCheckBox* cb) {
  s_autoHideCB = cb;
  if (!cb || cb->GetClientData()) return;
  cb->SetClientData(cb);
  cb->Bind(wxEVT_CHECKBOX, [](wxCommandEvent& e) {
    e.Skip();
    g_bAutoHideToolbar = e.IsChecked();
    SaveSettings();
    if (s_bar) s_bar->Touched();
  });
  cb->Bind(wxEVT_DESTROY, [cb](wxWindowDestroyEvent& e) {
    e.Skip();
    if (e.GetEventObject() == cb && s_autoHideCB == cb) s_autoHideCB = nullptr;
  });
}

#endif  // __OCPN__IOS__

// Style of the bars and boxes on the chart (toolbar, compass box, zoom bar, status and
// route box): 0 dark (as the toolbar always was), 1 light. Xander, build 11: "Die zijn nu
// zwart, maar moeten ook door de gebruiker wit in te stellen zijn."
int ocpnios_BarStyle() {
  if (s_barStyle < 0) {
    long v = 0;
    if (pConfig) {
      const wxString old = pConfig->GetPath();
      pConfig->SetPath("/Settings/iOS");
      pConfig->Read("BarStyle", &v, 0L);
      pConfig->SetPath(old);
    }
    s_barStyle = v == 1 ? 1 : 0;
  }
  return s_barStyle;
}

void ocpnios_StatusPanelRelayout();  // status_panel.cpp
void ocpnios_MapControlsRestyle();   // map_controls_ios.cpp

void ocpnios_SetBarStyle(int style) {
  s_barStyle = style == 1 ? 1 : 0;
  if (pConfig) {
    const wxString old = pConfig->GetPath();
    pConfig->SetPath("/Settings/iOS");
    pConfig->Write("BarStyle", (long)s_barStyle);
    pConfig->SetPath(old);
    pConfig->Flush();
  }
  ocpnios_ToolbarRelayout();
  ocpnios_MapControlsRestyle();
  ocpnios_StatusPanelRelayout();
  ocpnios_GlassRestyleAll();
}

// The bar and icon colour of the look now, for the tabs of the other bars
// (overlay_slide.cpp).
QColor ocpnios_BarColour() { return CurrentLook().bar; }
QColor ocpnios_BarIconColour() { return CurrentLook().icon; }

// The drawing of a toolbar button (OpenCPN's icon) in one colour, for the list in
// Settings ("Routes and Marks" shows the Route Manager's drawing, Xander 28 Nov 2026).
// Null when the toolbar has no such button.
QImage ocpnios_ToolDrawing(int id, const QColor& colour, int px) {
  for (const Tool& t : CoreTools(true)) {
    if (t.id != id || t.image.isNull()) continue;
    Tool one = t;
    QIcon icon = MakeIcon(one, colour);
    return icon.pixmap(QSize(px, px)).toImage();
  }
  return QImage();
}
