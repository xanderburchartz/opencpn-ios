// iOS layout of the OpenCPN Options dialog: category list like the Settings app,
// pages with a back button and an iOS-style header (Cancel/Apply/Done), iOS look
// and pages fitted to a phone screen; also the magnetic variation row and the
// tide dataset names. Most are members of class options
// (gui/include/gui/options.h); they live here so that gui/src/options.cpp only
// carries the hooks that call them.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <cstring>
#include <functional>
#include <vector>

#include <wx/wx.h>
#include <wx/weakref.h>
#include <wx/filename.h>
#include <wx/dir.h>
#include <wx/listbook.h>
#include <wx/notebook.h>
#include <wx/spinctrl.h>
#include <wx/progdlg.h>
#include <wx/evtloop.h>
#include <wx/statline.h>
#include <wx/grid.h>
#include <wx/listctrl.h>

#include <QCoreApplication>
#include <QGroupBox>
#include <QLocale>
#include <QCheckBox>
#include <QLabel>
#include <QSlider>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QFileInfo>
#include <QTimer>
#include <QEvent>
#include <QDateTime>
#include <dirent.h>
#include <climits>
#include <cstdlib>
#include <QTreeView>
#include <QElapsedTimer>
#include <QApplication>
#include <QColor>
#include <QtWidgets/QWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QAbstractScrollArea>
#include <QFontMetrics>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QMenu>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QStyledItemDelegate>
#include <wx/dirctrl.h>
#include <wx/gauge.h>
#include <wx/treectrl.h>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QGroupBox>

#include <QPainter>
#include <QPointer>
#include <QLineEdit>
#include <QPushButton>
#include <QtWidgets/QLabel>
#include <QtWidgets/QHBoxLayout>
#include <QMouseEvent>
#include "model/ais_state_vars.h"  // g_AIS_sound_file, g_anchorwatch_sound_file, g_DSC_sound_file
#include "model/config_vars.h"  // g_bAutoHideToolbar
#include "options.h"
#include "model/gui_vars.h"  // pInit_Chart_Dir
#include "font_mgr.h"
#include "model/route.h"  // pWayPointMan
#include "model/routeman.h"  // WayPointman

void ocpnios_ApplyChartTextSize(int v);  // below
void ocpnios_SheetGrabber(QWidget* w);  // window_fit.cpp
void ocpnios_SlideSheetAway(QWidget* w, std::function<void()> then);  // window_fit.cpp
void ocpnios_KeepColour(QWidget* w, const QColor& c);  // glass_nav.cpp
#include "ocpn_platform.h"  // g_Platform
#include "ocpn_frame.h"  // gFrame
#include "chcanv.h"      // ChartCanvas::GetUpMode
#include "chartdb.h"     // ChartData: the charts in a folder (Charts and Tides)
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_Accent

class QAbstractItemView;
void ocpnios_MakeNavList(QAbstractItemView* view);  // app/ios/nav_list.cpp
void ocpnios_PluginRowsBuild(wxWindow* page);  // app/ios/plugin_rows_ios.cpp
void ocpnios_PluginRowsRefresh();              // app/ios/plugin_rows_ios.cpp
bool ocpnios_PluginDetailBack();               // app/ios/plugin_rows_ios.cpp
void ocpnios_ChartDldrLook(wxWindow* page);    // app/ios/chartdldr_ios.cpp
bool ocpnios_ChartDldrBack();                  // app/ios/chartdldr_ios.cpp
void ocpnios_ChartDldrReset();                 // app/ios/chartdldr_ios.cpp
void ocpnios_BuildStatusPage(wxScrolledWindow* page);  // app/ios/status_panel.cpp
wxString ocpnios_StatusPageTitle();                   // app/ios/status_panel.cpp
void ocpnios_BuildToolbarPage(wxScrolledWindow* page);  // app/ios/toolbar_ios.cpp
wxString ocpnios_ToolbarPageTitle();                   // app/ios/toolbar_ios.cpp
void ocpnios_RefreshToolbarPage(wxWindow* shownPage);  // app/ios/toolbar_ios.cpp
void ocpnios_SetAutoHideCheckbox(wxCheckBox* cb);      // app/ios/toolbar_ios.cpp
int ocpnios_ChartBarWanted();                          // app/ios/chart_bar_ios.cpp
void ocpnios_ChartBarSetWanted(bool wanted);           // app/ios/chart_bar_ios.cpp
int ocpnios_CompassWanted();                           // app/ios/map_controls_ios.cpp
void ocpnios_SetCompassWanted(bool wanted);            // app/ios/map_controls_ios.cpp
// app/ios/swipe_rows.cpp: swipe to delete; in Settings a delete waits for Done.
void ocpnios_SwipeRows(QAbstractItemView* view, std::function<void(int)> del,
                       std::function<void(int)> edit, bool deferred);
void ocpnios_AddPending(QObject* owner, int key, std::function<void()> commit,
                        std::function<void(bool)> mark);
void ocpnios_UndoPending(QObject* owner, int key);
void ocpnios_ForgetFolderAccess(const QString& path);  // file_picker.mm
wxString ocpnios_ChartFolderOf(const wxString& path);  // plugins_ios.cpp
bool ocpnios_IsPending(QObject* owner, int key);
int ocpnios_PendingCount();
void ocpnios_CommitPending();
void ocpnios_RevertPending();
bool ocpnios_ChoiceSheetBusy();                          // action_sheet.mm
void ocpnios_AfterChoiceSheet(std::function<void()> f);  // action_sheet.mm
void ocpnios_WatchPending(std::function<void()> f);

#if defined(__OCPN__IOS__) && defined(OCPN_OPTIONS_USE_LISTBOOK)
// iOS: list mode = category list filling the dialog (like the Settings app);
// page mode = only the selected page, with a back button.
void options::IosShowList(bool list) {
  if (list)
    IosGoLevel(0);
  else
    IosOpenCategory();
}

// Rows of the section list (m_iosSubList) to notebook pages: a hidden page has no row.
static std::vector<int> s_iosSubPages;

// iOS calls it Settings in every language (Apple's own word); OpenCPN's "Options" stays in
// the core and on the desktop (Xander, ronde 9).
int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)
QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm

wxString ocpnios_SettingsWord() {
  static const std::map<std::string, const char*> words = {
      {"nl", "Instellingen"}, {"de", "Einstellungen"}, {"fr", "Réglages"},
      {"es", "Ajustes"},      {"it", "Impostazioni"},  {"pt", "Ajustes"},
      {"da", "Indstillinger"}, {"sv", "Inställningar"}, {"nb", "Innstillinger"},
      {"fi", "Asetukset"},    {"pl", "Ustawienia"},    {"cs", "Nastavení"},
      {"ru", "Настройки"},    {"el", "Ρυθμίσεις"},     {"tr", "Ayarlar"},
      {"hu", "Beállítások"},  {"et", "Seaded"},        {"ca", "Configuració"},
      {"gl", "Axustes"},      {"he", "הגדרות"},        {"ar", "الإعدادات"},
      {"vi", "Cài đặt"},      {"ja", "設定"},          {"zh_TW", "設定"},
      {"zh", "设置"}};
  const wxLocale* l = wxGetLocale();
  const std::string name = l ? std::string(l->GetCanonicalName().utf8_str()) : std::string();
  if (name.rfind("zh_TW", 0) == 0) return wxString::FromUTF8(words.at("zh_TW"));
  const auto it = words.find(name.substr(0, 2));
  return it != words.end() ? wxString::FromUTF8(it->second) : wxString("Settings");
}

void ocpnios_SwipeActionLook(QPushButton* b, const char* symbol, const char* colour);  // glass_nav.cpp

// A card without a heading and without the room for one: wxQt keeps a text line free for a
// heading at the top of the box; the box's own font sets that line, the rows keep theirs.
static void IosNoHeadingLine(wxStaticBoxSizer* sb) {
  wxFont tiny = sb->GetStaticBox()->GetFont();
  tiny.SetPointSize(1);
  sb->GetStaticBox()->SetFont(tiny);
  if (QWidget* q = sb->GetStaticBox()->GetHandle())
    q->setStyleSheet(q->styleSheet() + "QGroupBox { margin-top: 0px; padding-top: 0px; }");
}

wxString ocpnios_OrigLabel(wxWindow* c);  // fit_width.cpp

namespace {
// The top level of Settings on iOS (ronde 9): ten subjects, each with the OpenCPN pages
// that belong to it. The pages themselves and where their settings are stored stay as
// they are; only the way to them changes.
struct IosEntry {
  wxString name;
  const char* en;  // the English name: a key that does not depend on the language
  const char* symbol;
  unsigned color;
  std::vector<wxWindow*> pages;  // notebook pages or category pages of the listbook
  // The first page is the subject's own page, with rows that open the others (Charts and
  // Tides, Xander 28 Nov 2026), instead of a list of its pages.
  bool hub = false;
};
std::vector<IosEntry> s_entries;
int s_entry = -1;                 // subject being shown, -1 at the top
std::vector<wxWindow*> s_subPages;  // rows of the second level
wxPanel* s_top = nullptr;          // search field and list of the top level
wxListBox* s_topList = nullptr;
wxTextCtrl* s_search = nullptr;
std::vector<std::pair<wxString, wxWindow*>> s_found;  // search results: text, page
}  // namespace

static wxString IosText(const char* en, const char* nl);  // below
void ocpnios_SetNavSymbols(QAbstractItemView* view,
                           const std::vector<std::pair<std::string, unsigned>>& syms);

// A page of the listbook with this title: a category without tabs, or a tab of one.
static wxWindow* IosPageByTitle(wxListbook* lb, const char* en) {
  // Translations may start with a space (" Eigen Schip").
  const wxString want = wxString(wxGetTranslation(en)).Strip(wxString::both);
  for (size_t c = 0; c < lb->GetPageCount(); c++) {
    wxWindow* cat = lb->GetPage(c);
    if (auto* nb = dynamic_cast<wxNotebook*>(cat)) {
      for (size_t i = 0; i < nb->GetPageCount(); i++) {
        const wxString t = wxString(nb->GetPageText(i)).Strip(wxString::both);
        if (t == want || t == en) return nb->GetPage(i);
      }
    }
    const wxString t = wxString(lb->GetPageText(c)).Strip(wxString::both);
    if ((t == want || t == en) && !(dynamic_cast<wxNotebook*>(cat) &&
                                    static_cast<wxNotebook*>(cat)->GetPageCount() > 1))
      return cat;
  }
  return nullptr;
}

// Category and tab of a page.
static bool IosWhere(wxListbook* lb, wxWindow* page, int* cat, int* tab) {
  for (size_t c = 0; c < lb->GetPageCount(); c++) {
    wxWindow* w = lb->GetPage(c);
    if (w == page) {
      *cat = (int)c;
      *tab = -1;
      return true;
    }
    if (auto* nb = dynamic_cast<wxNotebook*>(w))
      for (size_t i = 0; i < nb->GetPageCount(); i++)
        if (nb->GetPage(i) == page) {
          *cat = (int)c;
          *tab = (int)i;
          return true;
        }
  }
  return false;
}

bool ocpnios_IsChartDldrPage(wxWindow* page);  // chartdldr_ios.cpp

static wxString IosPageName(wxListbook* lb, wxWindow* page) {
  int cat = -1, tab = -1;
  if (!IosWhere(lb, page, &cat, &tab)) return wxString();
  // Under Screen the user interface page is the general one.
  if (page == IosPageByTitle(lb, "General Options")) return IosText("General", "Algemeen");
  wxString t = tab >= 0 ? static_cast<wxNotebook*>(lb->GetPage(cat))->GetPageText(tab)
                        : lb->GetPageText(cat);
  t.Replace("\n", " ");
  t.Replace("&&", "&");  // a tab label escapes "&" ("Tides && Currents")
  t = t.Strip(wxString::both);
  // The names of the rows under Charts and Tides, as in the mockup Xander approved.
  wxString tides = wxGetTranslation("Tides && Currents");
  tides.Replace("&&", "&");
  if (t == tides.Strip(wxString::both) || t == "Tides & Currents")
    return IosText("Tides and Currents", "Getij en stroom");
  if (ocpnios_IsChartDldrPage(page)) return IosText("Download Charts", "Kaarten downloaden");
  return t;
}

// All pages of the listbook: the categories and the tabs of each.
static std::vector<wxWindow*> IosAllPages(wxListbook* lb) {
  std::vector<wxWindow*> out;
  for (size_t c = 0; c < lb->GetPageCount(); c++) {
    wxWindow* cat = lb->GetPage(c);
    out.push_back(cat);
    if (auto* nb = dynamic_cast<wxNotebook*>(cat))
      for (size_t i = 0; i < nb->GetPageCount(); i++) out.push_back(nb->GetPage(i));
  }
  return out;
}

// The pages the subjects were built from, and the iOS pages passed in.
static std::vector<wxWindow*> s_builtFrom;
static wxWindow *s_nmea = nullptr, *s_about = nullptr;

// The ten subjects (ronde 9). Built once all pages exist (IosApplyLook adds the iOS pages).
static void IosBuildEntries(wxListbook* lb, wxWindow* nmea, wxWindow* about) {
  s_entries.clear();
  s_builtFrom = IosAllPages(lb);
  s_nmea = nmea;
  s_about = about;
  auto page = [&](const char* en) { return IosPageByTitle(lb, en); };
  auto add = [&](const char* en, const char* nl, const char* sym, unsigned color,
                 std::vector<wxWindow*> pages) {
    std::vector<wxWindow*> ok;
    for (wxWindow* w : pages)
      if (w) ok.push_back(w);
    if (!ok.empty()) s_entries.push_back({IosText(en, nl), en, sym, color, ok});
  };
  wxWindow* vector = page("Vector Chart Display");
  // One page each (IosChartDisplayForm, IosScreenForm).
  add("Chart Display", "Kaartweergave", "map", 0x007aff, {vector});
  // Charts and tides: the Charts tabs except the vector display (plugins add their own
  // tabs here: Chart Downloader, o-charts).
  {
    std::vector<wxWindow*> charts;
    wxWindow* files = page("Chart Files");
    int cat = -1, tab = -1;
    if (files && IosWhere(lb, files, &cat, &tab))
      if (auto* nb = dynamic_cast<wxNotebook*>(lb->GetPage(cat)))
        for (size_t i = 0; i < nb->GetPageCount(); i++)
          if (nb->GetPage(i) != vector) charts.push_back(nb->GetPage(i));
    // Chart Files first (the subject's own page), then as in the mockup: download,
    // tides, groups, then other plugins' pages (o-charts).
    {
      wxWindow* files0 = files;
      wxWindow* groups = page("Chart Groups");
      std::vector<wxWindow*> rest, ordered;
      for (wxWindow* w : charts)
        if (w != files0 && w != groups) rest.push_back(w);
      auto take = [&](std::function<bool(wxWindow*)> want) {
        for (auto it = rest.begin(); it != rest.end(); ++it)
          if (want(*it)) {
            ordered.push_back(*it);
            rest.erase(it);
            return;
          }
      };
      const wxString download = IosText("Download Charts", "Kaarten downloaden");
      const wxString tideName = IosText("Tides and Currents", "Getij en stroom");
      take([&](wxWindow* w) { return IosPageName(lb, w) == download; });
      take([&](wxWindow* w) { return IosPageName(lb, w) == tideName; });
      if (files0) charts = {files0};
      else charts.clear();
      for (wxWindow* w : ordered) charts.push_back(w);
      if (groups) charts.push_back(groups);
      for (wxWindow* w : rest) charts.push_back(w);
    }
    add("Charts and Tides", "Kaarten en getijden", "square.stack.3d.up", 0x34c759, charts);
    if (!s_entries.empty() && !charts.empty() && s_entries.back().pages.front() == charts.front() &&
        page("Chart Files") == charts.front())
      s_entries.back().hub = true;
  }
  add("Screen", "Scherm", "display", 0x5856d6, {page("General Options")});
  add("Units", "Eenheden", "ruler", 0xff9500, {page("Units")});
  // One page (IosOwnShipAisForm) with a row to MMSI Properties; the three tabs when the
  // AIS groups have not moved.
  {
    wxWindow* ais = page("AIS Targets");
    const bool moved = ais && ais->GetName() == "ocpnios_ais_moved";
    add("Own Ship and AIS", "Eigen schip en AIS", "ferry", 0xff3b30,
        {page("Own ship"), moved ? nullptr : ais, page("MMSI Properties")});
    if (moved && !s_entries.empty() && s_entries.back().pages.front() == page("Own ship") &&
        s_entries.back().pages.size() > 1)
      s_entries.back().hub = true;
  }
  // The Route Manager's toolbar drawing (nav_list.cpp, "tool:<id>"), as in the toolbar.
  static const std::string routeTool = "tool:" + std::to_string(ID_ROUTEMANAGER);
  add("Routes and Marks", "Routes en markeringen", routeTool.c_str(), 0x30b0c7,
      {page("Routes/Points")});
  add("Connections", "Verbindingen", "antenna.radiowaves.left.and.right", 0xff9500,
      {nmea});
  add("Alerts and Sounds", "Meldingen en geluiden", "bell.badge", 0xff2d55, {page("Sounds")});
  add("Plugins", "Plugins", "puzzlepiece.extension", 0xaf52de, {page("Plugins")});
  add("About and Repair", "Over en herstel", "info.circle", 0x8e8e93, {about});
}

// A plugin switched on or off in Settings adds or removes its page (Chart Downloader,
// o-charts under Charts and Tides) while the dialog stays open: build the subjects again
// from the current pages. The subject being shown keeps its place by name. True when
// they were rebuilt.
static bool IosRefreshEntries(wxListbook* lb) {
  if (s_builtFrom.empty() || IosAllPages(lb) == s_builtFrom) return false;
  const wxString cur =
      s_entry >= 0 && s_entry < (int)s_entries.size() ? s_entries[s_entry].name : wxString();
  IosBuildEntries(lb, s_nmea, s_about);
  s_entry = -1;
  for (size_t i = 0; i < s_entries.size(); i++)
    if (!cur.empty() && s_entries[i].name == cur) s_entry = (int)i;
  return true;
}

// Show one page: select its category in the listbook and its tab.
static void IosSelectPage(wxListbook* lb, wxWindow* page) {
  int cat = -1, tab = -1;
  if (!IosWhere(lb, page, &cat, &tab)) return;
  // SetSelection, not ChangeSelection: OpenCPN fills some pages on the page-changed
  // event (the chart folder list of Chart Files stayed empty without it).
  if (lb->GetSelection() != cat) lb->SetSelection(cat);
  if (tab >= 0) {
    auto* nb = static_cast<wxNotebook*>(lb->GetPage(cat));
    if (nb->GetSelection() != tab) nb->SetSelection(tab);
  }
}

// The page shown: the tab of the category's notebook, or the category page.
static wxWindow* IosShownPage(wxListbook* lb) {
  wxWindow* cur = lb->GetCurrentPage();
  if (auto* nb = dynamic_cast<wxNotebook*>(cur))
    if (nb->GetPageCount() > 1 && nb->GetCurrentPage()) return nb->GetCurrentPage();
  return cur;
}

// Search: the names of the subjects and pages, and the texts on the pages (labels,
// switches, group headers), as the search field of the iOS Settings app.
static void IosCollectTexts(wxWindow* w, std::vector<wxString>& out) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    // Not what the iOS layer hides (Screen > General: the fonts and text sizes).
    if (!c->IsShown()) continue;
    wxString t;
    if (dynamic_cast<wxStaticText*>(c) || dynamic_cast<wxCheckBox*>(c) ||
        dynamic_cast<wxRadioButton*>(c) || dynamic_cast<wxStaticBox*>(c))
      t = c->GetName().StartsWith("ocpnios:") ? c->GetName().Mid(8) : c->GetLabel();
    t.Replace("\n", " ");
    t.Replace("&", "");
    t = t.Strip(wxString::both);
    if (t.EndsWith(":")) t.RemoveLast();
    if (t.length() >= 3 && t.length() <= 60) out.push_back(t);
    IosCollectTexts(c, out);
  }
}

static void IosFillTop(wxListbook* lb) {
  if (!s_topList) return;
  const wxString q = s_search ? s_search->GetValue().Strip(wxString::both).Lower() : wxString();
  s_topList->Clear();
  s_found.clear();
  std::vector<std::pair<std::string, unsigned>> syms;
  if (q.empty()) {
    for (const IosEntry& e : s_entries) {
      s_topList->Append(e.name);
      syms.push_back({e.symbol, e.color});
    }
  } else {
    std::set<std::pair<wxString, wxWindow*>> seen;
    for (const IosEntry& e : s_entries) {
      const bool subjectHit = e.name.Lower().Contains(q);
      for (wxWindow* pg : e.pages) {
        const wxString pname = IosPageName(lb, pg);
        // A subject's own page (a hub: Charts and Tides, Own Ship and AIS) is the subject.
        const bool own = e.pages.size() == 1 || (e.hub && pg == e.pages[0]);
        const wxString where = own ? e.name : e.name + wxString::FromUTF8(" › ") + pname;
        std::vector<wxString> texts;
        if (subjectHit || pname.Lower().Contains(q)) texts.push_back(pname);
        std::vector<wxString> all;
        IosCollectTexts(pg, all);
        for (const wxString& t : all)
          if (t.Lower().Contains(q)) texts.push_back(t);
        for (const wxString& t : texts) {
          if (!seen.insert({t, pg}).second) continue;
          s_found.push_back({t, pg});
          // Two lines (nav_list.cpp): the setting, under it in grey where it is.
          s_topList->Append(t == pname ? where : t + "\t" + where);
          syms.push_back({e.symbol, e.color});
        }
      }
    }
  }
  if (auto* v = dynamic_cast<QAbstractItemView*>(s_topList->GetHandle()))
    ocpnios_SetNavSymbols(v, syms);
}

// A search result on a long page (Chart Display and Screen are one page each): the page
// opens with the setting near the top, not at the top of the page.
static void IosScrollTo(wxWindow* page, const wxString& text) {
  wxWeakRef<wxWindow> pr(page);
  // After the page has been laid out for the sheet (IosGoLevel fits it a moment later).
  QTimer::singleShot(250, [pr, text]() {
    auto* sw = dynamic_cast<wxScrolledWindow*>(pr.get());
    if (!sw) return;
    wxWindow* hit = nullptr;
    std::function<void(wxWindow*)> find = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (hit) return;
        if (c->IsTopLevel() || !c->IsShown()) continue;
        if (dynamic_cast<wxStaticText*>(c) || dynamic_cast<wxCheckBox*>(c) ||
            dynamic_cast<wxRadioButton*>(c) || dynamic_cast<wxStaticBox*>(c)) {
          wxString t = c->GetName().StartsWith("ocpnios:") ? c->GetName().Mid(8) : c->GetLabel();
          t.Replace("\n", " ");
          t.Replace("&", "");
          t = t.Strip(wxString::both);
          if (t.EndsWith(":")) t.RemoveLast();
          if (t == text) hit = c;
        }
        find(c);
      }
    };
    find(sw);
    if (!hit || !hit->GetHandle() || !sw->GetHandle()) return;
    // Where it is in the whole page: its place in the viewport plus what is scrolled.
    QWidget* q = hit->GetHandle();
    QWidget* vp = q->parentWidget();
    while (vp && vp->parentWidget() && !qobject_cast<QAbstractScrollArea*>(vp->parentWidget()))
      vp = vp->parentWidget();
    if (!vp) return;
    const int yInView = q->mapTo(vp, QPoint(0, 0)).y();
    int ux = 0, uy = 0, vx = 0, vy = 0;
    sw->GetScrollPixelsPerUnit(&ux, &uy);
    sw->GetViewStart(&vx, &vy);
    if (uy <= 0) return;
    const int y = vy * uy + yInView - 60;  // a little of what is above it stays in view
    sw->Scroll(-1, std::max(0, y / uy));
  });
}

wxNotebook* options::IosCurrentNotebook() {
  auto* nb = dynamic_cast<wxNotebook*>(m_pListbook->GetCurrentPage());
  return (nb && nb->GetPageCount() > 1) ? nb : nullptr;
}

// The settings that the iOS layer keeps itself, shown with their current value when a
// page opens, from the list or from a search result.
bool ocpnios_ChartOutlines();              // chart_bar_ios.cpp
int ocpnios_ChartBarTextMode();             // chart_bar_ios.cpp
void ocpnios_SetChartBarTextMode(int mode);  // chart_bar_ios.cpp
void ocpnios_SetChartOutlines(bool show);  // chart_bar_ios.cpp

static void IosSyncValues(options* o) {
  ocpnios_PluginRowsRefresh();  // Plugins: the list in its new order
  ocpnios_ChartDldrReset();     // Download Charts: the catalogues
  ocpnios_RefreshToolbarPage(o->m_pListbook->GetCurrentPage());
  // "Show chart bar" is the user's choice; g_bShowChartBar itself is off while there is
  // only one chart here (chart_bar_ios.cpp).
  // Auto-hide of the toolbar is one setting, shown here and in Options > Toolbar
  // (toolbar_ios.cpp): show the current value, not the one from when Options was built,
  // otherwise Done wrote the old value back.
  if (o->pToolbarAutoHideCB) {
    o->pToolbarAutoHideCB->SetValue(g_bAutoHideToolbar);
    ocpnios_SetAutoHideCheckbox(o->pToolbarAutoHideCB);
  }
  // Same for the compass box (map_controls_ios.cpp keeps g_bShowCompassWin off).
  if (o->pShowCompassWin && ocpnios_CompassWanted() >= 0) {
    o->pShowCompassWin->SetValue(ocpnios_CompassWanted() == 1);
    if (!o->pShowCompassWin->GetClientData()) {
      o->pShowCompassWin->SetClientData(o->pShowCompassWin);
      o->pShowCompassWin->Bind(wxEVT_CHECKBOX, [](wxCommandEvent& e) {
        e.Skip();
        ocpnios_SetCompassWanted(e.IsChecked());
      });
      // Done or Apply: options.cpp copies this box into g_bShowCompassWin, and until the
      // frame switches it off again (frame_ios.cpp, IosRescaleCanvases) the chart drew
      // OpenCPN's own compass rose and satellite box: a flash of the old box when leaving
      // Settings (Xander, iPhone 17 Pro Max, 28 Nov 2026). The wish is stored already
      // (above); for OpenCPN the box is off. A bound handler runs before the dialog's own
      // event table. The box shows the wish again when Settings open (this function).
      wxWeakRef<wxCheckBox> wbox(o->pShowCompassWin);
      o->Bind(wxEVT_BUTTON, [wbox](wxCommandEvent& e) {
        if (wbox && (e.GetId() == xID_OK || e.GetId() == ID_APPLY)) wbox->SetValue(false);
        e.Skip();
      });
    }
  }
  // Chart outlines: the setting of the chart canvas (chart_bar_ios.cpp), at once.
  if (o->pCDOOutlines) {
    o->pCDOOutlines->SetValue(ocpnios_ChartOutlines());
    if (!o->pCDOOutlines->GetClientData()) {
      o->pCDOOutlines->SetClientData(o->pCDOOutlines);
      o->pCDOOutlines->Bind(wxEVT_CHECKBOX, [](wxCommandEvent& e) {
        e.Skip();
        ocpnios_SetChartOutlines(e.IsChecked());
      });
    }
  }
  if (o->pShowChartBar && ocpnios_ChartBarWanted() >= 0) {
    o->pShowChartBar->SetValue(ocpnios_ChartBarWanted() == 1);
    // A change is the user's choice right away: while the bar is off because there is
    // one chart, switching it off would otherwise not register.
    if (!o->pShowChartBar->GetClientData()) {
      o->pShowChartBar->SetClientData(o->pShowChartBar);
      o->pShowChartBar->Bind(wxEVT_CHECKBOX, [](wxCommandEvent& e) {
        e.Skip();
        ocpnios_ChartBarSetWanted(e.IsChecked());
      });
    }
  }
}

void options::IosOpenCategory() {
  IosSyncValues(this);
  // A subject of the top level (ronde 9): its one page, or the list of its pages.
  if (s_entry >= 0) IosRefreshEntries(m_pListbook);
  if (s_entry >= 0 && s_entry < (int)s_entries.size()) {
    const IosEntry& e = s_entries[s_entry];
    if (e.pages.size() == 1 || e.hub) {
      IosSelectPage(m_pListbook, e.pages[0]);
      // From the list a page opens at its top (it kept where a search result had
      // scrolled it to: Screen opened at its last card).
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(e.pages[0])) sw->Scroll(0, 0);
      ocpnios_RefreshToolbarPage(m_pListbook->GetCurrentPage());
      IosGoLevel(2);
      return;
    }
    m_iosSubList->Clear();
    s_subPages = e.pages;
    for (wxWindow* pg : s_subPages) m_iosSubList->Append(IosPageName(m_pListbook, pg));
    IosGoLevel(1);
    return;
  }
  wxNotebook* nb = IosCurrentNotebook();
  if (!nb) {
    IosGoLevel(2);
    return;
  }
  m_iosSubList->Clear();
  s_iosSubPages.clear();
  for (size_t i = 0; i < nb->GetPageCount(); i++) {
    // Templates (display configurations) are hidden on iOS (Xander, 27 Nov 2026).
    if (m_DisplayConfigsPage && nb->GetPage(i) == m_DisplayConfigsPage) continue;
    // A translation with a leading space was misaligned in the list.
    wxString name = wxString(nb->GetPageText(i)).Strip(wxString::both);
    name.Replace("&&", "&");
    m_iosSubList->Append(name);
    s_iosSubPages.push_back((int)i);
  }
  IosGoLevel(1);
}

void options::IosOpenSubPage(int row) {
  if (s_entry >= 0) {
    if (row >= 0 && row < (int)s_subPages.size()) IosSelectPage(m_pListbook, s_subPages[row]);
    ocpnios_RefreshToolbarPage(m_pListbook->GetCurrentPage());
    IosGoLevel(2);
    return;
  }
  wxNotebook* nb = IosCurrentNotebook();
  const int idx = row >= 0 && row < (int)s_iosSubPages.size() ? s_iosSubPages[row] : -1;
  if (nb && idx >= 0 && idx < (int)nb->GetPageCount()) nb->SetSelection(idx);
  IosGoLevel(2);
}

// A row of the top level: a subject (or a search result).
void ocpnios_OpenTopRow(options* o, int row);

void options::IosBack() {
  if (ocpnios_PluginDetailBack()) return;  // from a plugin's page to the list
  if (ocpnios_ChartDldrBack()) return;     // from a catalogue's charts to the catalogues
  if (s_entry >= 0) {
    const IosEntry& e = s_entries[s_entry];
    if (e.hub && m_iosLevel == 2) {
      if (IosShownPage(m_pListbook) != e.pages[0]) {
        IosSelectPage(m_pListbook, e.pages[0]);  // back to the subject's own page
        IosGoLevel(2);
      } else {
        IosGoLevel(0);
      }
      return;
    }
    if (m_iosLevel == 2 && s_entries[s_entry].pages.size() > 1)
      IosGoLevel(1);
    else
      IosGoLevel(0);
    return;
  }
  if (m_iosLevel == 2 && IosCurrentNotebook())
    IosGoLevel(1);
  else
    IosGoLevel(0);
}

void ocpnios_ConnEditBarToHeader(wxWindow* host, wxSizer* head, bool editing);  // connections_ios.cpp

// Hide the whole header row (Back/Cancel/Apply/Done) and the large title while a
// connection is being edited; the edit panel has its own titled Cancel/Done bar.
void options::ShowOKButtons(bool _show) {
  m_OK_Cancel_Apply_buttons->Show(_show);
  if (m_iosBackButton) m_iosBackButton->Show(_show && m_iosLevel > 0);
  // No Cancel and no Apply: changes count at once (IosDirectApply).
  if (m_CancelButton) m_CancelButton->Hide();
  if (m_OKButton) m_OKButton->Show(_show);
  if (m_ApplyButton) m_ApplyButton->Hide();
  if (m_iosTitle) m_iosTitle->Show(_show && m_iosLevel == 0);
  ocpnios_ConnEditBarToHeader(this, m_iosHead, !_show);  // OCI-110
  Layout();
}

// iOS 26 (Xander, 28 Nov 2026): on the main Settings page the title is large under the
// buttons; on every page below it the title is small and centred in the bar, between the
// back button and Done, shortened with "..." when it does not fit between them.
namespace {
class IosBarTitle : public QObject {
 public:
  IosBarTitle(QWidget* back, QWidget* done) : QObject(back), m_back(back), m_done(done) {
    m_label = new QLabel(back->parentWidget());
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_label->hide();
    for (QWidget* w : {back, done, back->parentWidget()}) w->installEventFilter(this);
  }
  void Set(const QString& text, const QString& colour) {
    m_text = text;
    QFont f = m_label->font();
    f.setPixelSize(ocpnios_TextPx(17));
    f.setWeight(QFont::DemiBold);
    m_label->setFont(f);
    m_label->setStyleSheet(QString("QLabel { color: %1; background: transparent; }").arg(colour));
    Place();
  }
  void Recolour(const QString& colour) { Set(m_text, colour); }
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize || ev->type() == QEvent::Move ||
        ev->type() == QEvent::Show || ev->type() == QEvent::Hide)
      QTimer::singleShot(0, this, [this]() { Place(); });
    return false;
  }

 private:
  void Place() {
    QWidget* host = m_label->parentWidget();
    const bool show = !m_text.isEmpty() && m_back->isVisible() && host;
    if (!show) {
      m_label->hide();
      return;
    }
    // As much room as the wider of the two buttons leaves on both sides, so the title
    // stays centred on the sheet.
    // The back button is a circle at its left; the rest of its width is room to tap
    // (glass_nav.cpp): the title may use that room.
    const QRect b(m_back->mapTo(host, QPoint(0, 0)),
                  QSize(std::min(m_back->width(), m_back->height()), m_back->height()));
    const QRect d(m_done->mapTo(host, QPoint(0, 0)), m_done->size());
    const int w = host->width();
    const QFontMetrics fm(m_label->font());
    const int side = std::max(b.right() + 1, m_done->isVisible() ? w - d.left() : 0) + 8;
    int left = side, room = std::max(0, w - 2 * side);
    if (fm.horizontalAdvance(m_text) > room) {
      // Too long to centre on the sheet: between the two buttons, as iOS does, and
      // only shortened when it does not fit there either.
      left = b.right() + 1 + 8;
      const int right = (m_done->isVisible() ? d.left() : w) - 8;
      room = std::max(0, right - left);
    }
    m_label->setText(fm.elidedText(m_text, Qt::ElideRight, room));
    m_label->setGeometry(left, b.top(), room, b.height());
    m_label->show();
    m_label->raise();
  }
  QWidget *m_back, *m_done;
  QLabel* m_label;
  QString m_text;
};
IosBarTitle* s_barTitle = nullptr;
}  // namespace

static QString IosTitleColour();
// A page that sets its own title (Settings > Plugins > one plugin, plugin_rows_ios.cpp).
void ocpnios_SetSettingsTitle(const wxString& t) {
  if (s_barTitle) s_barTitle->Set(QString::fromUtf8(t.utf8_str().data()), IosTitleColour());
}
void ocpnios_RefitSettingsPage(wxWindow* page) {
  if (g_options && page) g_options->IosFitPage(page);
}

// The sheet's height again after a page changed its own height later (Download Charts:
// the plugin builds the chart rows after the page was shown; on iPad the sheet follows its
// content and stayed three rows high). Once per turn of the event loop.
// Only the sheet's height is measured again, the page is not laid out again: a new
// layout made the plugin set its own list heights again, and the two asked each other
// for a new fit without end.
static bool s_sheetRefitPending = false;
static void IosWantHeight(wxWindow* dlg, wxListbook* lb, int level, wxListBox* sub,
                          wxWindow* pg, wxWindow* nmea);
void ocpnios_SettingsSheetRefit() {
  if (!g_options || s_sheetRefitPending) return;
  s_sheetRefitPending = true;
  g_options->CallAfter([]() {
    s_sheetRefitPending = false;
    options* o = g_options;
    if (!o || !o->IsShown() || !o->m_pListbook || o->m_iosLevel != 2) return;
    wxWindow* pg = o->m_pListbook->GetCurrentPage();
    if (auto* nb = dynamic_cast<wxNotebook*>(pg))
      if (nb->GetCurrentPage()) pg = nb->GetCurrentPage();
    if (!pg) return;
    pg->Layout();
    // The page's scroll range too: a plugin page that grew (Download Charts with many
    // catalogues at a large text size) was cut off at the sheet's largest height and could
    // not be scrolled, on the list or beside it (29 Nov 2026).
    for (wxWindow* w = pg; w && w != o; w = w->GetParent())
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(w)) {
        sw->FitInside();
        break;
      }
    // Not for Connections (it fills the sheet itself; IosWantHeight's nmea argument):
    // only plugin pages ask for this.
    IosWantHeight(o, o->m_pListbook, o->m_iosLevel, o->m_iosSubList, pg, nullptr);
  });
}

