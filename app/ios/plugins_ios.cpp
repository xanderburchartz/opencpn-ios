// iOS helpers for the plugin manager, the route manager dialog and the config
// loader. They were iOS-only blocks in gui/src/pluginmanager.cpp,
// gui/src/routemanagerdialog.cpp and gui/src/navutil.cpp; the core now only
// carries the declaration and the call, each inside #ifdef __OCPN__IOS__.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <initializer_list>
#include <set>
#include <vector>

#include <wx/wx.h>
#include <wx/filename.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/textwrapper.h>
#include <wx/utils.h>

#include <QCoreApplication>
#include <QRegularExpression>
#include <QFontMetrics>
#include <QVariant>
#include <QWidget>

#include "model/config_vars.h"
#include "navutil.h"
#include "ocpn_platform.h"

// ---------------------------------------------------------------------------
// gui/src/pluginmanager.cpp: plugin list as iOS cards. Behind the card the
// window background; the card itself white (night #1c1c1e), without border,
// also when expanded.
// ---------------------------------------------------------------------------
static bool IosDark() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}
wxColour ocpnios_PluginPageBg() {
  return IosDark() ? wxColour(0, 0, 0) : wxColour(0xf2, 0xf2, 0xf7);
}
wxColour ocpnios_PluginCardBg() {
  return IosDark() ? wxColour(0x1c, 0x1c, 0x1e) : wxColour(255, 255, 255);
}

namespace {
// Wraps like PanelHardBreakWrapper in pluginmanager.cpp, but measures as Qt
// draws (font after the stylesheet; wx measured about 15% too narrow) and
// breaks a word without spaces that is wider than the line per character
// (e.g. "$STALK,84,36,9D,88,40,00,FF,02,06*02").
class IosPluginWrapper : public wxTextWrapper {
public:
  IosPluginWrapper(wxWindow* win, const wxString& text, int width)
      : m_win(win), m_width(width) {
    Wrap(win, text, width);
  }
  const wxString& GetWrapped() const { return m_wrapped; }

protected:
  void OnOutputLine(const wxString& line) override {
    if (Width(line) <= m_width) {
      m_wrapped += line;
      return;
    }
    wxString part;
    for (wxUniChar c : line) {
      if (!part.empty() && Width(part + c) > m_width) {
        m_wrapped += part + '\n';
        part.clear();
      }
      part += c;
    }
    m_wrapped += part;
  }
  void OnNewLine() override { m_wrapped += '\n'; }

private:
  int Width(const wxString& t) const {
    if (QWidget* w = m_win->GetHandle()) {
      w->ensurePolished();
      return QFontMetrics(w->font()).horizontalAdvance(
          QString::fromUtf8(t.utf8_str().data()));
    }
    return m_win->GetTextExtent(t).x;
  }
  wxWindow* m_win;
  int m_width;
  wxString m_wrapped;
};
}  // namespace

wxString ocpnios_PluginWrap(wxWindow* win, const wxString& text, int width) {
  return IosPluginWrapper(win, text, width).GetWrapped();
}

// ---------------------------------------------------------------------------
// gui/src/routemanagerdialog.cpp: on a phone the list on top and the buttons
// below in two columns.
// ---------------------------------------------------------------------------

// FlexGrid with two growable columns: a wxGridSizer made every cell as wide
// as the widest button ("Send to Peer") and ran off the right edge.
static wxSizer* RmdButtonSizer() {
  auto* fg = new wxFlexGridSizer(0, 2, 0, 0);
  fg->AddGrowableCol(0, 1);
  fg->AddGrowableCol(1, 1);
  fg->SetFlexibleDirection(wxHORIZONTAL);
  return fg;
}

void ocpnios_RmdIosLook(wxWindow* dlg, std::initializer_list<wxScrolledWindow*> panels);

