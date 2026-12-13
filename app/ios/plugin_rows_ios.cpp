// Settings > Plugins as an iOS list (Xander, 28 Nov 2026, variant A of the mockup): two
// cards, "On" and "Available", each in alphabetical order; a row has the plugin's icon,
// its name, a short line and a switch. A tap on the row opens its page: icon, version
// and author, Preferences, the description and the manual. On means the plugin's
// toolbar button is on as well (no separate switch).
// The core's own list (PluginListPanel, one PluginPanel per plugin) stays, hidden: the
// switch and Preferences go through its panels, so the core does the work as before.
// The order changes only when the page is opened again, so a row does not jump away
// under the finger.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include <wx/wx.h>
#include <wx/scrolwin.h>
#include <wx/weakref.h>

#include <QCoreApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QLabel>
#include <QMouseEvent>
#include <QTimer>
#include <QWidget>

#include "pluginmanager.h"
#include "model/plugin_loader.h"
#include "ocpn_plugin.h"
#include "color_scheme.h"  // ocpnios_UiLook

#ifdef __OCPN__IOS__

void ocpnios_AddChevron(QWidget* button);           // options_ios.cpp
void ocpnios_SetSettingsTitle(const wxString& t);   // options_ios.cpp
void ocpnios_OpenUrl(const wxString& url);          // app_version.mm
void ocpnios_SetPluginToolbarShown(const wxString& commonName, bool shown);  // toolbar_ios.cpp
void ocpnios_KeepColour(QWidget* w, const QColor& c);  // glass_nav.cpp
void ocpnios_ForgetSizer(wxWindow* host, wxSizer* root);  // fit_width.cpp
void ocpnios_RefitSettingsPage(wxWindow* page);           // options_ios.cpp
void ocpnios_PluginRowsBuild(wxWindow* page);             // below
void ocpnios_ToolbarEditorInto(wxWindow* page, wxSizer* into);  // toolbar_edit_ios.cpp
int ocpnios_ToolbarDirect();                                     // toolbar_ios.cpp
void NotifySetupOptionsPlugin(const PlugInData* pd);             // pluginmanager.cpp

bool ocpnios_PluginHasToolbarButton(const wxString& commonName);  // toolbar_ios.cpp

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

// What a plugin waits for before it shows something, given by the plugin itself (course_predictor_pi): 0
// nothing, 1 position and course, 2 a turn.
static std::map<std::string, int (*)()> s_waits;
void ocpnios_RegisterPluginWait(const char* plugin, int (*missing)()) {
  if (missing) s_waits[plugin] = missing;
  else s_waits.erase(plugin);
}