// White also at night: the night filter makes it red as the rows (a red of its own was
// filtered again and the title stood almost black, build 13).
static QString IosTitleColour() {
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  return !dark ? "#000000" : "#ffffff";
}

void options::IosGoLevel(int level) {
  m_iosLevel = level;
  m_iosListMode = (level == 0);
  const int cat = m_pListbook->GetSelection();
  const wxString catName = cat >= 0 ? m_pListbook->GetPageText(cat) : wxString();
  wxNotebook* nb = IosCurrentNotebook();
  if (level == 0) {
    s_entry = -1;
    // Back at the top after switching a plugin: its subject list from the current pages.
    if (IosRefreshEntries(m_pListbook)) IosFillTop(m_pListbook);
  }
  wxString back = ocpnios_SettingsWord();
  wxString title = ocpnios_SettingsWord();
  if (s_entry >= 0 && s_entry < (int)s_entries.size() && level > 0) {
    const IosEntry& e = s_entries[s_entry];
    title = e.name;
    if (level == 2 && e.pages.size() > 1 &&
        !(e.hub && IosShownPage(m_pListbook) == e.pages[0])) {
      back = e.name;
      title = IosPageName(m_pListbook, m_pListbook->GetCurrentPage());
      if (wxNotebook* cur = IosCurrentNotebook())
        if (cur->GetCurrentPage()) title = IosPageName(m_pListbook, cur->GetCurrentPage());
      if (m_iosBackButton) {
        const QFontMetrics fm(m_iosBackButton->GetHandle()->font());
        const wxString label = wxString::FromUTF8("\u2039 ") + back;
        if (fm.horizontalAdvance(QString::fromUtf8(label.utf8_str().data())) + 32 >
            GetClientSize().x / 2)
          back = _("Back");
      }
    }
  } else if (level == 1) {
    title = catName;
  } else if (level == 2) {
    if (nb) {
      // Long (translated) names made the button two lines high; then just "Back",
      // as iOS does. Measured against the room the header leaves (half the
      // window width, the right half holds Apply and Done) instead of a fixed 16
      // characters: on iPad and for names that fit on iPhone the button now names the
      // previous page (HIG review 26 Nov 2026, item 9; "< Back" and "< Options"
      // alternated).
      back = catName;
      back.Replace("\n", " ");
      if (m_iosBackButton) {
        const QFontMetrics fm(m_iosBackButton->GetHandle()->font());
        const int room = GetClientSize().x / 2;
        const wxString label = wxString::FromUTF8("\u2039 ") + back;
        if (fm.horizontalAdvance(QString::fromUtf8(label.utf8_str().data())) + 32 > room)
          back = _("Back");
      } else if (catName.length() > 16) {
        back = _("Back");
      }
      const int sp = nb->GetSelection();
      title = sp >= 0 ? wxString(nb->GetPageText(sp)).Strip(wxString::both) : catName;
      title.Replace("&&", "&");
    } else {
      title = catName;
    }
  }
  // Category names may contain a hard line break for the list; as a title, use
  // one line.
  title.Replace("\n", " ");
  back.Replace("\n", " ");
  if (m_iosBackButton) {
    m_iosBackButton->SetLabel(wxString::FromUTF8("\u2039 ") + back);
    // Recompute the minimum width from the new text; otherwise the width of the
    // previous label stayed and the new one was clipped.
    if (QWidget* q = m_iosBackButton->GetHandle()) {
      q->adjustSize();
      m_iosBackButton->InvalidateBestSize();
      m_iosBackButton->SetMinSize(wxSize(std::max(64, q->sizeHint().width()),
                                         std::max(44, q->sizeHint().height())));
    }
    m_iosBackButton->Show(level > 0);
  }
  if (wxWindow* revert = wxWindow::FindWindowByName("ocpnios_revert", this))
    revert->Show(level == 0);
  // As the iOS Settings app: no Cancel and no Apply, a change counts at once
  // (IosDirectApply below); Done closes. Xander 26 nov 2026 asked whether
  // Cancel/Apply/Done "wel iOS" is; Apply does not exist on iOS.
  if (m_CancelButton) m_CancelButton->Hide();
  if (m_ApplyButton) m_ApplyButton->Hide();
  if (!s_barTitle && m_iosBackButton && m_OKButton && m_iosBackButton->GetHandle() &&
      m_OKButton->GetHandle() && m_iosBackButton->GetHandle()->parentWidget()) {
    s_barTitle = new IosBarTitle(m_iosBackButton->GetHandle(), m_OKButton->GetHandle());
    m_iosBackButton->Bind(wxEVT_DESTROY, [](wxWindowDestroyEvent& e) {
      e.Skip();
      s_barTitle = nullptr;  // owned by the back button's widget
    });
  }
  if (s_barTitle) s_barTitle->Set(level > 0 ? QString::fromUtf8(title.utf8_str().data()) : QString(),
                                  IosTitleColour());
  if (m_iosTitle) m_iosTitle->Show(level == 0);
  if (m_iosTitle) {
    m_iosTitle->SetLabel(title);
    // A long title with large text on a phone ran off the sheet: it wraps.
    // Measured in Qt's font: wx measured it narrower, and "Getijhoogten en -stromen" ran
    // off the sheet at night.
    const int room = GetClientSize().x - 6 * 8;
    if (QWidget* tq = m_iosTitle->GetHandle(); tq && room > 100) {
      const QFontMetrics fm(tq->font());
      const QString t = QString::fromUtf8(title.utf8_str().data());
      if (fm.horizontalAdvance(t) > room)
        for (int i = t.size() - 1; i > 0; i--)
          if (t[i] == ' ' && fm.horizontalAdvance(t.left(i)) <= room) {
            m_iosTitle->SetLabel(wxString::FromUTF8((t.left(i) + "\n" + t.mid(i + 1)).toUtf8().constData()));
            break;
          }
    }
    m_iosTitle->InvalidateBestSize();
  }
  // Hide the notebook tab bar: selection goes through the list.
  if (nb) {
    if (auto* tw = qobject_cast<QTabWidget*>(nb->GetHandle()))
      tw->tabBar()->setVisible(false);
  }
  if (m_iosSubList) m_iosSubList->SetSelection(wxNOT_FOUND);
  Layout();
  IosApplyLayout();
}

bool ocpnios_AppIsWindowed();  // app/ios/app_window.mm

// Settings in a single iOS style: categories as a grouped list with iOS symbols in
// coloured squares (app/ios/nav_list.cpp), static boxes on the pages as iOS sections
// (white rounded card, grey header above), no borders around pages and tabs.
void ocpnios_SetNavSymbols(QAbstractItemView* view,
                           const std::vector<std::pair<std::string, unsigned>>& syms);

QString ocpnios_DarkSwitchStyle();  // app/ios/fit_width.cpp
QString ocpnios_ButtonStyle(bool dark);  // app/ios/fit_width.cpp
QString ocpnios_SheetStyle(bool dark);   // app/ios/fit_width.cpp

// Sets the top margin of a one-button card (the space for its heading, above the
// white card) so that there is as much card above the button as below it.
class IosCardCentre : public QObject {
 public:
  IosCardCentre(QWidget* button, QWidget* box) : QObject(button), m_box(box) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Move && ev->type() != QEvent::Resize &&
        ev->type() != QEvent::Show)
      return false;
    auto* b = qobject_cast<QWidget*>(obj);
    if (!b || !m_box) return false;
    const QRect box = m_box->geometry(), g = b->geometry();
    const int below = box.y() + box.height() - (g.y() + g.height());
    const int top = std::max(0, g.y() - box.y() - below);
    if (top != m_top && below >= 0 && g.y() >= box.y()) {
      m_top = top;
      QString ss = m_box->styleSheet();
      const int cut = ss.indexOf("/*ocpnios-centre*/");
      if (cut >= 0) ss.truncate(cut);
      m_box->setStyleSheet(ss + "/*ocpnios-centre*/QGroupBox { margin-top: " +
                           QString::number(top) + "px; }");
    }
    return false;
  }

 private:
  QPointer<QWidget> m_box;
  int m_top = -1;
};

// A button label wider than its button on two lines, broken between words (with large
// text "Kaartdatabase opnieuw opbouwen" was wider than the screen).
class IosButtonWrap : public QObject {
 public:
  IosButtonWrap(QWidget* button, const wxString& label)
      : QObject(button), m_full(QString::fromUtf8(label.utf8_str().data())) {
    if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(button))
      m_baseH = w->GetBestSize().y;  // one line, as built
    button->installEventFilter(this);
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Resize && ev->type() != QEvent::Show) return false;
    auto* pb = qobject_cast<QPushButton*>(obj);
    if (!pb || pb->width() < 100) return false;
    const QFontMetrics fm(pb->font());
    const int avail = pb->width() - 40;
    QString text = m_full;
    if (fm.horizontalAdvance(m_full) > avail)
      for (int i = m_full.size() - 1; i > 0; i--)
        if (m_full[i] == ' ' && fm.horizontalAdvance(m_full.left(i)) <= avail) {
          text = m_full.left(i) + "\n" + m_full.mid(i + 1);
          break;
        }
    if (pb->text() != text) pb->setText(text);
    // The height for the lines it has now, also when the text did not change (the
    // repair button kept a two-line height from the first layout, iPad).
    if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(pb)) {
      const int h = std::max(44, m_baseH + static_cast<int>(text.count('\n')) * fm.lineSpacing());
      if (w->GetMinSize().y != h) {
        w->SetMinSize(wxSize(w->GetMinSize().x, h));
        if (wxWindow* p = w->GetParent())
          p->CallAfter([p] {
            p->Layout();
            if (auto* sw = dynamic_cast<wxScrolledWindow*>(p)) sw->FitInside();
          });
      }
    }
    return false;
  }

 private:
  QString m_full;
  int m_baseH = 0;
};

QString ocpnios_AppVersionLine();  // app_version.mm
QString ocpnios_PortLine();
void ocpnios_CopyText(const QString& text);

// The version lines: the second small and grey; a tap on either copies both and says so
// for a moment ("Copied").
void IosVersionCopy(wxStaticText* ver, wxStaticText* port) {
  QWidget* qv = ver ? ver->GetHandle() : nullptr;
  QWidget* qp = port ? port->GetHandle() : nullptr;
  if (!qv || !qp) return;
  qp->setStyleSheet(QString("color: %1; font-size: 13px;").arg(ocpnios_SecondaryText()));
  // Its grey again with each switch of the look (fit_width.cpp, ocpnios_SheetLook).
  qp->setProperty("ocpnios_secondary_px", 13);
  port->InvalidateBestSize();
  struct Tap : QObject {
    wxWeakRef<wxStaticText> v, p;
    Tap(QObject* parent, wxStaticText* vv, wxStaticText* pp) : QObject(parent), v(vv), p(pp) {}
    bool eventFilter(QObject*, QEvent* e) override {
      if (e->type() != QEvent::MouseButtonRelease || !v || !p) return false;
      const QString text = QString::fromUtf8(v->GetLabel().utf8_str().data()) + "\n" +
                           QString::fromUtf8(p->GetLabel().utf8_str().data());
      ocpnios_CopyText(text);
      const wxString before = p->GetLabel();
      p->SetLabel(IosText("Copied", "Gekopieerd"));
      wxWeakRef<wxStaticText> pr = p;
      QTimer::singleShot(1500, [pr, before]() {
        if (pr) pr->SetLabel(before);
      });
      return true;
    }
  };
  qv->installEventFilter(new Tap(qv, ver, port));
  qp->installEventFilter(new Tap(qp, ver, port));
}

static void IosChartDisplayForm(options* o);  // below
static void IosCrashCard(wxWindow* page, wxBoxSizer* col);
static wxWeakRef<wxCheckBox> s_crashAuto;
bool ocpnios_CrashAutoAvailable();  // crash_report.mm
bool ocpnios_CrashAuto();
void ocpnios_SetCrashAuto(bool on);
static void IosScreenForm(options* o);
static void IosMovedSettings(options* o, wxListbook* lb);
static void IosOwnShipAisForm(wxListbook* lb);

void options::IosApplyLook() {
  // Chart Display and Screen as one page each (Xander, 28 Nov 2026), built before the
  // subjects so the search finds their settings at once. The status display and the
  // toolbar are sections of Screen (status_panel.cpp, toolbar_ios.cpp).
  // The moved settings first: the forms hide what is left on their page.
  IosMovedSettings(this, m_pListbook);
  IosOwnShipAisForm(m_pListbook);
  IosChartDisplayForm(this);
  IosScreenForm(this);
  // iOS: "About and Repair" (ronde 9): About OpenCPN, and rebuilding the chart database
  // (moved here from Chart Files).
  wxWindow* aboutPage = nullptr;
  {
    const wxString title = IosText("About and Repair", "Over en herstel");
    for (size_t i = 0; i < m_pListbook->GetPageCount(); i++)
      if (m_pListbook->GetPageText(i) == title) aboutPage = m_pListbook->GetPage(i);
    if (!aboutPage) {
      const size_t p = CreatePanel(title);
      wxScrolledWindow* pg = AddPage(p, title);
      aboutPage = m_pListbook->GetPage(p);
      auto* col = new wxBoxSizer(wxVERTICAL);
      auto* info = new wxStaticBoxSizer(wxVERTICAL, pg, "");
      // Children of the page, as the controls of the other cards (inside the box they
      // got other margins: narrower cards, the header against the card above).
      // The version as TestFlight shows it, and below it in small grey the commit of the
      // port and the OpenCPN version; a tap copies it, for a bug report (Xander, 28 Nov).
      {
        auto* ver = new wxStaticText(pg, wxID_ANY,
                                     IosText("Version", "Versie") + "  " +
                                         wxString::FromUTF8(ocpnios_AppVersionLine().toUtf8().constData()));
        auto* port = new wxStaticText(pg, wxID_ANY,
                                      wxString::FromUTF8(ocpnios_PortLine().toUtf8().constData()));
        auto* verBox = new wxStaticBoxSizer(wxVERTICAL, pg, "");
        // One row (no line between the two), tall enough for the round card corners.
        auto* lines = new wxBoxSizer(wxVERTICAL);
        if (ver->GetHandle()) ver->GetHandle()->setProperty("ocpnios_onerow", true);
        // Two lines of one row, not two 44 pt rows (IosRowHeights; the card stood twice as
        // high as its text, build 13).
        for (wxWindow* w : {(wxWindow*)ver, (wxWindow*)port})
          if (w->GetHandle()) w->GetHandle()->setProperty("ocpnios_keepheight", true);
        lines->Add(ver, 0, wxBOTTOM, 2);
        lines->Add(port, 0);
        verBox->Add(lines, 0, wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 10);
        verBox->GetStaticBox()->Lower();
        // No heading line at the top of the card (it stood twice as high as its text).
        // No side margins of its own: the layout code gives this page the margins of the
        // cards of the other pages (measured: 20 pt on an iPhone).
        IosNoHeadingLine(verBox);
        col->Add(verBox, 0, wxEXPAND | wxTOP, 16);
        IosVersionCopy(ver, port);
      }
      auto* about = new wxButton(pg, wxID_ANY, _("About OpenCPN"));
      info->Add(about, 0, wxEXPAND | wxALL, 4);
      info->GetStaticBox()->Lower();
      col->Add(info, 0, wxEXPAND | wxTOP, 16);
      auto* repair = new wxStaticBoxSizer(wxVERTICAL, pg, IosText("Repair", "Herstel"));
      auto* rebuild = new wxButton(pg, wxID_ANY, _("Rebuild Chart Database"));
      repair->Add(rebuild, 0, wxEXPAND | wxALL, 4);
      repair->GetStaticBox()->Lower();
      col->Add(repair, 0, wxEXPAND | wxTOP, 16);
      if (ocpnios_CrashAutoAvailable()) IosCrashCard(pg, col);
      // The text in the middle of its card, as in an iOS cell: wx keeps a heading line
      // free at the top of the box (also without a heading), the style sheet a fixed
      // 30 pt; the card starts as far above the button as it ends below it.
      for (auto pr : {std::make_pair(info->GetStaticBox(), (wxWindow*)about),
                      std::make_pair(repair->GetStaticBox(), (wxWindow*)rebuild)})
        if (pr.first->GetHandle() && pr.second->GetHandle())
          pr.second->GetHandle()->installEventFilter(
              new IosCardCentre(pr.second->GetHandle(), pr.first->GetHandle()));
      pg->SetSizer(col);
      // The card's width, not the text's: with large text the cards ran past the
      // others and "Kaartdatabase opnieuw opbouwen" was cut off at the right.
      for (wxButton* b : {about, rebuild}) {
        b->SetMinSize(wxSize(80, -1));
        if (QWidget* q = b->GetHandle()) {
          q->setMinimumWidth(0);
          q->setProperty("ocpnios_origmin", 80);
          new IosButtonWrap(q, b->GetLabel());
        }
      }
      about->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        // Settings closes first (Done), then OpenCPN's own About window opens.
        wxCommandEvent done(wxEVT_BUTTON, m_OKButton->GetId());
        done.SetEventObject(m_OKButton);
        m_OKButton->GetEventHandler()->ProcessEvent(done);
        wxTheApp->CallAfter([]() {
          if (!gFrame) return;
          wxCommandEvent ev(wxEVT_MENU, wxID_ABOUT);
          gFrame->GetEventHandler()->ProcessEvent(ev);
        });
      });
      rebuild->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (!pRebuildChartDatabase) return;
        wxCommandEvent ev(wxEVT_BUTTON, pRebuildChartDatabase->GetId());
        ev.SetEventObject(pRebuildChartDatabase);
        pRebuildChartDatabase->GetEventHandler()->ProcessEvent(ev);
      });
    }
  }
  {
    if (s_entries.empty()) IosBuildEntries(m_pListbook, m_pNMEAForm, aboutPage);
    IosFillTop(m_pListbook);
  }
  if (auto* tv = dynamic_cast<QAbstractItemView*>(m_pListbook->GetListView()->GetHandle())) {
    std::vector<std::pair<std::string, unsigned>> syms(m_pListbook->GetPageCount(),
                                                       {"gearshape", 0x8e8e93});
    auto set = [&](int page, const char* name, unsigned color) {
      if (page >= 0 && page < (int)syms.size()) syms[page] = {name, color};
    };
    set(m_pageDisplay, "display", 0x007aff);
    set(m_pageCharts, "map", 0x34c759);
    set(m_pageConnections, "antenna.radiowaves.left.and.right", 0xff9500);
    set(m_pageShips, "ferry", 0xff3b30);
    set(m_pageUI, "slider.horizontal.3", 0x8e8e93);
    set(m_pagePlugins, "puzzlepiece.extension", 0xaf52de);
    ocpnios_SetNavSymbols(tv, syms);
  }
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  // Behind the list, the dialog background (otherwise stayed light in dark mode).
  {
    // Header colour: light (#f2f2f7), or black in dark mode. The wx colour of the
    // dialog stayed light.
    const bool darkBg = QCoreApplication::instance() &&
                        QCoreApplication::instance()->property("ocpnios_dark").toBool();
    // No rounded corners: the card rule below (QListView, border-radius) reached this
    // list too, and its corners showed the light dialog colour in dark mode.
    const QString ls = QString("QAbstractItemView { background: %1; border: none;"
                               " border-radius: 0px; padding-top: 12px; }")
                           .arg(darkBg ? "#000000" : "#f2f2f7");
    if (s_top) s_top->SetBackgroundColour(darkBg ? wxColour(0, 0, 0) : wxColour(0xf2, 0xf2, 0xf7));
    for (wxWindow* w : {static_cast<wxWindow*>(m_pListbook->GetListView()),
                        static_cast<wxWindow*>(m_iosSubList), static_cast<wxWindow*>(s_topList)})
      if (w && w->GetHandle()) w->GetHandle()->setStyleSheet(ls);
  }
  const QString card = dark ? "#1c1c1e" : "#ffffff";
  const QString head = dark ? "#8d8d93" : "#6d6d72";
  // The large title in the text colour of the look; switched from dark to light while
  // Options was open it stayed white on the light background.
  if (m_iosTitle && m_iosTitle->GetHandle())
    m_iosTitle->GetHandle()->setStyleSheet(
        QString("QLabel { color: %1; background: transparent; }")
            .arg(!dark ? "#000000" : "#ffffff"));
  if (s_barTitle) s_barTitle->Recolour(IosTitleColour());  // the bar title too
  if (QWidget* q = GetHandle()) {
    QString ss = q->styleSheet();
    // The style all sheets have (ocpnios_SheetLook) comes after this one and stays: it was
    // cut off here until the next change of day and night, and then came back (OCI-165).
    const bool sheet = ss.contains("/*ocpnios-sheetlook*/");
    const int cut = ss.indexOf("/*ocpnios-look*/");
    if (cut >= 0) ss.truncate(cut);
    ss += QString(
              "/*ocpnios-look*/"
              "QGroupBox { background-color: %1; border: none; border-radius: 24px;"
              "  margin-top: " + QString::number(std::max(30, ocpnios_TextPx(17) + 13)) + "px; padding: 10px 6px 6px 6px; }"
              "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;"
              // Header aligned with the headers above the other cards (fit_width.cpp
              // puts the box 16 pt from the edge; header there 28 pt).
              "  left: 6px; top: 4px; color: %2; }"
              "QTabWidget::pane { border: none; }"
              "QScrollArea { border: none; }"
              // Buttons as in the other sheets (fit_width.cpp, ocpnios_SheetLook):
              // glass with the text in the label colour (no blue). Header buttons are
              // left alone.
              "QPushButton { background-color: BTNFILL; color: BTNTEXT; border: none;"
              "  border-radius: 20px; padding: 10px 16px; }"
              "QPushButton:pressed { background-color: BTNPRESSED; }"
              "QPushButton:disabled { color: %2; }"
              "QPushButton[ocpnios_nav=\"true\"] { border: none; background: transparent;"
              "  color: BTNTEXT; font-size: 18px; padding: 12px 14px; }"
              "QPushButton[ocpnios_nav=\"true\"]:pressed { color: %2; }"
              // Lists and text boxes as cards, without the desktop border.
              "QTreeView, QListView, QTableView, QTextEdit { background: %1;"
              "  border: none; border-radius: 24px; }"
              "QHeaderView::section { background: %1; color: %2; border: none;"
              "  border-bottom: 1px solid %3; padding: 6px 8px; }")
              .arg(card, head, dark ? "#2c2c2e" : "#d1d1d6",
                   dark ? "#2c2c2e" : "#e3e3e8", dark ? "#636366" : "#ffffff");
    // Dark mode: muted red accent colour (as fit_width.cpp, ocpnios_SheetStyle).
    if (dark) {
      ss.replace("#007aff", ocpnios_Accent());
      if (ocpnios_UiNight()) ss.replace("#66aaff", "#e08080");
      ss += ocpnios_DarkSwitchStyle();  // app/ios/fit_width.cpp
    }
    ss.replace("BTNFILL", ocpnios_ButtonFill());
    ss.replace("BTNPRESSED", ocpnios_ButtonPressed());
    ss.replace("BTNTEXT", ocpnios_ButtonText());
    ss += ocpnios_ButtonStyle(dark);  // app/ios/fit_width.cpp
    if (sheet) ss += ocpnios_SheetStyle(dark);
    q->setStyleSheet(ss);
  }
}

void ocpnios_RefitSheet(QWidget* w);  // window_fit.cpp
static void IosWantHeight(wxWindow* dlg, wxListbook* lb, int level, wxListBox* sub,
                          wxWindow* pg, wxWindow* nmea);
void ocpnios_SheetLook(wxWindow* root);  // app/ios/fit_width.cpp

void options::IosApplyLayout() {
  if (!m_pListbook) return;
  if (s_crashAuto) s_crashAuto->SetValue(ocpnios_CrashAuto());
  {
    // Colour scheme changed while Options was closed: reapply the style.
    // The look (light, dark, dusk, night), not only dark or not: dusk and dark differ in
    // their accent colour.
    const int dark = ocpnios_UiLook();
    if (dark != m_iosLookDark) {
      m_iosLookDark = dark;
      IosApplyLook();
      // The pages' own colours (cards, page background, lists) too: changed while the
      // sheet was closed, Charts and Tides kept black behind its cards in light mode and
      // Download Charts kept light rows with white text in dark mode (iPad, 28 Nov 2026).
      ocpnios_SheetLook(this);
      // From here on only its colours: the pages set their own sizes (IosFitPage).
      if (QWidget* q = GetHandle()) q->setProperty("ocpnios_ownsizes", true);
    }
  }
  // Windowed mode (iPadOS 26): the window controls (●●●) sit at the left of the
  // header; "Cancel" / "‹ Back" was hidden underneath.
  if (m_iosHead && m_iosHead->GetItemCount() > 0) {
    const int inset = ocpnios_AppIsWindowed() ? 70 : 0;
    for (size_t i = 0; i < 2 && i < m_iosHead->GetItemCount(); i++) {
      wxSizerItem* it = m_iosHead->GetItem(i);
      it->SetFlag((it->GetFlag() & ~wxLEFT) | (inset ? wxLEFT : 0));
      it->SetBorder(inset);
    }
  }
  // As wide as the sheet is now, with the same margin left and right. The form code
  // fixes a book at the width of the moment (fit_width.cpp, clampBook): Settings kept the
  // width of its first, narrower placement, 22 pt less on the right on an iPhone, and on
  // an iPad a black strip of up to 40 % of the sheet (visual review build 13, B1/P1).
  {
    const int want = GetClientSize().x - 2 * m_pListbook->GetPosition().x;
    if (want > 150 && m_pListbook->GetMaxSize().x > 0 && m_pListbook->GetMaxSize().x != want) {
      m_pListbook->SetMinSize(wxSize(want, m_pListbook->GetMinSize().y));
      m_pListbook->SetMaxSize(wxSize(want, -1));
      for (size_t i = 0; i < m_pListbook->GetPageCount(); i++) {
        wxWindow* p = m_pListbook->GetPage(i);
        if (p->GetMaxSize().x > 0) p->SetMaxSize(wxSize(want, -1));
      }
      Layout();
    }
  }
  wxListView* lv = m_pListbook->GetListView();
  wxWindow* pg = m_pListbook->GetCurrentPage();
  const wxSize sz = m_pListbook->GetClientSize();
  auto place = [&](wxWindow* w, bool show) {
    if (!w) return;
    if (show) {
      w->SetSize(0, 0, sz.x, sz.y);
      w->Show();
      w->Raise();
    } else {
      w->Hide();
    }
  };
  place(lv, false);
  place(s_top, m_iosLevel == 0);
  place(m_iosSubList, m_iosLevel == 1);
  place(pg, m_iosLevel == 2);
  // Connections only follows the page size on a wxEVT_SIZE of Options; after the
  // placement above an empty area (~200 pt) remained at the bottom.
  if (m_iosLevel == 2 && pg && pg == m_pNMEAForm && comm_dialog) {
#ifdef OCPNIOS_OCPN_MASTER  // master removed ConnectionsDlg::OnResize (1cb501077)
    comm_dialog->SetSize(pg->GetClientSize());
    comm_dialog->Layout();
#else
    comm_dialog->OnResize(pg->GetClientSize());
#endif
  }
  if (m_iosLevel == 2 && pg) {
    wxNotebook* nb = IosCurrentNotebook();
    wxWindow* sub = nb ? nb->GetCurrentPage() : pg;
    if (sub) IosFitPage(sub);
    // The first time a page shows, its width was only right after a second pass (AIS
    // Targets was ~10 pt wider than the sheet until it was opened again).
    static std::set<wxWindow*> twice;
    if (sub && !twice.count(sub)) {
      twice.insert(sub);
      wxWeakRef<wxWindow> w(sub);
      CallAfter([this, w]() {
        if (w && w->IsShownOnScreen()) IosApplyLayout();
      });
    }
  }
  wxNotebook* cnb = IosCurrentNotebook();
  IosWantHeight(this, m_pListbook, m_iosLevel, m_iosSubList,
                cnb ? cnb->GetCurrentPage() : m_pListbook->GetCurrentPage(), m_pNMEAForm);
}

// The height the sheet needs for what it shows now: header, then the list or the page,
// then a margin (ronde 9: no empty area under the last group). window_fit.cpp makes the
// sheet that high, up to a maximum; beyond it the content scrolls.
static void IosWantHeight(wxWindow* dlg, wxListbook* lb, int level, wxListBox* sub,
                          wxWindow* pg, wxWindow* nmea) {
  QWidget* q = dlg->GetHandle();
  if (!q || !lb) return;
  const int head = lb->GetPosition().y;
  int content = 0;
  auto listHeight = [](wxWindow* w) {
    auto* v = w ? qobject_cast<QAbstractItemView*>(w->GetHandle()) : nullptr;
    if (!v || !v->model()) return 0;
    int h = 12 + 16;  // padding above the card (nav_list.cpp), margin below
    for (int r = 0; r < v->model()->rowCount(); r++) h += v->sizeHintForRow(r);
    return h;
  };
  if (level == 0 && s_top) {
    content = (s_search ? s_search->GetSize().y + 20 : 0) + listHeight(s_topList);
  } else if (level == 1) {
    content = listHeight(sub);
  } else {
    if (pg && pg->GetSizer()) content = pg->GetSizer()->GetMinSize().y + 24;
    // A plugin's panel can be taller than the page's sizer says (Chart Downloader with
    // large text: its action rows were below the sheet): down to its lowest widget.
    if (pg && pg->GetHandle()) {
      int deep = 0;
      QWidget* root = pg->GetHandle();
      // Only widgets without visible children: a panel that stretches to fill the
      // sheet is not content (Status Bar got an empty area below its switches).
      for (QWidget* c : root->findChildren<QWidget*>()) {
        if (!c->isVisible() || qobject_cast<QScrollBar*>(c)) continue;
        // Nor the scroll area's own bar holders (not its viewport): with the bar off
        // (IosFitPage) a holder has no visible child and is as high as the page.
        if (c->objectName() == "qt_scrollarea_hcontainer" ||
            c->objectName() == "qt_scrollarea_vcontainer")
          continue;
        bool leaf = true;
        for (QWidget* k : c->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
          if (k->isVisible()) { leaf = false; break; }
        // Overlays (an empty list's text over its viewport) are not content.
        if (leaf && !c->testAttribute(Qt::WA_TransparentForMouseEvents))
          deep = std::max(deep, c->mapTo(root, QPoint(0, c->height())).y());
      }
      content = std::max(content, deep + 24);
    }
    // Pages that fill themselves (connections list): their own size, the full sheet.
    if (pg && pg == nmea) content = 0;
  }
  const int want = content > 0 ? head + content : 0;
  if (q->property("ocpnios_want_h").toInt() == want) return;
  q->setProperty("ocpnios_want_h", want);
  QPointer<QWidget> pq(q);
  wxTheApp->CallAfter([pq]() {
    if (pq) ocpnios_RefitSheet(pq);
  });
}

// Options pages are designed for a wide desktop screen: on a phone, long texts next
// to an input ran off the right edge and the input disappeared. Checkbox, radio
// button and label texts are wrapped at word boundaries until they fit; if something
// is next to them (row in a sizer), they get just over half the width. The original
// text is kept, so this can be redone after rotation.

void ocpnios_CenterRowItems(wxWindow* root);  // app/ios/fit_width.cpp
void ocpnios_SectionGrids(wxWindow* root);     // app/ios/fit_width.cpp
void ocpnios_FixControls(wxWindow* root);      // app/ios/fit_width.cpp
void ocpnios_EdgeMargins(wxWindow* root);      // app/ios/fit_width.cpp
void ocpnios_PluginListLook(wxWindow* page);   // app/ios/plugin_list_ios.cpp

// Buttons on the Options pages were thick filled blue buttons; iOS Settings shows an
// action as a row with blue text ("Add Dataset", "Inland ECDIS Manual") and a removal
// in red (Xander, 24 Nov 2026). See fit_width.cpp, ocpnios_ActionRows.
void ocpnios_ActionRows(wxWindow* root,
                        const std::function<int(wxButton*)>& kind);  // fit_width.cpp
static void IosActionRows(wxWindow* page) {
  const wxString newLabel = _("New...");
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  ocpnios_ActionRows(page, [&](wxButton* b) {
    const int id = b->GetId();
    if (b->GetLabel() == newLabel && b->GetParent() && b->GetParent() != page) {
      // MMSI: the panel around the list and "New" kept the grey page colour; as a
      // filled button that did not show, as a row it was a grey band in the card.
      b->GetParent()->SetBackgroundColour(dark ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE);
    }
    if (id == ID_BUTTONADD || id == ID_TCDATAADD || id == ID_GROUPINSERTDIR ||
        id == ID_GROUPNEWGROUP || b->GetLabel() == newLabel)
      return 1;  // add
    if (id == ID_BUTTONDELETE || id == ID_TCDATADEL || id == ID_GROUPREMOVEDIR ||
        id == ID_GROUPDELETEGROUP)
      return 2;  // destructive
    return 0;
  });
}

// The sizer item that holds `target`, anywhere below `root`.
static wxSizerItem* IosFindSizerItem(wxSizer* root, wxSizer* target) {
  if (!root || !target) return nullptr;
  for (wxSizerItem* it : root->GetChildren()) {
    if (!it->IsSizer()) continue;
    if (it->GetSizer() == target) return it;
    if (wxSizerItem* r = IosFindSizerItem(it->GetSizer(), target)) return r;
  }
  return nullptr;
}

// Lists on Tides and Chart Files filled the page down to the bottom, with a large empty
// white area under the entries and the buttons (Xander, 24 Nov 2026). As in iOS: the
// list as high as its entries (at least one row), the card ending under the last row.
static void IosListHeights(wxWindow* page, wxListCtrl* tides, wxScrolledWindow* dirs,
                           wxSizer* dirsBox) {
  auto shrink = [&](wxWindow* list, wxSizer* box, int h) {
    list->SetMinSize(wxSize(list->GetMinSize().x, h));
    list->SetMaxSize(wxSize(-1, h));
    if (wxSizerItem* it = IosFindSizerItem(page->GetSizer(), box)) it->SetProportion(0);
  };
  if (tides && tides->GetParent() == page && tides->GetContainingSizer()) {
    int h = 44;
    if (auto* tv = dynamic_cast<QAbstractItemView*>(tides->GetHandle())) {
      const int rows = tv->model() ? tv->model()->rowCount() : 0;
      const int rowH = rows > 0 ? std::max(tv->sizeHintForRow(0), 30) : 44;
      h = std::max(1, rows) * rowH + 12;
    }
    shrink(tides, tides->GetContainingSizer(), std::min(h, 400));
  }
  if (dirs && dirs->GetParent() == page && dirsBox) {
    // Chart directories: no fixed height. The list follows its own content (best
    // size from its sizer), so it is empty when there are none and grows when a
    // directory is added, without the page having to be fitted again.
    // The list as high as its rows; again whenever a directory row is added or removed
    // (the page is not fitted again then).
    auto fit = [page, dirs]() {
      const int content = dirs->GetSizer() ? dirs->GetSizer()->CalcMin().y : 0;
      // Exactly the rows: 4 pt more showed as a dark strip under the last folder.
      const int h = std::min(content > 0 ? content : 0, 400);
      if (dirs->GetMinSize().y == h && dirs->GetMaxSize().y == h) return;
      dirs->SetMinSize(wxSize(dirs->GetMinSize().x, h));
      dirs->SetMaxSize(wxSize(-1, h));
      page->Layout();
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
    };
    // wx creates the rows in the viewport of the scroll area (or the widget itself).
    std::vector<QWidget*> inners;
    if (QWidget* q = dirs->GetHandle()) {
      inners.push_back(q);
      if (auto* sa = qobject_cast<QAbstractScrollArea*>(q)) inners.push_back(sa->viewport());
    }
    for (QWidget* inner : inners) {
      if (!inner->property("ocpnios_dirs_fit").toBool()) {
        inner->setProperty("ocpnios_dirs_fit", true);
        struct Watch : QObject {
          std::function<void()> fn;
          bool eventFilter(QObject*, QEvent* e) override {
            if (e->type() == QEvent::ChildAdded || e->type() == QEvent::ChildRemoved)
              QTimer::singleShot(0, this, fn);
            return false;
          }
        };
        auto* w = new Watch;
        w->setParent(inner);
        w->fn = fit;
        inner->installEventFilter(w);
      }
    }
    if (wxSizerItem* it = IosFindSizerItem(page->GetSizer(), dirsBox)) it->SetProportion(0);
    if (wxSizerItem* it = dirsBox->GetItem(dirs)) it->SetProportion(0);
    fit();
  }
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
}

// MMSI Properties: seven columns of desktop width scrolled sideways on a phone. Columns
// that do not fit are hidden, most important first (MMSI, ship name, track mode); all
// values stay in the edit window of an entry.
static void IosMmsiColumns(wxWindow* page) {
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      visit(c);
      auto* lc = dynamic_cast<MMSIListCtrl*>(c);
      auto* tv = lc ? dynamic_cast<QTreeView*>(lc->GetHandle()) : nullptr;
      if (!tv || !tv->header() || tv->viewport()->width() < 100) continue;
      // The rows are one column with two lines (IosMmsiRows, below): no header and
      // no columns of their own here.
      // As high as its rows (at least one), like the lists on Tides and Chart Files;
      // again when an entry is added or removed.
      auto fitHeight = [page, lc, tv]() {
        const int rows = tv->model() ? tv->model()->rowCount() : 0;
        const int rowH = rows > 0 ? std::max(tv->sizeHintForRow(0), 30) : 44;
        const int listH = std::min(std::max(1, rows) * rowH + 8, 400);
        if (lc->GetMinSize().y == listH) return;
        lc->SetMinSize(wxSize(lc->GetMinSize().x, listH));
        lc->SetMaxSize(wxSize(-1, listH));
        if (wxSizer* cs = lc->GetContainingSizer())
          if (wxSizerItem* it = cs->GetItem(lc)) it->SetProportion(0);
        if (wxWindow* panel = lc->GetParent()) {
          panel->Layout();
          if (wxSizer* ps = panel->GetContainingSizer())
            if (wxSizerItem* it = ps->GetItem(panel)) it->SetProportion(0);
        }
        page->Layout();
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
      };
      if (tv->model() && !tv->property("ocpnios_mmsi_fit").toBool()) {
        tv->setProperty("ocpnios_mmsi_fit", true);
        auto later = [tv, fitHeight]() { QTimer::singleShot(0, tv, fitHeight); };
        QObject::connect(tv->model(), &QAbstractItemModel::rowsInserted, tv, later);
        QObject::connect(tv->model(), &QAbstractItemModel::rowsRemoved, tv, later);
        QObject::connect(tv->model(), &QAbstractItemModel::modelReset, tv, later);
      }
      fitHeight();
    }
  };
  visit(page);
}