// Button area as tall as the buttons: no scrolling needed.
// Buttons may get narrower than their text, otherwise the widest button
// ("Send to Peer") sets both columns and they fall off the screen.
// dlg is the RouteManagerDialog, margin its DIALOG_MARGIN.
void ocpnios_RmdFitButtons(wxWindow* dlg, int margin, wxScrolledWindow* winr,
                           wxScrolledWindow* wint, wxScrolledWindow* winw,
                           wxScrolledWindow* winl) {
  for (wxScrolledWindow* w : {winr, wint, winw, winl}) {
    if (!w || !w->GetSizer()) continue;
    // The core builds the desktop layout: list and button column side by side,
    // buttons in one column. Stack the panel and move the buttons into a
    // two-column grid.
    if (auto* panel = dynamic_cast<wxBoxSizer*>(w->GetParent()->GetSizer()))
      panel->SetOrientation(wxVERTICAL);
    wxSizer* column = w->GetSizer();
    wxSizer* grid = RmdButtonSizer();
    for (wxSizerItem* it : column->GetChildren()) {
      if (it->IsWindow())
        grid->Add(it->GetWindow(), it->GetProportion(), it->GetFlag(),
                  it->GetBorder());
      else if (it->IsSpacer())
        grid->Add(it->GetSpacer().x, it->GetSpacer().y, it->GetProportion(),
                  it->GetFlag(), it->GetBorder());
    }
    column->Clear(false);
    w->SetSizer(grid);  // deletes the old column sizer
    // Half the screen width minus margins: the space a button has in a column.
    const int colw = dlg->GetParent()->GetClientSize().x / 2 - 6 * margin -
                     2 * dlg->GetCharWidth();
    for (wxWindow* c : w->GetChildren()) {
      auto* b = dynamic_cast<wxButton*>(c);
      if (!b) continue;
      b->SetMinSize(wxSize(10, -1));
      // If the text does not fit, use a slightly smaller font (down to 14 pt) so
      // that e.g. "Send to Peer" stays whole.
      wxString label = wxStripMenuCodes(b->GetLabel());
      wxFont f = b->GetFont();
      while (f.GetPointSize() > 14 && b->GetTextExtent(label).x > colw) {
        f.SetPointSize(f.GetPointSize() - 1);
        b->SetFont(f);
      }
    }
    w->SetMinSize(wxSize(-1, w->GetSizer()->GetMinSize().y));
  }
  // Then as an iOS screen: full-height lists, actions in a menu and on a swipe
  // (route_manager_ios.cpp).
  ocpnios_RmdIosLook(dlg, {winr, wint, winw, winl});
}

// ---------------------------------------------------------------------------
// gui/src/navutil.cpp: one-time config fixes and path remapping after a
// reinstall (MyConfig::LoadMyConfigRaw, MyConfig::LoadChartDirArray).
// ---------------------------------------------------------------------------

// On the GL path chart text is drawn in physical pixels and is tiny on Retina
// (about 6 pt). So default the text and sounding size sliders to 5 (2x), once,
// so that a later choice by the user is kept.
void ocpnios_ConfigTextScaleDefault(MyConfig* cfg) {
  long done = 0;
  cfg->Read(_T ( "IOSTextScaleDefaultApplied" ), &done, 0L);
  if (!done) {
    g_ENCSoundingScaleFactor = 5;
    g_ENCTextScaleFactor = 5;
    cfg->Write(_T ( "ENCSoundingScaleFactor" ), g_ENCSoundingScaleFactor);
    cfg->Write(_T ( "ENCTextScaleFactor" ), g_ENCTextScaleFactor);
    cfg->Write(_T ( "/Settings/GlobalState/ENCSoundingScaleFactor" ), 5);
    cfg->Write(_T ( "/Settings/GlobalState/ENCTextScaleFactor" ), 5);
    cfg->Write(_T ( "IOSTextScaleDefaultApplied" ), 1L);
    cfg->Flush();
  }
}

extern int g_NeedDBUpdate;  // ocpn_app.cpp
static void FixChartDirs(MyConfig* cfg);

// Reset the language to the device language once. A bug in the iOS language
// selection (options.cpp) stored en_US when the User Interface page was visited
// while the app had no translations yet. After that the user's own choice
// applies again.
void ocpnios_ConfigLocaleResetOnce(MyConfig* cfg) {
  long done = 0;
  cfg->Read(_T ( "IOSLocaleResetApplied" ), &done, 0L);
  if (!done) {
    g_locale.Clear();
    g_localeOverride.Clear();
    cfg->Write(_T ( "Locale" ), g_locale);
    cfg->Write(_T ( "LocaleOverride" ), g_localeOverride);
    cfg->Write(_T ( "IOSLocaleResetApplied" ), 1L);
    cfg->Flush();
  }
  FixChartDirs(cfg);
}

// The app bundle gets a new path on every (re)install, and on a Mac ("Designed for
// iPad", App Translocation) on every start. Map a source in a bundle
// (".../opencpn.app/SharedSupport/...") to the SharedSupport dir of the current
// bundle whenever it lies in another bundle. Checking only whether the old file
// still exists was not enough: an old translocated copy can still be there but no
// longer readable, and every start ended with "no tide/current harmonic data"
// (Mac, 26 Nov 2026).
void ocpnios_MapBundleDataPath(wxString& val) {
  int pos = val.Find(".app/SharedSupport/");
  if (pos != wxNOT_FOUND) pos += wxStrlen(".app");
  if (pos != wxNOT_FOUND && !val.StartsWith(g_Platform->GetSharedDataDir())) {
    wxString new_path =
        g_Platform->GetSharedDataDir() + val.Mid(pos + wxStrlen("/SharedSupport/"));
    if (wxFileExists(new_path)) val = new_path;
  }
}