namespace {

wxWindow* s_page = nullptr;          // the Plugins page
wxBoxSizer* s_holder = nullptr;      // the list or one plugin's page
bool s_stale = true;                 // build the list again at the next fit
std::vector<wxWeakRef<wxWindow>> s_rows;  // the windows of the rows in s_holder

// The holder of the rows. The core clears the page sizer when it reloads the
// plugins (options.cpp, DoOnPageChange), which deletes this sizer but not the
// windows in it: they are children of the page. The destructor removes them at
// once, so no old row (and no old switch of an autopilot plugin) stays on the
// page, visible or tappable, until the next build.
class RowsHolder : public wxBoxSizer {
public:
  RowsHolder() : wxBoxSizer(wxVERTICAL) {}
  ~RowsHolder() override {
    if (s_holder != this) return;
    // The items still exist here (~wxSizer deletes them after this body): the
    // card painters forget them while they are valid.
    if (s_page) ocpnios_ForgetSizer(s_page, this);
    for (auto& w : s_rows)
      if (w) w->Destroy();
    s_rows.clear();
    s_holder = nullptr;
    s_stale = true;
  }
};

void CollectWindows(wxSizer* sizer) {
  for (wxSizerItem* item : sizer->GetChildren()) {
    if (item->IsWindow()) s_rows.emplace_back(item->GetWindow());
    else if (item->IsSizer()) CollectWindows(item->GetSizer());
  }
}
wxString s_detail;                   // common name of the plugin shown, empty: the list
// s_detail for the Toolbar page (B-22): no plugin has this name.
const char* const kToolbarPage = "#toolbar";

// By the app's language (the translation of "Settings" did not say so on an iPad).
bool Dutch() {
  const wxLocale* l = wxGetLocale();
  return l && l->GetCanonicalName().StartsWith("nl");
}
wxString Tr(const char* en, const char* nl) { return ocpnios_Tr(en, nl); }

// Names and short lines as in the mockup Xander approved, for the plugins in the app;
// another plugin shows its own name and the first line of its own description.
struct Names {
  const char *en, *nl, *lineEn, *lineNl;
  // For the plugins built into the app the catalogue data are empty: the author as the
  // OpenCPN plugin catalogue gives it, and a manual whose page was checked to load
  // (28 Nov 2026). Empty: none known.
  const char* author = "";
  const char* manual = "";
};
const std::map<wxString, Names>& Known() {
  static const std::map<wxString, Names> m = {
      {"ChartDownloader", {"Chart Downloader", "Kaart-downloader", "Download charts", "Kaarten downloaden", "", "https://opencpn-manuals.github.io/main/chartdldr/index.html"}},
      {"Dashboard", {"Dashboard", "Instrumentenpaneel", "Instruments on the chart", "Instrumenten op de kaart", "", "https://opencpn-manuals.github.io/main/dashboard/index.html"}},
      {"GRIB", {"GRIB", "GRIB", "Weather and GRIB files", "Weer en GRIB-kaarten", "", "https://opencpn-manuals.github.io/main/grib/index.html"}},
      {"WeatherRouting", {"Weather Routing", "Weerroutering", "Route by the weather", "Route op basis van weer", "Sean d'Epagnier", "https://github.com/rgleason/weather_routing_pi"}},
      {"NavicoAutopilot", {"Navico Autopilot", "Navico-stuurautomaat", "B&G and Simrad over NMEA 2000", "B&G en Simrad via NMEA 2000"}},
      {"o-charts", {"o-charts", "o-charts", "Charts from o-charts.org", "Kaarten van o-charts.org"}},
      {"Tactics", {"Tactics", "Tactics", "Sailing performance and laylines", "Zeilprestaties en laylines", "", "https://opencpn.org/OpenCPN/plugins/tactics.html"}},
      {"Polar", {"Polar", "Polar", "Polar diagrams", "Polardiagrammen", "Peter Tulp", "https://opencpn.org/OpenCPN/plugins/polar.html"}},
      {"WMM", {"WMM", "WMM", "Magnetic variation", "Magnetische variatie", "", "https://opencpn-manuals.github.io/main/wmm/index.html"}},
      {"VDR", {"VDR", "VDR", "Record and play back voyage data", "Reisgegevens opnemen en afspelen", "", "https://opencpn.org/OpenCPN/plugins/vdr.html"}},
      {"Watchdog", {"Watchdog", "Watchdog", "Alarms for anchor, course and more", "Alarmen voor anker, koers en meer", "Sean d'Epagnier", "https://opencpn.org/OpenCPN/plugins/watchdog.html"}},
      {"RaymarineAutopilot", {"Raymarine Autopilot", "Raymarine-stuurautomaat", "Smartpilot and EVO", "Smartpilot en EVO", "Bernd Cirotzki", "https://opencpn-manuals.github.io/main/autopilot-rm/0.1/index.html"}},
      {"Raymarine autopilot", {"Raymarine Autopilot", "Raymarine-stuurautomaat", "Smartpilot and EVO", "Smartpilot en EVO", "Bernd Cirotzki", "https://opencpn-manuals.github.io/main/autopilot-rm/0.1/index.html"}},
      {"pypilot", {"pypilot", "pypilot", "Open source autopilot", "Open-source stuurautomaat", "", "https://opencpn-manuals.github.io/main/pypilot/index.html"}},
      {"Autopilot Route", {"Autopilot Route", "Autopilot Route", "Follow a route with the autopilot", "Route volgen met de stuurautomaat", "Sean D'Epagnier", ""}},
      {"Radar", {"Radar", "Radar", "Radar on the chart", "Radar op de kaart", "", "https://opencpn.org/OpenCPN/plugins/radarPI.html"}},
      {"Mayara", {"Mayara", "Mayara", "Radar from a mayara server", "Radar via mayara-server"}},
      {"Climatology", {"Climatology", "Klimatologie", "Monthly climate data", "Klimaatgegevens per maand"}},
      {"Course Predictor", {"Course Predictor", "Koersvoorspelling", "Curved course line", "Gebogen koerslijn", "", "https://github.com/xanderburchartz/course_predictor_pi"}},
  };
  return m;
}
// The iOS icon of a plugin (Xander, 28 Nov 2026: "Doe alle 16 maar zo"; Climatology the
// 17th, its own icon on the tile): a tile after
// the plugin's own icon, drawn for the app (app/ios/ui/plugins, in the bundle under
// SharedSupport/uidata/ios/plugins). Another plugin keeps its own bitmap.
wxBitmap IosIcon(const PlugInData& p, int pt) {
  static const std::map<wxString, const char*> keys = {
      {"ChartDownloader", "chartdldr"}, {"Dashboard", "dashboard"}, {"GRIB", "grib"},
      {"WeatherRouting", "weatherrouting"}, {"NavicoAutopilot", "navico"},
      {"o-charts", "ocharts"}, {"Tactics", "tactics"}, {"Polar", "polar"}, {"WMM", "wmm"},
      {"VDR", "vdr"}, {"Watchdog", "watchdog"}, {"RaymarineAutopilot", "raymarine"},
      {"Raymarine autopilot", "raymarine"}, {"pypilot", "pypilot"},
      {"Autopilot Route", "autopilotroute"}, {"Radar", "radar"}, {"Mayara", "mayara"},
      {"Climatology", "climatology"}, {"Course Predictor", "coursepredictor"}};
  auto it = keys.find(p.m_common_name);
  if (it == keys.end()) return wxBitmap();
  const wxString file = wxString::FromUTF8(
      (QCoreApplication::applicationDirPath() + "/SharedSupport/uidata/ios/plugins/" + it->second + ".png")
          .toUtf8()
          .constData());
  wxImage im;
  if (!wxFileExists(file) || !im.LoadFile(file, wxBITMAP_TYPE_PNG)) return wxBitmap();
  im.Rescale(pt * 2, pt * 2, wxIMAGE_QUALITY_HIGH);
  // At dusk and at night as dimmed as the rest of the screen (the light tiles were the
  // brightest thing on it at night).
  const double dim = ocpnios_UiLook() == kUiNight ? 0.4 : ocpnios_UiLook() == kUiDusk ? 0.7 : 1.0;
  if (dim < 1.0) {
    unsigned char* px = im.GetData();
    const size_t n = size_t(im.GetWidth()) * im.GetHeight() * 3;
    for (size_t i = 0; i < n; i++) px[i] = static_cast<unsigned char>(px[i] * dim);
  }
  wxBitmap out(im);
  out.SetScaleFactor(2.0);
  return out;
}

wxString DisplayName(const PlugInData& p) {
  auto it = Known().find(p.m_common_name);
  if (it == Known().end()) return p.m_common_name;
  return Tr(it->second.en, it->second.nl);
}
wxString ShortLine(const PlugInData& p) {
  auto it = Known().find(p.m_common_name);
  if (it != Known().end()) return Tr(it->second.lineEn, it->second.lineNl);
  wxString s = p.m_short_description;
  s.Replace("\n", " ");
  return s.Strip(wxString::both);
}

PluginListPanel* List() {
  PluginListPanel* found = nullptr;
  std::function<void(wxWindow*)> find = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (found) return;
      if (auto* l = dynamic_cast<PluginListPanel*>(c)) found = l;
      else find(c);
    }
  };
  if (s_page) find(s_page);
  return found;
}
std::vector<PluginPanel*> Panels() {
  std::vector<PluginPanel*> out;
  if (PluginListPanel* l = List())
    for (wxWindow* c : l->GetChildren())
      if (auto* p = dynamic_cast<PluginPanel*>(c))
        if (p->GetPlugin() && !p->GetPlugin()->m_common_name.empty()) out.push_back(p);
  return out;
}
PluginPanel* PanelFor(const wxString& name) {
  for (PluginPanel* p : Panels())
    if (p->GetPlugin()->m_common_name == name) return p;
  return nullptr;
}