// Chart folders (Charts > Chart Files) as an iOS list (review point 12): white
// rows with a hairline between them, swipe a row to the left for a red Delete;
// a tap opens a sheet with what is in the folder (Xander, 6 Dec 2026: a tap did
// nothing); no selecting and no separate Remove button. The core panels
// (OCPNChartDirPanel, declared in options.cpp) keep their handlers: Delete
// selects the row with a click and presses Remove.
wxString ocpnios_DisplayPath(const wxString& path);  // app/ios/display_path.cpp
static wxString IosText(const char* en, const char* nl);  // below
void IosUnitsForm(options* o, wxWindow* panel, wxFlexGridSizer* units,
                  bool wide = false);  // below

namespace {
// Right edge of the part of a row that shows: the row reaches past the edge of its
// card, and a button at its very end was cut off.
int VisibleRight(QWidget* row) {
  const QRect v = row->visibleRegion().boundingRect();
  return v.isEmpty() ? row->width() : v.right() + 1;
}

class ChartDirRow : public QObject {
public:
  ChartDirRow(QWidget* row, std::function<wxString(wxWindow*)> text,
              std::function<void(wxWindow*)> remove,
              std::function<wxString(wxWindow*)> sub = nullptr,
              std::function<void(wxWindow*)> tap = nullptr,
              std::function<bool(wxWindow*)> alert = nullptr)
      : QObject(row), m_text(std::move(text)), m_remove(std::move(remove)), m_sub(std::move(sub)),
        m_tap(std::move(tap)), m_alert(std::move(alert)) {
    row->installEventFilter(this);
    m_delete = new QPushButton(
        QString::fromUtf8(wxGetTranslation("Delete").utf8_str().data()), row);
    m_delete->setStyleSheet(
        "QPushButton { background: #ff3b30; color: white; border: none;"
        " border-radius: 0px; font-weight: 600; padding: 0px; margin: 0px;"
        " min-width: 0px; min-height: 0px; }");
    ocpnios_SwipeActionLook(m_delete, "trash", "#ff3b30");  // iOS 26 (glass_nav.cpp)
    m_delete->hide();
    // The delete waits for Done (swipe_rows.cpp): the row stays, grey and struck through,
    // with "Undo" at its end.
    QObject::connect(m_delete, &QPushButton::clicked, [this, row] {
      m_delete->hide();
      if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(row)) m_remove(w);
    });
    m_undo = new QPushButton(
        QString::fromUtf8(IosText("Undo", "Ongedaan maken").utf8_str().data()), row);
    m_undo->setStyleSheet(QString("QPushButton { border: none; background: transparent;"
                                  " color: %1; padding: 0px 12px; min-width: 0px; }")
                              .arg(ocpnios_ButtonText()));
    m_undo->setProperty("ocpnios_undo", true);
    m_undo->hide();
    QObject::connect(m_undo, &QPushButton::clicked, [row] {
      ocpnios_UndoPending(row->parentWidget(), row->property("ocpnios_dirkey").toInt());
    });
  }

  // Shown as waiting (or not), from the list of deletes that wait.
  static void Mark(QWidget* row, bool on) {
    row->setProperty("ocpnios_pending", on);
    for (QPushButton* b : row->findChildren<QPushButton*>(Qt::FindDirectChildrenOnly))
      // The Undo button. Not by its style: the swipe's Delete is transparent too since
      // its glass look (glass_nav.cpp), and showed over Undo.
      if (b->property("ocpnios_undo").toBool()) {
        const int w = b->sizeHint().width();
        b->setGeometry(VisibleRight(row) - w, 0, w, row->height());
        b->setVisible(on);
        b->raise();
      }
    row->update();
  }

protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* row = qobject_cast<QWidget*>(obj);
    wxWindow* w = row ? wxWindow::QtRetrieveWindowPointer(row) : nullptr;
    if (!w) return false;
    switch (ev->type()) {
      case QEvent::Paint: {
        QPainter p(row);
        const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
        p.fillRect(row->rect(), dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white));
        const bool waiting = row->property("ocpnios_pending").toBool();
        p.setPen(waiting ? QColor(0x8e, 0x8e, 0x93) : dark ? QColor(Qt::white) : QColor(Qt::black));
        QFont f = row->font();
        f.setStrikeOut(waiting);
        p.setFont(f);
        const QString t = QString::fromUtf8(m_text(w).utf8_str().data());
        // A folder the app cannot read (access lost): grey tile, the line under it in red.
        const bool alert = !waiting && m_alert && m_alert(w);
        // A folder symbol on a blue tile, then the folder and under it in grey what is in
        // it ("ENC · 42 charts"), as in the mockup of Charts and Tides (28 Nov 2026).
        const int tile = 29, gap = 12;
        {
          QPainterPath rr;
          const QRectF tr(2, (row->height() - tile) / 2.0, tile, tile);
          rr.addRoundedRect(tr, 6.5, 6.5);
          p.setRenderHint(QPainter::Antialiasing);
          p.fillPath(rr, waiting || alert ? QColor(0x8e, 0x8e, 0x93) : QColor(0x00, 0x7a, 0xff));
          const QImage sym = ocpnios_SymbolImage("folder.fill", 15);
          if (!sym.isNull()) {
            const QSizeF ss = QSizeF(sym.size()) / sym.devicePixelRatio();
            p.drawImage(QRectF(tr.center().x() - ss.width() / 2, tr.center().y() - ss.height() / 2,
                               ss.width(), ss.height()),
                        sym);
          }
        }
        const int x0 = 2 + tile + gap;
        const int room = row->width() - x0 - 20 - (waiting && m_undo ? m_undo->sizeHint().width() : 0);
        const QString sub = m_sub ? QString::fromUtf8(m_sub(w).utf8_str().data()) : QString();
        p.setPen(waiting ? QColor(0x8e, 0x8e, 0x93) : dark ? QColor(Qt::white) : QColor(Qt::black));
        if (sub.isEmpty()) {
          p.drawText(row->rect().adjusted(x0, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                     QFontMetrics(f).elidedText(t, Qt::ElideMiddle, room));
        } else {
          QFont sf = f;
          sf.setPixelSize(std::max(11, ocpnios_TextPx(13)));
          const QFontMetrics fm(f), sm(sf);
          const int h = fm.height() + 2 + sm.height();
          const int y = (row->height() - h) / 2;
          p.drawText(QRect(x0, y, room, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     fm.elidedText(t, Qt::ElideMiddle, room));
          p.setFont(sf);
          p.setPen(alert ? QColor(0xff, 0x3b, 0x30) : QColor(0x8e, 0x8e, 0x93));
          p.drawText(QRect(x0, y + fm.height() + 2, room, sm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     sm.elidedText(sub, Qt::ElideRight, room));
        }
        // Hairline under every row but the last.
        {  // also under the last: the "Add" row follows
          QPen pen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8));
          pen.setWidthF(0.6);
          p.setPen(pen);
          p.drawLine(QPointF(2 + 29 + 12, row->height() - 0.5), QPointF(row->width(), row->height() - 0.5));
        }
        return true;
      }
      case QEvent::MouseButtonPress:
        m_press = static_cast<QMouseEvent*>(ev)->position();
        m_moved = false;
        m_hadDelete = m_delete->isVisible();
        if (m_undo->isVisible() && m_undo->geometry().contains(m_press.toPoint()))
          return false;  // the Undo button
        if (m_delete->isVisible() && !m_delete->geometry().contains(m_press.toPoint()))
          m_delete->hide();
        return !m_delete->geometry().contains(m_press.toPoint()) || !m_delete->isVisible();
      case QEvent::MouseMove: {
        const QPointF d = static_cast<QMouseEvent*>(ev)->position() - m_press;
        if (std::abs(d.x()) + std::abs(d.y()) > 10) m_moved = true;
        if (d.x() < -30 && std::abs(d.x()) > 2 * std::abs(d.y()) && !m_delete->isVisible() &&
            !row->property("ocpnios_pending").toBool()) {
          const int bw = std::min(
              m_delete->fontMetrics().horizontalAdvance(m_delete->text()) + 32, row->width() / 2);
          m_delete->setGeometry(VisibleRight(row) - bw, 0, bw, row->height());
          m_delete->show();
          m_delete->raise();
        }
        return true;
      }
      case QEvent::MouseButtonRelease:
        // A tap (no swipe, no open Delete, not waiting to be deleted) opens the folder's
        // sheet; after this event, as the sheet is a view of its own.
        if (m_tap && !m_moved && !m_hadDelete && !m_delete->isVisible() &&
            !row->property("ocpnios_pending").toBool()) {
          QPointer<QWidget> pr(row);
          auto tap = m_tap;
          QTimer::singleShot(0, [pr, tap] {
            if (!pr) return;
            if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(pr)) tap(ww);
          });
        }
        return true;  // a tap does not select the row
      case QEvent::MouseButtonDblClick:
        return true;
      case QEvent::Resize:
        // Marked before the row had its height (a list built again): Undo to its place.
        if (row->property("ocpnios_pending").toBool()) Mark(row, true);
        return false;
      default:
        return false;
    }
  }

private:
  std::function<wxString(wxWindow*)> m_text;
  std::function<void(wxWindow*)> m_remove;
  std::function<wxString(wxWindow*)> m_sub;
  std::function<void(wxWindow*)> m_tap;
  std::function<bool(wxWindow*)> m_alert;
  bool m_moved = false, m_hadDelete = false;
  QPushButton* m_delete;
  QPushButton* m_undo = nullptr;
  QPointF m_press;
};
}  // namespace


// The sizer that holds `target` directly (a window or a sizer), searched from `root`.
static wxSizer* IosParentSizer(wxSizer* root, wxSizer* target) {
  if (!root) return nullptr;
  for (wxSizerItem* it : root->GetChildren()) {
    if (it->GetSizer() == target) return root;
    if (wxSizer* found = IosParentSizer(it->GetSizer(), target)) return found;
  }
  return nullptr;
}

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_DoneText();  // ios_tr.cpp
static wxString IosText(const char* en, const char* nl) { return ocpnios_Tr(en, nl); }

// While it lives: a quit (QEvent::Quit, or a close of a window) is held, and the ENC
// prepare progress dialog is told to skip the rest.
namespace {
class IosQuitGuard : public QObject {
 public:
  bool quit_held = false;
  IosQuitGuard() { qApp->installEventFilter(this); }
  ~IosQuitGuard() override { qApp->removeEventFilter(this); }

 protected:
  bool eventFilter(QObject* o, QEvent* e) override {
    // Nothing else closes a window while the modal progress dialog is up: a close
    // of any window here is part of the quit (Qt closes all windows on quit).
    const bool quit = e->type() == QEvent::Quit ||
                      (e->type() == QEvent::Close && o->isWidgetType() &&
                       static_cast<QWidget*>(o)->isWindow());
    if (!quit) return false;
    if (!quit_held) wxLogMessage("iOS: quit held until the ENC prepare stops");
    quit_held = true;
    for (wxWindow* w : wxTopLevelWindows) {
      auto* prog = dynamic_cast<wxGenericProgressDialog*>(w);
      if (!prog) continue;
      wxWindow* skip = prog->FindWindow(32000);  // progdlgg.cpp: wxID_SKIP
      if (skip) {
        wxCommandEvent ev(wxEVT_BUTTON, skip->GetId());
        ev.SetEventObject(skip);
        skip->GetEventHandler()->ProcessEvent(ev);
      }
    }
    e->ignore();
    return true;
  }
};
}  // namespace

// After the chart database changed (a folder added or removed, or "Update charts"):
// prepare the ENC charts as "Prepare all ENC Charts" did, so they open at once
// (Xander, 27 Nov 2026: scanning and preparing happen by themselves).
void ocpnios_CrashReportEnding();  // crash_report.mm
static void IosPrepareEncLater() {
  extern void ParseAllENC(wxWindow * parent);
  // Not with CallAfter: the update's progress dialog lets waiting calls run while it
  // updates, so the ENCs were prepared before the database had them. Wait until the
  // update is over: no yield in progress and no progress dialog on screen.
  auto* t = new QTimer(qApp);
  t->setInterval(300);
  QObject::connect(t, &QTimer::timeout, t, [t] {
    wxEventLoopBase* loop = wxEventLoopBase::GetActive();
    if (loop && loop->IsYielding()) return;
    for (wxWindow* w : wxTopLevelWindows)
      if (dynamic_cast<wxGenericProgressDialog*>(w) && w->IsShown()) return;
    t->stop();
    t->deleteLater();
    if (!gFrame) return;
    // Quitting while the ENCs are prepared (Cmd-Q on the Mac) closed the frame, and
    // with it the progress dialog, inside the dialog's Update: ParseAllENC then used
    // the deleted dialog (SIGSEGV). Hold the quit, skip the remaining charts (they are
    // prepared when first opened, or at the next update) and quit after.
    IosQuitGuard guard;
    // iOS ends the app (swiped away, Cmd-Q on a Mac) with a will-terminate notice: Qt
    // then leaves the event loops by a long jump, OpenCPN's exit runs while ParseAllENC
    // is still on the stack, and returns into it with the dialog gone (SIGSEGV). Save
    // the settings as on exit and end here; the rest of the charts is prepared at the
    // next start.
    QMetaObject::Connection ending =
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
          if (pConfig) {
            pConfig->UpdateSettings();
            pConfig->Flush();
          }
          wxLogMessage("iOS: app ends during ENC prepare");
          if (wxLog* l = wxLog::GetActiveTarget()) l->Flush();
          ocpnios_CrashReportEnding();  // crash_report.mm
          _exit(0);
        });
    ParseAllENC(gFrame);
    QObject::disconnect(ending);
    if (guard.quit_held) {
      wxLogMessage("iOS: quit after ENC prepare");
      QTimer::singleShot(0, qApp, [] { QCoreApplication::quit(); });
      return;
    }
    gFrame->ChartsRefresh();
  });
  t->start();
}

// Folders added in this visit of Settings: not in the database until Done.
static std::set<wxString> s_newDirs;
static void IosForgetOcharts();  // below, with IosFolderHasOcharts

// Options > Charts > Chart files: one button "Update charts" (scan and prepare) instead
// of a switch and two buttons; "Rebuild chart database" under the heading "Repair".
// "Update Charts" (IosChartsHub moves it); weak: Settings is new after a language change.
static wxWeakRef<wxButton> s_updateCharts;
static void IosChartUpdateControls(options* o) {
  if (!o->pScanCheckBox || !o->pRebuildChartDatabase || !o->pParseENCButton) return;
  QWidget* qs = o->pScanCheckBox->GetHandle();
  if (!qs || qs->property("ocpnios_chartupd").toBool()) return;
  wxWindow* parent = o->pScanCheckBox->GetParent();
  wxSizer* grid = o->pScanCheckBox->GetContainingSizer();
  wxSizer* boxSizer = parent ? IosParentSizer(parent->GetSizer(), grid) : nullptr;
  wxSizer* column = parent ? IosParentSizer(parent->GetSizer(), boxSizer) : nullptr;
  if (!grid || !boxSizer || !column) return;
  qs->setProperty("ocpnios_chartupd", true);
  o->pScanCheckBox->Hide();
  o->pParseENCButton->Hide();
  auto* update = new wxButton(o->pScanCheckBox->GetParent(), wxID_ANY,
                              IosText("Update Charts", "Kaarten bijwerken"));
  s_updateCharts = update;
  grid->Insert(0, update, 1, wxALL | wxEXPAND, 5);
  // Always the same plain row: as the dialog's default button it was drawn filled blue
  // on one visit and plain on the next.
  if (auto* qb = qobject_cast<QPushButton*>(update->GetHandle())) {
    qb->setAutoDefault(false);
    qb->setDefault(false);
  }
  update->Bind(wxEVT_BUTTON, [o](wxCommandEvent&) {
    // As the switch "Scan charts and update database" with Apply.
    IosForgetOcharts();
    o->pScanCheckBox->SetValue(true);
    wxCommandEvent apply(wxEVT_BUTTON, o->m_ApplyButton->GetId());
    apply.SetEventObject(o->m_ApplyButton);
    o->m_ApplyButton->GetEventHandler()->ProcessEvent(apply);
  });
  // Rebuilding the database is under Settings > About and Repair (ronde 9).
  o->pRebuildChartDatabase->Hide();
  // A change of the chart folders or the update button: Apply and Done update the
  // database (OpenCPN); the ENC charts are prepared after it.
  for (wxButton* b : {o->m_OKButton, o->m_ApplyButton})
    b->Bind(wxEVT_BUTTON, [o](wxCommandEvent& e) {
      if ((o->k_charts & CHANGE_CHARTS) || o->pScanCheckBox->GetValue()) {
        // OpenCPN's update from here (options::DoDBSUpdate) empties the chart cache but
        // leaves each canvas its single chart: drawing and the group refresh after the
        // update then used a deleted chart (OCI-107, crashes in build 14 on an iPad). Let
        // go of it first, as MyFrame::UpdateChartDatabaseInplace does.
        for (unsigned i = 0; i < g_canvasArray.GetCount(); i++)
          if (ChartCanvas* cc = g_canvasArray.Item(i)) {
            cc->InvalidateQuilt();
            cc->SetQuiltRefChart(-1);
            cc->m_singleChart = nullptr;
          }
        IosPrepareEncLater();
      }
      s_newDirs.clear();
      e.Skip();
    });
  parent->Layout();
}

static void IosChartDirRows(options* o);

// The charts the database has from a folder, by kind ("CM93", "ENC", ...).
static std::map<wxString, int> IosFolderKinds(const wxString& folder, int* total) {
  std::map<wxString, int> kinds;
  int n = 0;
  if (ChartData && !folder.empty()) {
    wxString dir = folder;
    if (!dir.EndsWith("/")) dir += "/";
    for (int i = 0; i < ChartData->GetChartTableEntries(); i++) {
      const ChartTableEntry& e = ChartData->GetChartTableEntry(i);
      if (!e.GetFullSystemPath().StartsWith(dir)) continue;
      n++;
      wxString k;
      switch (e.GetChartType()) {
        case CHART_TYPE_S57: k = "ENC"; break;
        case CHART_TYPE_KAP: case CHART_TYPE_GEO: k = "Raster"; break;
        case CHART_TYPE_CM93: case CHART_TYPE_CM93COMP: k = "CM93"; break;
        case CHART_TYPE_MBTILES: k = "MBTiles"; break;
        default: k = IosText("Other", "Overig"); break;
      }
      kinds[k]++;
    }
  }
  if (total) *total = n;
  return kinds;
}

static wxString IosChartCount(int n) {
  return n == 1 ? IosText("1 chart", "1 kaart")
                : wxString::Format(IosText("%d charts", "%d kaarten"), n);
}

// Whether the app can list a folder. A folder outside the app loses its access when the
// app has none kept for it (file_picker.mm); the path is still in the list. Asked at most
// every 2 s per folder, as the rows ask on every paint.
static std::map<wxString, std::pair<bool, qint64>> s_readable;
static void IosForgetReadable() { s_readable.clear(); }
static bool IosFolderReadable(const wxString& path) {
  auto& cache = s_readable;
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  auto it = cache.find(path);
  if (it != cache.end() && now - it->second.second < 2000) return it->second.first;
  bool ok = false;
  if (DIR* d = opendir(path.utf8_str())) {
    ok = true;
    closedir(d);
  }
  cache[path] = {ok, now};
  return ok;
}

// Why a folder cannot be read, in a few words (OCI-167).
static wxString IosFolderTrouble(const wxString& path) {
  struct stat st;
  if (stat(path.utf8_str(), &st) == 0)
    return S_ISDIR(st.st_mode) ? IosText("No access: choose again", "Geen toegang: kies opnieuw")
                               : IosText("Not a folder", "Geen map");
  return errno == ENOENT || errno == ENOTDIR
             ? IosText("Folder not found", "Map niet gevonden")
             : IosText("No access: choose again", "Geen toegang: kies opnieuw");
}

// The same folder, also when written differently (a trailing slash, a symlink).
static bool IosSameFolder(const wxString& a, const wxString& b) {
  auto norm = [](const wxString& p) {
    char buf[PATH_MAX];
    wxString r = realpath(p.utf8_str(), buf) ? wxString::FromUTF8(buf) : p;
    while (r.length() > 1 && r.EndsWith("/")) r.RemoveLast();
    return r;
  };
  return norm(a) == norm(b);
}

// Whether a folder holds o-charts charts (.oesu, .oernc, and the older .oesenc and
// .oeevc), also in a folder below it. They are not in the chart database while o-charts
// cannot be read on iOS. Looked up once per folder, until "Update Charts" or a folder is
// added (IosForgetOcharts). The look stops after a few thousand entries: it runs on the
// main thread, and a large folder without charts (iCloud Drive) would hold the screen.
static std::map<wxString, bool> s_ocharts;
static void IosForgetOcharts() { s_ocharts.clear(); }
static bool IosFolderHasOcharts(const wxString& folder) {
  auto it = s_ocharts.find(folder);
  if (it != s_ocharts.end()) return it->second;
  struct Find : wxDirTraverser {
    bool found = false;
    int seen = 0;
    wxDirTraverseResult OnFile(const wxString& f) override {
      const wxString ext = wxFileName(f).GetExt().Lower();
      if (ext == "oesu" || ext == "oernc" || ext == "oesenc" || ext == "oeevc") {
        found = true;
        return wxDIR_STOP;
      }
      return ++seen < 5000 ? wxDIR_CONTINUE : wxDIR_STOP;
    }
    wxDirTraverseResult OnDir(const wxString&) override {
      return ++seen < 5000 ? wxDIR_CONTINUE : wxDIR_STOP;
    }
  } find;
  wxDir dir;
  {
    wxLogNull quiet;  // a folder below it that cannot be read
    if (dir.Open(folder)) dir.Traverse(find);
  }
  if (find.seen >= 5000) wxLogMessage("ocpnios charts: o-charts look in %s stopped at 5000", folder);
  s_ocharts[folder] = find.found;
  return find.found;
}

// What a chart folder holds, from the chart database: "ENC · 42 charts". The kind is the
// one most of its charts are; nothing when the database has none from it (not scanned).
static wxString IosFolderSummary(const wxString& folder) {
  if (!ChartData || folder.empty()) return wxString();
  if (!IosFolderReadable(folder)) return IosFolderTrouble(folder);
  if (s_newDirs.count(folder)) return IosText("New", "Nieuw");
  int n = 0;
  const std::map<wxString, int> kinds = IosFolderKinds(folder, &n);
  if (n == 0) return IosFolderHasOcharts(folder) ? wxString("o-charts") : IosText("No charts OpenCPN can read", "Geen kaarten die OpenCPN kan lezen");
  wxString kind;
  int most = 0;
  for (const auto& [k, c] : kinds)
    if (c > most) {
      most = c;
      kind = k;
    }
  return kind + wxString::FromUTF8(" · ") + IosChartCount(n);
}

// After the list of folders changed: the rows and the height of the list again.
static void IosRefreshChartDirs(options* o) {
  for (wxWindow* c : o->m_scrollWinChartList->GetChildren())
    if (QWidget* q = c->GetHandle()) q->update();
  wxWindow* page = o->m_scrollWinChartList;
  while (page && page->GetParent() != o->m_pListbook) page = page->GetParent();
  if (page)
    o->IosFitPage(page);
  else
    IosChartDirRows(o);
}

// "Add Folder" (and "Choose Folder Again" in a folder's sheet): the system's picker, and
// a folder that is already in the list is not added again. Picking a folder again that
// the app could not read gives it its access back (file_picker.mm keeps it); its charts
// are read on Done. `again`: from "Choose Folder Again", its charts are always read again.
static void IosAddChartFolder(options* o, const wxString& start, bool again = false) {
  std::set<wxString> unreadable;
  for (size_t i = 0; i < o->ActiveChartArray.GetCount(); i++)
    if (!IosFolderReadable(o->ActiveChartArray[i].fullpath))
      unreadable.insert(o->ActiveChartArray[i].fullpath);
  wxString sel;
  const int r = g_Platform->DoDirSelectorDialog(
      o, &sel, _("Add a directory containing chart files"),
      start.empty() ? (pInit_Chart_Dir ? *pInit_Chart_Dir : wxString()) : start, false);
  if (r == wxID_CANCEL || sel.empty()) return;
  sel = ocpnios_ChartFolderOf(sel);
  IosForgetReadable();  // the pick may have given access
  IosForgetOcharts();
  for (size_t i = 0; i < o->ActiveChartArray.GetCount(); i++) {
    const wxString have = o->ActiveChartArray[i].fullpath;
    if (!IosSameFolder(have, sel)) continue;
    wxLogMessage("ocpnios charts: %s is already in the list", sel);
    // Waiting to be removed on Done (swiped, or "Remove Folder"): chosen again, it stays.
    wxWindowList& rows = o->m_scrollWinChartList->GetChildren();
    if (i < rows.size())
      if (QWidget* rq = rows[i]->GetHandle(); rq && rq->property("ocpnios_pending").toBool())
        ocpnios_UndoPending(rq->parentWidget(), rq->property("ocpnios_dirkey").toInt());
    if (again || unreadable.count(have)) {
      o->pScanCheckBox->SetValue(true);  // read its charts again on Done
      o->k_charts |= CHANGE_CHARTS;
      s_newDirs.insert(have);
      wxLogMessage("ocpnios charts: access to %s back", have);
    }
    IosRefreshChartDirs(o);
    return;
  }
  o->AddChartDir(sel);
  s_newDirs.insert(o->ActiveChartArray.GetCount()
                       ? o->ActiveChartArray[o->ActiveChartArray.GetCount() - 1].fullpath
                       : sel);
  IosRefreshChartDirs(o);
}

void ocpnios_ShowChoiceSheet(const QString& title, const QString& message,
                             const std::vector<QString>& choices,
                             const std::vector<bool>& destructive, QWidget* anchor,
                             const QString& cancel, std::function<void(int)> done,
                             const std::vector<bool>& at_once = {});  // action_sheet.mm

static QString IosQ(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

// A tap on a folder: its name, what is in it by kind, and what can be done with it.
static void IosChartFolderSheet(options* o, wxWindow* row, const wxString& path,
                                std::function<void(wxWindow*)> remove) {
  const bool readable = IosFolderReadable(path);
  wxString msg;
  if (!readable) {
    msg = IosFolderTrouble(path);
  } else if (s_newDirs.count(path)) {
    msg = IosText("New", "Nieuw");
  } else {
    int n = 0;
    const std::map<wxString, int> kinds = IosFolderKinds(path, &n);
    if (n == 0)
      msg = IosFolderHasOcharts(path) ? wxString("o-charts") : IosText("No charts OpenCPN can read", "Geen kaarten die OpenCPN kan lezen");
    for (const auto& [k, c] : kinds) {
      if (!msg.empty()) msg += "\n";
      msg += k + wxString::FromUTF8(" · ") + IosChartCount(c);
    }
  }
  std::vector<QString> choices;
  std::vector<bool> red;
  if (!readable) {
    choices.push_back(IosQ(IosText("Choose Folder Again", "Kies map opnieuw")));
    red.push_back(false);
  }
  const int removeAt = static_cast<int>(choices.size());
  choices.push_back(IosQ(IosText("Remove Folder", "Verwijder map")));
  red.push_back(true);
  std::vector<bool> atOnce(choices.size(), false);
  atOnce[removeAt] = true;
  wxWeakRef<wxWindow> wr(row);
  // The folder's name as the title, as in Files; where it is and what it holds under it.
  // The last part of the path as the row shows it ("iCloud Drive", not com~apple~CloudDocs).
  const wxString shown = ocpnios_DisplayPath(path);
  wxString name = shown.AfterLast(wxUniChar(0x203A));
  name.Trim(true).Trim(false);
  if (name.empty()) name = shown;
  if (shown != name) msg = shown + "\n" + msg;
  ocpnios_ShowChoiceSheet(
      IosQ(name), IosQ(msg), choices, red, row->GetHandle(),
      IosQ(wxGetTranslation("Cancel")), [wo = wxWeakRef<options>(o), wr, path, remove, removeAt](int i) {
        // "Choose Folder Again" comes 350 ms after the sheet (it opens the picker):
        // Settings may be closed by then. "Remove Folder" comes at once, so the row is
        // struck through before Done can be tapped.
        if (!wo) return;
        if (i == removeAt) {
          if (wr) remove(wr.get());
        } else {
          IosAddChartFolder(wo.get(), path, true);
        }
      },
      atOnce);
}

static void IosChartDirRows(options* o) {
  if (!o->m_scrollWinChartList || !o->m_removeBtn) return;
  // The full "Add Directory" (a compact layout on a phone gave "Add.." / "Voeg toe";
  // as an action row it has the width).
  if (auto* add = dynamic_cast<wxButton*>(
          wxWindow::FindWindowById(ID_BUTTONADD, o->m_scrollWinChartList->GetParent()))) {
    wxString full = _("Add Directory...");
    while (full.EndsWith(".") || full.EndsWith(" ")) full.RemoveLast();
    wxString now = add->GetLabel();
    now.Replace("+", "");
    now.Trim(true).Trim(false);
    if (now != full && !now.empty())
      add->SetLabel(add->GetHandle() && add->GetHandle()->property("ocpnios_actionrow").toBool()
                        ? "+  " + full
                        : full);
    // Before OpenCPN's own handler (options::OnButtonaddClick), which it replaces.
    if (QWidget* qa = add->GetHandle(); qa && !qa->property("ocpnios_addbound").toBool()) {
      qa->setProperty("ocpnios_addbound", true);
      add->Bind(wxEVT_BUTTON, [o](wxCommandEvent&) { IosAddChartFolder(o, wxString()); });
    }
  }
  o->m_removeBtn->Hide();
  const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
  o->m_scrollWinChartList->SetBackgroundColour(dark ? wxColour(0x1c, 0x1c, 0x1e)
                                                 : wxColour(255, 255, 255));
  if (QWidget* q = o->m_scrollWinChartList->GetHandle()) {
    q->setProperty("ocpnios_hswipe", true);
    // The gaps between and under the rows in the card colour too (in dark mode a black
    // bar showed under each folder).
    const QColor cc = dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white);
    std::vector<QWidget*> ws{q};
    if (auto* sa = qobject_cast<QAbstractScrollArea*>(q)) ws.push_back(sa->viewport());
    for (QWidget* w : ws) {
      QPalette pal = w->palette();
      pal.setColor(QPalette::Window, cc);
      pal.setColor(QPalette::Base, cc);
      w->setPalette(pal);
      w->setAutoFillBackground(true);
    }
    // The stylesheet of the sheet painted the area black in dark mode (iPhone); one of
    // its own wins.
    q->setStyleSheet(QString("QAbstractScrollArea, QAbstractScrollArea > QWidget { background: %1; }")
                         .arg(cc.name()));
  }
  for (wxWindow* c : o->m_scrollWinChartList->GetChildren()) {
    QWidget* q = c->GetHandle();
    if (!q || q->property("ocpnios_dirrow").toBool()) continue;
    q->setProperty("ocpnios_dirrow", true);
    // Two lines and the tile (Charts and Tides).
    // Our own height, not the panel's: OpenCPN's panel wraps a long path over several
    // lines and asked for that height, an empty band under a folder in /private/... or
    // iCloud Drive. The row draws the path on one line, shortened in the middle.
    const int rowH = std::max(56, ocpnios_TextPx(17) + ocpnios_TextPx(13) + 22);
    // No width of its own either: the width of the long path made the list wider than
    // the screen, with room for a scroll bar under the last folder.
    c->SetMinSize(wxSize(1, rowH));
    // OCPNChartDirPanel::OnSize sets that wrapped height again on every resize; this
    // runs before it and does not pass the event on.
    c->Bind(wxEVT_SIZE, [c, rowH](wxSizeEvent&) {
      if (c->GetMinSize() != wxSize(1, rowH)) c->SetMinSize(wxSize(1, rowH));
    });
    auto text = [o](wxWindow* w) -> wxString {
      size_t i = 0;
      for (wxWindow* k : o->m_scrollWinChartList->GetChildren()) {
        if (k == w) break;
        i++;
      }
      return i < o->ActiveChartArray.GetCount() ? ocpnios_DisplayPath(o->ActiveChartArray[i].fullpath)
                                             : wxString();
    };
    // Carried out on Done (swipe_rows.cpp): find the folder by its path then, as the
    // list may have changed; select only its row (a click on the panel toggles it) and
    // press Remove.
    auto commit = [o](const wxString& path) {
      size_t i = 0;
      while (i < o->ActiveChartArray.GetCount() && o->ActiveChartArray[i].fullpath != path) i++;
      if (i >= o->ActiveChartArray.GetCount()) return;
      wxWindowList& rows = o->m_scrollWinChartList->GetChildren();
      if (i >= rows.size()) return;
      wxWindow* w = rows[i];
      wxMouseEvent down(wxEVT_LEFT_DOWN);
      down.SetEventObject(w);
      w->GetEventHandler()->ProcessEvent(down);
      wxCommandEvent press(wxEVT_BUTTON, o->m_removeBtn->GetId());
      press.SetEventObject(o->m_removeBtn);
      o->m_removeBtn->GetEventHandler()->ProcessEvent(press);
      ocpnios_ForgetFolderAccess(IosQ(path));  // file_picker.mm
    };
    auto remove = [o, commit](wxWindow* w) {
      size_t i = 0;
      for (wxWindow* k : o->m_scrollWinChartList->GetChildren()) {
        if (k == w) break;
        i++;
      }
      if (i >= o->ActiveChartArray.GetCount()) return;
      const wxString path = o->ActiveChartArray[i].fullpath;
      QWidget* rowQ = w->GetHandle();
      if (!rowQ) return;
      rowQ->setProperty("ocpnios_dirkey", static_cast<int>(i));
      QPointer<QWidget> pr(rowQ);
      ocpnios_AddPending(rowQ->parentWidget(), static_cast<int>(i), [commit, path] { commit(path); },
                         [pr](bool on) {
                           if (pr) ChartDirRow::Mark(pr, on);
                         });
    };
    auto sub = [o](wxWindow* w) -> wxString {
      size_t i = 0;
      for (wxWindow* k : o->m_scrollWinChartList->GetChildren()) {
        if (k == w) break;
        i++;
      }
      return i < o->ActiveChartArray.GetCount() ? IosFolderSummary(o->ActiveChartArray[i].fullpath)
                                             : wxString();
    };
    auto pathOf = [o](wxWindow* w) -> wxString {
      size_t i = 0;
      for (wxWindow* k : o->m_scrollWinChartList->GetChildren()) {
        if (k == w) break;
        i++;
      }
      return i < o->ActiveChartArray.GetCount() ? o->ActiveChartArray[i].fullpath : wxString();
    };
    auto tap = [o, pathOf, remove](wxWindow* w) {
      const wxString path = pathOf(w);
      if (!path.empty()) IosChartFolderSheet(o, w, path, remove);
    };
    auto alert = [pathOf](wxWindow* w) {
      const wxString path = pathOf(w);
      return !path.empty() && !IosFolderReadable(path);
    };
    new ChartDirRow(q, text, remove, sub, tap, alert);
    // OpenCPN builds the rows again when a folder is added: a folder that waits to be
    // removed is shown struck through again.
    {
      int i = 0;
      for (wxWindow* k : o->m_scrollWinChartList->GetChildren()) {
        if (k == c) break;
        i++;
      }
      if (q->parentWidget() && ocpnios_IsPending(q->parentWidget(), i)) remove(c);
    }
    q->update();
  }
  o->m_scrollWinChartList->Layout();
}