// The data container of an iOS app gets a new path on reinstall and on some updates:
// .../Containers/Data/Application/<UUID>/. A saved path into the app's own earlier
// container points nowhere and cannot be created (iOS: "Operation not permitted"); chart
// downloader catalogues then failed with "Directory ... can't be created" (build
// 13 work version, 29 Nov 2026: a folder under <old container>/Library/Application
// Support). Such a path is mapped onto the current container. Only the app's own earlier
// containers: a chart folder chosen in Files in another app's Documents is used in place
// (file_picker.mm copies files, not folders) and does not exist for this app after a
// restart either; it stays as the user chose it.
// Own earlier container: the UUID saved by ocpnios_RememberContainer, or, before that was
// saved (an installation from before build 13), the UUID of the chart downloader's base
// folder (always inside the app) or of a path under <UUID>/Library/ (Files never shows
// another app's Library).
namespace {
const QRegularExpression& ContainerRe() {
  static const QRegularExpression re(
      "/Containers/Data/Application/([0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-"
      "[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12})(?=/(Documents|Library)(/|$))");
  return re;
}
QString ContainerOf(const wxString& path) {
  const QRegularExpressionMatch m = ContainerRe().match(QString::fromUtf8(path.utf8_str().data()));
  return m.hasMatch() ? m.captured(1).toUpper() : QString();
}
// Without "/private": iOS reports the same container as /var/... and /private/var/...
wxString Plain(const wxString& p) { return p.StartsWith("/private/") ? p.Mid(8) : p; }
}  // namespace

wxString ocpnios_MapToContainer(const wxString& path) {
  if (path.empty()) return path;
  const wxString home = wxGetHomeDir();
  if (Plain(path).StartsWith(Plain(home))) return path;  // already the current container
  if (wxDirExists(path) || wxFileExists(path)) return path;
  const QString q = QString::fromUtf8(path.utf8_str().data());
  const QRegularExpressionMatch m = ContainerRe().match(q);
  if (!m.hasMatch()) {
    // A path without a container UUID (Mac, "Designed for iPad": .../Data/Documents/):
    // the part from /Documents/ onto the current one, as before.
    const int at = path.Find("/Documents/");
    if (at == wxNOT_FOUND || !ContainerOf(home + "/Documents").isEmpty()) return path;
    return home + path.Mid(at);
  }
  const QString uuid = m.captured(1).toUpper();
  bool own = m.captured(2) == "Library";
  if (!own) {
    wxString saved;
    if (pConfig && pConfig->Read("/Settings/iOS/ContainerUUID", &saved) && !saved.empty()) {
      own = uuid == QString::fromUtf8(saved.utf8_str().data()).toUpper();
    } else if (pConfig) {
      wxString base;
      pConfig->Read("/Settings/ChartDnldr/BaseChartDir", &base);
      own = !base.empty() && ContainerOf(base) == uuid;
    }
  }
  if (!own) return path;
  const wxString tail = wxString::FromUTF8(q.mid(m.capturedEnd(1)).toUtf8().constData());
  return home + tail;
}

// The folder of a chart file; any other path as it is. Charts are added by the folder: a
// chart file in the list of folders showed "No access" and no chart (OCI-167).
wxString ocpnios_ChartFolderOf(const wxString& path) {
  static const char* ext[] = {"kap", "geo", "mbtiles", "000", "oesenc", "oernc", "oeevc", "oesu"};
  if (path.empty() || !wxFileExists(path)) return path;
  const wxFileName fn(path);
  for (const char* e : ext)
    if (fn.GetExt().IsSameAs(e, false)) return fn.GetPath();
  return path;
}