wxBitmap Scaled(const wxBitmap& b, int px) {
  if (!b.IsOk()) return wxBitmap();
  wxImage im = b.ConvertToImage();
  // The sheet draws in points; twice the points for a sharp icon on a Retina screen.
  im.Rescale(px * 2, px * 2, wxIMAGE_QUALITY_HIGH);
  wxBitmap out(im);
  out.SetScaleFactor(2.0);
  return out;
}

// A tap on a row (not on its switch) opens the plugin's page.
class RowTap : public QObject {
 public:
  RowTap(QWidget* w, const wxString& name) : QObject(w), m_name(name) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    // A tap, not the end of a swipe that scrolls the page (it opened a plugin).
    if (ev->type() == QEvent::MouseButtonPress) {
      m_down = static_cast<QMouseEvent*>(ev)->globalPosition().toPoint();
      return false;
    }
    if (ev->type() == QEvent::MouseButtonRelease &&
        (static_cast<QMouseEvent*>(ev)->globalPosition().toPoint() - m_down).manhattanLength() < 12) {
      const wxString name = m_name;
      wxTheApp->CallAfter([name]() {
        s_detail = name;
        s_stale = true;
        // Built and laid out at once: the page is on screen.
        if (s_page) ocpnios_RefitSettingsPage(s_page);
      });
      return true;
    }
    return false;
  }

 private:
  wxString m_name;
  QPoint m_down;
};