// Settings with one fixed value on iOS (frame_ios.cpp, ocpnios_FixedSettings): their
// switches are not shown (Xander's review, 27 Nov 2026). The controls stay in the
// dialog, so OpenCPN reads and writes them as before.
static void IosHideLabel(wxWindow* page, const wxString& text) {
  for (wxWindow* c : page->GetChildren()) {
    if (dynamic_cast<wxStaticText*>(c) || dynamic_cast<wxCheckBox*>(c))
      if (wxString(c->GetLabel()).Strip(wxString::both) == text) c->Hide();
    if (!c->GetChildren().empty()) IosHideLabel(c, text);
  }
}
static void IosHideSizerOf(wxWindow* w) {
  if (!w) return;
  if (wxSizer* row = w->GetContainingSizer())
    for (wxSizerItem* it : row->GetChildren())
      if (it->GetWindow()) it->GetWindow()->Hide();
  w->Hide();
}

// A short grey note below `after` (a sizer in the page), as an iOS section footer.
static void IosFootnote(wxWindow* page, wxSizer* after, const char* name,
                        const wxString& text, bool show) {
  // Kept here, not found by name: the width code renames text windows ("ocpnios:...").
  static std::map<std::pair<wxWindow*, std::string>, wxWeakRef<wxWindow>> notes;
  wxWeakRef<wxWindow>& slot = notes[{page, name}];
  wxWindow* note = slot.get();
  if (!note && page->GetSizer()) {
    if (wxSizer* parent = IosParentSizer(page->GetSizer(), after)) {
      int idx = 0;
      for (wxSizerItem* it : parent->GetChildren()) {
        idx++;
        if (it->GetSizer() == after) break;
      }
      wxWindow* host = page;
      for (wxSizerItem* it : after->GetChildren())
        if (it->GetWindow()) host = it->GetWindow()->GetParent();
      auto* t = new wxStaticText(host, wxID_ANY, text, wxDefaultPosition, wxDefaultSize, 0,
                                 name);
      t->SetForegroundColour(wxColour(142, 142, 147));
      ocpnios_KeepColour(t->GetHandle(), QColor(142, 142, 147));
      wxFont f = t->GetFont();
      f.SetPointSize(std::max(9, f.GetPointSize() - 2));
      t->SetFont(f);
      if (auto* fg = dynamic_cast<wxFlexGridSizer*>(parent); fg && fg->GetCols() == 2) {
        // In a two-column grid (wide layout): an empty label cell and the note in the value
        // column, so the cells after it keep their columns; the form code shows such a
        // note as grey text under its card (fit_width.cpp, MixedGrids).
        parent->Insert(idx, 0, 0);
        parent->Insert(idx + 1, t, 0, wxRIGHT | wxBOTTOM, 8);
      } else {
        parent->Insert(idx, t, 0, wxLEFT | wxRIGHT | wxBOTTOM, 16);
      }
      note = t;
      slot = t;
    }
  }
  if (note) note->Show(show);
}

// Sign of the magnetic variation, below the units form (the unit "(-W, +E)" next to the
// field ran past the right edge of the card).
static void IosMagVarNote(options* o, wxWindow* page) {
  if (!o->pMagVar || !page->IsDescendant(o->pMagVar)) return;
  wxSizer* field = o->pMagVar->GetContainingSizer();
  wxSizer* form = field && page->GetSizer() ? IosParentSizer(page->GetSizer(), field) : nullptr;
  // East or west is chosen in the row itself now (IosUnitsForm): no note.
  (void)form;
}


// Display > Advanced as an iOS form (ronde 9), both layouts: a card "Course up" with the
// damping and its note (only while the chart is course up or head up), a card with the
// zoom weighting sliders and its note, a card with the chart bar switch. The same
// controls in a new sizer; what is fixed on iOS (de-skew, screen size, OpenGL) stays
// hidden.
// The card and its box: the sizer is used only while its box lives (Settings is
// made anew after a language change, and the old sizer is gone with it).
static wxStaticBoxSizer* s_advDamping = nullptr;
static wxWeakRef<wxStaticBox> s_advDampingBox;
static wxWeakRef<wxWindow> s_advDampingNote;
// "Chart Rotation Averaging Time": the time over which OpenCPN averages the course before
// it turns a course-up chart. Named for what it does and only shown when the chart is
// course up or head up (Xander, ronde 8); north up it does nothing.
static void IosCourseUpDamping(options* o, wxWindow* page) {
  wxTextCtrl* secs = o->pCOGUPUpdateSecs;
  if (!secs) return;
  if (page->GetName() == "ocpnios_chart_form") {
    ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
    const bool up = cc && cc->GetUpMode() != NORTH_UP_MODE;
    if (s_advDamping && s_advDampingBox && s_advDampingBox->IsShown() != up) {
      s_advDamping->ShowItems(up);
      s_advDamping->GetStaticBox()->Show(up);
      if (s_advDampingNote) s_advDampingNote->Show(up);
      page->Layout();
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
    }
    return;
  }
  if (!page->IsDescendant(secs)) return;  // moved to Chart Display (IosChartDisplayForm)
  const wxString label = wxGetTranslation("Chart Rotation Averaging Time");
  wxWindow* title = nullptr;
  std::function<void(wxWindow*)> find = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (!title && dynamic_cast<wxStaticText*>(c) &&
          (c->GetLabel() == label || c->GetName() == "ocpnios:" + label ||
           c->GetName() == "ocpnios_damping"))
        title = c;
      find(c);
    }
  };
  find(page);
  ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
  const bool courseUp = cc && cc->GetUpMode() != NORTH_UP_MODE;
  if (title) {
    if (title->GetName() != "ocpnios_damping") {
      title->SetName("ocpnios_damping");
      title->SetLabel(IosText("Course-up damping", "Demping bij koers-boven"));
    }
    title->Show(courseUp);
  }
  wxSizer* row = secs->GetContainingSizer();
  if (!row) return;
  for (wxSizerItem* it : row->GetChildren())
    if (it->GetWindow()) it->GetWindow()->Show(courseUp);
  // The whole first group of the page ("Chart Display": the de-skew switch, hidden for
  // good, and this row) with the empty bands around it: north up it left a large empty
  // area at the top of the page.
  if (wxSizer* grid = page->GetSizer() ? IosParentSizer(page->GetSizer(), row) : nullptr) {
    // A group header stays hidden when nothing of its group is shown ("Chart Display":
    // its only switch, de-skew, is fixed on).
    auto anyShown = [](wxSizer* z) {
      std::function<bool(wxSizer*)> f = [&](wxSizer* zz) {
        for (wxSizerItem* k : zz->GetChildren())
          if ((k->GetWindow() && k->GetWindow()->IsShown()) || (k->GetSizer() && f(k->GetSizer())))
            return true;
        return false;
      };
      return f(z);
    };
    const size_t n = grid->GetItemCount();
    for (size_t i = 0; i < n; i++) {
      wxSizerItem* it = grid->GetItem(i);
      if (it->GetSizer() == row) break;
      if (it->IsSpacer()) {
        it->Show(courseUp);
      } else if (wxWindow* w = it->GetWindow()) {
        if (w == title) continue;
        wxSizerItem* next = i + 1 < n ? grid->GetItem(i + 1) : nullptr;
        const bool emptyGroup = dynamic_cast<wxStaticText*>(w) && next && next->GetSizer() &&
                                !anyShown(next->GetSizer());
        w->Show(courseUp && !emptyGroup);
      }
    }
  }
  IosFootnote(page, row, "ocpnios_damping_note",
              IosText("Course averaged over this time", "Koers gemiddeld over deze tijd"),
              courseUp);
}

// Chart text size (build 11, Xander: "Het gaat me om de tekst van de app zelf, niet van
// de kaart"): one slider instead of a font per element. Its value is OpenCPN's ENC text
// factor (-5..10; iOS starts at 5, plugins_ios.cpp); the ENC soundings follow it, and
// the waypoint and route names and the AIS labels get the same ratio from their default
// font. Stored as before (ENCTextScaleFactor, ENCSoundingScaleFactor); nothing new on
// the desktop.
static const char* const kChartTextFonts[] = {"Marks", "AIS Target Name"};
void ocpnios_ApplyChartTextSize(int v) {
  const double f = std::exp((v - 5) * std::log(2.0) / 5.0);
  for (const char* el : kChartTextFonts) {
    const wxString name = wxGetTranslation(el);
    const wxColour colour = FontMgr::Get().GetFontColor(name);
    FontMgr::Get().ResetFontToDefault(name);
    wxFont* base = FontMgr::Get().GetFont(name);
    if (!base) continue;
    auto* sized = new wxFont(*base);
    sized->SetPointSize(std::max(6, (int)std::lround(base->GetPointSize() * f)));
    FontMgr::Get().SetFont(name, sized, colour);
  }
  if (pWayPointMan) pWayPointMan->ClearRoutePointFonts();
  if (gFrame) gFrame->Refresh();
}

// The app's own text always in the system font and size (Dynamic Type): fonts chosen
// for interface elements before build 11 go back to the default; their colours stay.
// The chart text elements follow the slider above.
void ocpnios_SystemFontsForInterface() {
  for (int i = 0; i < FontMgr::Get().GetNumFonts(); i++) {
    const wxString name = FontMgr::Get().GetDialogString(i);
    bool chart = name == wxGetTranslation("ChartTexts");
    for (const char* el : kChartTextFonts) chart = chart || name == wxGetTranslation(el);
    if (chart) continue;
    const wxColour colour = FontMgr::Get().GetFontColor(name);
    FontMgr::Get().ResetFontToDefault(name);
    FontMgr::Get().SetFontColor(name, colour);
  }
}

static void IosHideFixedSettings(options* o, wxWindow* page) {
  for (wxWindow* w : std::initializer_list<wxWindow*>{
           o->pSmoothPanZoom, o->pEnableTenHertz, o->pMobile, o->pResponsive,
           o->m_pMouse_Zoom_Slider})
    if (w) w->Hide();
  // North up / course up: the compass box on the chart switches it.
  IosHideSizerOf(o->pCBNorthUp);
  // Physical screen width: automatic. The radio buttons may have moved into a
  // segmented control (fit_width.cpp): the field and its "mm" by themselves.
  IosHideSizerOf(o->pRBSizeAuto);
  if (o->pRBSizeManual) o->pRBSizeManual->Hide();
  IosHideSizerOf(o->pScreenMM);
  // Skewed raster charts are always shown north up (frame_ios.cpp, ocpnios_FixedSettings).
  IosHideSizerOf(o->pSkewComp);
  IosCourseUpDamping(o, page);
  IosMagVarNote(o, page);
  // OpenGL always on, its options fixed: the whole Graphics row.
  IosHideSizerOf(o->pOpenGL);
  // Fonts and text sizes of the interface: the system's (Dynamic Type); the chart text
  // has one slider in Chart Display > Advanced (build 11).
  for (wxSlider* sl : {o->m_pSlider_GUI_Factor, o->m_pSlider_Text_Factor, o->m_pSlider_ENCText_Factor})
    if (sl) sl->Hide();
  // Only while the list is still in a group of the page (Screen is a form of its own
  // since 28 Nov 2026: without a sizer, the first group of a page was hidden).
  if (o->m_itemFontElementListBox && o->m_itemFontElementListBox->GetContainingSizer() &&
      page->GetSizer()) {
    std::function<bool(wxSizer*)> hideFonts = [&](wxSizer* sz) {
      for (wxSizerItem* it : sz->GetChildren()) {
        wxSizer* in = it->GetSizer();
        if (!in) continue;
        auto* sb = dynamic_cast<wxStaticBoxSizer*>(in);
        if (sb && (o->m_itemFontElementListBox->GetContainingSizer() == in ||
                   IosParentSizer(in, o->m_itemFontElementListBox->GetContainingSizer()))) {
          sz->Show(in, false, true);
          sb->GetStaticBox()->Hide();
          return true;
        }
        if (hideFonts(in)) return true;
      }
      return false;
    };
    hideFonts(page->GetSizer());
  }
  // Debug in the chart menu: off (context_menu_items.cpp leaves it out as well).
  for (const char* t : {"Physical Screen Width", "Graphics", "Mouse wheel zoom sensitivity",
                        "Enable Debug in root context menu", "User Interface scale factor",
                        "ENC Sounding factor", "ENC Text Scale"})
    IosHideLabel(page, wxGetTranslation(t));
}

void ocpnios_NextPickIsSound(const QString& soundDir, const QString& current);  // file_picker.mm

QString ocpnios_SoundDisplayName(const QString& path);  // file_picker.mm

// OCPNSoundPanel's label is " Audio file name:\n <file>". OpenCPN wraps it at 80 % of the
// Settings window's width; on the first visit after a new installation that window has no
// size yet, and the label kept neither its colon nor the file name. So the label is found
// by its words without the colon (also the full-width colon of Chinese), with runs of
// spaces and line breaks made one space.
static wxString IosSoundSimplify(wxString s) {
  s.Replace(":", " ");
  s.Replace(wxString::FromUTF8("\xEF\xBC\x9A"), " ");  // U+FF1A, full-width colon
  s.Replace("\n", " ");
  s.Replace("\t", " ");
  while (s.Replace("  ", " ")) {
  }
  return s.Trim(true).Trim(false);
}
static wxString IosSoundLabelWord() { return IosSoundSimplify(_("Audio file name:")); }
static bool IosIsSoundLabel(wxStaticText* st) {
  const wxString word = IosSoundLabelWord();
  return !word.empty() && IosSoundSimplify(st->GetLabel()).Contains(word);
}

// The file name in the label: what is left without the label's words.
static wxString IosSoundName(wxStaticText* st) {
  wxString t = IosSoundSimplify(st->GetLabel());
  t.Replace(IosSoundLabelWord(), "");
  return t.Trim(true).Trim(false);
}
// The name the sound list shows ("Three beeps" for beep3.wav).
static QString IosSoundShown(wxStaticText* st) {
  return ocpnios_SoundDisplayName(QString::fromUtf8(IosSoundName(st).utf8_str().data()));
}

// Alarm sounds (OCPNSoundPanel in options.cpp: switch, file name, "Select ... Sound" with
// id 9341, "Test" with id 9342). As in the iOS Settings app (ronde 9): one row "Sound" with
// the file name on the right and a chevron; it opens the iOS list of built-in sounds, which
// plays a sound when tapped (file_picker.mm), so "Test" and the separate name line are gone.
static void IosSoundButtons(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    auto* b = dynamic_cast<wxButton*>(c);
    if (b && b->GetId() == 9341 && !b->GetClientData() && b->GetHandle()) {
      b->SetClientData(b);
      wxWindow* panel = b->GetParent();
      wxStaticText* name = nullptr;
      for (wxWindow* k : panel->GetChildren()) {
        if (auto* st = dynamic_cast<wxStaticText*>(k))
          if (IosIsSoundLabel(st)) name = st;
        if (auto* t = dynamic_cast<wxButton*>(k))
          if (t->GetId() == 9342) t->Hide();
      }
      if (name) name->Hide();
      b->SetLabel(IosText("Sound", "Geluid"));
      QPushButton* q = qobject_cast<QPushButton*>(b->GetHandle());
      q->setProperty("ocpnios_plainbtn", true);
      q->setStyleSheet("QPushButton { background: transparent; color: palette(text); border: none;"
                       " text-align: left; padding: 10px 0px 10px 2px; font-weight: normal; }");
      auto* value = new QLabel(q);
      value->setObjectName("ocpnios_soundname");
      value->setAttribute(Qt::WA_TransparentForMouseEvents);
      // iOS secondary label colour, again when the look changes (day, dark, dusk,
      // night): the placeholder grey was hard to read (Xander, build 10).
      {
        struct ValueColour : QObject {
          QPointer<QLabel> l;
          int look = -1;
          ValueColour(QObject* p, QLabel* lab) : QObject(p), l(lab) {}
          bool eventFilter(QObject*, QEvent* e) override {
            if (e->type() == QEvent::Paint && l && look != ocpnios_UiLook()) {
              look = ocpnios_UiLook();
              l->setStyleSheet(QString("color: %1; background: transparent;")
                                   .arg(ocpnios_SecondaryText()));
            }
            return false;
          }
        };
        auto* vc = new ValueColour(q, value);
        q->installEventFilter(vc);
        value->setStyleSheet(QString("color: %1; background: transparent;")
                                 .arg(ocpnios_SecondaryText()));
        vc->look = ocpnios_UiLook();
      }
      value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
      auto* lay = new QHBoxLayout(q);
      lay->setContentsMargins(0, 0, 4, 0);
      lay->addStretch(1);
      lay->addWidget(value);
      const QString chev = QString::fromUtf8("  \u203A");
      if (name) value->setText(IosSoundShown(name) + chev);
      b->SetMinSize(wxSize(-1, 44));
      // No gap under the row: the button sizer's borders were for the Test button below.
      if (wxSizer* bs = b->GetContainingSizer()) {
        if (wxSizerItem* it = bs->GetItem(b)) it->SetBorder(0);
        for (wxSizer* up = panel->GetSizer(); up;) {
          wxSizerItem* holder = nullptr;
          std::function<wxSizerItem*(wxSizer*)> find = [&](wxSizer* z) -> wxSizerItem* {
            for (wxSizerItem* i : z->GetChildren()) {
              if (i->GetSizer() == bs) return i;
              if (i->GetSizer())
                if (wxSizerItem* r = find(i->GetSizer())) return r;
            }
            return nullptr;
          };
          holder = find(up);
          if (holder) holder->SetBorder(0);
          break;
        }
      }
      wxWeakRef<wxStaticText> nameRef(name);
      QPointer<QLabel> valueRef(value);
      b->Bind(wxEVT_BUTTON, [nameRef, valueRef, chev](wxCommandEvent& e) {
        const wxString dir = g_Platform->GetSharedDataDir() + "sounds";
        // With the current sound, so the list shows its check mark.
        ocpnios_NextPickIsSound(QString::fromUtf8(dir.utf8_str().data()),
                                nameRef ? QString::fromUtf8(IosSoundName(nameRef).utf8_str().data())
                                        : QString());
        e.Skip();
        // OpenCPN sets the new name after the picker returns; not CallAfter (that ran
        // inside the picker's wait). Look until the name changed or the list closed.
        const wxString before = nameRef ? IosSoundName(nameRef) : wxString();
        auto* poll = new QTimer(qApp);
        auto* tries = new int(0);
        QObject::connect(poll, &QTimer::timeout, poll, [=] {
          const bool done = !nameRef || !valueRef || IosSoundName(nameRef) != before;
          if (done && nameRef && valueRef)
            valueRef->setText(IosSoundShown(nameRef) + chev);
          if (done || ++*tries > 600) {  // 600 x 200 ms
            poll->stop();
            poll->deleteLater();
            delete tries;
          }
        });
        poll->start(200);
      });
      panel->Layout();
    }
    if (!c->GetChildren().empty()) IosSoundButtons(c);
  }
}


// The two cards of user standard objects, shown for "Mariner's Standard" only (its
// selection comes after the form is made, SetInitialVectorSettings: also on every fit).
static wxStaticBoxSizer* s_vecObjects[2] = {nullptr, nullptr};
static wxWeakRef<wxStaticBox> s_vecObjectsBox[2];  // the sizers only while these live
static void IosVectorObjectsShown(options* o, wxWindow* page) {
  if (!o->pDispCat || !s_vecObjects[0] || !s_vecObjectsBox[0] || !s_vecObjectsBox[1]) return;
  // Hidden only after the card code has laid the boxes out once (fit_width.cpp,
  // GroupBoxCards): it sets the side margin from the box's position, and a hidden box
  // is at x 0 and got a double margin.
  for (wxStaticBoxSizer* sb : s_vecObjects) {
    QWidget* q = sb->GetStaticBox()->GetHandle();
    if (q && !q->property("ocpnios_boxcard").toBool()) {
      wxWeakRef<wxWindow> wo(o), wp(page);  // Options may be closed by then
      wxTheApp->CallAfter([wo, wp]() {
        if (wo && wp) IosVectorObjectsShown(static_cast<options*>(wo.get()), wp.get());
      });
      return;
    }
  }
  const bool mar = o->pDispCat->GetSelection() == 3;
  if (s_vecObjects[0]->GetStaticBox()->IsShown() == mar) return;
  for (wxStaticBoxSizer* sb : s_vecObjects) {
    sb->ShowItems(mar);
    sb->GetStaticBox()->Show(mar);
  }
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
}

// A control of another Settings page moved onto this one (Chart Display and Screen are
// one page each, Xander 28 Nov 2026). Options keeps its pointer, so it reads and stores
// the setting as before; its events still reach the dialog.
static void IosAdopt(wxWindow* w, wxWindow* to) {
  if (!w || !to) return;
  if (wxSizer* s = w->GetContainingSizer()) s->Detach(w);
  if (w->GetParent() == to) return;
  const bool shown = w->IsShown();
  w->Reparent(to);
  if (QWidget* q = w->GetHandle()) {
    // wxQt puts a child made on a scrolled page in the page's viewport, a reparented one
    // on the scroll area itself, behind the viewport (the Screen page's rows stayed
    // empty): in the viewport as well.
    QWidget* target = to->GetHandle();
    if (auto* sa = qobject_cast<QAbstractScrollArea*>(target)) target = sa->viewport();
    if (target && q->parentWidget() != target) q->setParent(target, q->windowFlags());
    // Qt hides a widget that gets a new parent; wx still thinks it is shown.
    q->setVisible(shown);
  }
}

// A row that opens something (CM93 > Offset, the Inland ECDIS manual): a grey chevron
// on its right, as a navigation row in the iOS Settings app (connections_ios.cpp).
namespace {
class IosChevron : public QObject {
 public:
  explicit IosChevron(QWidget* b) : QObject(b), m_b(b) {
    m_label = new QLabel(QString::fromUtf8("›"), b);
    QFont f = m_label->font();
    f.setPointSizeF(f.pointSizeF() * 1.5);
    m_label->setFont(f);
    m_label->setAttribute(Qt::WA_TransparentForMouseEvents);
    Colour();
    m_label->show();
    b->installEventFilter(this);
  }
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize || ev->type() == QEvent::Show ||
        ev->type() == QEvent::StyleChange) {
      Colour();
      m_label->adjustSize();
      m_label->move(m_b->width() - 16 - m_label->width(),
                    (m_b->height() - m_label->height()) / 2);
      m_label->raise();
    }
    return false;
  }

 private:
  void Colour() {
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    m_label->setStyleSheet(QString("color: %1; background: transparent;")
                               .arg(dark ? "#5a5a5e" : "#c4c4c7"));
  }
  QWidget* m_b;
  QLabel* m_label;
};
}  // namespace

void ocpnios_AddChevron(QWidget* button) {
  if (button) new IosChevron(button);
}

// Building blocks of the one-page forms: cards in a column.
namespace {
struct IosForm {
  options* o;
  wxWindow* page;
  wxBoxSizer* top;
  std::set<wxWindow*> keep;