// The list of chart folders in the settings, before OpenCPN reads it: a chart file becomes
// its folder, or goes when that folder is in the list already. The charts are read again.
static void FixChartDirs(MyConfig* cfg) {
  const wxString old_path = cfg->GetPath();
  cfg->SetPath("/ChartDirectories");
  std::vector<wxString> dirs;
  std::set<wxString> seen;
  bool changed = false;
  wxString key, val;
  long at = 0;
  std::vector<wxString> keys;
  for (bool more = cfg->GetFirstEntry(key, at); more; more = cfg->GetNextEntry(key, at))
    keys.push_back(key);
  for (const wxString& k : keys) {
    if (!cfg->Read(k, &val) || val.empty()) continue;
    const wxString path = ocpnios_MapToContainer(val.BeforeFirst('^'));
    if (ocpnios_ChartFolderOf(path) == path) seen.insert(path);
  }
  for (const wxString& k : keys) {
    if (!cfg->Read(k, &val) || val.empty()) continue;
    const wxString path = ocpnios_MapToContainer(val.BeforeFirst('^'));
    const wxString folder = ocpnios_ChartFolderOf(path);
    if (folder == path) {
      dirs.push_back(val);
      continue;
    }
    changed = true;
    wxLogMessage("ocpnios charts: %s in the list is a chart, its folder instead", path);
    bool held = false;  // the folder, or one above it, is in the list
    for (const wxString& s : seen) held |= folder == s || folder.StartsWith(s + "/");
    if (held) continue;
    seen.insert(folder);
    dirs.push_back(folder + "^");
  }
  if (changed) {
    for (const wxString& k : keys) cfg->DeleteEntry(k, false);
    for (size_t i = 0; i < dirs.size(); i++)
      cfg->Write(wxString::Format("ChartDir%d", static_cast<int>(i) + 1), dirs[i]);
    cfg->Flush();
    if (g_NeedDBUpdate == 0) g_NeedDBUpdate = 1;
  }
  cfg->SetPath(old_path);
}

static void MapChartGroups();

// The app's own container before the last update, without "/private"; empty when the app is
// still in the same one (OCI-137). Looked up at the first use: the chart database is read
// before ocpnios_RememberContainer, the groups are in memory by then.
static const wxString& OldHome() {
  static wxString old;
  static bool known = false;
  if (known || !pConfig) return old;
  known = true;
  const QString uuid = ContainerOf(wxGetHomeDir() + "/Documents");
  wxString saved;
  pConfig->Read("/Settings/iOS/ContainerUUID", &saved);
  const wxString now = wxString::FromUTF8(uuid.toUtf8().constData());
  if (now.empty() || saved.empty() || saved.IsSameAs(now, false)) return old;
  const wxString home = Plain(wxGetHomeDir());
  const int at = home.Upper().Find(now);
  if (at == wxNOT_FOUND) return old;
  old = home.Left(at) + saved + home.Mid(at + now.length());
  MapChartGroups();
  return old;
}

bool ocpnios_MapChartPath(wxString& path) {
  const wxString& old = OldHome();
  if (old.empty()) return false;
  const wxString p = Plain(path);
  if (!p.StartsWith(old + "/")) return false;
  path = wxGetHomeDir() + p.Mid(old.length());
  return true;
}

// The chart groups keep the full path of a folder or chart: after an update of the app they
// held no charts any more.
static void MapChartGroups() {
  if (!g_pGroupArray) return;
  bool changed = false;
  for (unsigned i = 0; i < g_pGroupArray->GetCount(); i++)
    for (ChartGroupElement& e : g_pGroupArray->Item(i)->m_element_array) {
      changed |= ocpnios_MapChartPath(e.m_element_name);
      for (wxString& m : e.m_missing_name_array) changed |= ocpnios_MapChartPath(m);
    }
  if (!changed) return;
  // OpenCPN writes the groups only when they are changed in Settings.
  const wxString path = pConfig->GetPath();
  pConfig->DestroyConfigGroups();
  pConfig->CreateConfigGroups(g_pGroupArray);
  pConfig->SetPath(path);
}

// After the paths were mapped: the current container is the one to recognise next time.
void ocpnios_RememberContainer() {
  const QString uuid = ContainerOf(wxGetHomeDir() + "/Documents");
  if (!pConfig || uuid.isEmpty()) return;
  wxString saved;
  pConfig->Read("/Settings/iOS/ContainerUUID", &saved);
  OldHome();  // before the saved one is replaced
  if (saved != wxString::FromUTF8(uuid.toUtf8().constData()))
    pConfig->Write("/Settings/iOS/ContainerUUID", wxString::FromUTF8(uuid.toUtf8().constData()));
}

// A chart dir (with its "^magic" suffix) in an earlier own container: onto the current
// one, but only when the folder is there (an empty list entry helps nobody).
void ocpnios_MapContainerChartDir(wxString& dirname, int& nAdjustChartDirs) {
  const wxString path = dirname.BeforeFirst('^');
  wxString new_path = ocpnios_MapToContainer(path);
  // Not recognised as the app's own (an install from before the container was saved,
  // without a chart downloader folder): as before, the part from /Documents/ onto the
  // current container, when that folder exists.
  if (new_path == path && !wxDirExists(path)) {
    const int at = path.Find("/Documents/");
    if (at != wxNOT_FOUND) new_path = wxGetHomeDir() + path.Mid(at);
  }
  if (new_path != path && wxDirExists(new_path)) {
    wxString magic = dirname.AfterFirst('^');
    dirname = magic.IsEmpty() ? new_path : new_path + "^" + magic;
    nAdjustChartDirs++;
  }
}