// The radius of a card one row high: at most half its height, or Qt drops the rounding
// and the card is a square band (as fit_width.cpp BoxRadius).
class RowRadius : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* box = qobject_cast<QWidget*>(obj);
    if (box && (ev->type() == QEvent::Resize || ev->type() == QEvent::Show)) {
      const int r = std::min(24, box->height() / 2 - 1);
      if (r > 0 && r != m_r) {
        m_r = r;
        QString ss = box->styleSheet();
        const int cut = ss.indexOf("/*ocpnios-rowradius*/");
        if (cut >= 0) ss.truncate(cut);
        box->setStyleSheet(ss + QString("/*ocpnios-rowradius*/QGroupBox { border-radius: %1px; }").arg(r));
      }
    }
    return false;
  }

 private:
  int m_r = 0;
};

wxStaticBoxSizer* Card(wxWindow* page, const wxString& title) {
  auto* sb = new wxStaticBoxSizer(wxVERTICAL, page, title);
  sb->GetStaticBox()->Lower();
  s_holder->Add(sb, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
  return sb;
}

wxStaticText* Grey(wxWindow* page, const wxString& text) {
  auto* t = new wxStaticText(page, wxID_ANY, text);
  t->SetForegroundColour(wxColour(142, 142, 147));
  ocpnios_KeepColour(t->GetHandle(), QColor(142, 142, 147));
  wxFont f = t->GetFont();
  f.SetPointSize(std::max(9, f.GetPointSize() - 3));
  t->SetFont(f);
  return t;
}

// One line, shortened with "..." to the room beside the icon and the switch, as an iOS
// cell does (a wrapped or wide line made the page code put the row's parts under each
// other). "&" is not a mnemonic here ("B&G").
void Fit(wxStaticText* t, wxString text, int room) {
  if (QWidget* q = t->GetHandle()) {
    q->setProperty("ocpnios_nowrap", true);
    if (room > 40)
      text = wxString::FromUTF8(QFontMetrics(q->font())
                                    .elidedText(QString::fromUtf8(text.utf8_str().data()),
                                                Qt::ElideRight, room)
                                    .toUtf8()
                                    .constData());
  }
  text.Replace("&", "&&");
  t->SetLabel(text);
}

void BuildList(wxWindow* page) {
  // Card margins and padding, icon, gaps and switch (51 pt).
  const int room = page->GetClientSize().x - 2 * (8 + 16) - 2 * 10 - 29 - 12 - 8 - 51;
  // Toolbar (B-22): "Toolbar   3 direct ›", to the page with the order of the plugins on
  // the toolbar (the same page as a long press on the toolbar).
  {
    wxStaticBoxSizer* card = Card(page, "");
    // No heading and no room kept for one (as options_ios.cpp IosNoHeadingLine), and a
    // radius that fits the one row: with the sheet's 24 px the card was a square band.
    wxFont tiny = card->GetStaticBox()->GetFont();
    tiny.SetPointSize(1);
    card->GetStaticBox()->SetFont(tiny);
    if (QWidget* q = card->GetStaticBox()->GetHandle()) {
      q->setStyleSheet(q->styleSheet() + "QGroupBox { margin-top: 0px; padding-top: 0px; }");
      q->installEventFilter(new RowRadius(q));
    }
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* title = new wxStaticText(page, wxID_ANY, Tr("Toolbar", "Werkbalk"));
    row->Add(title, 1, wxALIGN_CENTER_VERTICAL);
    wxStaticText* value = Grey(page, wxString::Format("%d ", ocpnios_ToolbarDirect()) +
                                         Tr("direct", "direct"));
    value->SetFont(title->GetFont());
    row->Add(value, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
    wxStaticText* chev = Grey(page, wxString::FromUTF8("\u203A"));
    chev->SetFont(title->GetFont().Larger());
    row->Add(chev, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
    card->Add(row, 0, wxEXPAND | wxALL, 10);
    for (wxWindow* w : std::initializer_list<wxWindow*>{title, value, chev})
      if (w->GetHandle()) w->GetHandle()->installEventFilter(new RowTap(w->GetHandle(), kToolbarPage));
  }
  std::vector<PluginPanel*> on, off;
  for (PluginPanel* p : Panels()) (p->GetPlugin()->m_enabled ? on : off).push_back(p);
  auto byName = [](PluginPanel* a, PluginPanel* b) {
    return QString::fromUtf8(DisplayName(*a->GetPlugin()).utf8_str().data())
               .localeAwareCompare(QString::fromUtf8(DisplayName(*b->GetPlugin()).utf8_str().data())) < 0;
  };
  std::sort(on.begin(), on.end(), byName);
  std::sort(off.begin(), off.end(), byName);
  for (auto* group : {&on, &off}) {
    if (group->empty()) continue;
    wxStaticBoxSizer* card = Card(page, group == &on ? Tr("On", "Aan") : Tr("Available", "Beschikbaar"));
    for (PluginPanel* p : *group) {
      const PlugInData& d = *p->GetPlugin();
      const wxString name = d.m_common_name;
      auto* row = new wxBoxSizer(wxHORIZONTAL);
      wxBitmap tile = IosIcon(d, 29);
      auto* icon = new wxStaticBitmap(page, wxID_ANY, tile.IsOk() ? tile : Scaled(d.m_bitmap, 29));
      icon->SetMinSize(wxSize(29, 29));
      row->Add(icon, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
      auto* col = new wxBoxSizer(wxVERTICAL);
      auto* title = new wxStaticText(page, wxID_ANY, wxEmptyString);
      Fit(title, DisplayName(d), room);
      // Over the row's width up to the switch: a tap right of a short name ("Watchdog")
      // landed on the card and did nothing.
      col->Add(title, 0, wxEXPAND);
      wxStaticText* line = nullptr;
      const wxString sub = ShortLine(d);
      if (!sub.empty()) {
        line = Grey(page, wxEmptyString);
        Fit(line, sub, room);
        col->Add(line, 0, wxEXPAND | wxTOP, 2);
      }
      row->Add(col, 1, wxALIGN_CENTER_VERTICAL | wxTOP | wxBOTTOM, 6);
      auto* sw = new wxCheckBox(page, wxID_ANY, wxEmptyString);
      // Found by the test hooks (the page code renames check boxes, a property stays).
      if (sw->GetHandle()) sw->GetHandle()->setProperty("ocpnios_plugin_switch", QString::fromUtf8(name.utf8_str().data()));
      sw->SetValue(d.m_enabled);
      row->Add(sw, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
      card->Add(row, 0, wxEXPAND | wxALL, 4);
      for (wxWindow* w : std::initializer_list<wxWindow*>{icon, title, line})
        if (w && w->GetHandle()) w->GetHandle()->installEventFilter(new RowTap(w->GetHandle(), name));
      sw->Bind(wxEVT_CHECKBOX, [name, sw](wxCommandEvent& e) {
        e.Skip();
        // Only a switch of the rows shown now acts (never one of an old list).
        if (!s_holder || !s_holder->GetItem(sw, true)) return;
        const bool on = e.IsChecked();
        // On means its toolbar button is on too (Xander 28 Nov 2026).
        if (on) ocpnios_SetPluginToolbarShown(name, true);
        // What PluginPanel::OnPluginEnableToggle does, without the panel afterwards: a plugin
        // that adds a settings page as it starts (o-charts) has the core rebuild its list, the
        // panel is gone then and its font update crashed (OCI-129).
        if (PluginPanel* p = PanelFor(name)) {
          const PlugInData data = *p->GetPlugin();
          auto* loader = PluginLoader::GetInstance();
          loader->SetEnabled(name, on);
          loader->UpdatePlugIns();
          if (on) NotifySetupOptionsPlugin(&data);
          if (data.m_status == PluginStatus::System) loader->evt_pluglist_change.Notify();
        }
        // The core rebuilds and shows its list after a change: hidden again.
        wxTheApp->CallAfter([]() {
          if (PluginListPanel* l = List()) l->Hide();
          if (s_page) s_page->Layout();
        });
      });
    }
  }
}

void BuildDetail(wxWindow* page, PluginPanel* p) {
  const PlugInData& d = *p->GetPlugin();
  // Icon, then version and author under it, as an app's page in the iOS Settings app.
  auto* top = new wxBoxSizer(wxVERTICAL);
  wxBitmap tile = IosIcon(d, 76);
  auto* icon = new wxStaticBitmap(page, wxID_ANY, tile.IsOk() ? tile : Scaled(d.m_bitmap, 76));
  icon->SetMinSize(wxSize(76, 76));
  top->Add(icon, 0, wxALIGN_CENTER_HORIZONTAL | wxTOP, 12);
  wxString ver = d.m_version_str.empty()
                     ? wxString::Format("%d.%d", d.m_version_major, d.m_version_minor)
                     : d.m_version_str;
  wxString info = Tr("Version", "Versie") + " " + ver;
  auto known = Known().find(d.m_common_name);
  wxString author = wxString::FromUTF8(d.m_managed_metadata.author.c_str());
  if (author.empty() && known != Known().end()) author = wxString::FromUTF8(known->second.author);
  if (!author.empty()) info += wxString::FromUTF8(" · ") + author;
  top->Add(Grey(page, info), 0, wxALIGN_CENTER_HORIZONTAL | wxTOP, 10);
  s_holder->Add(top, 0, wxEXPAND);

  const wxString name = d.m_common_name;
  if (d.m_enabled && d.m_init_state && (d.m_cap_flag & WANTS_PREFERENCES)) {
    wxStaticBoxSizer* c = Card(page, "");
    auto* prefs = new wxButton(page, wxID_ANY, Tr("Preferences", "Voorkeuren"));
    // One row: a little higher than the row itself, or Qt drops the card's rounding
    // (a radius larger than half its height) and it is a square band.
    auto* one = new wxBoxSizer(wxVERTICAL);
    one->Add(prefs, 0, wxEXPAND);
    c->Add(one, 0, wxEXPAND | wxALL, 6);
    if (prefs->GetHandle()) ocpnios_AddChevron(prefs->GetHandle());
    prefs->Bind(wxEVT_BUTTON, [name](wxCommandEvent&) {
      if (PluginPanel* pp = PanelFor(name)) {
        wxCommandEvent ev(wxEVT_BUTTON);
        pp->OnPluginPreferences(ev);
      }
    });
  }
  // Switched on and nothing happens (OCI-153): where it is, and what it waits for.
  if (d.m_enabled && d.m_init_state) {
    auto note = [&](const wxString& t) {
      wxStaticText* g = Grey(page, t);
      s_holder->Add(g, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 18);
      return g;
    };
    if (!ocpnios_PluginHasToolbarButton(name))
      note(Tr("This plugin has no button on the toolbar.", "Deze plugin heeft geen knop in de werkbalk."));
    if (s_waits.count(name.ToStdString())) {
      auto waits = [name]() -> wxString {
        const auto it = s_waits.find(name.ToStdString());
        const int m = it == s_waits.end() ? 0 : it->second();
        return m == 1   ? Tr("Waiting for position and course.", "Wacht op positie en koers.")
               : m == 2 ? Tr("Waiting for rate of turn (ROT), compass or GPS course.", "Wacht op draaisnelheid (ROT), kompas of GPS-koers.")
                        : wxString();
      };
      // A blank line keeps its place, so nothing on the page moves.
      wxStaticText* line = note(waits().empty() ? wxString(" ") : waits());
      auto* t = new QTimer(line->GetHandle());
      auto last = std::make_shared<wxString>(line->GetLabel());
      QObject::connect(t, &QTimer::timeout, line->GetHandle(), [line, waits, last] {
        const wxString now = waits().empty() ? wxString(" ") : waits();
        if (*last == now) return;
        *last = now;
        line->SetLabel(now);
        line->Wrap(std::max(100, line->GetSize().x));  // two lines with large text
        if (s_page) s_page->Layout();
      });
      t->start(1000);
    }
  }
  wxString text = d.m_long_description.empty() ? d.m_short_description : d.m_long_description;
  text.Trim(true).Trim(false);
  if (!text.empty()) {
    wxStaticBoxSizer* c = Card(page, Tr("Description", "Beschrijving"));
    c->Add(new wxStaticText(page, wxID_ANY, text), 0, wxEXPAND | wxALL, 6);
  }
  wxString url = wxString::FromUTF8(d.m_managed_metadata.info_url.c_str());
  if (url.empty() && known != Known().end()) url = wxString::FromUTF8(known->second.manual);
  if (!url.empty()) {
    wxStaticBoxSizer* c = Card(page, "");
    auto* manual = new wxButton(page, wxID_ANY, Tr("Manual", "Handleiding"));
    // One row: a little higher than the row itself, or Qt drops the card's rounding
    // (a radius larger than half its height) and it is a square band.
    auto* one = new wxBoxSizer(wxVERTICAL);
    one->Add(manual, 0, wxEXPAND);
    c->Add(one, 0, wxEXPAND | wxALL, 6);
    if (manual->GetHandle()) ocpnios_AddChevron(manual->GetHandle());
    manual->Bind(wxEVT_BUTTON, [url](wxCommandEvent&) { ocpnios_OpenUrl(url); });
  }
  ocpnios_SetSettingsTitle(DisplayName(d));
}

}  // namespace

// Called when Settings opens a page (options_ios.cpp, IosSyncValues): the list in its
// new order the next time it is laid out.
void ocpnios_PluginRowsRefresh() {
  s_stale = true;
  s_detail.clear();
}

// Back from a plugin's page to the list (options_ios.cpp, IosBack). False when the list
// itself is shown.
bool ocpnios_PluginDetailBack() {
  if (s_detail.empty() || !s_page) return false;
  s_detail.clear();
  s_stale = true;
  ocpnios_RefitSettingsPage(s_page);
  ocpnios_SetSettingsTitle(wxString(wxGetTranslation("Plugins")));
  return true;
}

// Whether the iOS list stands in for the core's list on this page.
bool ocpnios_PluginRowsActive(wxWindow* page) { return s_page && page == s_page && s_holder; }

// Called after Options laid out a page (options_ios.cpp, IosFitPage).
void ocpnios_PluginRowsBuild(wxWindow* page) {
  if (!page || !page->GetSizer()) return;
  PluginListPanel* list = nullptr;
  {
    std::function<void(wxWindow*)> find = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (list) return;
        if (auto* l = dynamic_cast<PluginListPanel*>(c)) list = l;
        else find(c);
      }
    };
    find(page);
  }
  if (!list) return;
  if (page != s_page) {
    s_page = page;
    s_holder = nullptr;
    s_stale = true;
    page->Bind(wxEVT_DESTROY, [page](wxWindowDestroyEvent& e) {
      e.Skip();
      if (e.GetEventObject() == page) {
        s_page = nullptr;
        s_holder = nullptr;
      }
    });
  }
  list->Hide();
  // The icons follow the look (dimmed at dusk and night): again when it changed.
  static int builtLook = -1;
  if (builtLook != ocpnios_UiLook()) {
    builtLook = ocpnios_UiLook();
    s_stale = true;
  }
  if (!s_stale && s_holder) return;
  s_stale = false;
  if (!s_holder) {
    s_holder = new RowsHolder;
    page->GetSizer()->Insert(0, s_holder, 0, wxEXPAND);
  } else {
    ocpnios_ForgetSizer(page, s_holder);  // card painters point into the old rows
    s_holder->Clear(true);
  }
  PluginPanel* detail = s_detail.empty() ? nullptr : PanelFor(s_detail);
  if (s_detail == kToolbarPage) {
    ocpnios_ToolbarEditorInto(page, s_holder);
    ocpnios_SetSettingsTitle(Tr("Toolbar", "Werkbalk"));
  } else if (detail) BuildDetail(page, detail);
  else {
    s_detail.clear();
    BuildList(page);
  }
  s_holder->AddSpacer(32);
  s_rows.clear();
  CollectWindows(s_holder);
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) {
    sw->FitInside();
    sw->Scroll(0, 0);
  }
}

#endif  // __OCPN__IOS__