  wxStaticBoxSizer* Card(const wxString& title) {
    auto* sb = new wxStaticBoxSizer(wxVERTICAL, page, title);
    // Made after the controls it holds: behind them, or its card covers them.
    sb->GetStaticBox()->Lower();
    top->Add(sb, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
    return sb;
  }
  // A card that belongs to the one above it: no heading, and no room for one.
  wxStaticBoxSizer* PlainCard() {
    wxStaticBoxSizer* sb = Card("");
    IosNoHeadingLine(sb);
    return sb;
  }
  wxStaticText* Label(const wxString& text) {
    auto* t = new wxStaticText(page, wxID_ANY, text);
    keep.insert(t);
    return t;
  }
  void Switches(wxStaticBoxSizer* sb, std::initializer_list<wxCheckBox*> list) {
    for (wxCheckBox* c : list)
      if (c) {
        IosAdopt(c, page);
        sb->Add(c, 0, wxEXPAND | wxALL, 4);
        keep.insert(c);
      }
  }
  // "label ... value" rows; the form code lays them out as iOS rows.
  wxFlexGridSizer* Grid(wxStaticBoxSizer* sb) {
    auto* g = new wxFlexGridSizer(2);
    g->AddGrowableCol(1, 1);
    // The labels in line with the switches and sliders of the other rows (4 pt).
    sb->Add(g, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
    return g;
  }
  void ValueRow(wxFlexGridSizer* g, const wxString& label, wxWindow* ctrl) {
    if (!ctrl) return;
    IosAdopt(ctrl, page);
    g->Add(Label(label), o->labelFlags);
    keep.insert(ctrl);
    g->Add(ctrl, o->inputFlags);
  }
  // A slider with its value under its label, as wide as the card (the value as in
  // fit_width.cpp, SliderRow). Label and slider side by side left little room for either
  // on an iPhone; a value beside the label made the label wrap early.
  void SliderRow(wxStaticBoxSizer* sb, const wxString& label, wxSlider* sl) {
    if (!sl) return;
    IosAdopt(sl, page);
    auto* col = new wxBoxSizer(wxVERTICAL);
    wxStaticText* lab = Label(label);
    // Label and slider are one row of the card (fit_width.cpp, BoxLines).
    if (QWidget* q = lab->GetHandle()) q->setProperty("ocpnios_onerow", true);
    // Room above it as between rows: after a two-line label above (Vector Charts, "Aantal
    // kleuren voor diepteweergave") 8 left the two labels touching (Xander, build 12.1).
    col->Add(lab, 0, wxTOP, 14);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    col->Add(row, 0, wxEXPAND);
    sl->Show();
    sl->SetMinSize(wxSize(100, -1));
    sl->SetMaxSize(wxSize(-1, -1));
    if (QWidget* q = sl->GetHandle()) {
      q->setMinimumWidth(0);
      q->setMaximumWidth(QWIDGETSIZE_MAX);
      q->setProperty("ocpnios_noclamp", true);  // fit_width.cpp: no width cap
      // IosFitPage leaves its width to the row (it made it as wide as the page and the
      // value went under it with large text).
      q->setProperty("ocpnios_rowslider", true);
    }
    row->Add(sl, 1, wxALIGN_CENTER_VERTICAL);
    auto* value = new wxStaticText(page, wxID_ANY, wxString::Format("%d", sl->GetValue()),
                                   wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT);
    value->SetForegroundColour(wxColour(0x8e, 0x8e, 0x93));
    ocpnios_KeepColour(value->GetHandle(), QColor(0x8e, 0x8e, 0x93));
    if (QWidget* q = value->GetHandle()) q->setProperty("ocpnios_nowrap", true);
    value->SetMinSize(wxSize(value->GetTextExtent("-88").x + 4, -1));
    row->Add(value, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
    keep.insert(value);
    if (auto* qs = qobject_cast<QSlider*>(sl->GetHandle())) {
      // Also when Options sets the stored value after the page was built.
      wxWeakRef<wxSlider> ws(sl);
      wxWeakRef<wxStaticText> wv(value);
      QObject::connect(qs, &QSlider::valueChanged, value->GetHandle(), [ws, wv](int) {
        if (ws && wv) wv->SetLabel(wxString::Format("%d", ws->GetValue()));
      });
    }
    // A little room above and below, as the other rows (it stood against the row of
    // choices above it in Vector Charts).
    sb->Add(col, 0, wxEXPAND | wxALL, 4);
    keep.insert(sl);
  }
  // "label ... field unit" on one line.
  void FieldRow(wxStaticBoxSizer* sb, wxWindow* label, wxWindow* field, wxWindow* unit) {
    if (!field) return;
    for (wxWindow* w : {label, field, unit})
      if (w) {
        IosAdopt(w, page);
        w->Show();
        keep.insert(w);
      }
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    if (label) row->Add(label, 1, wxALIGN_CENTER_VERTICAL);
    row->Add(field, 0, wxALIGN_CENTER_VERTICAL);
    if (unit) row->Add(unit, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 8);
    sb->Add(row, 0, wxEXPAND | wxALL, 4);
  }
  wxStaticText* Note(const wxString& text) {
    auto* t = new wxStaticText(page, wxID_ANY, text);
    t->SetForegroundColour(wxColour(142, 142, 147));
    ocpnios_KeepColour(t->GetHandle(), QColor(142, 142, 147));
    wxFont f = t->GetFont();
    f.SetPointSize(std::max(9, f.GetPointSize() - 2));
    t->SetFont(f);
    top->Add(t, 0, wxLEFT | wxRIGHT | wxTOP, 24);
    if (QWidget* q = t->GetHandle()) q->setProperty("ocpnios_footnote", true);
    keep.insert(t);
    return t;
  }
  // The new sizer in place of the page's own (its old sizers go, with their group
  // boxes; windows stay); everything not in the form out of sight.
  void Finish() {
    top->AddSpacer(32);  // room below the last card, as in the iOS Settings app
    page->SetSizer(top, true);
    std::set<wxWindow*> fresh(keep);
    std::function<void(wxSizer*)> mark = [&](wxSizer* sz) {
      if (auto* sb = dynamic_cast<wxStaticBoxSizer*>(sz)) fresh.insert(sb->GetStaticBox());
      for (wxSizerItem* it : sz->GetChildren()) {
        if (it->GetWindow()) fresh.insert(it->GetWindow());
        if (it->GetSizer()) mark(it->GetSizer());
      }
    };
    mark(top);
    for (wxWindow* c : page->GetChildren())
      if (!fresh.count(c)) c->Hide();
  }
};
}  // namespace

// "Crash Reports" on About and Repair: the answer to the question at the first start
// (crash_report.mm), to be changed here. Counts at once, as every setting.
static void IosCrashCard(wxWindow* page, wxBoxSizer* col) {
  auto* box = new wxStaticBoxSizer(wxVERTICAL, page, IosText("Crash Reports", "Crashrapporten"));
  auto* sw = new wxCheckBox(page, wxID_ANY, IosText("Send Automatically", "Automatisch sturen"));
  sw->SetValue(ocpnios_CrashAuto());
  sw->Bind(wxEVT_CHECKBOX, [](wxCommandEvent& e) { ocpnios_SetCrashAuto(e.IsChecked()); });
  s_crashAuto = sw;
  box->Add(sw, 0, wxEXPAND | wxALL, 4);
  box->GetStaticBox()->Lower();
  col->Add(box, 0, wxEXPAND | wxTOP, 16);
  // In the page's own column: in a sizer of its own the note got a card around it.
  IosForm f{nullptr, page, col, {}};
  f.Note(IosText("After an unexpected stop a report goes to the developer at the next start. Your position, routes and charts are not sent.",
                 "Na een onverwachte stop gaat bij de volgende start een rapport naar de ontwikkelaar. Je positie, routes en kaarten worden niet meegestuurd."));
}

void ocpnios_OpenCm93Offset();  // dialogs_ios.cpp

// Chart Display as one page (Xander, 28 Nov 2026; before: General, Advanced and Vector
// Chart Display): All charts, Raster charts, Vector charts, CM93. Built on the vector
// page; the controls of General and Advanced move onto it. Groups with a grey header on
// white cards; the choices open the iOS menu with a check mark (touch_ui.cpp). The list
// of user standard objects is a card of switches that grows with its content and is
// only there for "Mariner's Standard", the only category that uses it.
static void IosChartDisplayForm(options* o) {
  auto* page = dynamic_cast<wxScrolledWindow*>(o->ps57Ctl);
  if (!page || page->GetName() == "ocpnios_chart_form") return;
  if (!o->pDispCat || !o->pCheck_SOUNDG || !o->pPointStyle || !o->pCDOQuilting) return;
  page->SetName("ocpnios_chart_form");
  IosForm f{o, page, new wxBoxSizer(wxVERTICAL), {}};

  // All charts.
  wxStaticBoxSizer* all = f.Card(IosText("All Charts", "Alle kaarten"));
  f.Switches(all, {o->pCBLookAhead, o->pCDOQuilting, o->pPreserveScale,
                   o->pEnableZoomToCursor, o->pSDisplayGrid, o->pCDOOutlines,
                   o->pSDepthUnits, o->pHiconColors});
  // Chart text size (see ocpnios_ApplyChartTextSize), the size of the depth soundings
  // on their own (OCI-35), and the size of the chart objects.
  {
    wxStaticBoxSizer* sizes = f.PlainCard();
    if (o->m_pSlider_ENCText_Factor && o->m_pSlider_Text_Factor) {
      for (wxSlider* hidden : {o->m_pSlider_ENCText_Factor, o->m_pSlider_Text_Factor})
        hidden->SetRange(-5, 10);
      auto* sl = new wxSlider(page, wxID_ANY, std::clamp(g_ENCTextScaleFactor, -5, 10), -5, 10);
      f.SliderRow(sizes, IosText("Chart text size", "Tekstgrootte op de kaart"), sl);
      sl->Bind(wxEVT_SLIDER, [o, sl](wxCommandEvent& e) {
        e.Skip();  // Options applies it a moment later (direct apply)
        const int v = sl->GetValue();
        o->m_pSlider_ENCText_Factor->SetValue(v);
        ocpnios_ApplyChartTextSize(v);
      });
      auto* depth =
          new wxSlider(page, wxID_ANY, std::clamp(g_ENCSoundingScaleFactor, -5, 10), -5, 10);
      f.SliderRow(sizes, IosText("Depth soundings", "Dieptecijfers"), depth);
      depth->Bind(wxEVT_SLIDER, [o, depth](wxCommandEvent& e) {
        e.Skip();
        o->m_pSlider_Text_Factor->SetValue(depth->GetValue());
      });
    }
    f.SliderRow(sizes, _("Chart Object scale factor"), o->m_pSlider_Chart_Factor);
  }
  // Course up: the time over which the course is averaged (IosCourseUpDamping shows it
  // only when the chart is course up or head up).
  if (o->pCOGUPUpdateSecs) {
    s_advDamping = f.PlainCard();
    s_advDampingBox = s_advDamping->GetStaticBox();
    f.FieldRow(s_advDamping, f.Label(IosText("Course-up damping", "Demping bij koers-boven")),
               o->pCOGUPUpdateSecs, f.Label(_("seconds")));
    s_advDampingNote = f.Note(IosText("Course averaged over this time",
                                      "Koers gemiddeld over deze tijd"));
  }
  const wxString weighting = _("Chart Zoom/Scale Weighting");

  // Raster charts.
  if (o->m_pSlider_Zoom_Raster) {
    wxStaticBoxSizer* raster = f.Card(IosText("Raster Charts", "Rasterkaarten"));
    f.SliderRow(raster, weighting, o->m_pSlider_Zoom_Raster);
    f.Note(IosText("Lower: less detailed charts at the same zoom. Higher: more detail.",
                   "Lager: minder gedetailleerde kaart bij dezelfde zoom. Hoger: meer detail."));
  }

  // Vector charts.
  wxStaticBoxSizer* vec = f.Card(IosText("Vector Charts", "Vectorkaarten"));
  {
    wxFlexGridSizer* g = f.Grid(vec);
    f.ValueRow(g, _("Display Category"), o->pDispCat);
    f.ValueRow(g, _("Graphics Style"), o->pPointStyle);
    f.ValueRow(g, _("Boundaries"), o->pBoundStyle);
    f.ValueRow(g, _("Colors"), o->p24Color);
  }
  f.SliderRow(vec, weighting, o->m_pSlider_Zoom_Vector);
  f.Switches(vec, {o->pInlandEcdis});
  if (wxWindow* manual = wxWindow::FindWindowById(ID_BUTTONECDISHELP, o)) {
    IosAdopt(manual, page);
    manual->Show();
    // The same name as the switch above it (the core says "Binnenland" for the manual).
    manual->SetLabel(IosText("Inland ECDIS manual", "Inland ECDIS-handleiding"));
    vec->Add(manual, 0, wxEXPAND | wxALL, 4);
    f.keep.insert(manual);
    if (QWidget* q = manual->GetHandle()) new IosChevron(q);
  }
  f.Switches(f.Card(IosText("Chart data", "Kaartgegevens")), {o->pCheck_SOUNDG, o->pCheck_META});
  f.Switches(f.Card(_("Buoys/Lights")),
             {o->pCheck_ATONTEXT, o->pCheck_LDISTEXT, o->pCheck_XLSECTTEXT});
  f.Switches(f.Card(_("Chart Texts")),
             {o->pCheck_NATIONALTEXT, o->pCheck_SHOWIMPTEXT, o->pCheck_DECLTEXT});
  f.Switches(f.Card(_("Chart Detail")), {o->pCheck_SCAMIN, o->pCheck_SuperSCAMIN});
  {
    wxStaticBoxSizer* depths = f.Card(IosText("Depths", "Dieptes"));
    f.FieldRow(depths, f.Label(_("Shallow Depth")), o->m_ShallowCtl, o->m_depthUnitsShal);
    f.FieldRow(depths, f.Label(_("Safety Depth")), o->m_SafetyCtl, o->m_depthUnitsSafe);
    f.FieldRow(depths, f.Label(_("Deep Depth")), o->m_DeepCtl, o->m_depthUnitsDeep);
    // The three fields one width, for five figures (each was as wide as its own value:
    // 19.69 stood out on an iPad).
    for (wxTextCtrl* t : {o->m_ShallowCtl, o->m_SafetyCtl, o->m_DeepCtl})
      if (t && t->GetHandle()) {
        const int w = QFontMetrics(t->GetHandle()->font()).horizontalAdvance("000.00") + 24;
        t->GetHandle()->setProperty("ocpnios_origmin", w);
        t->SetMinSize(wxSize(w, t->GetMinSize().y));
        t->SetMaxSize(wxSize(w, -1));
      }
  }
  wxStaticBoxSizer* objects = f.Card(_("User Standard Objects"));
  for (wxButton* b : {o->itemButtonSelectList, o->itemButtonClearList, o->itemButtonSetStd})
    if (b) {
      objects->Add(b, 0, wxEXPAND | wxALL, 4);
      f.keep.insert(b);
    }
  // The object classes on their own card below the actions.
  wxStaticBoxSizer* objList = f.Card("");
  if (wxWindow* list = wxWindow::FindWindowById(ID_CHECKLISTBOX, page)) {
    objList->Add(list, 0, wxEXPAND);
    f.keep.insert(list);
    // Not a scrolling box inside the page: as tall as its rows (set again when the
    // rows are filled, IosVectorObjectsHeight).
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(list)) sw->SetScrollRate(0, 0);
  }

  // CM93.
  {
    wxStaticBoxSizer* cm93 = f.Card("CM93");
    f.SliderRow(cm93, _("CM93 Detail level"), o->m_pSlider_CM93_Zoom);
    // The cell offsets: a window of their own (the chart menu has it too, with a single
    // CM93 chart on screen).
    auto* offset = new wxButton(page, wxID_ANY, IosText("Offset", "Offset"));
    cm93->Add(offset, 0, wxEXPAND | wxALL, 4);
    f.keep.insert(offset);
    if (QWidget* q = offset->GetHandle()) new IosChevron(q);
    offset->Bind(wxEVT_BUTTON, [o](wxCommandEvent&) {
      // Settings closes first (Done), then the offset window opens.
      wxCommandEvent done(wxEVT_BUTTON, o->m_OKButton->GetId());
      done.SetEventObject(o->m_OKButton);
      o->m_OKButton->GetEventHandler()->ProcessEvent(done);
      wxTheApp->CallAfter([]() { ocpnios_OpenCm93Offset(); });
    });
  }
  f.Finish();
  // Options sizes the dialog from this page's sizer (RecalculateSize): the new one, the
  // old one is gone (it crashed on an iPad, where it is used).
  o->vectorPanel = f.top;

  s_vecObjects[0] = objects;
  s_vecObjects[1] = objList;
  s_vecObjectsBox[0] = objects->GetStaticBox();
  s_vecObjectsBox[1] = objList->GetStaticBox();
  o->pDispCat->Bind(wxEVT_CHOICE, [o, page](wxCommandEvent& e) {
    IosVectorObjectsShown(o, page);
    e.Skip();
  });
}

wxStaticBoxSizer* ocpnios_StatusFieldsCard(wxWindow* page);                 // status_panel.cpp
void ocpnios_StatusStyleRow(wxWindow* page, wxSizer* into);                  // status_panel.cpp
void ocpnios_ToolbarModeRow(wxWindow* page, wxSizer* into, wxWindow* secs);  // toolbar_ios.cpp
void ocpnios_ToolbarBarsRow(wxWindow* page, wxSizer* into);                  // toolbar_ios.cpp
void ocpnios_ToolbarButtonsCard(wxWindow* page, wxSizer* into, int border);  // toolbar_ios.cpp

// Screen as one page (Xander, 28 Nov 2026; before: General, Status Bar and Toolbar):
// Language, Toolbar, Status bar, Chart bar, Chart buttons, Chart panes. Built on the
// general page; the controls of Chart Display > General and Advanced that are about the
// screen move onto it. Ships' bells went to Alerts and Sounds, the size of the own ship
// to Own Ship and AIS, the chart colours and Inland ECDIS to Chart Display.
static void IosScreenForm(options* o) {
  wxWindow* page = o->m_itemLangListBox ? o->m_itemLangListBox->GetParent() : nullptr;
  if (!page || page->GetName() == "ocpnios_screen_form") return;
  if (!o->pShowStatusBar || !o->pShowChartBar || !o->pToolbarHideSecs) return;
  page->SetName("ocpnios_screen_form");
  IosForm f{o, page, new wxBoxSizer(wxVERTICAL), {}};

  {
    wxStaticBoxSizer* lang = f.PlainCard();
    wxFlexGridSizer* g = f.Grid(lang);
    o->m_itemLangListBox->SetName("ocpnios_choicerow");  // IosChoiceRow: already a row
    f.ValueRow(g, _("Language"), o->m_itemLangListBox);
  }
  {
    wxStaticBoxSizer* bar = f.Card(ocpnios_ToolbarPageTitle());
    // The seconds after which it hides, under "Automatically". OpenCPN's own switch
    // (Enable Toolbar auto-hide) stays hidden: the segment sets it.
    ocpnios_SetAutoHideCheckbox(o->pToolbarAutoHideCB);
    o->pToolbarAutoHideCB->SetValue(g_bAutoHideToolbar);
    ocpnios_ToolbarModeRow(page, bar, o->pToolbarHideSecs);
    f.FieldRow(bar, f.Label(IosText("Hide after (seconds)", "Verbergen na (seconden)")),
               o->pToolbarHideSecs, nullptr);
    ocpnios_ToolbarBarsRow(page, bar);
    ocpnios_ToolbarButtonsCard(page, f.top, 8);
  }
  {
    wxStaticBoxSizer* status = f.Card(ocpnios_StatusPageTitle());
    f.Switches(status, {o->pShowStatusBar});
    ocpnios_StatusStyleRow(page, status);
    f.Switches(status, {o->pSLiveETA});
    // The core pads the label with spaces for the desktop grid; they made it wrap.
    if (o->m_Text_def_boat_speed)
      o->m_Text_def_boat_speed->SetLabel(
          wxString(o->m_Text_def_boat_speed->GetLabel()).Strip(wxString::both));
    f.FieldRow(status, o->m_Text_def_boat_speed, o->pSDefaultBoatSpeed, nullptr);
    wxStaticBoxSizer* fields = ocpnios_StatusFieldsCard(page);
    fields->GetStaticBox()->Lower();
    f.top->Add(fields, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
  }
  // Under its own heading "Chart bar" the switch needs no more than this (the core's
  // text ends in a full stop).
  if (o->pChartBarEX) o->pChartBarEX->SetLabel(IosText("Extended information", "Uitgebreide informatie"));
  {
    wxStaticBoxSizer* chartBar = f.Card(IosText("Chart Bar", "Kaartbalk"));
    f.Switches(chartBar, {o->pShowChartBar, o->pChartBarEX});
    // Text in the keys (B-27): none, the chart type, or the type and its scale.
    auto* text = new wxChoice(page, wxID_ANY);
    text->Append(IosText("None", "Geen"));
    text->Append(IosText("Type", "Type"));
    text->Append(IosText("Type and Scale", "Type en schaal"));
    text->SetSelection(ocpnios_ChartBarTextMode());
    text->SetName("ocpnios_choicerow");
    text->Bind(wxEVT_CHOICE, [](wxCommandEvent& e) {
      e.Skip();
      ocpnios_SetChartBarTextMode(e.GetSelection());
    });
    f.ValueRow(f.Grid(chartBar), IosText("Text in Chart Bar", "Tekst in kaartbalk"), text);
  }
  f.Switches(f.Card(IosText("Chart Buttons", "Kaartknoppen")), {o->pShowCompassWin});
  // One or two chart panes (only where the screen is large enough, options.cpp).
  if (o->m_sconfigSelect_single && o->m_sconfigSelect_twovertical) {
    wxStaticBoxSizer* panes = f.Card(IosText("Chart Panes", "Kaartvensters"));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    for (wxWindow* w : std::initializer_list<wxWindow*>{o->m_sconfigSelect_single,
                                                         o->m_sconfigSelect_twovertical}) {
      IosAdopt(w, page);
      w->Show();
      row->Add(w, 0, wxRIGHT, 16);
      f.keep.insert(w);
    }
    panes->Add(row, 0, wxALL, 6);
  }
  f.Finish();
  o->m_itemBoxSizerFontPanel = f.top;  // the old sizer is gone (OnFontChoice lays it out)
}

// Ships' bells under Alerts and Sounds, the size of the own ship under Own Ship and AIS
// (Xander, 28 Nov 2026): a card at the end of each page.
static void IosMovedSettings(options* o, wxListbook* lb) {
  auto addCard = [&](wxWindow* page, const wxString& title,
                     std::function<void(IosForm&, wxStaticBoxSizer*)> fill) {
    if (!page || !page->GetSizer()) return;
    IosForm f{o, page, nullptr, {}};
    auto* sb = new wxStaticBoxSizer(wxVERTICAL, page, title);
    sb->GetStaticBox()->Lower();
    // The same margins as the group above it (Sounds: 4 pt more than elsewhere).
    int flags = wxEXPAND | wxLEFT | wxRIGHT | wxTOP, border = 8;
    const wxSizerItemList& items = page->GetSizer()->GetChildren();
    for (auto it = items.rbegin(); it != items.rend(); ++it)
      if ((*it)->IsSizer() && dynamic_cast<wxStaticBoxSizer*>((*it)->GetSizer())) {
        flags = (*it)->GetFlag() | wxEXPAND;
        border = (*it)->GetBorder();
        break;
      }
    page->GetSizer()->Add(sb, 0, flags, border);
    fill(f, sb);
    page->Layout();
  };
  wxWindow* sounds = IosPageByTitle(lb, "Sounds");
  if (o->pPlayShipsBells && sounds && o->pPlayShipsBells->GetParent() != sounds)
    addCard(sounds, IosText("Ship's Bells", "Scheepsklok"),
            [&](IosForm& f, wxStaticBoxSizer* sb) { f.Switches(sb, {o->pPlayShipsBells}); });
  wxWindow* ship = IosPageByTitle(lb, "Own ship");
  if (o->m_pSlider_Ship_Factor && ship && o->m_pSlider_Ship_Factor->GetParent() != ship)
    addCard(ship, IosText("Size on the Chart", "Grootte op de kaart"),
            [&](IosForm& f, wxStaticBoxSizer* sb) {
              f.SliderRow(sb, _("Ship scale factor"), o->m_pSlider_Ship_Factor);
            });
}

// Own Ship and AIS as one page (Xander, 28 Nov 2026; before: the tabs Own Ship, AIS Targets
// and MMSI Properties): the groups of AIS Targets move under those of Own Ship, as they
// are (each keeps its card and header); MMSI Properties, a list of its own, becomes a row
// with a chevron below them (the hub of IosChartsHub). The AIS page stays, empty, so the
// core finds its controls where it expects them by pointer.
static void IosOwnShipAisForm(wxListbook* lb) {
  wxWindow* ship = IosPageByTitle(lb, "Own ship");
  wxWindow* ais = IosPageByTitle(lb, "AIS Targets");
  if (!ship || !ais || !ship->GetSizer() || !ais->GetSizer() ||
      ais->GetName() == "ocpnios_ais_moved")
    return;
  ais->SetName("ocpnios_ais_moved");
  // The windows to the Own Ship page, staying in their sizers (IosAdopt takes them out).
  std::vector<wxWindow*> kids(ais->GetChildren().begin(), ais->GetChildren().end());
  for (wxWindow* w : kids) {
    if (w->IsTopLevel()) continue;
    const bool shown = w->IsShown();
    w->Reparent(ship);
    if (QWidget* q = w->GetHandle()) {
      QWidget* target = ship->GetHandle();
      if (auto* sa = qobject_cast<QAbstractScrollArea*>(target)) target = sa->viewport();
      if (target && q->parentWidget() != target) q->setParent(target, q->windowFlags());
      q->setVisible(shown);
    }
  }
  // The groups to the end of the Own Ship sizer, with their own margins.
  wxSizer* from = ais->GetSizer();
  wxSizer* to = ship->GetSizer();
  while (!from->GetChildren().empty()) {
    wxSizerItem* it = from->GetItem((size_t)0);
    const int flag = it->GetFlag(), border = it->GetBorder(), prop = it->GetProportion();
    if (wxSizer* sz = it->GetSizer()) {
      from->Detach((size_t)0);
      // "Display" is also a group of Own Ship: this one is the AIS display.
      if (auto* sb = dynamic_cast<wxStaticBoxSizer*>(sz))
        if (sb->GetStaticBox()->GetLabel() == _("Display"))
          sb->GetStaticBox()->SetLabel(IosText("AIS Display", "AIS-weergave"));
      to->Add(sz, prop, flag, border);
    } else if (wxWindow* w = it->GetWindow()) {
      from->Detach((size_t)0);
      to->Add(w, prop, flag, border);
    } else {
      from->Remove(0);  // a spacer
    }
  }
  ship->Layout();
  ais->Layout();
}

// Tide data sets: swipe a row for Delete (it waits for Done), instead of selecting it and
// pressing "Remove Selected" below the list.
// A tide data set as a row of the mockup of Charts and Tides (28 Nov 2026): a wave
// symbol on a teal tile, the file's name and under it in grey whether it came with the
// app or is the user's own file.
namespace {
class TideRowDelegate : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& ix) const override {
    QSize s = QStyledItemDelegate::sizeHint(opt, ix);
    s.setHeight(std::max(56, ocpnios_TextPx(17) + ocpnios_TextPx(13) + 22));
    return s;
  }
  void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& ix) const override {
    const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
    const QRect r = opt.rect;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const int tile = 29;
    const QRectF tr(r.left() + 12, r.center().y() - tile / 2.0, tile, tile);
    QPainterPath rr;
    rr.addRoundedRect(tr, 6.5, 6.5);
    p->fillPath(rr, QColor(0x30, 0xb0, 0xc7));
    const QImage sym = ocpnios_SymbolImage("water.waves", 15);
    if (!sym.isNull()) {
      const QSizeF ss = QSizeF(sym.size()) / sym.devicePixelRatio();
      p->drawImage(QRectF(tr.center().x() - ss.width() / 2, tr.center().y() - ss.height() / 2,
                          ss.width(), ss.height()),
                   sym);
    }
    const QString path = ix.data().toString();
    const QString name = path.contains('/') ? QFileInfo(path).fileName() : path;
    const bool builtIn = !path.contains('/') ||
                         path.startsWith(QCoreApplication::applicationDirPath());
    const QString sub = QString::fromUtf8(
        (builtIn ? IosText("Built in", "Ingebouwd") : IosText("Own file", "Eigen bestand"))
            .utf8_str()
            .data());
    const int x0 = int(tr.right()) + 12, room = r.right() - x0 - 12;
    QFont f = opt.font;
    QFont sf = f;
    sf.setPixelSize(std::max(11, ocpnios_TextPx(13)));
    const QFontMetrics fm(f), sm(sf);
    const int h = fm.height() + 2 + sm.height();
    const int y = r.top() + (r.height() - h) / 2;
    p->setFont(f);
    p->setPen(dark ? QColor(0xf2, 0xf2, 0xf7) : QColor(0x1c, 0x1c, 0x1e));
    p->drawText(QRect(x0, y, room, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                fm.elidedText(name, Qt::ElideMiddle, room));
    p->setFont(sf);
    p->setPen(QColor(0x8e, 0x8e, 0x93));
    p->drawText(QRect(x0, y + fm.height() + 2, room, sm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                sub);
    // The line under a row starts at the text, as in iOS.
    if (ix.row() + 1 < ix.model()->rowCount()) {
      QPen pen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8));
      pen.setWidthF(0.6);
      p->setPen(pen);
      p->drawLine(QPointF(x0, r.bottom() + 0.5), QPointF(r.right(), r.bottom() + 0.5));
    }
    p->restore();
  }
};
}  // namespace

static void IosTideRows(options* o, wxWindow* page) {
  auto* lc = dynamic_cast<wxListCtrl*>(wxWindow::FindWindowById(ID_TIDESELECTED, page));
  if (!lc) return;
  wxWindow* btn = wxWindow::FindWindowById(ID_TCDATADEL, page);
  if (btn) btn->Hide();
  auto* view = qobject_cast<QAbstractItemView*>(lc->GetHandle());
  // Text in the colour of the current look (the list kept a dark grey from the desktop
  // palette: hardly readable on a dark card).
  if (view) {
    const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
    QPalette pal = view->palette();
    pal.setColor(QPalette::Text, dark ? QColor(0xf2, 0xf2, 0xf7) : QColor(0x1c, 0x1c, 0x1e));
    view->setPalette(pal);
    lc->SetTextColour(dark ? wxColour(0xf2, 0xf2, 0xf7) : wxColour(0x1c, 0x1c, 0x1e));
    // A long file name in the middle shortened, not cut at the right edge.
    view->setTextElideMode(Qt::ElideMiddle);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The core sets the column to its longest name (options.cpp); here the visible width.
    // After the page has its width (this runs before the list is laid out).
    wxWeakRef<wxListCtrl> lr(lc);
    QPointer<QAbstractItemView> vr(view);
    QTimer::singleShot(0, [lr, vr]() {
      if (!lr || !vr) return;
      const int w = vr->viewport()->width();
      // Stretch: the layout code set the width of the longest name again afterwards.
      if (auto* tv = qobject_cast<QTreeView*>(vr.data()))
        if (QHeaderView* h = tv->header()) {
          h->setStretchLastSection(true);
          h->setSectionResizeMode(0, QHeaderView::Stretch);
          tv->setProperty("ocpnios_treecol", true);
        }
      if (w > 100 && lr->GetColumnCount() > 0 && lr->GetColumnWidth(0) != w)
        lr->SetColumnWidth(0, w);
    });
    for (long i = 0; i < lc->GetItemCount(); i++)
      lc->SetItemTextColour(i, dark ? wxColour(0xf2, 0xf2, 0xf7) : wxColour(0x1c, 0x1c, 0x1e));
  }
  if (view && !dynamic_cast<TideRowDelegate*>(view->itemDelegate())) {
    view->setItemDelegate(new TideRowDelegate(view));
    lc->InvalidateBestSize();
  }
  wxWeakRef<wxWindow> wb(btn);
  ocpnios_SwipeRows(
      view,
      [lc, wb](int row) {
        if (!wb || row < 0 || row >= lc->GetItemCount()) return;
        for (long i = 0; i < lc->GetItemCount(); i++)
          lc->SetItemState(i, i == row ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
        wxCommandEvent press(wxEVT_BUTTON, wb->GetId());
        press.SetEventObject(wb.get());
        wb->GetEventHandler()->ProcessEvent(press);
      },
      nullptr, true);
}

// MMSI properties (AIS filters): swipe a row for Delete (waits for Done) and Edit,
// instead of a long press for a menu with the two.
// MMSI Properties as an iOS list (ronde 9): the desktop table had seven columns with a
// header row, also above an empty list. One row per MMSI: the ship's name (or the MMSI)
// and below it in grey the MMSI, the track mode and the switches that are on, by the
// names of their columns. An empty list says so.
namespace {
class MmsiRowDelegate : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& ix) const override {
    const QFontMetrics fm(o.font);
    return QSize(QStyledItemDelegate::sizeHint(o, ix).width(), fm.height() * 2 + 22);
  }
  void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& ix) const override {
    const QAbstractItemModel* m = ix.model();
    auto cell = [&](int c) { return m->index(ix.row(), c, ix.parent()).data().toString().trimmed(); };
    const QString mmsi = cell(0), name = cell(5);
    QStringList sub;
    if (!name.isEmpty()) sub << mmsi;
    if (!cell(1).isEmpty()) sub << cell(1);
    for (int c : {2, 3, 4, 6})
      if (cell(c) == "X") sub << m->headerData(c, Qt::Horizontal).toString();
    const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
    p->save();
    if (o.state & QStyle::State_Selected)
      p->fillRect(o.rect, dark ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea));
    const QRect r = o.rect.adjusted(16, 0, -12, 0);
    QFont small = o.font;
    small.setPointSizeF(small.pointSizeF() * 0.85);
    const QFontMetrics fm(o.font), sm(small);
    const int top = r.top() + (r.height() - fm.height() - sm.height() - 2) / 2;
    p->setFont(o.font);
    p->setPen(dark ? QColor(0xf2, 0xf2, 0xf7) : QColor(0x1c, 0x1c, 0x1e));
    p->drawText(QRect(r.left(), top, r.width(), fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                fm.elidedText(name.isEmpty() ? mmsi : name, Qt::ElideRight, r.width()));
    p->setFont(small);
    p->setPen(QColor(0x8e, 0x8e, 0x93));
    p->drawText(QRect(r.left(), top + fm.height() + 2, r.width(), sm.height()),
                Qt::AlignLeft | Qt::AlignVCenter,
                sm.elidedText(sub.join(QString::fromUtf8(" \u00b7 ")), Qt::ElideRight, r.width()));
    p->setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6));
    p->drawLine(QPointF(r.left(), o.rect.bottom() + 0.5), QPointF(o.rect.right(), o.rect.bottom() + 0.5));
    p->restore();
  }
};
}  // namespace

static void IosMmsiRows(QAbstractItemView* view) {
  auto* tv = qobject_cast<QTreeView*>(view);
  if (!tv || tv->property("ocpnios_mmsirows").toBool()) return;
  tv->setProperty("ocpnios_mmsirows", true);
  if (QHeaderView* h = tv->header()) {
    h->hide();
    for (int c = 1; c < h->count(); c++) tv->setColumnHidden(c, true);
    h->setStretchLastSection(false);
    h->setSectionResizeMode(0, QHeaderView::Stretch);
  }
  tv->setItemDelegateForColumn(0, new MmsiRowDelegate(tv));
  tv->setUniformRowHeights(true);
  const QString text = QString::fromUtf8(
      ocpnios_Tr("No MMSI properties", "Geen MMSI-eigenschappen").utf8_str().data());
  auto* label = new QLabel(text, tv->viewport());
  label->setAlignment(Qt::AlignCenter);
  label->setAttribute(Qt::WA_TransparentForMouseEvents);
  label->setStyleSheet("QLabel { color: #8e8e93; background: transparent; }");
  QPointer<QTreeView> v(tv);
  QPointer<QLabel> lb(label);
  tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  auto update = [v, lb]() {
    if (!v || !lb) return;
    lb->setGeometry(v->viewport()->rect());
    lb->setVisible(!v->model() || v->model()->rowCount() == 0);
    // wx sets the column widths again (and shows the columns): one column, no sideways
    // scrolling (a swipe moved the table instead of showing Delete).
    if (QHeaderView* h = v->header()) {
      for (int c = 1; c < h->count(); c++)
        if (!v->isColumnHidden(c)) v->setColumnHidden(c, true);
      if (h->sectionResizeMode(0) != QHeaderView::Stretch)
        h->setSectionResizeMode(0, QHeaderView::Stretch);
    }
    if (v->horizontalScrollBar() && v->horizontalScrollBar()->value())
      v->horizontalScrollBar()->setValue(0);
  };
  QObject::connect(tv->horizontalScrollBar(), &QScrollBar::valueChanged, tv, [v](int x) {
    if (v && x) v->horizontalScrollBar()->setValue(0);
  });
  // A virtual list: rows change without a model signal to rely on.
  auto* t = new QTimer(label);
  QObject::connect(t, &QTimer::timeout, label, update);
  t->start(500);
  update();
}

static void IosMmsiSwipe(options* o, wxWindow* page) {
  if (!o->pPropsPanel || !page->IsDescendant(o->pPropsPanel)) return;
  MMSIListCtrl* lc = o->pPropsPanel->m_pListCtrlMMSI;
  if (!lc) return;
  auto* view = qobject_cast<QAbstractItemView*>(lc->GetHandle());
  IosMmsiRows(view);
  auto act = [lc](int row, int id) {
    if (row < 0 || row >= lc->GetItemCount()) return;
    lc->m_context_item = row;
    wxCommandEvent ev(wxEVT_MENU, id);
    lc->PopupMenuHandler(ev);
  };
  ocpnios_SwipeRows(
      view, [act](int row) { act(row, ID_DEF_MENU_MMSI_DELETE); },
      [act](int row) { act(row, ID_DEF_MENU_MMSI_EDIT); }, true);
}

// A plugin's list with its own Delete and Edit buttons below it (Chart Downloader:
// catalogues): swipe a row instead, the buttons go. Carried out at once: the plugin asks
// first and saves its list itself.
static void IosPluginListSwipe(wxWindow* page) {
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (auto* lc = dynamic_cast<wxListCtrl*>(c)) {
        if (lc->GetName() == "ocpnios_swipelist" ||
            dynamic_cast<MMSIListCtrl*>(lc) || lc->GetId() == ID_TIDESELECTED)
          continue;
        wxButton *del = nullptr, *edit = nullptr;
        // The buttons of the list: in the same panel or one level up.
        std::function<void(wxWindow*, int)> find = [&](wxWindow* p, int depth) {
          for (wxWindow* k : p->GetChildren()) {
            if (auto* b = dynamic_cast<wxButton*>(k)) {
              const wxString l = wxString(b->GetLabel()).Strip(wxString::both);
              for (const char* dom : {"opencpn-chartdldr_pi", ""}) {
                const wxString tDel = *dom ? wxGetTranslation("Delete", dom) : _("Delete");
                const wxString tEdit = *dom ? wxGetTranslation("Edit...", dom) : _("Edit...");
                if (l == tDel) del = b;
                if (l == tEdit) edit = b;
              }
            }
            if (depth > 0) find(k, depth - 1);
          }
        };
        find(lc->GetParent(), 2);
        if (!del) continue;
        lc->SetName("ocpnios_swipelist");
        del->Hide();
        if (edit) edit->Hide();
        wxWeakRef<wxWindow> wd(del), we(edit);
        auto press = [lc](wxWeakRef<wxWindow> b, int row) {
          if (!b || row < 0 || row >= lc->GetItemCount()) return;
          for (long i = 0; i < lc->GetItemCount(); i++)
            lc->SetItemState(i, i == row ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
          wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
          ev.SetEventObject(b.get());
          b->GetEventHandler()->ProcessEvent(ev);
        };
        ocpnios_SwipeRows(
            qobject_cast<QAbstractItemView*>(lc->GetHandle()),
            [press, wd](int row) { press(wd, row); },
            edit ? std::function<void(int)>([press, we](int row) { press(we, row); })
                 : std::function<void(int)>(),
            false);
      }
      visit(c);
    }
  };
  visit(page);
}


// A choice alone in its group (Language; the element of Fonts): as a form row "label ...
// value", as in Units, instead of a full-width box with a border.
static void IosChoiceRow(options* o, wxChoice* c, const wxString& label) {
  if (!c || c->GetName() == "ocpnios_choicerow") return;
  wxSizer* sz = c->GetContainingSizer();
  if (!sz) return;
  c->SetName("ocpnios_choicerow");
  int idx = 0;
  for (wxSizerItem* it : sz->GetChildren()) {
    if (it->GetWindow() == c) break;
    idx++;
  }
  sz->Detach(c);
  auto* g = new wxFlexGridSizer(2);
  g->AddGrowableCol(1, 1);
  g->Add(new wxStaticText(c->GetParent(), wxID_ANY, label), o->labelFlags);
  g->Add(c, o->inputFlags);
  // The label in line with the rows of the other cards (Display > General: "Language"
  // stood 6 pt from the card edge, the switch rows below it at 11 pt).
  sz->Insert(idx, g, 0, wxEXPAND | wxLEFT, 6);
  // No group header that says the same as the row ("Taal" above "Taal").
  if (auto* sb = dynamic_cast<wxStaticBox*>(c->GetParent()))
    if (wxString(sb->GetLabel()).Strip(wxString::both) == label) sb->SetLabel("");
}

// The objects list is filled after the form is made (SetInitialVectorSettings): its
// height follows its rows.
static void IosVectorObjectsHeight(options* o, wxWindow* page) {
  wxWindow* list = page ? wxWindow::FindWindowById(ID_CHECKLISTBOX, page) : nullptr;
  if (!list || !list->GetSizer()) return;
  // On the white card, not the system grey of a scrolled window (as FlattenInnerScroll
  // in fit_width.cpp does for lists that are children of a group box).
  if (QWidget* q = list->GetHandle()) {
    if (!q->property("ocpnios_cardlist").toBool()) {
      q->setProperty("ocpnios_cardlist", true);
      q->setAutoFillBackground(false);
      // Hairlines between the rows, as between the switch rows of the other cards.
      q->setStyleSheet(
          "QAbstractScrollArea { background: transparent; border: none; }"
          "QCheckBox { border-bottom: 1px solid rgba(60, 60, 67, 0.18); padding: 9px 0px; }");
      if (auto* sa = qobject_cast<QAbstractScrollArea*>(q)) {
        sa->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        if (QWidget* vp = sa->viewport()) {
          vp->setAutoFillBackground(false);
          vp->setProperty("ocpnios_flat", true);  // a swipe scrolls the page (touch_ui.cpp)
          for (QWidget* k : vp->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
            k->setAutoFillBackground(false);
        }
      }
    }
    const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
    list->SetBackgroundColour(dark ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE);
  }
  const int h = list->GetSizer()->GetMinSize().y;
  if (list->GetMinSize().y != h) {
    list->SetMinSize(wxSize(-1, h));
    page->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
  }
}

// Routes and Marks: "Waypoint default icon" / "Mark default icon" with the icon choice on
// a row of its own below (options.cpp stacks them on iOS, and the layout code stacked the
// grid because the choice asked 15 lines of width). The label is short: one form row,
// label on the left, icon and name on the right, as the other choices in Settings.
// After a layout outside the normal pass: the cards place their separator lines while
// they paint (fit_width.cpp, BoxLines), from where the rows are; repaint them, or the lines
// stayed where the rows were before (through a label or a switch).
static void IosRepaintCards(wxWindow* w) {
  if (!w || !w->GetHandle()) return;
  w->GetHandle()->update();
  for (QWidget* c : w->GetHandle()->findChildren<QWidget*>()) c->update();
}

static void IosIconChoiceRow(wxWindow* choice) {
  if (!choice) return;
  auto* fg = dynamic_cast<wxFlexGridSizer*>(choice->GetContainingSizer());
  if (!fg || fg->GetItemCount() != 2) return;
  QWidget* q = choice->GetHandle();
  // As wide as its current name with icon and chevron, between 150 and 300 pt; as high
  // as its text (with large text the name was cut at the bottom).
  int cw = 150, h = choice->GetMinSize().y;
  if (q) {
    const QFontMetrics fm(q->font());
    wxString name;
    if (auto* ic = dynamic_cast<wxItemContainerImmutable*>(choice)) name = ic->GetStringSelection();
    // Icon (about the text height), gaps and the chevron around the name.
    cw = std::clamp(fm.horizontalAdvance(QString::fromUtf8(name.utf8_str().data())) +
                        fm.height() + 90,
                    150, 300);
    h = std::max(h, fm.height() + 16);
    // Not widened to its longest icon name (IosFitChoices): the row shows one name.
    // The layout code puts back a control's first minimum width on each pass
    // (fit_width.cpp, "ocpnios_origmin"); for this choice that was 15 lines wide.
    q->setProperty("ocpnios_fixedw", true);
    q->setProperty("ocpnios_origmin", cw);
    q->setMinimumWidth(0);
  }
  choice->SetMinSize(wxSize(cw, h));
  choice->InvalidateBestSize();
  auto* label = dynamic_cast<wxStaticText*>(fg->GetItem((size_t)0)->GetWindow());
  wxWindow* holder = fg->GetContainingWindow();
  if (!label || !holder) return;
  // The label on one line when it fits beside the choice, else wrapped in what the
  // choice leaves; with large text even one word can be wider than that: then the label
  // above the choice, as iOS does with large text.
  // Card margins and gaps; on a wide sheet (iPad) the label measured slightly short.
  const int room = holder->GetClientSize().x - cw - 60;
  // From the text before any wrapping (an earlier pass can have broken it, build 13).
  const wxString text = ocpnios_OrigLabel(label);
  if (label->GetLabel() != text) label->SetLabel(text);
  label->InvalidateBestSize();
  if (room > 80 && label->GetBestSize().x > room) {
    label->Wrap(room);
    label->InvalidateBestSize();
  }
  // Later passes of the layout code set the first minimum width again: once more after.
  wxWeakRef<wxWindow> cwin(choice);
  QTimer::singleShot(0, [cwin, cw]() {
    if (!cwin || cwin->GetMinSize().x == cw) return;
    cwin->SetMinSize(wxSize(cw, cwin->GetMinSize().y));
    for (wxWindow* w = cwin->GetParent(); w; w = w->GetParent())
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(w)) {
        sw->Layout();
        sw->FitInside();
        IosRepaintCards(sw);
        break;
      }
  });
  const bool beside = label->GetBestSize().x <= room;
  const int cols = beside ? 2 : 1;
  // Above its choice the label is one row with it, as in iOS with large text: no line
  // between the two (BoxLines; Routes, "Standaardpictogram markeringspunt", build 13).
  if (QWidget* lq = label->GetHandle()) lq->setProperty("ocpnios_onerow", !beside);
  if (!beside) {
    // Above the choice: wrapped at the width of the card.
    const int cardW = holder->GetClientSize().x - 60;
    if (cardW > 80 && label->GetBestSize().x > cardW) {
      label->Wrap(cardW);
      label->InvalidateBestSize();
    }
  }
  if (fg->GetCols() == cols) return;
  for (int i = 15; i >= 0; i--)
    if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
  if (fg->GetRows() > 0) fg->SetRows(0);
  fg->SetCols(cols);
  fg->AddGrowableCol(cols - 1, 1);
  fg->GetItem((size_t)0)->SetFlag(wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxALL);
  fg->GetItem((size_t)1)->SetFlag(wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL | wxALL);
  holder->Layout();
  IosRepaintCards(holder);
}

// Own Ship (ronde 9): short labels as in the Settings app, the unit in brackets; the
// card header says what the group is about. The MMSI label was a sentence on a row of
// its own with the field below; now "MMSI" and the field on one row. "Automatic Daily
// Tracks at" with the time on the next row: a switch "Daily tracks" and a row
// "Starts at  00:00".
static void IosShortLabel(wxWindow* ctrl, const wxString& text) {
  if (!ctrl) return;
  auto* fg = dynamic_cast<wxFlexGridSizer*>(ctrl->GetContainingSizer());
  if (!fg) return;
  wxStaticText* label = nullptr;
  for (wxSizerItem* it : fg->GetChildren()) {
    if (it->GetWindow() == ctrl) break;
    if (auto* st = dynamic_cast<wxStaticText*>(it->GetWindow())) label = st;
  }
  if (label && label->GetLabel() != text) label->SetLabel(text);
}

// Choices drawn as form values shorten their text themselves (fit_width.cpp,
// FormValueText); with large text their width of the longest value (up to 260 pt) made
// cards wider than the sheet (Own Ship: fields and a switch off the right side).
static void IosCapFormChoices(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (auto* ch = dynamic_cast<wxChoice*>(c))
      if (QWidget* q = ch->GetHandle())
        if (q->property("ocpnios_formtext").toBool() && !q->property("ocpnios_fixedw").toBool()) {
          q->setProperty("ocpnios_fixedw", true);
          q->setProperty("ocpnios_origmin", 80);
          q->setMinimumWidth(0);
          ch->SetMinSize(wxSize(80, ch->GetMinSize().y));
        }
    IosCapFormChoices(c);
  }
}

// Form rows "label | choice" on a narrow sheet with large text: the label took its
// one-line width and the choice kept a few letters ("st..." for standard). The label
// wraps at a bit over half the card, the value gets the rest, as in the Settings app.
static void IosBalanceFormRows(wxWindow* page) {
  const int cardW = page->GetClientSize().x - 2 * 30;
  if (cardW < 200) return;
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    if (!sz) return;
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sz))
      if (fg->GetCols() == 2) {
        std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
        bool stack = false, all = v.size() >= 2 && v.size() % 2 == 0;
        for (size_t i = 0; all && i + 1 < v.size(); i += 2) {
          auto* st = dynamic_cast<wxStaticText*>(v[i]->GetWindow());
          auto* ch = dynamic_cast<wxChoice*>(v[i + 1]->GetWindow());
          // A text field as value counts too (Own Ship: two fields and the ship icon
          // choice in one grid).
          auto* tc = dynamic_cast<wxTextCtrl*>(v[i + 1]->GetWindow());
          // A slider too (Screen > General: the scale factors); it needs room to slide.
          if (auto* sl = dynamic_cast<wxSlider*>(v[i + 1]->GetWindow()); st && sl) {
            wxString one = st->GetLabel();
            one.Replace("\n", " ");
            int longestWord = 0;
            for (const wxString& w : wxSplit(one, ' ', '\0'))
              longestWord = std::max(longestWord, st->GetTextExtent(w).x);
            if (longestWord + 160 + 64 > cardW) stack = true;
            continue;
          }
          if (st && tc && tc->GetHandle()) {
            wxString one = st->GetLabel();
            one.Replace("\n", " ");
            int longestWord = 0;
            for (const wxString& w : wxSplit(one, ' ', '\0'))
              longestWord = std::max(longestWord, st->GetTextExtent(w).x);
            if (longestWord + tc->GetMinSize().x + 64 > cardW) stack = true;
            continue;
          }
          if (!st || !ch || !ch->GetHandle() ||
              !ch->GetHandle()->property("ocpnios_formtext").toBool()) {
            all = false;
            break;
          }
          // The current value with the chevron must fit beside the label.
          wxString one = st->GetLabel();
          one.Replace("\n", " ");
          int longestWord = 0;
          for (const wxString& w : wxSplit(one, ' ', '\0'))
            longestWord = std::max(longestWord, st->GetTextExtent(w).x);
          const QFontMetrics fm(ch->GetHandle()->font());
          const int value =
              fm.horizontalAdvance(QString::fromUtf8(ch->GetStringSelection().utf8_str().data())) + 40;
          // Room for the card's inner margins and the gap between the columns (24 left
          // "standaard" at "stand..." beside "scheepspictogram", iPhone 27 Nov 2026).
          if (longestWord + value + 64 > cardW) stack = true;
        }
        // Beside their labels (room enough): the sliders fill their column up to the
        // right edge, as the other values (they stopped short of it on an iPad and Mac).
        if (all && !stack) {
          bool sliders = false;
          for (size_t i = 1; i < v.size(); i += 2)
            if (auto* sl = dynamic_cast<wxSlider*>(v[i]->GetWindow())) {
              v[i]->SetFlag((v[i]->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
              sl->SetMaxSize(wxSize(-1, -1));
              if (QWidget* q = sl->GetHandle()) {
                q->setMaximumWidth(QWIDGETSIZE_MAX);
                q->setProperty("ocpnios_noclamp", true);
              }
              sliders = true;
              // A row as high as the other rows (the slider rows stood close together).
              v[i]->SetFlag(v[i]->GetFlag() | wxALIGN_CENTER_VERTICAL);
              if (wxWindow* lw = v[i - 1]->GetWindow()) {
                lw->SetMinSize(wxSize(lw->GetMinSize().x, std::max(44, lw->GetBestSize().y)));
                v[i - 1]->SetFlag(v[i - 1]->GetFlag() | wxALIGN_CENTER_VERTICAL);
                if (auto* ql = qobject_cast<QLabel*>(lw->GetHandle()))
                  ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
              }
            }
          if (sliders && !fg->IsColGrowable(1)) fg->AddGrowableCol(1, 1);
        }
        if (all && stack) {
          // As iOS with large text: the label on its own line, the value below it on
          // the right; every row of the group the same way.
          for (int c = 15; c >= 0; c--)
            if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
          if (fg->GetRows() > 0) fg->SetRows(0);
          fg->SetCols(1);
          fg->AddGrowableCol(0, 1);
          for (size_t i = 0; i < v.size(); i++) {
            if (i % 2 == 0) {
              v[i]->SetFlag((v[i]->GetFlag() & ~wxALIGN_RIGHT) | wxALIGN_LEFT | wxTOP);
              if (auto* st = dynamic_cast<wxStaticText*>(v[i]->GetWindow())) {
                st->SetLabel(ocpnios_OrigLabel(st));
                st->Wrap(cardW);
                st->InvalidateBestSize();
              }
            } else if (auto* sl = dynamic_cast<wxSlider*>(v[i]->GetWindow())) {
              // The slider over the whole row under its label.
              v[i]->SetFlag((v[i]->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
              sl->SetMinSize(wxSize(80, sl->GetMinSize().y));
              sl->SetMaxSize(wxSize(-1, -1));
              if (QWidget* q = sl->GetHandle()) {
                q->setMinimumWidth(0);
                q->setMaximumWidth(QWIDGETSIZE_MAX);
                q->setProperty("ocpnios_noclamp", true);
              }
            } else if (dynamic_cast<wxTextCtrl*>(v[i]->GetWindow())) {
              // A field keeps its width, on the right under its label.
              v[i]->SetFlag((v[i]->GetFlag() & ~(wxEXPAND | wxALIGN_CENTER_HORIZONTAL)) |
                            wxALIGN_RIGHT);
            } else {
              v[i]->SetFlag((v[i]->GetFlag() | wxEXPAND));
              // The value gets the whole row (a width of its own kept it at a few
              // letters: "st...").
              if (wxWindow* w = v[i]->GetWindow()) {
                if (QWidget* q = w->GetHandle()) {
                  q->setProperty("ocpnios_fixedw", true);
                  q->setProperty("ocpnios_origmin", cardW - 20);
                  q->setMinimumWidth(0);
                }
                const int h = w->GetHandle()
                                  ? QFontMetrics(w->GetHandle()->font()).height() + 16
                                  : w->GetMinSize().y;
                w->SetMinSize(wxSize(cardW - 20, std::max(h, w->GetMinSize().y)));
                w->SetMaxSize(wxSize(-1, -1));
              }
            }
          }
        }
      }
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsSizer()) walk(it->GetSizer());
  };
  walk(page->GetSizer());
}

static void IosOwnShipForm(options* o) {
  // Rows as high as the other rows of the card: a choice row was only as high as its
  // text, with large text the rows "Ship icon type" and "Show range rings" were cramped.
  if (o->m_pText_OSCOG_Predictor)
    for (wxWindow* c : o->m_pText_OSCOG_Predictor->GetParent()->GetChildren())
      if (auto* ch = dynamic_cast<wxChoice*>(c))
        if (QWidget* q = ch->GetHandle()) {
          const int h = QFontMetrics(q->font()).height() + 20;
          if (ch->GetMinSize().y < h) ch->SetMinSize(wxSize(ch->GetMinSize().x, h));
        }
  IosShortLabel(o->m_pText_OSCOG_Predictor, IosText("COG predictor (min)", "GrK-vector (min)"));
  IosShortLabel(o->m_pText_OSHDT_Predictor,
                IosText("Heading predictor (NM)", "Koersvoorspeller (NM)"));
  // With large text the labels kept their one-line width: the grid became wider than the
  // card and the fields and the waypoint switch fell off its right side. The fields get a
  // width of their own, the labels wrap in what is left.
  for (wxTextCtrl* f : {o->m_pText_OSCOG_Predictor, o->m_pText_OSHDT_Predictor})
    if (f && f->GetHandle()) {
      const int w = QFontMetrics(f->GetHandle()->font()).horizontalAdvance("0000") + 40;
      f->GetHandle()->setProperty("ocpnios_origmin", w);
      f->SetMinSize(wxSize(w, f->GetMinSize().y));
    }
  if (o->m_pText_OSCOG_Predictor)
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(o->m_pText_OSCOG_Predictor->GetContainingSizer()))
      if (wxWindow* holder = o->m_pText_OSCOG_Predictor->GetParent();
          holder && fg->GetCols() == 2) {  // not when stacked (IosBalanceFormRows)
        const int room = holder->GetClientSize().x / 2 - 20;  // half the card for the label
        for (wxSizerItem* it : fg->GetChildren())
          if (auto* st = dynamic_cast<wxStaticText*>(it->GetWindow())) {
            if (room > 60 && st->GetBestSize().x > room) {
              st->SetLabel(ocpnios_OrigLabel(st));  // from the text before any wrapping
              st->Wrap(room);
              st->InvalidateBestSize();
            }
          }
      }
  if (o->m_pTxt_OwnMMSI) {
    IosShortLabel(o->m_pTxt_OwnMMSI, "MMSI");
    auto* fg = dynamic_cast<wxFlexGridSizer*>(o->m_pTxt_OwnMMSI->GetContainingSizer());
    if (fg && fg->GetItemCount() == 2 && fg->GetCols() != 2) {
      for (int i = 15; i >= 0; i--)
        if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
      if (fg->GetRows() > 0) fg->SetRows(0);
      fg->SetCols(2);
      fg->AddGrowableCol(1, 1);
      fg->GetItem((size_t)0)->SetFlag(wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxALL);
      fg->GetItem((size_t)1)->SetFlag(wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL | wxALL);
    }
    if (QWidget* q = o->m_pTxt_OwnMMSI->GetHandle()) {
      const int w = QFontMetrics(q->font()).horizontalAdvance("244000000") + 84;
      q->setProperty("ocpnios_origmin", w);
      o->m_pTxt_OwnMMSI->SetMinSize(wxSize(w, o->m_pTxt_OwnMMSI->GetMinSize().y));
      // On the right at the width of nine digits, as the other fields (it filled the
      // card on an iPad).
      o->m_pTxt_OwnMMSI->SetMaxSize(wxSize(w, -1));
      if (wxSizer* cs = o->m_pTxt_OwnMMSI->GetContainingSizer())
        if (wxSizerItem* it = cs->GetItem(o->m_pTxt_OwnMMSI))
          it->SetFlag((it->GetFlag() & ~(wxEXPAND | wxALIGN_CENTER_HORIZONTAL)) | wxALIGN_RIGHT);
    }
  }
  // The highlight colour row as high as the rows around it (with large text it was only
  // as high as its label and stood against the row below it).
  if (o->m_colourTrackLineColour)
    if (wxSizer* cs = o->m_colourTrackLineColour->GetContainingSizer())
      for (wxSizerItem* it : cs->GetChildren())
        if (auto* st = dynamic_cast<wxStaticText*>(it->GetWindow()))
          if (QWidget* q = st->GetHandle()) {
            const int h = QFontMetrics(q->font()).height() + 20;
            if (st->GetMinSize().y < h) st->SetMinSize(wxSize(st->GetMinSize().x, h));
            if (auto* ql = qobject_cast<QLabel*>(q)) ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
          }
  // Room above and below the Computer/UTC/LMT segment (it stood against the rows around
  // it once it was one line).
  if (o->pTrackRotateUTC)
    if (wxSizer* seg = o->pTrackRotateUTC->GetContainingSizer())
      if (wxWindow* p = o->pTrackRotateUTC->GetParent())
        if (p->GetSizer())
          if (wxSizerItem* it = p->GetSizer()->GetItem(seg, true))
            if (!(it->GetFlag() & wxTOP)) {
              it->SetFlag(it->GetFlag() | wxTOP | wxBOTTOM);  // the same border as the sides
            }
  if (o->pTrackDaily) o->pTrackDaily->SetLabel(IosText("Daily tracks", "Dagelijkse tracks"));
  if (o->pTrackRotateTime && !o->pTrackRotateTime->GetClientData()) {
    o->pTrackRotateTime->SetClientData(o->pTrackRotateTime);
    if (wxSizer* row = o->pTrackRotateTime->GetContainingSizer()) {
      auto* st = new wxStaticText(o->pTrackRotateTime->GetParent(), wxID_ANY,
                                  IosText("Starts at", "Vanaf"));
      st->SetName("ocpnios_track_from");
      row->Insert(0, st, 0, wxALIGN_CENTER_VERTICAL);
    }
  }
  // "Starts at" at the left edge of the other rows of the card: the row is a sizer with a
  // border of its own and stood 16 pt further in than "Daily tracks" (build 13). Measured
  // once the page is laid out, the row's border made smaller by the difference.
  if (o->pTrackDaily && o->pTrackRotateTime) {
    wxWeakRef<wxWindow> daily(o->pTrackDaily);
    wxWeakRef<wxWindow> from(o->pTrackRotateTime->GetParent()->FindWindow("ocpnios_track_from"));
    QTimer::singleShot(0, [daily, from]() {
      if (!daily || !from || !daily->GetHandle() || !from->GetHandle()) return;
      wxWindow* page = daily->GetParent();
      if (!page || !page->GetSizer()) return;
      QWidget* top = daily->GetHandle()->window();
      int dx = from->GetHandle()->mapTo(top, QPoint(0, 0)).x() -
               daily->GetHandle()->mapTo(top, QPoint(0, 0)).x();
      if (dx <= 0) return;
      // The sizer items from the page down to a window.
      std::function<bool(wxSizer*, wxWindow*, std::vector<wxSizerItem*>&)> path =
          [&](wxSizer* z, wxWindow* w, std::vector<wxSizerItem*>& out) {
            for (wxSizerItem* it : z->GetChildren()) {
              out.push_back(it);
              if (it->GetWindow() == w) return true;
              if (it->GetSizer() && path(it->GetSizer(), w, out)) return true;
              out.pop_back();
            }
            return false;
          };
      std::vector<wxSizerItem*> toFrom, toDaily;
      if (!path(page->GetSizer(), from, toFrom) || !path(page->GetSizer(), daily, toDaily)) return;
      size_t common = 0;
      while (common < toFrom.size() && common < toDaily.size() && toFrom[common] == toDaily[common])
        common++;
      // The left borders only "Starts at" has, made smaller by the difference.
      for (size_t k = common; k < toFrom.size() && dx > 0; k++) {
        wxSizerItem* it = toFrom[k];
        if (!(it->GetFlag() & wxLEFT) || it->GetBorder() <= 0) continue;
        const int cut = std::min(dx, it->GetBorder());
        it->SetBorder(it->GetBorder() - cut);
        dx -= cut;
      }
      page->Layout();
      IosRepaintCards(page);
    });
  }
}

// Chart Groups as an iOS form (ronde 9). The desktop panel has a tree of all chart
// folders with "Add" next to it and below it a notebook with one tab per group. Here: a
// choice row "Group" instead of the tabs, the folders of that group below it, and
// "Add Folder" opens a menu of the chart folders (the tree of all folders is hidden).
// ChartGroupsUI itself does the work: the menu selects the folder in its hidden tree and
// presses its Add button, the choice selects the notebook page.
void ocpnios_MarkFormValue(wxWindow* w);  // fit_width.cpp

static void IosGroupChoiceSync(wxChoice* ch, wxNotebook* nb) {
  if (!ch || !nb) return;
  wxArrayString names;
  for (size_t i = 0; i < nb->GetPageCount(); i++) names.Add(nb->GetPageText(i));
  if (ch->GetStrings() != names) ch->Set(names);
  if (nb->GetSelection() >= 0) ch->SetSelection(nb->GetSelection());
}

// "Add Folder" at the left edge of the other action rows once it shows (their sizers got
// margins of their own from the layout code).
static void IosAlignAddFolder(wxButton* add) {
  if (!add || !add->IsShown()) return;
  wxButton* ref = nullptr;
  for (wxWindow* c : add->GetParent()->GetChildren())
    if (c->GetId() == ID_GROUPNEWGROUP) ref = dynamic_cast<wxButton*>(c);
  wxSizerItem* it = add->GetContainingSizer() ? add->GetContainingSizer()->GetItem(add) : nullptr;
  if (!ref || !it) return;
  add->GetParent()->Layout();
  const int dx = ref->GetPosition().x - add->GetPosition().x;
  if (dx == 0) return;
  it->SetFlag(it->GetFlag() | wxLEFT);
  it->SetBorder(std::max(0, it->GetBorder() + dx));
  add->GetParent()->Layout();
}

// The folders of the shown group as high as their rows (the tree filled the page with
// an empty grey area under one folder). Again when a folder is opened or closed.
static void IosFitGroupBook(wxNotebook* nb) {
  if (!nb || !nb->GetCurrentPage() || !nb->GetCurrentPage()->GetHandle()) return;
  QTreeView* tv = nb->GetCurrentPage()->GetHandle()->findChild<QTreeView*>();
  if (!tv || !tv->model()) return;
  if (!tv->property("ocpnios_groupfit").toBool()) {
    tv->setProperty("ocpnios_groupfit", true);
    // A tap in the tree brought up the keyboard: Qt turned text input on again when the
    // tree got the focus. The trees take no focus at all (a tap still selects and opens
    // a folder).
    for (QTreeView* t : nb->GetHandle()->findChildren<QTreeView*>()) {
      t->setFocusPolicy(Qt::NoFocus);
      t->setAttribute(Qt::WA_InputMethodEnabled, false);
      t->viewport()->setAttribute(Qt::WA_InputMethodEnabled, false);
      t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    }
    wxWeakRef<wxNotebook> ref(nb);
    auto again = [ref]() {
      QTimer::singleShot(0, [ref]() { if (ref) IosFitGroupBook(ref.get()); });
    };
    QObject::connect(tv, &QTreeView::expanded, again);
    QObject::connect(tv, &QTreeView::collapsed, again);
  }
  int rows = 0;
  for (QModelIndex i = tv->model()->index(0, 0, tv->rootIndex()); i.isValid(); i = tv->indexBelow(i))
    rows++;
  const int rowH = std::max(tv->sizeHintForRow(0), QFontMetrics(tv->font()).height() + 16);
  const int h = std::max(1, rows) * rowH + 2 * tv->frameWidth() + 8;
  if (wxSizer* cs = nb->GetContainingSizer())
    if (wxSizerItem* it = cs->GetItem(nb)) it->SetProportion(0);
  const bool changed = nb->GetMinSize().y != h;
  nb->SetMinSize(wxSize(nb->GetMinSize().x, h));
  nb->SetMaxSize(wxSize(-1, h));
  if (wxWindow* p = nb->GetParent()) {
    p->Layout();
    for (wxWindow* w = p; w; w = w->GetParent())
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(w)) {
        sw->FitInside();
        break;
      }
  }
  // The sheet as high as the page now (iPad, Mac: it kept the height of the full tree).
  if (changed && g_options)
    g_options->CallAfter([]() { if (g_options) g_options->IosApplyLayout(); });
}

static void IosChartGroupsForm(wxWindow* panel) {
  wxGenericDirCtrl* all = nullptr;
  wxNotebook* nb = nullptr;
  wxButton *add = nullptr, *newGroup = nullptr, *delGroup = nullptr;
  for (wxWindow* c : panel->GetChildren()) {
    if (c->GetId() == ID_GROUPAVAILABLE) all = dynamic_cast<wxGenericDirCtrl*>(c);
    if (c->GetId() == ID_GROUPNOTEBOOK) nb = dynamic_cast<wxNotebook*>(c);
    if (c->GetId() == ID_GROUPINSERTDIR) add = dynamic_cast<wxButton*>(c);
    if (c->GetId() == ID_GROUPNEWGROUP) newGroup = dynamic_cast<wxButton*>(c);
    if (c->GetId() == ID_GROUPDELETEGROUP) delGroup = dynamic_cast<wxButton*>(c);
  }
  if (!all || !nb || !add || panel->GetClientData()) {
    if (nb && panel->GetClientData())
      IosGroupChoiceSync(static_cast<wxChoice*>(panel->GetClientData()), nb);
    return;
  }
  // The two headers ("All Available Charts", "Chart Groups") and the tree of all folders.
  for (wxWindow* c : panel->GetChildren())
    if (auto* st = dynamic_cast<wxStaticText*>(c))
      if (st->GetLabel() == _("All Available Charts") || st->GetLabel() == _("Chart Groups"))
        st->Hide();
  all->Hide();
  if (auto* tw = qobject_cast<QTabWidget*>(nb->GetHandle())) tw->tabBar()->hide();

  // "Group" with the group's name on the right, above the folders of the group.
  wxSizer* top = panel->GetSizer();
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(panel, wxID_ANY, IosText("Group", "Groep")), 0,
           wxALIGN_CENTER_VERTICAL | wxLEFT, 16);
  auto* choice = new wxChoice(panel, wxID_ANY);
  row->Add(choice, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
  ocpnios_MarkFormValue(choice);  // value on the right with a chevron, no box
  if (QWidget* q = choice->GetHandle()) {
    q->style()->unpolish(q);
    q->style()->polish(q);
  }
  if (wxSizer* nbRow = nb->GetContainingSizer()) {
    // nbSizer sits in sizerGroups, which sits in the top sizer.
    for (size_t i = 0; i < top->GetItemCount(); i++) {
      wxSizerItem* it = top->GetItem(i);
      if (it->IsSizer() && IosParentSizer(it->GetSizer(), nbRow)) {
        top->Insert(i, row, 0, wxEXPAND | wxTOP | wxBOTTOM, 8);
        break;
      }
    }
  }
  panel->SetClientData(choice);
  IosGroupChoiceSync(choice, nb);
  wxWeakRef<wxNotebook> nbRef(nb);
  choice->Bind(wxEVT_CHOICE, [nbRef](wxCommandEvent& e) {
    if (nbRef && e.GetSelection() >= 0) nbRef->SetSelection(e.GetSelection());
  });
  // New Group asks the name in a dialog of its own; a CallAfter ran inside that dialog's
  // wait, before the group existed. Look until the number of groups changed.
  auto resync = [choice, nbRef, add](wxCommandEvent& e) {
    e.Skip();
    if (!nbRef) return;
    const size_t before = nbRef->GetPageCount();
    wxWeakRef<wxChoice> chRef(choice);
    wxWeakRef<wxButton> addRef(add);
    auto* poll = new QTimer(qApp);
    auto* tries = new int(0);
    QObject::connect(poll, &QTimer::timeout, poll, [=] {
      const bool gone = !nbRef || !chRef || !addRef;
      const bool done = gone || nbRef->GetPageCount() != before || ++*tries > 600;
      if (!gone && done) {
        IosGroupChoiceSync(chRef, nbRef);
        ocpnios_FixControls(nbRef);  // the new group's folder tree as an iOS list
        addRef->Show(nbRef->GetSelection() > 0);
        addRef->Enable(nbRef->GetSelection() > 0);
        addRef->GetParent()->Layout();
        IosAlignAddFolder(addRef);
      }
      if (done) {
        poll->stop();
        poll->deleteLater();
        delete tries;
      }
    });
    poll->start(200);
  };
  if (newGroup) newGroup->Bind(wxEVT_BUTTON, resync);
  if (delGroup) delGroup->Bind(wxEVT_BUTTON, resync);
  nb->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [choice, add](wxBookCtrlEvent& e) {
    e.Skip();
    const int sel = e.GetSelection();
    choice->CallAfter([choice, add, sel]() {
      if (sel >= 0 && sel < (int)choice->GetCount()) choice->SetSelection(sel);
      add->Show(sel > 0);
      add->Enable(sel > 0);  // OnGroupPageChange disables it until a folder is chosen
      add->GetParent()->Layout();
      IosAlignAddFolder(add);
      if (auto* book = dynamic_cast<wxNotebook*>(choice->GetParent()->FindWindow(ID_GROUPNOTEBOOK)))
        IosFitGroupBook(book);
    });
  });
  {
    wxWeakRef<wxNotebook> ref(nb);
    QTimer::singleShot(0, [ref]() { if (ref) IosFitGroupBook(ref.get()); });
  }

  // "Add Folder": a menu of the chart folders; the choice is put in the hidden tree and
  // ChartGroupsUI's own Add handler takes it from there.
  add->SetLabel(IosText("Add Folder", "Map toevoegen"));
  // With the actions under the group's folders, not up where the hidden tree was.
  if (newGroup && add->GetContainingSizer() && newGroup->GetContainingSizer()) {
    wxSizer* from = add->GetContainingSizer();
    wxSizer* to = newGroup->GetContainingSizer();
    from->Detach(add);
    size_t at = 0;
    for (size_t i = 0; i < to->GetItemCount(); i++)
      if (to->GetItem(i)->GetWindow() == newGroup) at = i;
    wxSizerItem* ref = to->GetItem(newGroup);
    to->Insert(at, add, 0, ref ? ref->GetFlag() : wxALL | wxEXPAND, ref ? ref->GetBorder() : 2);
  }
  add->Show(nb->GetSelection() > 0);
  add->Enable(nb->GetSelection() > 0);
  wxWeakRef<wxGenericDirCtrl> allRef(all);
  static bool inner = false;
  add->Bind(wxEVT_BUTTON, [allRef, add](wxCommandEvent& e) {
    if (inner || !allRef) {
      e.Skip();
      return;
    }
    wxTreeCtrl* tree = allRef->GetTreeCtrl();
    QMenu menu;
    menu.setProperty("ocpnios_plain", true);
    wxWeakRef<wxButton> addRef(add);
    wxTreeItemIdValue cookie;
    for (wxTreeItemId id = tree->GetFirstChild(tree->GetRootItem(), cookie); id.IsOk();
         id = tree->GetNextChild(tree->GetRootItem(), cookie)) {
      auto* d = dynamic_cast<wxDirItemData*>(tree->GetItemData(id));
      if (!d) continue;
      // The folder's name; the tree shows the whole app container path.
      wxString name = wxFileName::DirName(d->m_path).GetDirs().IsEmpty()
                          ? d->m_path
                          : wxFileName::DirName(d->m_path).GetDirs().Last();
      QAction* a = menu.addAction(QString::fromUtf8(name.utf8_str().data()));
      // The iOS menu answers later (context_menu_ios.mm), not as exec()'s result.
      QObject::connect(a, &QAction::triggered, [allRef, addRef, id]() {
        if (!allRef || !addRef) return;
        allRef->GetTreeCtrl()->SelectItem(id);  // GetPath() is what Add takes
        addRef->Enable();
        inner = true;
        wxCommandEvent press(wxEVT_BUTTON, addRef->GetId());
        press.SetEventObject(addRef);
        addRef->GetEventHandler()->ProcessEvent(press);
        inner = false;
        addRef->Enable();
        ocpnios_FixControls(addRef->GetParent());
      });
    }
    if (menu.actions().isEmpty()) return;
    QWidget* q = add->GetHandle();
    menu.exec(q->mapToGlobal(QPoint(40, q->height() / 2)));
  });
  panel->Layout();
}

// A row with only a switch and a button (o-charts: "Show expired charts" beside "Show
// chart info"): the switch sat on the left with its text squeezed in two lines. As in the
// Settings app: the switch on a row of its own (text left, switch right), the button
// below it as an action row.
static void IosSplitSwitchButtonRows(wxWindow* page) {
  std::vector<wxBoxSizer*> rows;
  std::vector<wxFlexGridSizer*> grids;
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    if (!sz) return;
    // The same in a grid of two columns with only texts, switches and buttons.
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sz))
      if (fg->GetCols() == 2) {
        int cb = 0, btn = 0, other = 0;
        for (wxSizerItem* it : sz->GetChildren()) {
          if (it->IsSpacer() || !it->IsShown()) continue;
          wxWindow* w = it->GetWindow();
          // A button without text is an icon (the "i" beside a switch in Connections):
          // it belongs beside its row.
          auto* b = dynamic_cast<wxButton*>(w);
          if (dynamic_cast<wxCheckBox*>(w)) cb++;
          else if (b && !b->GetLabel().empty()) btn++;
          else if (!dynamic_cast<wxStaticText*>(w)) other++;
        }
        if (cb >= 1 && btn >= 1 && !other) grids.push_back(fg);
      }
    if (auto* bs = dynamic_cast<wxBoxSizer*>(sz))
      if (bs->GetOrientation() == wxHORIZONTAL && !dynamic_cast<wxStaticBoxSizer*>(sz)) {
        int cb = 0, btn = 0, other = 0;
        for (wxSizerItem* it : sz->GetChildren()) {
          if (it->IsSpacer()) continue;
          if (!it->IsWindow()) { other++; continue; }
          if (!it->IsShown()) continue;
          auto* b = dynamic_cast<wxButton*>(it->GetWindow());
          if (dynamic_cast<wxCheckBox*>(it->GetWindow())) cb++;
          else if (b && !b->GetLabel().empty()) btn++;
          else other++;
        }
        if (cb == 1 && btn == 1 && !other) rows.push_back(bs);
      }
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsSizer()) walk(it->GetSizer());
  };
  std::function<void(wxWindow*)> wins = [&](wxWindow* w) {
    walk(w->GetSizer());
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel()) wins(c);
  };
  wins(page);
  for (wxBoxSizer* bs : rows) {
    bs->SetOrientation(wxVERTICAL);
    for (wxSizerItem* it : bs->GetChildren()) {
      if (it->IsSpacer()) it->Show(false);
      else it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
    }
  }
  for (wxFlexGridSizer* fg : grids) {
    for (int i = 15; i >= 0; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    if (fg->GetRows() > 0) fg->SetRows(0);
    fg->SetCols(1);
    fg->AddGrowableCol(0, 1);
    for (wxSizerItem* it : fg->GetChildren())
      it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
  }
  if (!rows.empty() || !grids.empty()) page->Layout();
}

// Own tests only (test_screen_ios.cpp, env OCPNIOS_TEST_SCREEN): a screen of Settings by a
// fixed key, not by its translated name. "" is the top level; "kaarten-getij" a subject;
// "kaarten-getij/downloaden" a page under it. The keys are in docs/visuele-controle.md.
bool ocpnios_TestSettingsPath(const wxString& path) {
  options* o = g_options;
  if (!o || !o->IsShown() || !o->m_pListbook) return false;
  wxListbook* lb = o->m_pListbook;
  IosRefreshEntries(lb);
  const wxString subject = path.BeforeFirst('/');
  const wxString sub = path.AfterFirst('/');
  if (subject.empty()) {
    s_entry = -1;
    o->IosGoLevel(0);
    return true;
  }
  static const std::map<wxString, const char*> subjects = {
      {"kaartweergave", "Chart Display"},      {"kaarten-getij", "Charts and Tides"},
      {"scherm", "Screen"},                    {"eenheden", "Units"},
      {"eigen-schip", "Own Ship and AIS"},     {"routes", "Routes and Marks"},
      {"verbindingen", "Connections"},         {"meldingen", "Alerts and Sounds"},
      {"plugins", "Plugins"},                  {"over", "About and Repair"}};
  auto it = subjects.find(subject);
  if (it == subjects.end()) return false;
  int index = -1;
  for (size_t i = 0; i < s_entries.size(); i++)
    if (!std::strcmp(s_entries[i].en, it->second)) index = (int)i;
  if (index < 0) return false;
  s_entry = index;
  o->IosOpenCategory();
  if (sub.empty()) return true;
  wxWindow* page = nullptr;
  if (sub == "downloaden") {
    for (wxWindow* w : IosAllPages(lb))
      if (ocpnios_IsChartDldrPage(w)) page = w;
  } else {
    static const std::map<wxString, const char*> pages = {
        {"kaartbestanden", "Chart Files"},
        {"getij", "Tides && Currents"},
        {"groepen", "Chart Groups"},
        {"mmsi", "MMSI Properties"}};
    if (auto p = pages.find(sub); p != pages.end()) page = IosPageByTitle(lb, p->second);
  }
  if (!page) return false;
  IosSelectPage(lb, page);
  if (sub == "downloaden") ocpnios_ChartDldrReset();
  o->IosGoLevel(2);
  return true;
}

// "Hide toolbar after" / "seconds" (User Interface): in Dutch and other languages the
// switch read as half a sentence with "seconds" on the next row. As in the Settings app:
// a switch with its own name and a row "After (s)" with the field.
// Charts and Tides as one page (Xander, 28 Nov 2026): Chart Files is the subject's own
// page. "Update Charts" goes into the card of folders ("My Charts"), and under it a list
// opens the other pages: Download Charts, Tides and Currents, Chart Groups, o-charts.
// One list per subject page that has one (Charts and Tides, Own Ship and AIS): the
// list and the pages its rows open.
static std::map<wxWindow*, std::pair<wxListBox*, std::vector<wxWindow*>>> s_hubs;
static void IosChartsHub(options* o, wxWindow* page) {
  const IosEntry* hub = nullptr;
  for (const IosEntry& e : s_entries)
    if (e.hub && !e.pages.empty() && e.pages[0] == page) hub = &e;
  if (!hub || !page->GetSizer()) return;
  // The folders card: its heading, and "Update Charts" in it under "Add Folder".
  if (auto* add = dynamic_cast<wxButton*>(wxWindow::FindWindowById(ID_BUTTONADD, page))) {
    wxSizer* addRow = add->GetContainingSizer();
    for (wxSizer* z = addRow; z; z = IosParentSizer(page->GetSizer(), z))
      if (auto* box = dynamic_cast<wxStaticBoxSizer*>(z)) {
        box->GetStaticBox()->SetLabel(IosText("My Charts", "Mijn kaarten"));
        break;
      }
    if (s_updateCharts && addRow && s_updateCharts->GetContainingSizer() != addRow) {
      wxSizer* oldGrid = s_updateCharts->GetContainingSizer();
      if (oldGrid) oldGrid->Detach(s_updateCharts);
      // The update card, now without a visible row, goes.
      for (wxSizer* z = oldGrid; z; z = IosParentSizer(page->GetSizer(), z))
        if (auto* box = dynamic_cast<wxStaticBoxSizer*>(z)) {
          box->ShowItems(false);
          box->GetStaticBox()->Hide();
          break;
        }
      size_t at = 0;
      for (wxSizerItem* it : addRow->GetChildren()) {
        at++;
        if (it->GetWindow() == add) break;
      }
      addRow->Insert(at, s_updateCharts, 0, wxEXPAND);
      s_updateCharts->Show();
    }
  }
  // The rows to the other pages.
  std::vector<wxWindow*> pages(hub->pages.begin() + 1, hub->pages.end());
  wxListbook* lb = o->m_pListbook;
  auto& slot = s_hubs[page];
  wxListBox*& s_hubList = slot.first;
  std::vector<wxWindow*>& s_hubPages = slot.second;
  if (!s_hubList) {
    s_hubList = new wxListBox(page, wxID_ANY);
    // The list draws its own card with the margins (nav_list.cpp), as the main list.
    page->GetSizer()->Add(s_hubList, 0, wxEXPAND | wxTOP, 12);
    s_hubPages.clear();
    s_hubList->Bind(wxEVT_DESTROY, [page](wxWindowDestroyEvent& e) {
      e.Skip();
      auto it = s_hubs.find(page);
      if (it != s_hubs.end() && e.GetEventObject() == it->second.first) s_hubs.erase(it);
    });
    if (auto* v = dynamic_cast<QAbstractItemView*>(s_hubList->GetHandle())) {
      v->setProperty("ocpnios_owncard", true);  // fit_width.cpp: no card around it
      ocpnios_MakeNavList(v);
      v->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
      QObject::connect(v, &QAbstractItemView::clicked, v, [o, page](const QModelIndex& ix) {
        const int row = ix.row();
        o->CallAfter([o, page, row]() {
          auto it = s_hubs.find(page);
          if (it == s_hubs.end()) return;
          const std::vector<wxWindow*>& pages = it->second.second;
          if (row < 0 || row >= (int)pages.size()) return;
          IosSelectPage(o->m_pListbook, pages[row]);
          ocpnios_ChartDldrReset();  // Download Charts opens on its catalogues
          if (it->second.first) it->second.first->SetSelection(wxNOT_FOUND);
          o->IosGoLevel(2);
        });
      });
    }
  }
  // Behind the rows the page colour, as behind the main list (IosApplyLook); the
  // style sheet of the pages gave it the card colour and a second card around the rows.
  if (QWidget* q = s_hubList->GetHandle()) {
    const bool dark = QCoreApplication::instance()->property("ocpnios_dark").toBool();
    q->setStyleSheet(QString("QAbstractItemView { background: %1; border: none;"
                             " border-radius: 0px; padding-top: 0px; }")
                         .arg(dark ? "#000000" : "#f2f2f7"));
  }
  if (pages != s_hubPages) {
    s_hubPages = pages;
    s_hubList->Clear();
    std::vector<std::pair<std::string, unsigned>> syms;
    const wxString download = IosText("Download Charts", "Kaarten downloaden");
    const wxString tides = IosText("Tides and Currents", "Getij en stroom");
    for (wxWindow* pg : pages) {
      const wxString name = IosPageName(lb, pg);
      s_hubList->Append(name);
      if (name == download) syms.push_back({"arrow.down", 0x34c759});
      else if (name == tides) syms.push_back({"water.waves", 0x30b0c7});
      else if (pg == IosPageByTitle(lb, "Chart Groups")) syms.push_back({"square.grid.2x2", 0xff9500});
      else if (pg == IosPageByTitle(lb, "MMSI Properties"))
        syms.push_back({"person.text.rectangle", 0x007aff});
      else syms.push_back({"map", 0xd9302b});
    }
    if (auto* v = dynamic_cast<QAbstractItemView*>(s_hubList->GetHandle())) {
      ocpnios_SetNavSymbols(v, syms);
      // As high as its rows: a card on the page, not a scrolling box.
      const int rowH = std::max(44, v->sizeHintForRow(0));
      s_hubList->SetMinSize(wxSize(-1, rowH * (int)pages.size() + 4));
    }
  }
  page->Layout();
}

void ocpnios_FitRowHeights(wxWindow* root);  // fit_width.cpp
bool ocpnios_IsChartList(wxWindow* w);       // fit_width.cpp

// Every one-line row of a card 44 pt high, as in the iOS Settings app (Xander, iPhone 17
// Pro Max, 28 Nov 2026: "rijhoogtes"). The rows were laid out with a 4 to 6 pt border
// around content of different heights: switch rows 51 pt, segment rows 52, text rows
// 43. Now no border above or below and a minimum of 44; a row that needs more (two lines,
// a slider with its label) keeps its own height.
static bool IosOneLine(wxWindow* w) {
  if (!w || !w->IsShown()) return false;
  return dynamic_cast<wxCheckBox*>(w) || dynamic_cast<wxStaticText*>(w) ||
         dynamic_cast<wxChoice*>(w) || dynamic_cast<wxSpinCtrl*>(w) ||
         dynamic_cast<wxRadioButton*>(w) ||
         (dynamic_cast<wxTextCtrl*>(w) && !w->HasFlag(wxTE_MULTILINE));
}

static void IosRowHeights(wxWindow* page) {
  if (!page || !page->GetSizer()) return;
  const int row = 44;
  auto rowItem = [&](wxSizerItem* it) {
    if (!it->IsShown()) return;
    if (it->IsWindow()) {
      wxWindow* w = it->GetWindow();
      if (!IosOneLine(w) || w->GetBestSize().y > row) return;
      // Lines that belong together in one row (the version and the port line below it;
      // a slider's label above it, whose room above was taken away: Vector Charts).
      if (w->GetHandle() && (w->GetHandle()->property("ocpnios_keepheight").toBool() ||
                             w->GetHandle()->property("ocpnios_onerow").toBool()))
        return;
      it->SetFlag(it->GetFlag() & ~(wxTOP | wxBOTTOM));
      if (w->GetMinSize().y < row) w->SetMinSize(wxSize(w->GetMinSize().x, row));
    } else if (it->IsSizer()) {
      auto* hs = dynamic_cast<wxBoxSizer*>(it->GetSizer());
      if (!hs || dynamic_cast<wxStaticBoxSizer*>(hs) || hs->GetOrientation() != wxHORIZONTAL)
        return;
      // Only rows of one-line controls (not a row with a list or a panel in it).
      for (wxSizerItem* c : hs->GetChildren())
        if (c->IsShown() && c->IsWindow() && !IosOneLine(c->GetWindow()) &&
            !dynamic_cast<wxButton*>(c->GetWindow()))
          return;
      if (hs->CalcMin().y > row) return;
      it->SetFlag(it->GetFlag() & ~(wxTOP | wxBOTTOM));
      hs->SetMinSize(wxSize(hs->GetMinSize().x, row));
    }
  };
  std::function<void(wxSizer*, bool)> walk = [&](wxSizer* sz, bool inCard) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    // A horizontal row is one row: what is in it (a label, segments) keeps its own size.
    if (auto* bs = dynamic_cast<wxBoxSizer*>(sz);
        bs && !dynamic_cast<wxStaticBoxSizer*>(sz) && bs->GetOrientation() == wxHORIZONTAL)
      return;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) {
        if (inCard && !fg) rowItem(it);
        continue;
      }
      wxSizer* c = it->GetSizer();
      if (auto* sb = dynamic_cast<wxStaticBoxSizer*>(c)) {
        walk(sb, true);
        continue;
      }
      if (inCard && !fg) rowItem(it);
      walk(c, inCard);
    }
    // "label | value" grids in a card: each cell without its border above and below,
    // the label 44 pt high.
    if (inCard && fg && fg->GetEffectiveColsCount() == 2) {
      int col = 0;
      for (wxSizerItem* it : fg->GetChildren()) {
        if (it->IsWindow() && IosOneLine(it->GetWindow()) && it->GetWindow()->GetBestSize().y <= row) {
          it->SetFlag(it->GetFlag() & ~(wxTOP | wxBOTTOM));
          if (col == 0 && it->GetWindow()->GetMinSize().y < row)
            it->GetWindow()->SetMinSize(wxSize(it->GetWindow()->GetMinSize().x, row));
        }
        col = (col + 1) % 2;
      }
    }
  };
  walk(page->GetSizer(), false);
}

// Settings > Screen > Language: each language in its own name, as iOS shows them
// ("Nederlands (België)", not "Dutch (Belgium)"), and a language listed twice once (tester,
// build 13). OpenCPN reads the choice back by its text (ApplyChanges compares with its own
// name of each language), so the original text of the chosen line is put back just before
// OpenCPN applies (IosLangRestore), and the own names again after.
static std::vector<wxString> s_langOrig;  // OpenCPN's text per line
static std::vector<wxString> s_langShown;  // the text shown per line

static void IosLangRelabel(options* o) {
  wxChoice* c = o ? o->m_itemLangListBox : nullptr;
  if (!c || c->GetCount() == 0) return;
  // First time for this list (OpenCPN fills it when the page is visited): remember.
  if (s_langOrig.size() != c->GetCount() ||
      (c->GetCount() && c->GetString(0) != s_langShown.front() &&
       c->GetString(0) != s_langOrig.front())) {
    // Lines with the same text once.
    const wxString sel = c->GetStringSelection();
    std::vector<wxString> seen;
    for (int i = (int)c->GetCount() - 1; i >= 0; i--) {
      const wxString t = c->GetString(i);
      int first = -1;
      for (unsigned k = 0; k < c->GetCount(); k++)
        if (c->GetString(k) == t) {
          first = (int)k;
          break;
        }
      if (first != i) c->Delete(i);
    }
    if (!sel.empty()) c->SetStringSelection(sel);
    s_langOrig.clear();
    for (unsigned i = 0; i < c->GetCount(); i++) s_langOrig.push_back(c->GetString(i));
    // Own names: the language (and its country where the same language is there twice).
    std::vector<QLocale> locs;
    std::vector<bool> known;
    for (const wxString& t : s_langOrig) {
      const wxLanguageInfo* li = wxLocale::FindLanguageInfo(t);
      known.push_back(li != nullptr);
      locs.push_back(li ? QLocale(QString::fromUtf8(li->CanonicalName.utf8_str().data()))
                        : QLocale::c());
    }
    s_langShown.clear();
    for (size_t i = 0; i < s_langOrig.size(); i++) {
      if (!known[i]) {
        s_langShown.push_back(s_langOrig[i]);  // already OpenCPN's own name ("Nederlands")
        continue;
      }
      QString n = locs[i].nativeLanguageName();
      if (n.isEmpty()) {
        s_langShown.push_back(s_langOrig[i]);
        continue;
      }
      n[0] = n[0].toUpper();
      int same = 0;
      for (size_t k = 0; k < locs.size(); k++)
        if (known[k] && locs[k].language() == locs[i].language()) same++;
      // Also a regional line next to OpenCPN's own name of the language ("Nederlands").
      for (size_t k = 0; k < s_langOrig.size(); k++)
        if (!known[k] && s_langOrig[k].Lower().StartsWith(wxString::FromUTF8(n.toLower().toUtf8().constData())))
          same++;
      if (same > 1 && !locs[i].nativeTerritoryName().isEmpty())
        n += " (" + locs[i].nativeTerritoryName() + ")";
      s_langShown.push_back(wxString::FromUTF8(n.toUtf8().constData()));
    }
  }
  for (unsigned i = 0; i < c->GetCount() && i < s_langShown.size(); i++)
    if (c->GetString(i) != s_langShown[i]) c->SetString(i, s_langShown[i]);
}

static void IosLangRestore(options* o) {
  wxChoice* c = o ? o->m_itemLangListBox : nullptr;
  if (!c) return;
  const int sel = c->GetSelection();
  if (sel != wxNOT_FOUND && sel < (int)s_langOrig.size() && c->GetString(sel) != s_langOrig[sel])
    c->SetString(sel, s_langOrig[sel]);
}

void ocpnios_TrEnsure();  // ios_tr.cpp
void options::IosFitPage(wxWindow* page) {
  ocpnios_TrEnsure();  // after a change of language: the iOS layer's catalogue again
  // No vertical scroll bar beside the page: it took 6 pt off the right of a long page and
  // the cards sat off centre (Chart Display 28 pt left, 34 right; visual review build 13,
  // B1). Swiping scrolls as before.
  if (auto* sa = qobject_cast<QAbstractScrollArea*>(page->GetHandle()))
    if (sa->verticalScrollBarPolicy() != Qt::ScrollBarAlwaysOff)
      sa->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  const int pageW = page->GetClientSize().x;
  if (pageW < 100) return;
  // Cards at their own height, as in iOS Settings: the core spreads the four cards of
  // Sounds over the page (proportion 1). On an iPad they stood far apart, and the sheet,
  // which follows the lowest card, grew by 4 pt with every pass to its largest height
  // (Notifications, 29 Nov 2026).
  // (OCPNSoundPanel is only declared in options.h: compared as windows.)
  if (wxSizer* ps = page->GetSizer()) {
    const std::set<wxWindow*> sounds = {
        reinterpret_cast<wxWindow*>(m_soundPanelAnchor), reinterpret_cast<wxWindow*>(m_soundPanelAIS),
        reinterpret_cast<wxWindow*>(m_soundPanelSART), reinterpret_cast<wxWindow*>(m_soundPanelDSC)};
    for (wxSizerItem* it : ps->GetChildren())
      if (it->GetProportion() > 0 && it->IsWindow() && sounds.count(it->GetWindow()))
        it->SetProportion(0);
  }
  // Settings > Plugins as an iOS list (plugin_rows_ios.cpp), before the form code styles
  // the page.
  ocpnios_PluginRowsBuild(page);
  if (m_itemLangListBox && page->IsDescendant(m_itemLangListBox)) IosLangRelabel(this);
  // Units, wide layout (iPad, Mac): the same form as on the iPhone.
  if (pCBTrueShow && page->IsDescendant(pCBTrueShow) && page->GetSizer())
    if (auto* units = dynamic_cast<wxFlexGridSizer*>(
            IosParentSizer(page->GetSizer(), pCBTrueShow->GetContainingSizer())))
      IosUnitsForm(this, page, units, true);
  if (page == ps57Ctl) {
    IosChartDisplayForm(this);
    IosVectorObjectsShown(this, page);
    IosVectorObjectsHeight(this, page);
  }
  IosHideFixedSettings(this, page);
  IosSplitSwitchButtonRows(page);
  IosBalanceFormRows(page);
  // Only when the page is wider than the sheet (Own Ship with large text on the iPhone);
  // with room to spare the values keep their full width (Vector Chart Display, iPad).
  if (page->GetVirtualSize().x > page->GetClientSize().x + 2) IosCapFormChoices(page);
  if (groupsPanel && (page == groupsPanel || page->IsDescendant(groupsPanel)))
    IosChartGroupsForm(groupsPanel);
  if (m_pWplAction && page->IsDescendant(m_pWplAction)) {
    // The WPL action as a form value (on the right, no box) like the other choices.
    ocpnios_MarkFormValue(m_pWplAction);
    if (QWidget* q = m_pWplAction->GetHandle()) {
      q->style()->unpolish(q);
      q->style()->polish(q);
    }
    if (wxSizer* cs = m_pWplAction->GetContainingSizer())
      if (wxSizerItem* it = cs->GetItem(m_pWplAction)) it->SetFlag(it->GetFlag() | wxEXPAND);
    // "Ship name" MMSI (call sign) is a label in a column of switches: as high as its
    // text (it got a switch row's proportion and stood in a tall empty area).
    if (pStatic_CallSign)
      if (wxSizer* cs = pStatic_CallSign->GetContainingSizer())
        if (wxSizerItem* it = cs->GetItem(pStatic_CallSign)) it->SetProportion(0);
  }
  if (m_pText_OSCOG_Predictor && page->IsDescendant(m_pText_OSCOG_Predictor))
    IosOwnShipForm(this);
  if (m_itemLangListBox && page->IsDescendant(m_itemLangListBox))
    IosChoiceRow(this, m_itemLangListBox, _("Language"));
  if (m_itemFontElementListBox && page->IsDescendant(m_itemFontElementListBox)) {
    // The choice and its three buttons on rows of their own, also on an iPad (the core
    // stacks them only below 700 pt; side by side they ran off the sheet with large
    // text and pushed the whole page wider).
    if (auto* bs = dynamic_cast<wxBoxSizer*>(m_itemFontElementListBox->GetContainingSizer()))
      if (bs->GetOrientation() != wxVERTICAL) {
        bs->SetOrientation(wxVERTICAL);
        for (wxSizerItem* it : bs->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
      }
    IosChoiceRow(this, m_itemFontElementListBox, IosText("Text", "Tekst"));
  }
  IosTideRows(this, page);
  IosMmsiSwipe(this, page);
  IosPluginListSwipe(page);
  // The sound panels' file labels again from the sound settings: built while the window
  // had no size, they lost the file name (see IosSoundSimplify).
  for (auto [panel, file] : std::initializer_list<std::pair<wxWindow*, const wxString*>>{
           {reinterpret_cast<wxWindow*>(m_soundPanelAnchor), &g_anchorwatch_sound_file},
           {reinterpret_cast<wxWindow*>(m_soundPanelAIS), &g_AIS_sound_file},
           {reinterpret_cast<wxWindow*>(m_soundPanelSART), &g_SART_sound_file},
           {reinterpret_cast<wxWindow*>(m_soundPanelDSC), &g_DSC_sound_file}}) {
    if (!panel || !page->IsDescendant(panel) || file->empty()) continue;
    const wxString shown = wxFileName(*file).GetFullName();
    for (wxWindow* k : panel->GetChildren())
      if (auto* st = dynamic_cast<wxStaticText*>(k))
        if (IosIsSoundLabel(st) && !st->GetLabel().Contains(shown))
          st->SetLabel(" " + _("Audio file name:") + "\n " + shown);
  }
  IosSoundButtons(page);
  IosActionRows(page);
  ocpnios_SectionGrids(page);    // "header | items" as iOS sections (fit_width.cpp)
  // Units: the choices may be narrower than their longest value (it is shortened with
  // "..."). The form code gives a choice the width of its longest value; with large text
  // that and the label were wider than the card and the value ran over the label.
  if (pMagVar && page->IsDescendant(pMagVar) && page->GetSizer())
    if (wxSizer* units = IosParentSizer(page->GetSizer(), pMagVar->GetContainingSizer())) {
      for (wxSizerItem* it : units->GetChildren())
        if (auto* c = dynamic_cast<wxChoice*>(it->GetWindow()))
          c->SetMinSize(wxSize(80, c->GetMinSize().y));
      page->Layout();
    }
  ocpnios_CenterRowItems(page);  // centre text next to a field or button
  const int fieldW = pageW * 28 / 100;  // inputs next to a text
  auto inSharedRow = [](wxWindow* c) {
    wxSizer* row = c->GetContainingSizer();
    if (auto* bs = dynamic_cast<wxBoxSizer*>(row))
      return bs->GetOrientation() == wxHORIZONTAL && bs->GetItemCount() > 1;
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(row)) return fg->GetCols() > 1;
    return false;
  };
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (ocpnios_IsChartList(c)) continue;  // its rows wrap themselves (OCI-220)
      // Inputs next to a text no wider than ~28% (choices: see above).
      if ((dynamic_cast<wxTextCtrl*>(c) || dynamic_cast<wxSpinCtrl*>(c)) &&
          !dynamic_cast<wxComboBox*>(c) && inSharedRow(c) && c->GetSize().x > fieldW &&
          c->GetScreenPosition().x - page->GetScreenPosition().x +
                  c->GetSize().x > pageW - 2 * GetCharWidth()) {
        // Only if the field really runs off screen.
        c->SetMinSize(wxSize(fieldW, -1));
        c->SetMaxSize(wxSize(fieldW, -1));
        c->SetSize(fieldW, -1);
      }
      const bool isText = dynamic_cast<wxCheckBox*>(c) ||
                          dynamic_cast<wxRadioButton*>(c) ||
                          dynamic_cast<wxStaticText*>(c);
      // Do not wrap a header title (connection_edit.cpp).
      // Nor a segment: it is one line ("Dit / apparaat" with large text, Own Ship).
      const bool noWrap =
          c->GetHandle() && (c->GetHandle()->property("ocpnios_nowrap").toBool() ||
                             c->GetHandle()->property("ocpnios_segment").toBool());
      if (isText && c->IsShown() && !noWrap) {
        const wxString orig = ocpnios_OrigLabel(c);
        // Space: up to the right edge of the page, or just over half if something
        // else is in the same row.
        int budget = pageW - (c->GetScreenPosition().x - page->GetScreenPosition().x) -
                     4 * GetCharWidth();
        // Something next to it: the rest after an input plus margins.
        // Only if something follows on the right; otherwise a label after the field
        // ("degrees (-W, +E)") wrapped needlessly.
        if (inSharedRow(c)) {
          bool last = false;
          if (wxSizer* row = c->GetContainingSizer()) {
            wxSizerItem* lastShown = nullptr;
            for (wxSizerItem* it : row->GetChildren())
              if (it->IsShown() && !it->IsSpacer()) lastShown = it;
            last = lastShown && lastShown->GetWindow() == c &&
                   !dynamic_cast<wxFlexGridSizer*>(row);
          }
          if (!last) budget -= fieldW + 6 * GetCharWidth();
        }
        if (dynamic_cast<wxCheckBox*>(c) || dynamic_cast<wxRadioButton*>(c))
          budget -= 70;  // switch/radio and spacing
        if (budget > 80 && c->GetTextExtent(orig).x > budget) {
          wxString out, line;
          for (const wxString& word : wxSplit(orig, ' ', '\0')) {
            wxString trial = line.empty() ? word : line + " " + word;
            if (!line.empty() && c->GetTextExtent(trial).x > budget) {
              out += line + "\n";
              line = word;
            } else {
              line = trial;
            }
          }
          out += line;
          if (out != c->GetLabel()) {
            c->SetLabel(out);
            c->InvalidateBestSize();
          }
        } else if (c->GetLabel() != orig &&
                   c->GetLabel().Contains("\n") && !orig.Contains("\n")) {
          c->SetLabel(orig);
          c->InvalidateBestSize();
        }
      }
      visit(c);
    }
  };
  // A few passes: after wrapping the layout shifts and there is more or less
  // space (measured: virtual width 870, after the second pass 476, screen 410).
  for (int round = 0; round < 4; round++) {
    visit(page);
    page->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
    if (page->GetVirtualSize().x <= pageW + 2) break;
  }
  // Sliders (User Interface: scale factors) have a fixed width of half the screen;
  // next to their label they ran off the right edge on iPhone. Make them as wide as
  // the space up to the right edge, at least 120 pt.
  std::function<void(wxWindow*)> fitSliders = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (dynamic_cast<wxSlider*>(c) && c->GetHandle() && page->GetHandle() &&
          !c->GetHandle()->property("ocpnios_rowslider").toBool()) {
        const int cx = c->GetHandle()->mapTo(page->GetHandle(), QPoint(0, 0)).x();
        const int room = pageW - cx - 2 * GetCharWidth();
        const int nw = std::max(120, room);
        if (c->GetSize().x > room || c->GetMinSize().x > room) {
          c->SetMinSize(wxSize(nw, -1));
          c->SetMaxSize(wxSize(nw, -1));
          c->SetSize(nw, -1);
        }
      }
      fitSliders(c);
    }
  };
  fitSliders(page);
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
  fitSliders(page);  // after Layout the sliders are at their final x
  // Choices only after the passes: during the first pass they still follow an
  // unwrapped label (measured x=268 instead of 157 pt) and there seems to be no room.
  std::function<void(wxWindow*)> fitChoices = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      // Choices with a fixed, too small width ("Paper Cha"): widen until their
      // longest item fits, as long as there is room on the right.
      // A value in an iOS form row that is drawn on the right itself
      // (fit_width.cpp, FormValueText): fills the column, no width of its own.
      if (c->GetHandle() && c->GetHandle()->property("ocpnios_formtext").toBool()) {
        fitChoices(c);
        continue;
      }
      if (c->GetHandle() && c->GetHandle()->property("ocpnios_fixedw").toBool()) continue;
      if (dynamic_cast<wxChoice*>(c) || dynamic_cast<wxComboBox*>(c)) {
        // Compute it ourselves: longest item in the real Qt font + arrow and padding
        // (~70 pt). wx and Qt returned a size too small (fixed initial size, style not
        // counted). Target = min(needed, space to the right edge), also set as max,
        // so the 28% limit below does not override it.
        int longest = 0;
        QFontMetrics fm(c->GetHandle() ? c->GetHandle()->font() : QFont());
        if (auto* ch = dynamic_cast<wxItemContainerImmutable*>(c))
          for (unsigned int k = 0; k < ch->GetCount(); k++)
            longest = std::max(
                {longest, c->GetTextExtent(ch->GetString(k)).x,
                 fm.horizontalAdvance(QString::fromUtf8(ch->GetString(k).utf8_string().c_str()))});
        const int best = longest + 70;
        // Position via Qt relative to the page: GetScreenPosition returned a
        // stale x here (266 instead of 157 pt).
        const int cx = (c->GetHandle() && page->GetHandle())
                           ? c->GetHandle()->mapTo(page->GetHandle(), QPoint(0, 0)).x()
                           : c->GetScreenPosition().x - page->GetScreenPosition().x;
        // Whatever is to the right in the same row (e.g. "Choose Font...") keeps its
        // own width: subtract it from the available space.
        int rightOf = 0;
        if (c->GetHandle()) {
          const QRect cr = c->GetHandle()->geometry();
          for (wxWindow* sib : c->GetParent()->GetChildren()) {
            if (sib == c || !sib->IsShown() || !sib->GetHandle()) continue;
            const QRect sr = sib->GetHandle()->geometry();
            if (sr.left() >= cr.left() + cr.width() / 2 && sr.top() < cr.bottom() &&
                sr.bottom() > cr.top())
              rightOf += sib->GetBestSize().x + GetCharWidth();
          }
        }
        int room = pageW - cx - 2 * GetCharWidth() - rightOf;
        // In a static box (iOS card) also subtract the card's right margin; otherwise
        // the language choice was 404 pt and the box 12 pt wider than the page.
        // In wx the items are not children of the box but lie on top of it, so check by
        // position: is the centre of the choice inside a static box of the same parent.
        if (QWidget* cq = c->GetHandle())
          if (QWidget* par = cq->parentWidget())
            for (QGroupBox* gb :
                 par->findChildren<QGroupBox*>(Qt::FindDirectChildrenOnly))
              if (gb->isVisible() && gb->geometry().contains(cq->geometry().center())) {
                room -= 24;
                break;
              }
        // Right-aligned (WPL action under AIS): grows to the left, so the space is not
        // what lies to its right ("APRS position repo").
        if (wxSizer* cs = c->GetContainingSizer())
          if (wxSizerItem* si = cs->GetItem(c))
            if (si->GetFlag() & wxALIGN_RIGHT) room = std::max(room, pageW * 45 / 100);
        // Value in an iOS form row (fit_width.cpp): next to the label, within the
        // card edges; truncate the value rather than the label.
        if (c->GetHandle() && c->GetHandle()->property("ocpnios_formvalue").toBool())
          room = pageW - c->GetHandle()->property("ocpnios_formlabel").toInt() - 2 * 30 - 40;
        int nw = std::max(std::min(best, room), std::min(c->GetSize().x, room));
        if (c->GetHandle() && c->GetHandle()->property("ocpnios_formvalue").toBool())
          nw = std::min(best, room);
        if (room >= 6 * GetCharWidth() && nw != c->GetSize().x) {
          c->SetMinSize(wxSize(nw, -1));
          c->SetMaxSize(wxSize(nw, -1));
          c->SetSize(nw, -1);
        }
      }
      fitChoices(c);
    }
  };
  fitChoices(page);
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
  // Still too wide: force the layout to the screen width; no horizontal
  // scrolling (unexpected on a phone).
  if (page->GetVirtualSize().x > pageW + 2 && page->GetSizer()) {
    const int h = page->GetSizer()->GetMinSize().y;
    page->GetSizer()->SetDimension(0, 0, pageW, h);
    page->SetVirtualSize(pageW, h);
  }
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) {
    int vx, vy;
    sw->GetViewStart(&vx, &vy);
    if (vx) sw->Scroll(0, vy);
  }
  for (wxWindow* c : page->GetChildren())
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(c)) {
      sw->Layout();
      sw->FitInside();
    }
  // The folder rows first: they set their own height, which the list's height adds up.
  IosChartDirRows(this);
  IosListHeights(page, tcDataSelected, m_scrollWinChartList, activeSizer);
  IosChartUpdateControls(this);
  IosChartsHub(this, page);
  // "Confirm deletion of tracks and routes": always on, no switch (frame_ios.cpp).
  if (pConfirmObjectDeletion) {
    pConfirmObjectDeletion->SetValue(true);
    pConfirmObjectDeletion->Hide();
  }
  // "Update Charts" is made above, after the action rows: the same row look as the other
  // buttons of the page, not a filled button on the first visit.
  IosActionRows(page);
  IosMmsiColumns(page);
  // Last: size buttons, fields and rows to their content (fit_width.cpp); otherwise
  // the rules above made a field narrower than its value (2147483646).
  ocpnios_FixControls(page);
  // Keep buttons and switches off the screen edge (o-charts shop panel).
  ocpnios_EdgeMargins(page);
  ocpnios_PluginListLook(page);  // Plugins as one grouped list (when not the iOS list)
  ocpnios_ChartDldrLook(page);   // Download Charts as in the mockup (chartdldr_ios.cpp)
  // Switch rows as high as their text once the page has its width (with large text a
  // two-line switch label was cut: General > "Preserve scale when switching charts").
  ocpnios_FitRowHeights(page);
  // Progress bars and text fields with a fixed desktop width (o-charts with large text
  // on a phone: 408 and 411 pt pushed the page past the sheet): no wider than the card.
  {
    const int maxW = page->GetClientSize().x - 2 * 30;
    bool capped = false;
    std::function<void(wxWindow*)> cap = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        if ((dynamic_cast<wxGauge*>(c) || dynamic_cast<wxTextCtrl*>(c)) && maxW > 100 &&
            c->GetEffectiveMinSize().x > maxW) {
          c->SetMinSize(wxSize(maxW, c->GetMinSize().y));
          if (QWidget* q = c->GetHandle()) {
            q->setProperty("ocpnios_origmin", maxW);
            q->setMinimumWidth(0);
          }
          c->InvalidateBestSize();
          capped = true;
        }
        cap(c);
      }
    };
    cap(page);
    // A row of controls side by side wider than the page (o-charts with large text: the
    // computer name, its field and "Refresh chart list"): the controls under each other.
    {
      const int pw = page->GetClientSize().x - 20;
      std::function<void(wxSizer*)> stack = [&](wxSizer* sz) {
        if (!sz) return;
        for (wxSizerItem* it : sz->GetChildren())
          if (it->IsSizer()) stack(it->GetSizer());
        auto* bs = dynamic_cast<wxBoxSizer*>(sz);
        if (!bs || dynamic_cast<wxStaticBoxSizer*>(sz) || bs->GetOrientation() != wxHORIZONTAL)
          return;
        int shown = 0;
        for (wxSizerItem* it : sz->GetChildren())
          if (it->IsShown() && !it->IsSpacer()) shown++;
        if (shown < 2 || pw < 100 || sz->CalcMin().x <= pw) return;
        bs->SetOrientation(wxVERTICAL);
        for (wxSizerItem* it : sz->GetChildren()) {
          if (it->IsSpacer()) {
            it->Show(false);
            continue;
          }
          it->SetProportion(0);
          it->SetFlag((it->GetFlag() & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL |
                                         wxALIGN_CENTER_VERTICAL | wxALIGN_BOTTOM)) |
                      wxALIGN_LEFT);
        }
        capped = true;
      };
      std::function<void(wxWindow*)> each = [&](wxWindow* w) {
        stack(w->GetSizer());
        for (wxWindow* c : w->GetChildren())
          if (!c->IsTopLevel()) each(c);
      };
      each(page);
    }
    // A panel whose sizer is laid out wider than the panel (a plugin page sets it again
    // after our pass, at the old desktop width): lay it out again at its own width once
    // things have settled.
    {
      wxWeakRef<wxWindow> pg(page);
      auto fix = [pg]() {
        if (!pg) return;
        bool any = false;
        for (wxWindow* c : pg->GetChildren())
          if (c->GetSizer() && c->GetSizer()->GetSize().x > c->GetClientSize().x + 2) {
            // wx lays a window out at its virtual size, which kept the desktop width.
            c->SetVirtualSize(c->GetClientSize().x, c->GetSizer()->GetMinSize().y);
            c->Layout();
            any = true;
          }
        if (any)
          if (auto* sw = dynamic_cast<wxScrolledWindow*>(pg.get())) sw->FitInside();
        // The page scrolls down to its lowest part: rows that grew after the page was
        // measured (a plugin panel, wrapped text) ended below the scroll range, cut off
        // (o-charts "Actions", Connections "Adjust Nav data priorities").
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(pg.get())) {
          int bottom = 0;
          for (wxWindow* c : sw->GetChildren())
            if (!c->IsTopLevel() && c->IsShown()) {
              int y = 0;
              sw->CalcUnscrolledPosition(0, c->GetPosition().y, nullptr, &y);
              // A child down to the scroll height follows it (a plugin panel the sizer
              // stretches): measured, the height grew 16 pt per pass (Chart Downloader).
              if (std::abs(y + c->GetSize().y - sw->GetVirtualSize().y) <= 1) continue;
              bottom = std::max(bottom, y + c->GetSize().y);
            }
          bottom += 16;
          if (bottom > sw->GetVirtualSize().y) sw->SetVirtualSize(sw->GetVirtualSize().x, bottom);
        }
        // A list panel of a plugin inside a group box card (o-charts "My Chart Sets"):
        // the card's colour, not the page's (it was a black or grey block in the card).
        const bool dark = ocpnios_UiLook() != kUiLight;
        const QString card = dark ? "#1c1c1e" : "#ffffff";
        QWidget* pq = pg->GetHandle();
        std::vector<std::pair<QRect, QGroupBox*>> boxes;
        if (pq)
          for (QGroupBox* gb : pq->findChildren<QGroupBox*>())
            if (gb->isVisible())
              boxes.emplace_back(QRect(gb->mapTo(pq, QPoint(0, 0)), gb->size()), gb);
        std::function<void(wxWindow*)> lists = [&](wxWindow* w) {
          for (wxWindow* c : w->GetChildren()) {
            if (c->IsTopLevel()) continue;
            // Panels too: the plugin gives them OpenCPN's dialog colour (black at dusk and
            // night).
            if ((dynamic_cast<wxScrolledWindow*>(c) || dynamic_cast<wxPanel*>(c)) &&
                c->GetHandle() && pq && c != pg.get()) {
              QWidget* q = c->GetHandle();
              const QRect r(q->mapTo(pq, QPoint(0, 0)), q->size());
              for (const auto& [b, gb] : boxes)
                // Not the panel that holds the box itself (Connections' "Output to GPS
                // or autopilot": as high as its box, its heading then stood on white).
                if (b.contains(r) && !q->isAncestorOf(gb)) {
                  // wx colour: the plugin clears its panels with it (ClearBackground).
                  const wxColour cc(card.toUtf8().constData());
                  if (c->GetBackgroundColour() != cc) {
                    c->SetBackgroundColour(cc);
                    c->Refresh();
                  }
                  // The inside of a list (its viewport) kept the dark app palette, black
                  // in a grey card (o-charts "My Chart Sets" at dusk and night).
                  if (auto* sa = qobject_cast<QAbstractScrollArea*>(q))
                    if (QWidget* vp = sa->viewport()) {
                      QPalette pal = vp->palette();
                      if (pal.color(vp->backgroundRole()) != QColor(card)) {
                        pal.setColor(vp->backgroundRole(), QColor(card));
                        vp->setPalette(pal);
                        vp->update();
                      }
                    }
                  break;
                }
            }
            lists(c);
          }
        };
        lists(pg.get());
      };
      QTimer::singleShot(300, fix);
      QTimer::singleShot(1200, fix);
    }
    // Something inside wider than the page on screen (a plugin's own scrolled panel kept
    // its desktop virtual width): lay it out again at the page width.
    {
      const int pw = page->GetClientSize().x;
      std::function<bool(wxWindow*)> tooWide = [&](wxWindow* w) {
        for (wxWindow* c : w->GetChildren()) {
          if (c->IsTopLevel() || !c->IsShown() || !c->GetHandle()) continue;
          if (c->GetHandle()->width() > pw + 2) return true;
          if (tooWide(c)) return true;
        }
        return false;
      };
      if (pw > 100 && tooWide(page)) capped = true;
    }
    if (capped) {
      // The panels inside (a plugin's page) keep the layout of their old width until
      // they are laid out themselves.
      std::function<void(wxWindow*)> relayout = [&](wxWindow* w) {
        for (wxWindow* c : w->GetChildren())
          if (!c->IsTopLevel() && c->GetSizer()) {
            c->SetSize(std::min(c->GetSize().x, page->GetClientSize().x), -1);
            if (auto* sw = dynamic_cast<wxScrolledWindow*>(c)) {
              sw->SetVirtualSize(sw->GetClientSize().x, sw->GetVirtualSize().y);
              sw->FitInside();
            }
            c->Layout();
            relayout(c);
          }
      };
      page->Layout();
      relayout(page);
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
    }
  }
  // Routes and Marks: after the general passes above, which set the grids and widths
  // again (done before them, the label wrapped and the fields stood left of the edge).
  if (pRoutepointDefaultIconChoice && page->IsDescendant(pRoutepointDefaultIconChoice)) {
    IosIconChoiceRow(pRoutepointDefaultIconChoice);
    IosIconChoiceRow(pWaypointDefaultIconChoice);
    // The number fields of the page at one width, on the right of their card: "no
    // limit" is 2147483646 and the field shows the whole number (measured in the Qt font;
    // wx measured a smaller one and a digit was cut). The others filled the card on an
    // iPad or stood a little to the left.
    // Choice rows as high as the other rows (range rings with large text).
    for (wxWindow* c : pRoutepointDefaultIconChoice->GetParent()->GetChildren())
      if (auto* ch = dynamic_cast<wxChoice*>(c))
        if (QWidget* q = ch->GetHandle()) {
          const int h = QFontMetrics(q->font()).height() + 20;
          if (ch->GetMinSize().y < h) ch->SetMinSize(wxSize(ch->GetMinSize().x, h));
        }
    if (m_pText_ScaMin && m_pText_ScaMin->GetHandle()) {
      // Not wider than the card leaves (with large text on a phone the number is
      // scrolled in its field rather than pushing the page past the sheet).
      // At least wide enough for the number itself (the field code widens a field
      // to its text plus 28 later on, which made one field wider than the others).
      const int adv =
          QFontMetrics(m_pText_ScaMin->GetHandle()->font()).horizontalAdvance("2147483646");
      const int w = std::min(adv + 84, std::max((page->GetClientSize().x - 2 * 30) / 2, adv + 32));
      for (wxTextCtrl* f : {m_pText_ACRadius, m_pText_ScaMax, m_pText_ScaMin}) {
        if (!f || !f->GetHandle()) continue;
        f->GetHandle()->setProperty("ocpnios_origmin", w);
        f->SetMinSize(wxSize(w, f->GetMinSize().y));
        f->SetMaxSize(wxSize(w, -1));
        if (wxSizer* cs = f->GetContainingSizer()) {
          // The same right edge for all: the right border of the other fields.
          if (wxSizerItem* it = cs->GetItem(f)) {
            // Keep the core's border: it is also the space above and below the field.
            it->SetFlag((it->GetFlag() & ~(wxEXPAND | wxALIGN_CENTER_HORIZONTAL)) |
                        wxALIGN_RIGHT);
          }
          // A one-column grid only aligns to the right in a column that grows.
          if (auto* fg = dynamic_cast<wxFlexGridSizer*>(cs))
            if (fg->GetCols() == 1 && !fg->IsColGrowable(0)) fg->AddGrowableCol(0, 1);
        }
        // The form code narrows fields afterwards: set it again once the pass is done.
        // Then the right edges in line with the other fields (the grids around them have
        // different borders).
        wxWeakRef<wxTextCtrl> ref(m_pText_ScaMax);
        wxWeakRef<wxTextCtrl> fr(f);
        QTimer::singleShot(0, [fr, ref, w]() {
          if (!fr) return;
          if (fr->GetMinSize().x != w) fr->SetMinSize(wxSize(w, fr->GetMinSize().y));
          if (ref && ref.get() != fr.get() && fr->GetHandle() && ref->GetHandle()) {
            QWidget* top = fr->GetHandle()->window();
            const int dx = ref->GetHandle()->mapTo(top, QPoint(ref->GetHandle()->width(), 0)).x() -
                           fr->GetHandle()->mapTo(top, QPoint(fr->GetHandle()->width(), 0)).x();
            if (dx != 0)
              if (wxSizer* cs = fr->GetContainingSizer())
                if (wxSizerItem* it = cs->GetItem(fr.get())) {
                  it->SetFlag(it->GetFlag() | wxRIGHT);
                  it->SetBorder(std::max(0, it->GetBorder() - dx));
                }
          }
          for (wxWindow* p = fr->GetParent(); p; p = p->GetParent())
            if (auto* sw = dynamic_cast<wxScrolledWindow*>(p)) {
              sw->Layout();
              sw->FitInside();
              IosRepaintCards(sw);
              break;
            }
        });
      }
    }
    // The scale only with its switch on, as a dependent row in iOS Settings. Off, the
    // field showed OpenCPN's "no limit", the raw number 2147483646 (visual review build
    // 13, I5). The value itself is kept and saved as before.
    if (pScaMinChckB && m_pText_ScaMin) {
      m_pText_ScaMin->Show(pScaMinChckB->GetValue());
      if (QWidget* q = pScaMinChckB->GetHandle(); q && !q->property("ocpnios_scamin").toBool()) {
        q->setProperty("ocpnios_scamin", true);
        pScaMinChckB->Bind(wxEVT_CHECKBOX, [this, page](wxCommandEvent& e) {
          e.Skip();
          if (!m_pText_ScaMin) return;
          m_pText_ScaMin->Show(pScaMinChckB->GetValue());
          page->Layout();
          if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) {
            sw->FitInside();
            IosRepaintCards(sw);
          }
          IosApplyLayout();
        });
      }
    }
  }
  IosRowHeights(page);
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) {
    sw->FitInside();
    // Rows the layout code makes higher after this (sliders, two-line labels, cards'
    // heading space from the style sheet) are not in the sizer's height: Chart Display
    // ended at "Chart data" and its depth, light and text settings below could not be
    // scrolled to (Xander, build 12.1: "de keuzes zijn helemaal niet goed leesbaar").
    // Measured where the last child ends, the scroll height at least that.
    wxWeakRef<wxScrolledWindow> ref(sw);
    for (int ms : {0, 500})
      QTimer::singleShot(ms, [ref]() {
        if (!ref) return;
        int vx = 0, vy = 0, px = 0, py = 0;
        ref->GetVirtualSize(&vx, &vy);
        ref->GetViewStart(&px, &py);
        int ux = 0, uy = 0;
        ref->GetScrollPixelsPerUnit(&ux, &uy);
        const int top = py * std::max(1, uy);  // positions are relative to the view
        int bottom = 0;
        for (wxWindow* c : ref->GetChildren())
          if (c->IsShown() && !c->IsTopLevel()) {
            const int b = top + c->GetPosition().y + c->GetSize().y;
            if (std::abs(b - vy) <= 1) continue;  // follows the scroll height (see fix above)
            bottom = std::max(bottom, b);
          }
        bottom += 24;
        if (bottom > vy) ref->SetVirtualSize(vx, bottom);
      });
  }
}
#endif

#if defined(__OCPN__IOS__) && defined(OCPN_OPTIONS_USE_LISTBOOK)
// iOS: part of CreateControls, before the listbook is added to itemBoxSizer2.
void options::IosCreateHeader(options* itemDialog1, wxBoxSizer* itemBoxSizer2,
                              int border_size) {
  // iOS: back button above the page (only visible in page mode).
  m_iosBackButton = new wxButton(itemDialog1, wxID_ANY,
                                 wxString::FromUTF8("\u2039 ") + ocpnios_SettingsWord(),
                                 wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
  m_iosBackButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { IosBack(); });
  m_iosBackButton->Hide();
  // Header like an iOS navigation bar: back button left, title next to it.
  m_iosTitle = new wxStaticText(itemDialog1, wxID_ANY, "");
  {
    wxFont tf = m_iosTitle->GetFont();
    tf.SetWeight(wxFONTWEIGHT_BOLD);
    m_iosTitle->SetFont(tf);
  }
  // iOS-style header: "‹ Back" or "Cancel" on the left, "Apply" and "Done" on the
  // right; below it a large bold title. Replaces OK/Cancel/Apply at the bottom.
  // The buttons are created further down and inserted here (m_iosHead).
  m_iosHead = new wxBoxSizer(wxHORIZONTAL);
  m_iosHead->Add(m_iosBackButton, 0, wxALIGN_CENTER_VERTICAL);
  m_iosHead->AddStretchSpacer(1);
  // Just below the status bar; buttons are 44 pt high (touch_ui.cpp, ocpnios_nav).
  itemBoxSizer2->Add(m_iosHead, 0, wxEXPAND | wxLEFT | wxTOP | wxRIGHT, border_size + 8);
  {
    wxFont tf = m_iosTitle->GetFont();
    tf.SetPointSize(tf.GetPointSize() * 14 / 10);
    m_iosTitle->SetFont(tf);
  }
  itemBoxSizer2->Add(m_iosTitle, 0, wxLEFT | wxTOP, 3 * border_size);
  // No close button (window_fit.cpp): Cancel is in the header.
  if (GetHandle()) {
    GetHandle()->setProperty("ocpnios_noclose", true);
    // Full-screen sheet, also in landscape (window_fit.cpp).
    GetHandle()->setProperty("ocpnios_sheet", 2);
  }
}

// iOS: part of CreateControls, right after the listbook is added.
void options::IosSetupNavLists() {
  // A tap on a category opens its page, also if it is the current one (no
  // PAGE_CHANGED then). Reapply our layout after every resize, because wxListbook
  // redistributes the space between list and page on resize.
  // Qt's clicked signal fires on every tap, also on the already selected category
  // (wx sends no event then).
  if (auto* tv = dynamic_cast<QAbstractItemView*>(
          m_pListbook->GetListView()->GetHandle())) {
    ocpnios_MakeNavList(tv);  // chevron and separator (app/ios/nav_list.cpp)
    QObject::connect(tv, &QAbstractItemView::clicked, tv,
                     [this](const QModelIndex&) {
                       if (m_iosListMode)
                         CallAfter([this]() { IosShowList(false); });
                     });
  }
  m_pListbook->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    e.Skip();
    CallAfter([this]() { IosApplyLayout(); });
  });
  // A new Settings dialog (also after a language change): its own pages.
  s_entries.clear();
  s_entry = -1;
  s_found.clear();
  s_subPages.clear();
  // Top level (ronde 9): a search field and the ten subjects, in place of the listbook's
  // own list of OpenCPN's categories (which stays, hidden, for the pages).
  s_top = new wxPanel(m_pListbook, wxID_ANY);
  s_top->Hide();
  {
    auto* col = new wxBoxSizer(wxVERTICAL);
    s_search = new wxTextCtrl(s_top, wxID_ANY, "");
    s_search->SetName("ocpnios_settings_search");
    col->Add(s_search, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);
    s_topList = new wxListBox(s_top, wxID_ANY);
    col->Add(s_topList, 1, wxEXPAND | wxTOP, 4);
    s_top->SetSizer(col);
    if (QWidget* q = s_search->GetHandle()) {
      q->setStyleSheet("QLineEdit { border: none; border-radius: 18px; padding: 7px 10px;"
                       " background: rgba(118,118,128,0.12); }");
      // Qt's own placeholder, not wx' hint: that puts the hint in the field as text,
      // with a grey colour that turned black when Settings opened again.
      if (auto* le = qobject_cast<QLineEdit*>(q)) {
        le->setClearButtonEnabled(true);
        le->setPlaceholderText(QString::fromUtf8(IosText("Search", "Zoeken").utf8_str().data()));
      }
      ocpnios_KeepColour(q, QColor(142, 142, 147));  // the placeholder stays grey
    }
    s_search->Bind(wxEVT_TEXT, [this](wxCommandEvent& e) {
      e.Skip();
      IosFillTop(m_pListbook);
      CallAfter([this]() { IosApplyLayout(); });
    });
    if (auto* tv = dynamic_cast<QAbstractItemView*>(s_topList->GetHandle())) {
      ocpnios_MakeNavList(tv);
      QObject::connect(tv, &QAbstractItemView::clicked, tv, [this](const QModelIndex& ix) {
        const int row = ix.row();
        if (m_iosLevel != 0) return;
        CallAfter([this, row]() {
          const bool search = s_search && !s_search->GetValue().Strip(wxString::both).empty();
          if (search) {
            if (row < 0 || row >= (int)s_found.size()) return;
            wxWindow* pg = s_found[row].second;
            for (size_t i = 0; i < s_entries.size(); i++)
              for (wxWindow* w : s_entries[i].pages)
                if (w == pg) s_entry = (int)i;
            IosSelectPage(m_pListbook, pg);
            IosSyncValues(this);
            IosGoLevel(2);
            IosScrollTo(pg, s_found[row].first);
            return;
          }
          if (row < 0 || row >= (int)s_entries.size()) return;
          s_entry = row;
          IosOpenCategory();
        });
      });
    }
  }
  // List of the sections (tabs) of a category. Tabs with scroll arrows are awkward
  // on a phone; as in the iOS Settings app: another list, then the page.
  m_iosSubList = new wxListBox(m_pListbook, wxID_ANY);
  m_iosSubList->Hide();
  if (auto* sv = dynamic_cast<QAbstractItemView*>(m_iosSubList->GetHandle())) {
    ocpnios_MakeNavList(sv);
    QObject::connect(sv, &QAbstractItemView::clicked, sv,
                     [this](const QModelIndex& ix) {
                       const int row = ix.row();
                       if (m_iosLevel == 1)
                         CallAfter([this, row]() { IosOpenSubPage(row); });
                     });
  }
}

// iOS: part of CreateControls, after OK/Cancel/Apply are created.
void options::IosMoveButtonsToHeader(int border_size) {
  // iOS: move the buttons to the header (see m_iosHead).
  m_OK_Cancel_Apply_buttons->Detach(m_OKButton);
  m_OK_Cancel_Apply_buttons->Detach(m_CancelButton);
  m_OK_Cancel_Apply_buttons->Detach(m_ApplyButton);
  m_OKButton->SetLabel(ocpnios_DoneText());
  {
    wxFont bf = m_OKButton->GetFont();
    bf.SetWeight(wxFONTWEIGHT_BOLD);
    m_OKButton->SetFont(bf);
  }
  // Cancel and Apply stay in the dialog (OpenCPN uses them) but are never shown: a
  // change counts at once, as in the iOS Settings app; Done closes.
  m_OK_Cancel_Apply_buttons->Add(m_CancelButton);
  m_OK_Cancel_Apply_buttons->Add(m_ApplyButton);
  m_CancelButton->Hide();
  m_ApplyButton->Hide();
  m_iosHead->Add(m_OKButton, 0, wxALIGN_CENTER_VERTICAL);
  // Deletes that wait (swipe_rows.cpp) are carried out on Done, before OpenCPN applies
  // the settings (OnXidOkClick reads the lists). Bound handlers run before the table.
  m_OKButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) {
    // A choice from a sheet (Remove Folder) that UIKit has not handed over yet: Done
    // after it, or the removal was lost.
    if (ocpnios_ChoiceSheetBusy()) {
      wxWeakRef<wxButton> ok(m_OKButton);
      ocpnios_AfterChoiceSheet([ok] {
        if (!ok) return;
        wxCommandEvent again(wxEVT_BUTTON, ok->GetId());
        again.SetEventObject(ok.get());
        ok->GetEventHandler()->ProcessEvent(again);
      });
      return;  // no Skip: OpenCPN's own Done waits too
    }
    // The sheet goes down first; the same event again does the work (OCI-124).
    static bool s_slidAway = false;
    if (!s_slidAway && GetHandle() && GetHandle()->isVisible()) {
      if (GetHandle()->property("ocpnios_sliding").toBool()) return;  // a second tap
      wxWeakRef<wxButton> ok(m_OKButton);
      ocpnios_SlideSheetAway(GetHandle(), [ok] {
        if (!ok) return;
        s_slidAway = true;
        wxCommandEvent again(wxEVT_BUTTON, ok->GetId());
        again.SetEventObject(ok.get());
        ok->GetEventHandler()->ProcessEvent(again);
        s_slidAway = false;
      });
      return;
    }
    ocpnios_CommitPending();
    IosLangRestore(this);  // OpenCPN reads the language back by its own name
    e.Skip();
  });
  // A swipe down on the grabber closes as Done (window_fit.cpp finds it by this name).
  if (QWidget* q = m_OKButton->GetHandle()) q->setObjectName("ocpnios_sheet_done");
  if (GetHandle()) ocpnios_SheetGrabber(GetHandle());
  // "Revert changes" at the top of Settings: every delete that waits comes back. Only
  // on the first level (there the left of the header is free); enabled while a delete
  // waits.
  {
    auto* revert = new wxButton(this, wxID_ANY, IosText("Revert Changes", "Herstel wijzigingen"),
                                wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    revert->SetName("ocpnios_revert");
    m_iosHead->Insert(1, revert, 0, wxALIGN_CENTER_VERTICAL);
    revert->Enable(ocpnios_PendingCount() > 0);
    revert->Bind(wxEVT_BUTTON, [](wxCommandEvent&) { ocpnios_RevertPending(); });
    wxWeakRef<wxWindow> wr(revert);
    ocpnios_WatchPending([wr]() {
      if (wr) wr->Enable(ocpnios_PendingCount() > 0);
    });
    if (QWidget* q = revert->GetHandle()) {
      q->setProperty("ocpnios_nav", true);
      q->style()->unpolish(q);
      q->style()->polish(q);
      revert->InvalidateBestSize();
      revert->SetMinSize(wxSize(q->sizeHint().width(), std::max(44, q->sizeHint().height())));
    }
  }
  // Direct apply: a switch, choice, radio button, slider or spin box that the user
  // changed is applied a moment later, as Apply did (OnApplyClick), without closing.
  // Only after a touch on the dialog: building a page may change controls from code.
  // Typed text counts on Done (or when a switch changes after it).
  {
    auto* lastTouch = new QElapsedTimer;  // lives as long as Options (deleted below)
    auto* pending = new QTimer;
    pending->setSingleShot(true);
    pending->setInterval(700);
    QObject::connect(pending, &QTimer::timeout, [this]() {
      if (!IsShown()) return;
      // Own ship at real scale with sizes still 0 or out of range: wait for Done, where
      // OpenCPN checks them (ApplyChanges). Applying at once showed its error message
      // right after choosing the icon type, before the sizes could be typed.
      if (m_pShipIconType && m_pShipIconType->GetSelection() > 0) {
        double len = 0, beam = 0, offx = 0, offy = 0;
        long minmm = 0;
        m_pOSLength->GetValue().ToDouble(&len);
        m_pOSWidth->GetValue().ToDouble(&beam);
        m_pOSGPSOffsetX->GetValue().ToDouble(&offx);
        m_pOSGPSOffsetY->GetValue().ToDouble(&offy);
        m_pOSMinSize->GetValue().ToLong(&minmm);
        if (len <= 0 || beam <= 0 || std::fabs(offx) > beam / 2.0 || offy < 0 || offy > len ||
            minmm <= 0 || minmm > 100)
          return;
      }
      wxLogMessage("ocpnios: Options applied after a change");
      wxCommandEvent ev(wxEVT_BUTTON, m_ApplyButton ? m_ApplyButton->GetId() : wxID_APPLY);
      IosLangRestore(this);  // OpenCPN reads the language back by its own name
      OnApplyClick(ev);
      IosLangRelabel(this);
    });
    if (QWidget* q = GetHandle()) {
      struct TouchFilter : QObject {
        QElapsedTimer* t;
        explicit TouchFilter(QElapsedTimer* tt, QObject* parent) : QObject(parent), t(tt) {}
        bool eventFilter(QObject* o, QEvent* e) override {
          const auto ty = e->type();
          if (ty == QEvent::MouseButtonRelease || ty == QEvent::TouchEnd ||
              ty == QEvent::KeyRelease)
            t->start();
          return false;
        }
      };
      qApp->installEventFilter(new TouchFilter(lastTouch, q));
    }
    auto changed = [this, lastTouch, pending](wxCommandEvent& e) {
      e.Skip();
      // A choice can show or hide rows (own ship at real scale, range rings). OpenCPN
      // then lays out the page but does not resize its scroll area: the new rows ran
      // over the ones below and the page did not scroll (iPad, Eigen Schip, 26 nov 2026).
      CallAfter([this]() {
        wxNotebook* nb = IosCurrentNotebook();
        wxWindow* page = nb ? nb->GetCurrentPage() : m_pListbook->GetCurrentPage();
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) {
          sw->Layout();
          sw->FitInside();
          sw->Refresh();
        }
      });
      wxLogDebug("ocpnios: Options change, touch %lld ms ago",
                 lastTouch->isValid() ? (long long)lastTouch->elapsed() : -1LL);
      if (lastTouch->isValid() && lastTouch->elapsed() < 1500 && IsShown())
        pending->start();
    };
    Bind(wxEVT_CHECKBOX, changed);
    Bind(wxEVT_RADIOBUTTON, changed);
    Bind(wxEVT_CHOICE, changed);
    Bind(wxEVT_COMBOBOX, changed);
    Bind(wxEVT_SLIDER, changed);
    Bind(wxEVT_SPINCTRL, [changed](wxSpinEvent& e) { changed(e); });
    Bind(wxEVT_SPINCTRLDOUBLE, [changed](wxSpinDoubleEvent& e) { changed(e); });
    Bind(wxEVT_DESTROY, [this, lastTouch, pending](wxWindowDestroyEvent& e) {
      e.Skip();
      if (e.GetEventObject() != this) return;
      pending->stop();
      pending->deleteLater();
      delete lastTouch;
    });
  }
  // Same style as the header of other dialogs (window_fit.cpp): blue text without
  // a frame (style rule in touch_ui.cpp).
  for (wxButton* b : {m_OKButton, m_iosBackButton})
    if (b && b->GetHandle()) {
      QWidget* q = b->GetHandle();
      q->setProperty("ocpnios_nav", true);
      // Already polished (wx queries the size on creation): polish again.
      q->style()->unpolish(q);
      q->style()->polish(q);
      b->InvalidateBestSize();
      b->SetMinSize(wxSize(std::max(64, q->sizeHint().width()), std::max(44, q->sizeHint().height())));
    }
}
#endif

#ifdef __OCPN__IOS__
// Units as one iOS form, for the compact layout (iPhone, built by IosAddMagVarRow) and
// the wide one (iPad and Mac, rebuilt when the page is fitted):
//  - bearings as one choice "True / Magnetic / Both" instead of two switches with long
//    texts (Xander, ronde 8: one list with a check mark). The two check boxes stay, hidden
//    and out of the form: OpenCPN fills and reads them as before (SetInitialSettings,
//    ApplyChanges); the choice follows and sets them;
//  - date and time as a choice like the units above (the segmented control ran past the
//    right edge of the card), kept in step with the radio buttons;
//  - the magnetic variation as a row "label ... field" (no box with an indent, no unit
//    beside the field that ran off the card, no desktop note about the WMM plugin);
//  - no empty bands between the groups.
// wide: the layout of an iPad or Mac (the page fitted), where the choices made here are not
// made form values by the layout code as on an iPhone.
void IosUnitsForm(options* o, wxWindow* panel, wxFlexGridSizer* units, bool wide) {
  if (!o->pCBTrueShow || !o->pCBMagShow || !o->pMagVar || panel->GetName() == "ocpnios_units")
    return;
  panel->SetName("ocpnios_units");
  auto holds = [](wxSizer* sz, wxWindow* w) {
    std::function<bool(wxSizer*)> f = [&](wxSizer* z) {
      for (wxSizerItem* it : z->GetChildren())
        if (it->GetWindow() == w || (it->GetSizer() && f(it->GetSizer()))) return true;
      return false;
    };
    return f(sz);
  };
  auto indexOf = [&](wxWindow* w) {
    int i = 0;
    for (wxSizerItem* it : units->GetChildren()) {
      if (it->GetWindow() == w || (it->GetSizer() && holds(it->GetSizer(), w))) return i;
      i++;
    }
    return -1;
  };
  // Field and label of the variation out of their old place (wide layout: a row in the
  // bearings group).
  for (wxWindow* w : {(wxWindow*)o->itemStaticTextUserVar, (wxWindow*)o->pMagVar,
                      (wxWindow*)o->itemStaticTextUserVar2})
    if (w && w->GetContainingSizer()) w->GetContainingSizer()->Detach(w);
  // Everything from the bearing switches on goes; what is left in it is hidden.
  const int from = indexOf(o->pCBTrueShow);
  if (from >= 0) {
    std::vector<wxWindow*> gone;
    std::function<void(wxSizer*)> collect = [&](wxSizer* z) {
      for (wxSizerItem* it : z->GetChildren()) {
        if (it->GetWindow()) gone.push_back(it->GetWindow());
        if (it->GetSizer()) collect(it->GetSizer());
      }
    };
    while ((int)units->GetItemCount() > from) {
      wxSizerItem* it = units->GetItem((size_t)from);
      if (it->GetWindow()) {
        gone.push_back(it->GetWindow());
        units->Detach(from);
      } else {
        if (it->GetSizer()) collect(it->GetSizer());
        units->Remove(from);  // deletes the sizer, not its windows
      }
    }
    for (wxWindow* w : gone)
      if (w == o->pCBTrueShow || w == o->pCBMagShow)
        w->Hide();
      else
        w->Destroy();
  }
  wxArrayString kinds;
  kinds.Add(IosText("True", "Waar"));
  kinds.Add(IosText("Magnetic", "Magnetisch"));
  kinds.Add(IosText("Both", "Beide"));
  auto* bearings = new wxChoice(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, kinds);
  units->Add(bearings, o->inputFlags);
  // A grey value with the chevrons, as the units above (on an iPad it was a boxed
  // desktop choice beside its label, build 13).
  if (wide) ocpnios_MarkFormValue(bearings);
  wxCheckBox* t = o->pCBTrueShow;
  wxCheckBox* m = o->pCBMagShow;
  bearings->Bind(wxEVT_CHOICE, [t, m](wxCommandEvent& e) {
    const int i = e.GetSelection();
    t->SetValue(i != 1);
    m->SetValue(i != 0);
  });
  bearings->Bind(wxEVT_UPDATE_UI, [t, m, bearings](wxUpdateUIEvent&) {
    const int i = t->GetValue() && m->GetValue() ? 2 : m->GetValue() ? 1 : 0;
    if (bearings->GetSelection() != i) bearings->SetSelection(i);
  });

  // Date and time.
  const int tzIndex = o->pTimezoneLocalTime ? indexOf(o->pTimezoneLocalTime) : -1;
  if (tzIndex >= 0) {
    wxSizerItem* it = units->GetItem((size_t)tzIndex);
    wxRadioButton* local = o->pTimezoneLocalTime;
    wxRadioButton* utc = o->pTimezoneUTC;
    if (it->GetSizer()) {
      // Detach the radio buttons first: removing the sizer keeps them, hidden.
      for (wxWindow* w : {(wxWindow*)local, (wxWindow*)utc})
        if (w->GetContainingSizer()) w->GetContainingSizer()->Detach(w);
      units->Remove(tzIndex);
    } else {
      units->Detach(tzIndex);
    }
    local->Hide();
    utc->Hide();
    wxArrayString zones;
    zones.Add(local->GetLabel());
    zones.Add(utc->GetLabel());
    auto* tz = new wxChoice(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, zones);
    units->Insert(tzIndex, tz, o->inputFlags);
    tz->SetName("ocpnios_units_tz");
    if (wide) ocpnios_MarkFormValue(tz);  // as the bearings above
    tz->Bind(wxEVT_CHOICE, [local, utc](wxCommandEvent& e) {
      local->SetValue(e.GetSelection() == 0);
      utc->SetValue(e.GetSelection() == 1);
    });
    tz->Bind(wxEVT_UPDATE_UI, [utc, tz](wxUpdateUIEvent&) {
      const int i = utc->GetValue() ? 1 : 0;
      if (tz->GetSelection() != i) tz->SetSelection(i);
    });
  }
  // One form without the desktop's empty bands between the groups.
  for (int i = (int)units->GetItemCount() - 1; i >= 0; i--)
    if (units->GetItem((size_t)i)->IsSpacer()) units->Remove(i);

  // Variation: label and field. The label as the other labels of the form (with the
  // flags of the first one: on an iPad labelFlags indented it).
  units->Add(o->itemStaticTextUserVar, o->labelFlags);
  if (wide && units->GetItemCount() > 1)
    if (wxSizerItem* first = units->GetItem((size_t)0))
      if (wxSizerItem* mine = units->GetItem(o->itemStaticTextUserVar)) {
        mine->SetFlag(first->GetFlag());
        mine->SetBorder(first->GetBorder());
      }
  // Over the width of the value column, the field at its right end, in line with the
  // arrows of the choices above.
  // One row "Variation [2.0] ° [W]": the amount and east or west in the row itself,
  // as on a chart, not a sign with a note below the list (Xander, 28 Nov 2026; the
  // desktop has "deg (-W, +E)" behind the field). OpenCPN's own field stays, hidden,
  // and gets the signed value.
  auto* magVarSizer = new wxBoxSizer(wxHORIZONTAL);
  magVarSizer->AddStretchSpacer(1);
  auto* amount = new wxTextCtrl(panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                wxTE_RIGHT);
  amount->SetMinSize(wxSize(panel->GetCharWidth() * 5, -1));
  // Only a variation can be typed: 0 to 180 with one decimal (testers, build 13: the field
  // took "99999abc-"). East or west is the choice beside it, so no sign either.
  if (auto* le = qobject_cast<QLineEdit*>(amount->GetHandle())) {
    le->setValidator(new QRegularExpressionValidator(
        QRegularExpression("^(180([.,]0?)?|(1[0-7][0-9]|[0-9]{1,2})([.,][0-9]?)?)?$"), le));
    le->setInputMethodHints(Qt::ImhFormattedNumbersOnly | Qt::ImhNoPredictiveText);
    le->setMaxLength(5);
  }
  auto* deg = new wxStaticText(panel, wxID_ANY, wxString::FromUTF8("\u00b0"));
  wxArrayString ew;
  ew.Add(IosText("E", "O"));
  ew.Add(IosText("W", "W"));
  auto* side = new wxChoice(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, ew);
  magVarSizer->Add(amount, 0, wxALIGN_CENTRE_VERTICAL);
  magVarSizer->Add(deg, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 4);
  magVarSizer->Add(side, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
  ocpnios_MarkFormValue(side);  // grey value with the chevrons, as the rows above
  magVarSizer->Add(o->pMagVar, 0, wxALIGN_CENTRE_VERTICAL);  // in the row, hidden
  o->pMagVar->Hide();
  units->Add(magVarSizer, 0, wxEXPAND | wxALIGN_CENTRE_VERTICAL);
  {
    wxWeakRef<wxTextCtrl> mv = o->pMagVar, am = amount;
    wxWeakRef<wxChoice> sd = side;
    // OpenCPN's value (signed, + east) into the row.
    auto load = [mv, am, sd]() {
      if (!mv || !am || !sd) return;
      double v = 0;
      mv->GetValue().ToDouble(&v);
      am->ChangeValue(wxString::Format("%.1f", std::fabs(v)));
      sd->SetSelection(v < 0 ? 1 : 0);
      am->Enable(mv->IsEnabled());  // with the WMM plugin the variation comes from it
      sd->Enable(mv->IsEnabled());
    };
    // The row into OpenCPN's field, with the sign of east or west.
    auto store = [mv, am, sd]() {
      if (!mv || !am || !sd) return;
      double v = 0;
      wxString t = am->GetValue();
      t.Replace(",", ".");
      t.ToDouble(&v);
      v = std::fabs(v);
      if (sd->GetSelection() == 1) v = -v;
      mv->ChangeValue(wxString::Format("%.1f", v));
    };
    load();
    o->pMagVar->Bind(wxEVT_TEXT, [load](wxCommandEvent& e) { e.Skip(); load(); });
    amount->Bind(wxEVT_TEXT, [store](wxCommandEvent& e) { e.Skip(); store(); });
    side->Bind(wxEVT_CHOICE, [store](wxCommandEvent& e) { e.Skip(); store(); });
    // OpenCPN fills its field when Settings opens (SetInitialSettings): again then.
    amount->Bind(wxEVT_UPDATE_UI, [load, mv, am](wxUpdateUIEvent&) {
      if (!mv || !am) return;
      double a = 0, b = 0;
      mv->GetValue().ToDouble(&a);
      wxString t = am->GetValue();
      t.Replace(",", ".");
      t.ToDouble(&b);
      if (std::fabs(std::fabs(a) - b) > 0.05 || am->IsEnabled() != mv->IsEnabled()) load();
    });
  }
  if (o->itemStaticTextUserVar2) o->itemStaticTextUserVar2->Hide();
  // The values made here with the right edge of the units above (with inputFlags their
  // chevrons stood 30 pt further right on an iPad, build 13).
  if (wide && units->GetItemCount() > 1)
    if (wxSizerItem* ref = units->GetItem((size_t)1))
      for (wxSizerItem* it : units->GetChildren()) {
        const bool mine = it->GetWindow() == bearings ||
                          (it->GetSizer() && it->GetSizer() == magVarSizer) ||
                          (o->pTimezoneUTC && it->GetWindow() &&
                           dynamic_cast<wxChoice*>(it->GetWindow()) &&
                           it->GetWindow()->GetName() == "ocpnios_units_tz");
        if (!mine) continue;
        const int sides = wxLEFT | wxRIGHT | wxTOP | wxBOTTOM;  // one border for all
        it->SetFlag((it->GetFlag() & ~sides) | (ref->GetFlag() & sides));
        it->SetBorder(ref->GetBorder());
      }
  panel->Layout();
}

// iOS: part of CreatePanel_Units (compact layout): the variation row, then the form.
void options::IosAddMagVarRow(wxScrolledWindow* panelUnits,
                              wxFlexGridSizer* unitsSizer,
                              int group_item_spacing) {
  itemStaticTextUserVar =
      new wxStaticText(panelUnits, wxID_ANY, _("Assumed magnetic variation"));
  pMagVar = new wxTextCtrl(panelUnits, ID_OPTEXTCTRL, "", wxDefaultPosition,
                           wxSize(GetCharWidth() * 5, -1), wxTE_RIGHT);
  // The unit is in the note below the form (IosMagVarNote): next to the field it ran
  // past the right edge of the card. OpenCPN still uses the label (hidden).
  itemStaticTextUserVar2 = new wxStaticText(panelUnits, wxID_ANY, wxString::FromUTF8("\u00b0"));
  IosUnitsForm(this, panelUnits, unitsSizer);
}

#endif

#ifdef __OCPN__IOS__
// iOS: show tide datasets by file name instead of the full app container path
// (unreadably long). The full path is restored on save (options::ApplyChanges).
static std::map<wxString, wxString> s_iosTcFull;
wxString ocpnios_TcShow(const wxString& full) {
  wxString shown = wxFileName(full).GetFullName();
  if (shown.empty()) return full;
  auto it = s_iosTcFull.find(shown);
  if (it != s_iosTcFull.end() && it->second != full) return full;  // duplicate name
  s_iosTcFull[shown] = full;
  return shown;
}
wxString ocpnios_TcFull(const wxString& shown) {
  auto it = s_iosTcFull.find(shown);
  return it != s_iosTcFull.end() ? it->second : shown;
}
#endif

#if defined(__OCPN__IOS__) && defined(OCPN_OPTIONS_USE_LISTBOOK)
// Light/dark switched while Options is open (color_scheme.mm via
// ocpnios_RefreshSheetLooks): its own look again, as after a resize.
void ocpnios_RefreshOptionsLook() {
  if (!g_options || !g_options->IsShown()) return;
  g_options->IosApplyLayout();
  // The waypoint icons in the colours of the look: they were filled in with the page. After
  // this: OpenCPN dims its icons later in the same change.
  QTimer::singleShot(0, qApp, [] {
    if (!g_options || !pWayPointMan) return;
    for (OCPNIconCombo* c : {g_options->pWaypointDefaultIconChoice, g_options->pRoutepointDefaultIconChoice}) {
      if (!c || c->GetCount() == 0) continue;
      // By name: the change of scheme loads the icons again, and their number can differ by
      // one from when the page was made (OCI-171).
      const wxString chosen = c->GetStringSelection();
      c->Clear();
      for (int i = 0; i < pWayPointMan->GetNumIcons(); i++)
        c->Append(*pWayPointMan->GetIconDescription(i),
                  pWayPointMan->GetIconBitmapForList(i, 2 * g_options->GetCharHeight()));
      if (const int at = c->FindString(chosen, true); at != wxNOT_FOUND) c->Select(at);
    }
  });
  if (QWidget* q = g_options->GetHandle())
    for (QWidget* c : q->findChildren<QWidget*>()) c->update();
}
#else
void ocpnios_RefreshOptionsLook() {}
#endif
