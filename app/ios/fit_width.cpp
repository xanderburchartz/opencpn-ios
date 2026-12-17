// Inhoud van een venster op schermbreedte brengen (iOS-blad, zie window_fit.cpp).
//
// Dialogen van OpenCPN en van plugins zijn op desktopmaat ontworpen: vaste
// minimumbreedtes (bv. een vinkje van 240 pt), lijsten met een vaste kolombreedte
// (598 pt), labels op één regel. Gemeten in het voorkeurenvenster van Dashboard
// (10 nov 2026): paneel 719 pt breed op een scherm van 440 pt, rechts afgekapt.
//
// Werkwijze, in een paar rondes (na elke ronde schuift de indeling op):
//  - een element dat rechts buiten zijn ouder valt:
//    - tekst (label, vinkje, rondje): op woordgrenzen afbreken tot de beschikbare
//      breedte; de oorspronkelijke tekst bewaard in de naam ("ocpnios:" + tekst);
//    - vaste minimumbreedte groter dan nodig: loslaten;
//    - overige (lijst, invulvak, keuzelijst): minimumbreedte = wat er nog past;
//  - daarna opnieuw indelen; schuifvensters zonder horizontale schuifruimte.
// Zelfde aanpak als IosFitPage in OpenCPN's options.cpp, maar voor elk venster.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <wx/button.h>
#include <wx/gauge.h>
#include <wx/checkbox.h>
#include <wx/textctrl.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/notebook.h>
#include <wx/radiobut.h>
#include <wx/radiobox.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/hyperlink.h>
#include <wx/clrpicker.h>
#include <wx/stattext.h>
#include <wx/window.h>
#include <wx/splitter.h>
#include <wx/slider.h>
#include <wx/dirctrl.h>
#include <wx/statline.h>
#include <wx/wrapsizer.h>
#include <wx/glcanvas.h>
#include <wx/bookctrl.h>
#include <wx/treectrl.h>
#include <wx/gbsizer.h>
#include <wx/filepicker.h>
#include "ocpn_platform.h"  // g_Platform (sound folder)
#include <wx/filename.h>
#include <wx/listbox.h>
#include <wx/pickerbase.h>
#include <wx/checklst.h>
#include <wx/listctrl.h>
#include <wx/spinctrl.h>
#include <wx/datectrl.h>
#include <wx/timectrl.h>
#include <wx/imaglist.h>
#include <wx/bmpbuttn.h>
#include <wx/panel.h>
#include <wx/tglbtn.h>
#include <wx/image.h>
#include <wx/dataview.h>
#include <wx/weakref.h>

#ifdef OCPNIOS_OCPN_MASTER
#include "libgui/form_grid.h"  // FormGrid (libs/gui; master moved it)
#else
#include "form_grid.h"  // FormGrid (libs/gui)
#endif
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_Accent

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QScroller>
#include <QListWidget>
#include <QFontInfo>
#include <QFontMetrics>
#include <QFileInfo>
#include <QStyledItemDelegate>
#include <QLabel>
#include <QMouseEvent>
#include <QFontMetrics>
#include <QVariant>
#include <QCoreApplication>
#include <QEvent>
#include <QPainter>
#include <QScreen>
#include <QSlider>
#include <QWidget>

// The chart list of Download Charts (chartdldr_ios.cpp marks it): its rows style and size
// themselves (StyleRows). The page passes leave it out: with a large catalogue (NOAA,
// 7280 cells) every pass over its rows cost seconds, and the app stood still (OCI-220).
bool ocpnios_IsChartList(wxWindow* w) {
  QWidget* q = w ? w->GetHandle() : nullptr;
  return q && q->property("ocpnios_dllist").toBool();
}

#include <algorithm>
#include <map>
#include <set>
#include <typeinfo>
#include <string>
#include <vector>
#include <cstdlib>
#include <wx/log.h>
#include <functional>

void ocpnios_KeepColour(QWidget* w, const QColor& c);  // glass_nav.cpp

class options;
extern options* g_options;  // gui/options.cpp: the Settings window

int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)

namespace {

bool IsContainer(wxWindow* w) {
  return w->GetChildren().GetCount() > 0 || dynamic_cast<wxStaticBox*>(w) ||
         dynamic_cast<wxBookCtrlBase*>(w);
}

bool IsTextLike(wxWindow* w) {
  return dynamic_cast<wxStaticText*>(w) || dynamic_cast<wxCheckBox*>(w) ||
         dynamic_cast<wxRadioButton*>(w);
}

// Tekstbreedte zoals Qt hem tekent. wx' GetTextExtent viel op iOS ~15% te smal uit
// (lettertype na de stylesheet), waardoor een rondje in GRIB toch afgekapt bleef.
int TextWidth(wxWindow* w, const wxString& t) {
  if (QWidget* q = w->GetHandle()) {
    q->ensurePolished();
    return QFontMetrics(q->font()).horizontalAdvance(QString::fromUtf8(t.utf8_string().c_str()));
  }
  return w->GetTextExtent(t).x;
}

// Op woordgrenzen afbreken tot breedte `budget` (in het lettertype van w).
wxString WrapWords(wxWindow* w, const wxString& text, int budget) {
  wxString out, line;
  for (wxString word : wxSplit(text, ' ', '\0')) {
    // A word wider than the line (a link without spaces, Watchdog): per letter. Callers
    // wrap from the original text (ocpnios_OrigLabel), so a word broken on a narrow pass
    // is whole again on the next one.
    while (TextWidth(w, word) > budget && word.length() > 1) {
      if (!line.empty()) {
        out += line + "\n";
        line.clear();
      }
      size_t n = 1;
      while (n < word.length() && TextWidth(w, word.Left(n + 1)) <= budget) n++;
      out += word.Left(n) + "\n";
      word = word.Mid(n);
    }
    const wxString trial = line.empty() ? word : line + " " + word;
    if (!line.empty() && TextWidth(w, trial) > budget) {
      out += line + "\n";
      line = word;
    } else {
      line = trial;
    }
  }
  return out + line;
}

}  // namespace

// The text a label had before any wrapping, kept in its name ("ocpnios:<text>", as FitText
// does). Every pass that wraps a label starts from it: joining wrapped lines with a space
// gave "Windsnelhei d" when an earlier, narrower pass had broken inside a word (build 13).
// A label seen for the first time is taken as it is, with any line breaks as spaces. A
// label that got another text since (the iOS layer shortens some: "Magn. variatie (WMM)")
// is taken anew: the kept text is only used while the label is a wrapping of it.
wxString ocpnios_OrigLabel(wxWindow* c) {
  if (!c) return wxString();
  const wxString now = c->GetLabel();
  auto letters = [](wxString t) {
    t.Replace("\n", "");
    t.Replace(" ", "");
    return t;
  };
  if (c->GetName().StartsWith("ocpnios:")) {
    const wxString kept = c->GetName().Mid(8);
    if (letters(kept) == letters(now)) return kept;
  }
  wxString orig = now;
  orig.Replace("\n", " ");
  c->SetName("ocpnios:" + orig);
  return orig;
}

namespace {

// Oorspronkelijke minimumbreedte onthouden (als Qt-eigenschap van het widget), zodat
// een volgende passing (bv. na draaien naar liggend) eerst kan terugzetten.
const char* const kOrigMinProp = "ocpnios_origmin";
// A button a plugin draws itself says how wide its text is; wx and Qt cannot tell (the Navico
// autopilot's "Change", OCI-161).
int OwnTextWidth(wxWindow* c) {
  return c->GetHandle() ? c->GetHandle()->property("ocpnios_textw").toInt() : 0;
}
void SetMinWidth(wxWindow* c, int w) {
  // Knoppen niet smaller dan hun tekst (Tactics: "oevoege", "epass").
  if (dynamic_cast<wxButton*>(c) && w >= 0 && w < c->GetBestSize().x) return;
  // Links neither (About after a switch to dusk: "e OpenCPN-auteur", "Verzend"); the
  // generic link draws its text right-aligned and was cut off on the left. Only a link
  // short beside the window (at most 60 % of its width) and within its parent's area: a
  // long URL in a mark's, route's or track's link list may be made narrower, else the
  // card and the sheet grew wider than a small iPhone (review 13.1, B3). Not against the
  // parent alone: that list grows to the URL's width in an earlier pass (review of
  // f3ce303); not against the link's own x: a right-aligned link stands further right
  // while it is too narrow. A parent not laid out yet (width 0) gives no measure: the link
  // is left as it is until the next pass.
  if (dynamic_cast<wxHyperlinkCtrl*>(c) && w >= 0 && w < c->GetBestSize().x) {
    wxWindow* in = c->GetParent();
    wxWindow* top = wxGetTopLevelParent(c);
    if (!in || !top || in->GetClientSize().x <= 0) return;
    const int room = std::min(in->GetClientSize().x - 20, top->GetClientSize().x * 6 / 10);
    if (c->GetBestSize().x <= room) return;
  }
  // Keuzelijsten niet smaller dan hun langste keuze plus pijltje (Dashboard liggend:
  // "Vertic" in plaats van "Verticaal", 10 nov 2026).
  if (auto* ch = dynamic_cast<wxItemContainerImmutable*>(c)) {
    if (w >= 0 && (dynamic_cast<wxChoice*>(c) || dynamic_cast<wxComboBox*>(c))) {
      int need = 0;
      for (unsigned int k = 0; k < ch->GetCount(); k++)
        need = std::max(need, TextWidth(c, ch->GetString(k)));
      if (w < need + 50) return;
    }
  }
  QWidget* q = c->GetHandle();
  if (w >= 0) w = std::max(w, OwnTextWidth(c));
  if (q && !q->property(kOrigMinProp).isValid()) q->setProperty(kOrigMinProp, c->GetMinSize().x);
  c->SetMinSize(wxSize(w, c->GetMinSize().y));
}

// Alles terug naar de oorspronkelijke tekst en minimumbreedte.
void Restore(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (c->GetName().StartsWith("ocpnios:")) {
      // The kept text only while the label still is that text (OpenCPN may have set
      // another since: "WMM Plugin calculated magnetic variation").
      const wxString orig = ocpnios_OrigLabel(c);
      if (c->GetLabel() != orig) c->SetLabel(orig);
      c->InvalidateBestSize();
    }
    if (QWidget* q = c->GetHandle()) {
      const QVariant v = q->property(kOrigMinProp);
      if (v.isValid()) c->SetMinSize(wxSize(v.toInt(), c->GetMinSize().y));
    }
    Restore(c);
  }
}

// Rijen en rasters van blokken (sizers, panelen) die naast elkaar staan en samen
// breder zijn dan het scherm, onder elkaar zetten (Autopilot Route: blokken Mode,
// NMEA en Bearing in twee kolommen, rechts buiten beeld). Oorspronkelijke stand
// onthouden zodat liggend weer naast elkaar kan.
std::map<wxSizer*, int> g_origLayout;  // box: oriëntatie, raster: aantal kolommen

int CountSections(wxSizer* sz) {
  int n = 0;
  for (wxSizerItem* item : sz->GetChildren()) {
    if (item->IsSizer()) n++;
    else if (item->IsWindow() && item->GetWindow()->GetChildren().GetCount() > 0) n++;
  }
  return n;
}

// A row a plugin's iOS form laid out to fit the screen itself (wr_ios.cpp marks a window
// in it "ocpnios_onerow"): no fitting step changes it. They measured its text fields at
// their desktop width and broke the row up (Climatology with large text, 28 Nov 2026).
bool KeptRow(wxSizer* sz) {
  for (wxSizerItem* item : sz->GetChildren())
    if (item->IsWindow() && item->GetWindow()->GetHandle() &&
        item->GetWindow()->GetHandle()->property("ocpnios_onerow").toBool())
      return true;
  return false;
}

void ForEachSizer(wxWindow* w, const std::function<void(wxSizer*)>& fn) {
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    for (wxSizerItem* item : sz->GetChildren())
      if (item->IsSizer()) walk(item->GetSizer());
    if (!KeptRow(sz)) fn(sz);
  };
  if (w->GetSizer()) walk(w->GetSizer());
  for (wxWindow* c : w->GetChildren())
    if (!c->IsTopLevel()) ForEachSizer(c, fn);
}

void RestoreSizers(wxWindow* root) {
  ForEachSizer(root, [](wxSizer* sz) {
    auto it = g_origLayout.find(sz);
    if (it == g_origLayout.end()) return;
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sz)) {
      if (it->second == -1000) {
        fg->SetCols(0);
        fg->SetRows(1);
        return;
      }
      fg->SetCols(it->second);
    } else if (auto* bs = dynamic_cast<wxBoxSizer*>(sz)) {
      bs->SetOrientation(it->second);
    }
  });
}

  // Raster met alleen schakelaars in meer kolommen (WeatherRouting › Opties: "Detecteer
  // land | Detecteer gebiedsgrens"): op een smal scherm één kolom, zodat ze iOS-regels
  // worden (tekst links, schakelaar rechts) in plaats van twee schakelaars naast elkaar
  // met afgebroken tekst (11 nov 2026).
// Grids of "choice | value" rows that keep their columns on a phone (ChoiceValueRows,
// further on).
std::set<wxSizer*> g_choiceValueGrids;

bool SwitchGridsToColumn(wxWindow* root, int limit) {
  bool changed = false;
  if (limit < 600)
    ForEachSizer(root, [&](wxSizer* sz) {
      auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
      if (!fg || fg->GetEffectiveColsCount() <= 1) return;
      // Ook schakelaar naast een groepsvak (WeatherRouting › Gegevensbron: "GRIB" naast
      // "Klimatologie"): onder elkaar.
      int n = 0, boxes = 0;
      for (wxSizerItem* it : fg->GetChildren()) {
        if (!it->IsShown()) continue;
        if (it->IsSpacer()) continue;
        if (it->IsSizer() && dynamic_cast<wxStaticBoxSizer*>(it->GetSizer())) {
          boxes++;
          continue;
        }
        if (!it->IsWindow() || !dynamic_cast<wxCheckBox*>(it->GetWindow())) return;
        n++;
      }
      if (n < 1 || n + boxes < 2) return;
      if (!g_origLayout.count(sz)) g_origLayout[sz] = fg->GetCols();
      for (int i = 15; i >= 0; i--)
        if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
      if (fg->GetRows() > 0) fg->SetRows(0);
      fg->SetCols(1);
      fg->AddGrowableCol(0);
      for (wxSizerItem* it : fg->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
      changed = true;
    });
  return changed;
}

bool ReflowSections(wxWindow* root, int limit) {
  bool changed = false;
  // Raster van één rij met groeiend aantal kolommen (pypilot: Config, Gains, Calibration,
  // Settings, Stats, X; "Settings" viel rechts weg): over meer regels verdelen.
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || fg->GetRows() != 1 || fg->GetCols() != 0) return;
    int n = 0, widest = 0;
    for (wxSizerItem* it : fg->GetChildren())
      if (it->IsShown()) {
        n++;
        widest = std::max(widest, it->CalcMin().x + 2 * it->GetBorder());
      }
    if (n < 2 || fg->CalcMin().x <= limit) return;
    int cols = std::max(1, std::min(n, limit / std::max(1, widest)));
    // Alleen knoppen (WeatherRouting: Berekenen, Als track, Als route, Exporteer): even
    // brede knoppen, twee naast elkaar als ze passen, anders één per regel over de
    // volle breedte. Ze stonden links uitgelijnd in wisselende breedtes onder elkaar en
    // vielen onder de kaart weg (11 nov 2026).
    bool buttons = true;
    int widestBtn = 0;
    for (wxSizerItem* it : fg->GetChildren()) {
      if (!it->IsShown()) continue;
      if (!it->IsWindow() || !(dynamic_cast<wxButton*>(it->GetWindow()) ||
                               dynamic_cast<wxGauge*>(it->GetWindow()))) {
        buttons = false;
        break;
      }
      if (dynamic_cast<wxButton*>(it->GetWindow()))
        widestBtn = std::max(widestBtn, it->GetWindow()->GetBestSize().x + 2 * it->GetBorder());
    }
    if (buttons) {
      cols = widestBtn * 2 <= limit - 8 ? 2 : 1;
      for (int i = 15; i >= 0; i--)  // GetCols() is 0 bij een rij met groeiend aantal kolommen
        if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
      for (wxSizerItem* it : fg->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
    }
    if (!g_origLayout.count(sz)) g_origLayout[sz] = -1000;  // markering: 1 rij
    fg->SetRows(0);
    fg->SetCols(cols);
    if (buttons)
      for (int i = 0; i < cols; i++)
        if (!fg->IsColGrowable(i)) fg->AddGrowableCol(i, 1);
    changed = true;
  });
  // Raster van drietallen "label | veld | eenheid" naast elkaar (WeatherRouting ›
  // Motoring: "Drempel [2,0] knopen  Motorsnelheid [5,0] knopen") dat te breed is: één
  // drietal per regel.
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || fg->GetCols() < 6 || fg->GetCols() % 3 != 0 || fg->CalcMin().x <= limit) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    for (size_t i = 0; i < v.size(); i++) {
      wxWindow* w = v[i]->IsWindow() ? v[i]->GetWindow() : nullptr;
      const bool text = w && dynamic_cast<wxStaticText*>(w);
      if ((i % 3 == 1) == text) return;  // midden een veld, buiten een tekst
    }
    if (!g_origLayout.count(sz)) g_origLayout[sz] = fg->GetCols();
    for (int i = 15; i >= 0; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    if (fg->GetRows() > 0) fg->SetRows(0);
    fg->SetCols(3);
    changed = true;
  });
  // Raster met een heel breed element (Raymarine: label naast een keuzelijst met een
  // lange tekst; het label werd overlapt): één kolom, label erboven.
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || fg->GetCols() <= 1) return;
    if (g_choiceValueGrids.count(sz)) return;  // "choice | value" rows stay side by side
    bool wide = false;
    for (wxSizerItem* it : fg->GetChildren())
      if (it->IsWindow() && it->IsShown() && !IsContainer(it->GetWindow()) &&
          !IsTextLike(it->GetWindow()) && it->GetWindow()->GetBestSize().x > limit * 6 / 10)
        wide = true;
    if (!wide) return;
    if (!g_origLayout.count(sz)) g_origLayout[sz] = fg->GetCols();
    for (int i = fg->GetCols() - 1; i >= 1; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    fg->SetCols(1);
    changed = true;
  });
  ForEachSizer(root, [&](wxSizer* sz) {
    if (CountSections(sz) < 2 || sz->CalcMin().x <= limit) return;
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sz)) {
      if (fg->GetCols() <= 1) return;
      // Zoveel kolommen als er passen (het breedste kader telt), niet meteen één: op de
      // iPad bleef bij de radarvoorkeuren twee derde van de breedte leeg (10 nov 2026).
      int widest = 1;
      for (wxSizerItem* it : fg->GetChildren())
        if (it->IsShown()) widest = std::max(widest, it->CalcMin().x + 2 * it->GetBorder());
      const int cols = std::max(1, std::min(fg->GetCols() - 1, limit / widest));
      if (!g_origLayout.count(sz)) g_origLayout[sz] = fg->GetCols();
      // Groeibare kolommen buiten het nieuwe aantal bestaan niet meer.
      for (int i = fg->GetCols() - 1; i >= cols; i--)
        if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
      if (fg->GetRows() > 0) fg->SetRows(0);  // anders te weinig cellen
      fg->SetCols(cols);
      changed = true;
    } else if (auto* bs = dynamic_cast<wxBoxSizer*>(sz)) {
      if (bs->GetOrientation() != wxHORIZONTAL) return;
      if (!g_origLayout.count(sz)) g_origLayout[sz] = wxHORIZONTAL;
      bs->SetOrientation(wxVERTICAL);
      changed = true;
    }
  });
  return changed;
}

// Een sizer in de boom vervangen (wx: Replace zoekt alleen binnen één venster).
bool ReplaceSizer(wxWindow* w, wxSizer* old, wxSizer* repl) {
  if (w->GetSizer() == old) {
    w->SetSizer(repl, true);
    return true;
  }
  if (w->GetSizer() && w->GetSizer()->Replace(old, repl, true)) return true;
  for (wxWindow* c : w->GetChildren())
    if (!c->IsTopLevel() && ReplaceSizer(c, old, repl)) return true;
  return false;
}

// Rij met veel losse elementen (Polar: "Ringen [9] Graden [10] Wind [elke] ..."):
// doorlopen naar een volgende regel (wxWrapSizer) in plaats van alles onder elkaar.
// Een label blijft bij het element erna; scheidingsstreepjes en rek vervallen.
// Blijvend: een wrap-rij past zich zelf aan staand en liggend aan.
void WrapRow(wxWindow* root, wxBoxSizer* bs) {
  struct Part { wxWindow* w; wxSizer* s; int flag; int border; };
  std::vector<Part> parts;
  for (wxSizerItem* it : bs->GetChildren()) {
    if (it->IsSpacer()) continue;
    if (it->IsWindow()) {
      if (dynamic_cast<wxStaticLine*>(it->GetWindow())) {
        it->GetWindow()->Hide();
        continue;
      }
      parts.push_back({it->GetWindow(), nullptr, it->GetFlag(), it->GetBorder()});
    } else if (it->IsSizer()) {
      parts.push_back({nullptr, it->GetSizer(), it->GetFlag(), it->GetBorder()});
    }
  }
  for (const Part& p : parts) {
    if (p.w) bs->Detach(p.w);
    else bs->Detach(p.s);
  }
  auto* wrap = new wxWrapSizer(wxHORIZONTAL);
  for (size_t i = 0; i < parts.size(); i++) {
    const Part& p = parts[i];
    const int flag = (p.flag & ~wxEXPAND) | wxALIGN_CENTER_VERTICAL;
    if (p.w && dynamic_cast<wxStaticText*>(p.w) && i + 1 < parts.size() && parts[i + 1].w &&
        !dynamic_cast<wxStaticText*>(parts[i + 1].w)) {
      auto* pair = new wxBoxSizer(wxHORIZONTAL);
      pair->Add(p.w, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
      pair->Add(parts[i + 1].w, 0, wxALIGN_CENTER_VERTICAL);
      wrap->Add(pair, 0, wxALL, 4);
      i++;
    } else if (p.w) {
      wrap->Add(p.w, 0, flag, p.border);
    } else {
      wrap->Add(p.s, 0, flag, p.border);
    }
  }
  g_origLayout.erase(bs);
  if (!ReplaceSizer(root, bs, wrap)) {
    // Niet gevonden (mag niet): terugzetten in de oude rij.
    for (const Part& p : parts) {
      if (p.w) bs->Add(p.w, 0, p.flag, p.border);
      else bs->Add(p.s, 0, p.flag, p.border);
    }
    delete wrap;
  }
}

// Scheidingsbalk van een wx-splitter (generiek getekend: dikke zwarte balk met
// stippels, WeatherRouting 11 nov 2026) als iOS-scheiding: achtergrondkleur met een dun
// lijntje en een kleine grijze greep in het midden. Na het tekenen van wx eroverheen.
class SashLook : public QObject {
 public:
  explicit SashLook(wxSplitterWindow* sp) : QObject(sp->GetHandle()), m_sp(sp) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Paint || m_busy || !m_sp->IsSplit()) return false;
    auto* w = static_cast<QWidget*>(obj);
    m_busy = true;
    QCoreApplication::sendEvent(w, ev);
    m_busy = false;
    const bool horiz = m_sp->GetSplitMode() == wxSPLIT_HORIZONTAL;
    const int pos = m_sp->GetSashPosition();
    const int size = std::max(4, m_sp->GetSashSize());
    const QRect r = horiz ? QRect(0, pos, w->width(), size) : QRect(pos, 0, size, w->height());
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    QPainter p(w);
    p.fillRect(r, dark ? QColor(0, 0, 0) : QColor(0xf2, 0xf2, 0xf7));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(0x48, 0x48, 0x4a) : QColor(0xc7, 0xc7, 0xcc));
    const QPoint c = r.center();
    const QRectF grip = horiz ? QRectF(c.x() - 18, c.y() - 2.5, 36, 5)
                              : QRectF(c.x() - 2.5, c.y() - 18, 5, 36);
    p.drawRoundedRect(grip, 2.5, 2.5);
    return true;
  }

 private:
  wxSplitterWindow* m_sp;
  bool m_busy = false;
};

// Splitter met twee vensters naast elkaar (Polar: diagram | tabel): op een smal
// scherm boven elkaar, breed weer naast elkaar.
void FitSplitters(wxWindow* w, int limit) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (auto* sp = dynamic_cast<wxSplitterWindow*>(c)) {
      QWidget* q = sp->GetHandle();
      if (q && !q->property("ocpnios_sash").toBool()) {
        q->setProperty("ocpnios_sash", true);
        q->installEventFilter(new SashLook(sp));
        q->update();
      }
      if (sp->IsSplit() && q) {
        wxWindow* a = sp->GetWindow1();
        wxWindow* b = sp->GetWindow2();
        const bool narrow = limit < 600;
        if (narrow && sp->GetSplitMode() == wxSPLIT_VERTICAL) {
          q->setProperty("ocpnios_split_v", true);
          sp->Unsplit(b);
          b->Show();
          sp->SplitHorizontally(a, b, 0);
        } else if (!narrow && sp->GetSplitMode() == wxSPLIT_HORIZONTAL &&
                   q->property("ocpnios_split_v").toBool()) {
          sp->Unsplit(b);
          b->Show();
          sp->SplitVertically(a, b, 0);
        }
      }
    }
    FitSplitters(c, limit);
  }
}

int GetCharW(wxWindow* c) { return std::max(6, c->GetCharWidth()); }

bool FitText(wxWindow* c, int avail) {
  // Not a text that has the room it needs by design (a header title, a version number).
  if (c->GetHandle() && c->GetHandle()->property("ocpnios_nowrap").toBool()) return false;
  // A segment is one line ("Dit / apparaat" with large text, Own Ship, iPhone).
  if (c->GetHandle() && c->GetHandle()->property("ocpnios_segment").toBool()) return false;
  const wxString orig = ocpnios_OrigLabel(c);
  int budget = avail;
  if (!dynamic_cast<wxStaticText*>(c)) budget -= 70;  // schakelaar/rondje + ruimte
  if (budget < 60) return false;
  // Een woord dat net niet past niet midden in het woord breken ("Cursorgegev / ens",
  // GRIB › Instellingen, 11 nov 2026): de ruimte iets groter maken; de kolom groeit
  // mee. Alleen bij een kleine overschrijding; een lange link (Watchdog) blijft per
  // teken afgebroken.
  {
    int longest = 0;
    for (const wxString& word : wxSplit(orig, ' ', '\0'))
      longest = std::max(longest, TextWidth(c, word));
    if (longest > budget && longest <= budget * 14 / 10) budget = longest;
  }
  const wxString wrapped = WrapWords(c, orig, budget);
  bool changed = false;
  if (wrapped != c->GetLabel()) {
    c->SetLabel(wrapped);
    changed = true;
  }
  if (c->GetMinSize().x > 0) {
    SetMinWidth(c, -1);
    changed = true;
  }
  c->InvalidateBestSize();
  return changed;
}

// Keuzelijsten: minimumbreedte ook op het Qt-widget zetten. wx bewaart zijn minimum
// alleen voor zijn eigen indeling; bij een latere indeling (na draaien) maakte Qt de
// lijst toch smaller (gemeten 120 → 66 pt, "Vertic", 10 nov 2026).
void LockChoiceWidths(wxWindow* w, int limit) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    auto* ch = dynamic_cast<wxItemContainerImmutable*>(c);
    // Formulierwaarde (FormValueText): vult de kolom en kort de tekst zelf in; met de
    // breedte van de langste keuze werd Routes breder dan het scherm (pictogramnamen).
    // A width of its own set by the page (options_ios.cpp: icon choices in Routes and Marks).
    if (c->GetHandle() && c->GetHandle()->property("ocpnios_fixedw").toBool()) continue;
    if (ch && c->GetHandle() && c->GetHandle()->property("ocpnios_formtext").toBool()) {
      c->GetHandle()->setMinimumWidth(0);
      c->SetMinSize(wxSize(80, c->GetMinSize().y));
    } else if (ch && (dynamic_cast<wxChoice*>(c) || dynamic_cast<wxComboBox*>(c)) &&
               c->GetHandle()) {
      int need = 0;
      for (unsigned int k = 0; k < ch->GetCount(); k++)
        need = std::max(need, TextWidth(c, ch->GetString(k)));
      // Grens vanaf de plaats van de lijst, niet vanaf de linkerrand: in een kaart (GRIB ›
      // Instellingen: "Wind") werd de lijst anders 30 pt breder dan de pagina (11 nov 2026).
      int cap = limit - 20;
      if (QWidget* top = c->GetHandle()->window()) {
        const int x = c->GetHandle()->mapTo(top, QPoint(0, 0)).x();
        if (x > 0 && x < limit) cap = limit - 20 - x;
      }
      need = std::min(std::max(need + 50, c->GetMinSize().x), std::max(60, cap));
      c->GetHandle()->setMinimumWidth(need);
      // Ook in wx, anders reserveert de indeling minder ruimte dan Qt tekent en
      // overlapt de lijst het volgende label (Polar, 10 nov 2026).
      if (c->GetMinSize().x < need) {
        QWidget* q = c->GetHandle();
        if (!q->property(kOrigMinProp).isValid()) q->setProperty(kOrigMinProp, c->GetMinSize().x);
        c->SetMinSize(wxSize(need, c->GetMinSize().y));
      }
    }
    LockChoiceWidths(c, limit);
  }
}

}  // namespace

// In een horizontale rij staan onderdelen zonder eigen verticale uitlijning bovenaan
// (wx-standaard). Met de hogere iOS-velden en -knoppen stond tekst er zo boven naast:
// "Verberg werkbalk na [2] seconden", "Voorbeeld" naast de lettertypeknoppen (iPad,
// 10 nov 2026). Zulke onderdelen in het midden zetten.
void CenterRowItems(wxWindow* root) {
  // Rasters (label | veld): een label naast één venster (veld, keuzelijst) in het midden
  // van zijn cel. Labels met wxEXPAND vulden de cel en tekenden hun tekst bovenaan
  // (Eenheden, Eigen Schip, Verbindingen; iPad 10 nov 2026). Staat er een sizer naast
  // (meerdere schakelaars onder elkaar), dan blijft het label bovenaan.
  ForEachSizer(root, [](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg) return;
    const int cols = fg->GetEffectiveColsCount();
    if (cols < 2) return;
    wxSizerItemList& items = fg->GetChildren();
    std::vector<wxSizerItem*> v(items.begin(), items.end());
    for (size_t i = 0; i < v.size(); i++) {
      wxSizerItem* it = v[i];
      if (!it->IsWindow() || !dynamic_cast<wxStaticText*>(it->GetWindow())) continue;
      int f = it->GetFlag();
      if (f & (wxALIGN_CENTER_VERTICAL | wxALIGN_BOTTOM)) continue;
      const size_t rowStart = i - i % cols;
      bool neighbourIsWindow = false, neighbourIsSizer = false;
      for (size_t j = rowStart; j < std::min(v.size(), rowStart + cols); j++) {
        if (j == i) continue;
        if (v[j]->IsSizer()) {
          // Eén rij naast elkaar (keuzerondjes "Locale Tijd ○ UTC") telt als een veld.
          auto* hb = dynamic_cast<wxBoxSizer*>(v[j]->GetSizer());
          if (hb && hb->GetOrientation() == wxHORIZONTAL &&
              !dynamic_cast<wxWrapSizer*>(v[j]->GetSizer()))
            neighbourIsWindow = true;
          else
            neighbourIsSizer = true;
        }
        else if (v[j]->IsWindow() && !dynamic_cast<wxStaticText*>(v[j]->GetWindow()))
          neighbourIsWindow = true;
      }
      if (!neighbourIsWindow || neighbourIsSizer) continue;
      if (f & wxEXPAND) {
        f &= ~wxEXPAND;
        if (it->GetWindow()->GetWindowStyleFlag() & wxALIGN_RIGHT) f |= wxALIGN_RIGHT;
      }
      it->SetFlag(f | wxALIGN_CENTER_VERTICAL);
    }
  });
  ForEachSizer(root, [](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (!bs || bs->GetOrientation() != wxHORIZONTAL) return;
    wxSizerItemList& kids = bs->GetChildren();
    for (auto node = kids.begin(); node != kids.end(); ++node) {
      wxSizerItem* it = *node;
      if (!it->IsWindow()) continue;
      // Keuzerondjes naast elkaar: ruimte rechts, anders plakte de tekst tegen het
      // volgende rondje ("Locale Tijd ○ UTC", Eenheden, iPad 10 nov 2026).
      if (dynamic_cast<wxRadioButton*>(it->GetWindow()) && std::next(node) != kids.end() &&
          !(it->GetWindow()->GetHandle() &&
            it->GetWindow()->GetHandle()->property("ocpnios_segment").toBool()) &&
          !((it->GetFlag() & wxRIGHT) && it->GetBorder() >= 12)) {
        it->SetFlag(it->GetFlag() | wxRIGHT);
        it->SetBorder(std::max(it->GetBorder(), 16));
      }
      const int f = it->GetFlag();
      if (f & (wxEXPAND | wxALIGN_CENTER_VERTICAL | wxALIGN_BOTTOM)) continue;
      it->SetFlag(f | wxALIGN_CENTER_VERTICAL);
    }
  });
}

// Bladen zijn schermhoog: een blok met uitrekfactor in een verticale indeling vulde de
// rest met lege ruimte (GRIB-voorkeuren: kader met zes schakelaars tot halverwege de
// pagina, iPad 10 nov 2026). Alleen laten uitrekken wat er baat bij heeft.
bool WantsSpace(wxWindow* w) {
  if (!w || !w->IsShown()) return false;
  // Korte lijst met vinkjes: wordt uitgevouwen (FlattenInnerScroll), geen lege rest.
  if (auto* cl = dynamic_cast<wxCheckListBox*>(w))
    if (cl->GetCount() > 0 && cl->GetCount() <= 40) return false;
  if (dynamic_cast<wxListCtrl*>(w) || dynamic_cast<wxListBox*>(w) ||
      dynamic_cast<wxTreeCtrl*>(w) || dynamic_cast<wxBookCtrlBase*>(w) ||
      dynamic_cast<wxScrolledWindow*>(w) || dynamic_cast<wxSplitterWindow*>(w) ||
      dynamic_cast<wxGLCanvas*>(w))
    return true;
  if (auto* t = dynamic_cast<wxTextCtrl*>(w)) return t->IsMultiLine();
  if (dynamic_cast<wxControl*>(w)) return false;  // knop, schakelaar, label, keuzelijst
  // Eigen tekenvlak (polair diagram, grafiek): een venster zonder kinderen.
  bool any = false;
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    any = true;
    if (WantsSpace(c)) return true;
  }
  return !any;
}

bool ItemWantsSpace(wxSizerItem* it) {
  if (it->IsWindow()) return WantsSpace(it->GetWindow());
  if (it->IsSizer()) {
    if (auto* sb = dynamic_cast<wxStaticBoxSizer*>(it->GetSizer()))
      if (!sb->GetStaticBox()->IsShown()) return false;
    for (wxSizerItem* c : it->GetSizer()->GetChildren())
      if (c->IsShown() && ItemWantsSpace(c)) return true;
  }
  return false;
}

void CollapseStretch(wxWindow* root) {
  ForEachSizer(root, [](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (!bs || bs->GetOrientation() != wxVERTICAL) return;
    for (wxSizerItem* it : bs->GetChildren()) {
      if (it->GetProportion() <= 0 || it->IsSpacer()) continue;
      if (!ItemWantsSpace(it)) it->SetProportion(0);
    }
  });
}

// Lijst met vinkjes (wxCheckListBox): een tik op de hele regel zet het vinkje om, zoals
// in iOS. Qt wisselde bij een tik op de tekst alleen de selectie; alleen het rondje zelf
// zette het vinkje om (WR-importvraag, iPad 11 nov 2026). Vegen gaat via touch_ui.cpp,
// dat bij slepen een loslating ver buiten de lijst stuurt: die raakt geen regel.
class CheckRowTap : public QObject {
 public:
  explicit CheckRowTap(QListWidget* lw) : QObject(lw), m_lw(lw) {}

 protected:
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() != QEvent::MouseButtonPress && ev->type() != QEvent::MouseButtonRelease &&
        ev->type() != QEvent::MouseButtonDblClick)
      return false;
    auto* me = static_cast<QMouseEvent*>(ev);
    QListWidgetItem* it = m_lw->itemAt(me->position().toPoint());
    if (ev->type() == QEvent::MouseButtonPress) {
      m_pressed = it;
      return it != nullptr;
    }
    if (ev->type() == QEvent::MouseButtonRelease && it && it == m_pressed &&
        (it->flags() & Qt::ItemIsUserCheckable))
      it->setCheckState(it->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
    m_pressed = nullptr;
    return it != nullptr;
  }

 private:
  QListWidget* m_lw;
  QListWidgetItem* m_pressed = nullptr;
};

// Schuifvlak in een schuifvlak: in een blad (dat zelf schuift) gaf een wxScrolledWindow
// in een kader een eigen, grijs schuifvak met afgesneden velden, en een lijst met
// vinkjes een tweede schuifvak (Weerrouterings-instellingen, Xander 11 nov 2026:
// "ziet er niet uit"). Uitvouwen tot de volle inhoud; het blad schuift dan als geheel.
void FlattenInnerScroll(wxWindow* root) {
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(c)) {
        // In a group box, as its child or in its sizer (Vector Chart Display: the list of
        // user standard objects, options_ios.cpp).
        if ((dynamic_cast<wxStaticBox*>(sw->GetParent()) ||
             dynamic_cast<wxStaticBoxSizer*>(sw->GetContainingSizer())) &&
            sw->GetSizer()) {
          sw->EnableScrolling(false, false);
          sw->SetScrollRate(0, 0);
          // Eén kolom zonder groeikolom: de regels bleven zo smal als hun inhoud, met
          // schakelaars en velden midden in de kaart in plaats van rechts.
          if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sw->GetSizer()))
            if (fg->GetCols() == 1 && !fg->IsColGrowable(0)) fg->AddGrowableCol(0);
          sw->Layout();
          const wxSize need = sw->GetSizer()->GetMinSize();
          sw->SetMinSize(wxSize(-1, need.y));
          // wx tekent zelf de achtergrond van het schuifvenster (systeemgrijs): de
          // kleur van de kaart (ocpnios_SheetStyle, QGroupBox).
          {
            const bool dark = QCoreApplication::instance() &&
                              QCoreApplication::instance()->property("ocpnios_dark").toBool();
            sw->SetBackgroundColour(dark ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE);
          }
          if (QWidget* q = sw->GetHandle()) {
            // Doorzichtig: de witte kaart (kader) erachter, niet het grijs van het blad.
            q->setAutoFillBackground(false);
            q->setStyleSheet("QAbstractScrollArea { background: transparent; border: none; }");

            if (auto* sa = qobject_cast<QAbstractScrollArea*>(q)) {
              sa->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
              sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
              if (QWidget* vp = sa->viewport()) {
                vp->setAutoFillBackground(false);
                for (QWidget* k : vp->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
                  k->setAutoFillBackground(false);
              }
            }
          }
        }
      }
      // Tabbladen binnen een kaart (Kaart-downloader › Nieuwe kaartbron): de pagina's
      // hadden systeemgrijs en gaven een grijze rand om de lijst (iPhone 12 nov 2026).
      if (auto* bk = dynamic_cast<wxBookCtrlBase*>(c)) {
        if (dynamic_cast<wxStaticBox*>(bk->GetParent()) ||
            dynamic_cast<wxStaticBoxSizer*>(bk->GetContainingSizer())) {
          const bool dark = QCoreApplication::instance() &&
                            QCoreApplication::instance()->property("ocpnios_dark").toBool();
          const wxColour card = dark ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE;
          for (size_t pi = 0; pi < bk->GetPageCount(); pi++)
            if (wxWindow* pg = bk->GetPage(pi)) {
              pg->SetBackgroundColour(card);
              pg->Refresh();
            }
        }
      }
      if (auto* cl = dynamic_cast<wxCheckListBox*>(c)) {
        const unsigned n = cl->GetCount();
        if (n > 0 && n <= 40) {
          int rowH = 0;
          if (auto* lv = qobject_cast<QAbstractItemView*>(cl->GetHandle()))
            rowH = lv->sizeHintForRow(0);
          if (rowH <= 0) rowH = cl->GetCharHeight() + 12;
          cl->SetMinSize(wxSize(-1, rowH * static_cast<int>(n) + 8));
          // Elke regel een vinkjesstaat: zonder (nooit aangevinkt) tekende Qt geen rondje.
          for (unsigned i = 0; i < n; i++) cl->Check(i, cl->IsChecked(i));
          if (auto* lw = qobject_cast<QListWidget*>(cl->GetHandle()))
            if (!lw->property("ocpnios_checktap").toBool()) {
              lw->setProperty("ocpnios_checktap", true);
              // Room on the left inside the card, as the other rows (Weather Routing
              // settings: the circles stood against the card edge).
              lw->setStyleSheet(lw->styleSheet() +
                                "QListWidget::item { padding-left: 12px; }");
              lw->viewport()->installEventFilter(new CheckRowTap(lw));
            }
          if (auto* sa = qobject_cast<QAbstractScrollArea*>(cl->GetHandle())) {
            sa->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            // Geen blauwe selectiebalk: in een lijst met vinkjes is het vinkje de keuze.
            if (auto* iv = qobject_cast<QAbstractItemView*>(sa)) {
              iv->setSelectionMode(QAbstractItemView::NoSelection);
              iv->clearSelection();
              iv->setCurrentIndex(QModelIndex());
            }
            // Vegen op de lijst schuift het blad (touch_ui.cpp kijkt naar ocpnios_flat);
            // de lijst pakte de veeg zelf en het blad bleef staan (11 nov 2026).
            if (QWidget* vp = sa->viewport()) {
              vp->setProperty("ocpnios_flat", true);
              if (vp->property("ocpnios_kinetic").toBool()) {
                QScroller::ungrabGesture(vp);
                vp->setProperty("ocpnios_kinetic", false);
              }
            }
          }
        }
      }
      visit(c);
    }
  };
  visit(root);
}

// Rand die links/rechts al gold (zie ook SideBorder verderop).
int SideBorderOf(wxSizerItem* it) {
  return (it->GetFlag() & (wxLEFT | wxRIGHT)) ? it->GetBorder() : 0;
}

// Knoppen en schakelaars die tegen de schermrand staan (geen rand aan die kant): ruimte
// ertussen. o-charts winkelpaneel: "Kaartenlijst vernieuwen" en "Toon kaartinformatie"
// rechts tegen de rand, "Toon verlopen kaarten" links (iPhone 11 nov 2026). Ook voor
// pagina's in Instellingen (options.cpp, IosFitPage).
void ocpnios_LooseSwitchCard(wxSizerItem* it, wxWindow* w);
bool ocpnios_OnCard(wxWindow* w);

void ocpnios_EdgeMargins(wxWindow* root) {
  if (!root) return;
  const int client = root->GetClientSize().x;
  if (client < 100) return;
  auto rootRect = [root](wxWindow* c) {
    wxPoint p(0, 0);
    for (wxWindow* w = c; w && w != root; w = w->GetParent()) p += w->GetPosition();
    return wxRect(p, c->GetSize());
  };
  bool moved = false;
  std::set<wxWindow*> parents;
  ForEachSizer(root, [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsWindow() || !it->IsShown()) continue;
      wxWindow* w = it->GetWindow();
      const bool text = dynamic_cast<wxStaticText*>(w) != nullptr;
      if (!dynamic_cast<wxButton*>(w) && !dynamic_cast<wxCheckBox*>(w) && !text) continue;
      const wxRect r = rootRect(w);
      // A text against the left edge of the sheet (o-charts: "System Name"): the card
      // margin on the left, as the rows below it. Only the left: a text never had a
      // right border to fill.
      if (text) {
        if (r.x < 6 && w->IsShown() && !(it->GetFlag() & wxLEFT)) {
          it->SetFlag(it->GetFlag() | wxLEFT);
          it->SetBorder(std::max(it->GetBorder(), 16));  // kCardSide (defined further on)
          parents.insert(w->GetParent());
          moved = true;
        }
        continue;
      }
      // A switch row over the full width of its card that has room on the left and only
      // reached the right edge while the page was still too wide (large text): a border
      // of 16 on all sides moved its text right of the labels below it (Own Ship, iPhone
      // 27 Nov 2026). Rows against the left edge still get their border.
      // A switch straight on a sheet, outside any card (Weather Routing settings: "Use
      // Local Time" at 10 pt): the card margin as the cards above it.
      // Also further in (a column on the iPad), when it is not on a card already.
      // Only a switch alone in its sizer: a run of them would each get a card.
      bool alone = true;
      for (wxSizerItem* o : sz->GetChildren())
        if (o != it && o->IsWindow() && dynamic_cast<wxCheckBox*>(o->GetWindow())) alone = false;
      const bool looseSwitch = dynamic_cast<wxCheckBox*>(w) && w->GetParent() &&
                               w->GetParent()->IsTopLevel() && alone && !ocpnios_OnCard(w);
      if (looseSwitch) {
        const int f0 = it->GetFlag();
        // On a card of its own, as iOS shows a single switch row: card margin plus the
        // inner margin of the cards (kCardSide + kCardInner, defined further on).
        if (!(f0 & wxLEFT) || !(f0 & wxRIGHT) || SideBorderOf(it) < 30) {
          it->SetFlag(f0 | wxLEFT | wxRIGHT);
          it->SetBorder(30);
          ocpnios_LooseSwitchCard(it, w);
          parents.insert(w->GetParent());
          moved = true;
        }
        continue;
      }
      if (dynamic_cast<wxCheckBox*>(w) && (it->GetFlag() & wxEXPAND) && r.x >= 6) continue;
      int f = it->GetFlag();
      const int b = SideBorderOf(it);
      const int right = client;
      // Ook een te kleine rand aan die kant (o-charts: wxRIGHT met 5 pt).
      if (r.GetRight() > right - 14 && (!(f & wxRIGHT) || b < 16)) f |= wxRIGHT;
      else if (r.x < 6 && (!(f & wxLEFT) || b < 16)) f |= wxLEFT;
      else continue;
      it->SetFlag(f);
      it->SetBorder(std::max(b, 16));  // gelijk met de kaarten (kCardSide)
      parents.insert(w->GetParent());
      moved = true;
    }
  });
  if (!moved) return;
  for (wxWindow* p : parents) p->Layout();
  root->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
}

void ocpnios_CenterRowItems(wxWindow* root) { CenterRowItems(root); }

void ocpnios_SheetLook(wxWindow* root);  // verderop
void ocpnios_TideWindowForm(wxWindow* root);  // tc_win_ios.cpp
void ocpnios_TideWindowColumn(wxWindow* root);  // tc_win_ios.cpp
void ocpnios_EdgeMargins(wxWindow* root);
void ocpnios_FitColumns(QWidget* q);      // verderop

static void RadioGrids(wxWindow* root);
static void CheckRows(wxWindow* root);
static void TreeBesideInfo(wxWindow* root);
static void HtmlAboveControls(wxWindow* root);
void ocpnios_UpdateSheetScroll(QWidget* w);  // window_fit.cpp
static void StackGroups(wxWindow* root);
static void GridBagBelow(wxWindow* root);
static void ValuePairs(wxWindow* root);
static void SoundPickers(wxWindow* root);
static void ValuePairsFor(wxWindow* root, int width);
void ocpnios_ValueTableCards(wxWindow* ww);
static void PairRows(wxWindow* root);
static void LabelBlocks(wxWindow* root);
// A list of file paths (Weather Routing batch: the boats, "/Users/.../Library/...
// /Boat.xml"): the path into the app's container ran off the screen. Shown is the file
// name without extension; the item keeps the path, which the plugin reads back.
static void PathListNames(wxWindow* root) {
  struct NameDelegate : QStyledItemDelegate {
    using QStyledItemDelegate::QStyledItemDelegate;
    QString displayText(const QVariant& v, const QLocale& l) const override {
      const QString t = v.toString();
      if (t.startsWith('/') && t.count('/') > 1) return QFileInfo(t).completeBaseName();
      return QStyledItemDelegate::displayText(v, l);
    }
  };
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (dynamic_cast<wxListBox*>(c) && !dynamic_cast<wxCheckListBox*>(c))
        if (auto* lw = qobject_cast<QListWidget*>(c->GetHandle()))
          if (!lw->property("ocpnios_pathnames").toBool() &&
              typeid(*lw->itemDelegate()) == typeid(QStyledItemDelegate)) {
            lw->setProperty("ocpnios_pathnames", true);
            lw->setItemDelegate(new NameDelegate(lw));
          }
      visit(c);
    }
  };
  visit(root);
}

// Group boxes side by side in two columns in a plugin window (Weather Routing batch:
// "Sources | Destinations" lists, "Auto Connect | Disconnect All"): on a phone the
// names in the lists were cut off and a button stood off the right edge. One column,
// each over the full width. Not in Settings, which places its own sections.
static void BoxesStacked(wxWindow* root) {
  if (root->GetClientSize().x <= 0 || root->GetClientSize().x >= 600) return;
  if (wxGetTopLevelParent(root) == reinterpret_cast<wxWindow*>(g_options)) return;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* gs = dynamic_cast<wxGridSizer*>(sz);
    if (!gs || gs->GetCols() != 2 || dynamic_cast<wxStaticBoxSizer*>(sz)) return;
    bool box = false;
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsSizer() && dynamic_cast<wxStaticBoxSizer*>(it->GetSizer())) box = true;
    if (!box) return;
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (fg)
      for (int c = 1; c >= 0; c--)
        if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
    if (gs->GetRows() > 0) gs->SetRows(0);
    gs->SetCols(1);
    if (fg) fg->AddGrowableCol(0);
    for (wxSizerItem* it : sz->GetChildren()) {
      it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL |
                                                  wxALIGN_BOTTOM));
      // A button beside the boxes ("Disconnect All"): on the edges of the cards.
      if (it->IsWindow() && dynamic_cast<wxButton*>(it->GetWindow())) {
        it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT);
        it->SetBorder(std::max(it->GetBorder(), 16));  // kCardSide (defined further on)
      }
    }
  });
}

// A horizontal row of "text [field]" pairs, maybe with a unit at the end (Weather
// Routing courses: "From [0] To [180]", "By [5.0] degrees"): on a phone pairs one
// below the other with fields of every width. As a grid of unit rows "label | field |
// unit" (an empty cell without unit), which UnitGrids lines up with the other rows.
static void FieldBoxRows(wxWindow* root) {
  if (root->GetClientSize().x <= 0 || root->GetClientSize().x >= 600) return;
  auto isField = [](wxWindow* w) {
    return dynamic_cast<wxSpinCtrl*>(w) || dynamic_cast<wxSpinCtrlDouble*>(w) ||
           (dynamic_cast<wxTextCtrl*>(w) && !(w->GetWindowStyle() & wxTE_MULTILINE));
  };
  std::vector<std::pair<wxSizer*, wxBoxSizer*>> rows;
  ForEachSizer(root, [&](wxSizer* parent) {
    for (wxSizerItem* it : parent->GetChildren()) {
      auto* bs = it->IsSizer() ? dynamic_cast<wxBoxSizer*>(it->GetSizer()) : nullptr;
      if (!bs || bs->GetOrientation() != wxHORIZONTAL || dynamic_cast<wxStaticBoxSizer*>(bs) ||
          dynamic_cast<wxStdDialogButtonSizer*>(bs))
        continue;
      std::vector<wxWindow*> w;
      bool ok = true;
      for (wxSizerItem* c : bs->GetChildren()) {
        if (c->IsSpacer()) continue;
        if (!c->IsWindow()) { ok = false; break; }
        w.push_back(c->GetWindow());
      }
      if (!ok || w.size() < 2) continue;
      const size_t n = w.size();
      const bool unit = n % 2 == 1;
      for (size_t i = 0; ok && i + 1 < n; i += 2)
        ok = dynamic_cast<wxStaticText*>(w[i]) && isField(w[i + 1]);
      if (ok && unit) ok = dynamic_cast<wxStaticText*>(w[n - 1]) != nullptr;
      if (ok && (n >= 4 || unit)) rows.push_back({parent, bs});
    }
  });
  for (auto& [parent, bs] : rows) {
    std::vector<wxWindow*> w;
    for (wxSizerItem* c : bs->GetChildren())
      if (c->IsWindow()) w.push_back(c->GetWindow());
    wxSizerItem* first = bs->GetItem((size_t)0);
    const int flag = (first ? first->GetFlag() : wxALL) & wxALL;
    const int border = first ? first->GetBorder() : 5;
    bs->Clear(false);  // out of the old row first: a window is in one sizer only
    auto* fg = new wxFlexGridSizer(0, 3, 0, 0);
    const bool unit = w.size() % 2 == 1;
    for (size_t i = 0; i + 1 < w.size(); i += 2) {
      fg->Add(w[i], 0, flag | wxALIGN_CENTER_VERTICAL, border);
      fg->Add(w[i + 1], 0, flag | wxALIGN_CENTER_VERTICAL, border);
      if (unit && i + 3 == w.size())  // the unit after the last field
        fg->Add(w[i + 2], 0, flag | wxALIGN_CENTER_VERTICAL, border);
      else
        fg->Add(0, 0);
    }
    parent->Replace(bs, fg);  // the old row is deleted with it
  }
}

// Rows of "choice | value" (Weather Routing plot: the variable to plot and its value
// under the finger, "        N/A         "): the value padded with spaces made the row
// wider than a phone, it was stacked, and the next pass read "N/A" as the label of the
// next choice. Side by side as an iOS row: the choice on the left, the value on the
// right without its padding.
static void ChoiceValueRows(wxWindow* root) {
  std::vector<wxSizer*> moveOut;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || fg->GetCols() != 2 || fg->GetItemCount() < 2 || fg->GetItemCount() % 2) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    for (size_t i = 0; i < v.size(); i += 2)
      if (!v[i]->IsWindow() || !dynamic_cast<wxChoice*>(v[i]->GetWindow()) ||
          !v[i + 1]->IsWindow() || !dynamic_cast<wxStaticText*>(v[i + 1]->GetWindow()))
        return;
    g_choiceValueGrids.insert(sz);
    if (!fg->IsColGrowable(0)) fg->AddGrowableCol(0);
    for (size_t i = 0; i < v.size(); i += 2) {
      // The choice may be narrower than its longest item: the text is cut off with "...".
      v[i]->GetWindow()->SetMinSize(wxSize(120, v[i]->GetWindow()->GetMinSize().y));
      auto* st = static_cast<wxStaticText*>(v[i + 1]->GetWindow());
      const wxString t = st->GetLabel();
      if (t != t.Strip(wxString::both)) st->SetLabel(t.Strip(wxString::both));
      st->SetMinSize(wxSize(-1, -1));
      st->InvalidateBestSize();
      if (auto* ql = qobject_cast<QLabel*>(st->GetHandle()))
        ql->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
      v[i + 1]->SetFlag((v[i + 1]->GetFlag() | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL) &
                        ~wxALIGN_CENTER_HORIZONTAL);
      v[i]->SetFlag(v[i]->GetFlag() | wxEXPAND);
    }
    // A block beside the rows (the radio buttons "Current Route | Cursor Route"): on a
    // phone below them, else it stood off the right edge.
    const bool narrow = root->GetClientSize().x > 0 && root->GetClientSize().x < 600;
    ForEachSizer(root, [&](wxSizer* outer) {
      for (wxSizerItem* o : outer->GetChildren())
        if (o->IsSizer() && o->GetSizer() == sz) {
          o->SetFlag(o->GetFlag() | wxEXPAND);
          auto* og = dynamic_cast<wxFlexGridSizer*>(outer);
          if (narrow && og && og->GetCols() == 2 && !g_choiceValueGrids.count(outer)) {
            for (int c = 1; c >= 0; c--)
              if (og->IsColGrowable(c)) og->RemoveGrowableCol(c);
            if (og->GetRows() > 0) og->SetRows(0);
            og->SetCols(1);
            og->AddGrowableCol(0);
            for (wxSizerItem* k : og->GetChildren()) k->SetFlag(k->GetFlag() | wxEXPAND);
            moveOut.push_back(og);
          }
        }
    });
  });
  // That block in the second column of a "label | slider" grid behind an empty cell
  // (Weather Routing plot: under "Position" and "Scale"): it was squeezed into the
  // slider column. Out of that grid, under it, over the full width.
  for (wxSizer* blk : moveOut) {
    wxFlexGridSizer* from = nullptr;
    int cell = -1;
    ForEachSizer(root, [&](wxSizer* grid) {
      auto* fg = dynamic_cast<wxFlexGridSizer*>(grid);
      if (from || !fg || fg->GetCols() != 2) return;
      std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
      for (size_t i = 1; i < v.size(); i++)
        if (v[i]->IsSizer() && v[i]->GetSizer() == blk && i % 2 == 1 && v[i - 1]->IsSpacer()) {
          from = fg;
          cell = static_cast<int>(i - 1);
        }
    });
    if (!from) continue;
    wxSizer* parent = nullptr;
    size_t at = 0;
    ForEachSizer(root, [&](wxSizer* p) {
      size_t k = 0;
      for (wxSizerItem* o : p->GetChildren()) {
        if (o->IsSizer() && o->GetSizer() == from) {
          parent = p;
          at = k;
        }
        k++;
      }
    });
    if (!parent) continue;
    from->Detach(blk);
    from->Remove(cell);  // the empty cell before it
    parent->Insert(at + 1, blk, 0, wxEXPAND | wxLEFT | wxRIGHT, 5);
    // What stays is "label | slider": the slider takes the width, the label on the left.
    if (from->IsColGrowable(0)) from->RemoveGrowableCol(0);
    if (!from->IsColGrowable(1)) from->AddGrowableCol(1);
    size_t k = 0;
    for (wxSizerItem* o : from->GetChildren()) {
      if (k++ % 2 == 0 && o->IsWindow() && dynamic_cast<wxStaticText*>(o->GetWindow())) {
        o->SetFlag((o->GetFlag() | wxALIGN_CENTER_VERTICAL) & ~(wxALIGN_RIGHT | wxEXPAND));
        if (auto* ql = qobject_cast<QLabel*>(o->GetWindow()->GetHandle()))
          ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      }
    }
  }
}

// One row "text field | ... | Edit" (Weather Routing configuration: the boat file, its
// browse button and Edit): on a phone each goes on a row of its own, and the "..." (a
// grey chevron elsewhere, MoreButtons) stood alone on a row without a word. Here it is
// a blue text row "Choose a file", as an iOS action.
// Styles of buttons laid out once (file, inline and check-value buttons). They hold the
// colours of the look they were drawn in, so ocpnios_RefreshSheetLooks sets them again on
// a switch between day, dusk and night (Watchdog's "Sync to Boat" stayed red by day, OCI-192).
static bool LookDark() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}
static QString FileButtonStyle() {
  return QString("QPushButton { background-color: %1; color: %2; border: none;"
                 " border-radius: 17px; padding: 7px 14px; font-weight: 600; }"
                 "QPushButton:pressed { background-color: %3; }")
      .arg(ocpnios_ButtonFill(), ocpnios_ButtonText(), ocpnios_ButtonPressed());
}
static QString InlineButtonStyle() {
  return QString("QPushButton { background-color: %1; color: %2; border: none;"
                 " border-radius: 17px; padding: 7px 14px; font-weight: 600; }"
                 "QPushButton:pressed { background-color: %3; }"
                 "QPushButton:disabled { color: %4; }")
      .arg(ocpnios_ButtonFill(), ocpnios_ButtonText(), ocpnios_ButtonPressed(),
           LookDark() ? "#636366" : "#c7c7cc");
}
static QString CheckValueButtonStyle() {
  return QString("QPushButton { background: transparent; color: %2;"
                 " border: none; text-align: left; padding: 10px 4px; font-weight: normal; }"
                 "QPushButton:pressed { color: %1; }")
      .arg(LookDark() ? "#8d8d93" : "#6d6d72", ocpnios_ButtonText());
}

static void FileRows(wxWindow* root) {
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || fg->GetItemCount() < 2) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    if (!v[0]->IsWindow() || !dynamic_cast<wxTextCtrl*>(v[0]->GetWindow())) return;
    auto* b = v[1]->IsWindow() ? dynamic_cast<wxButton*>(v[1]->GetWindow()) : nullptr;
    QWidget* q = b ? b->GetHandle() : nullptr;
    if (!q || q->property("ocpnios_filebtn").toBool()) return;
    const wxString l = b->GetLabel().Strip(wxString::both);
    if (l != "..." && l != wxString::FromUTF8("\u2026")) return;
    q->setProperty("ocpnios_filebtn", true);
    b->SetLabel(wxGetTranslation("Choose a file"));
    (void)dark;
    q->setStyleSheet(FileButtonStyle());
    b->SetMinSize(wxSize(-1, -1));
    b->InvalidateBestSize();
  });
}

// A button beside a value in a grid row (Weather Routing configuration: "Date
// [15-06-2017] [Grib Time]", "Time [00:00] [Current Time]"): a filled button in the
// middle of a form row, cut off on a phone ("Huidige tijc"). As in iOS forms a blue
// text button at the end of the row.
static void InlineButtons(wxWindow* root) {
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg) return;
    const int cols = fg->GetEffectiveColsCount();
    if (cols < 3) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    for (size_t r = 0; r + cols <= v.size(); r += cols) {
      bool value = false;
      for (int c = 0; c < cols; c++) {
        wxWindow* w = v[r + c]->IsWindow() ? v[r + c]->GetWindow() : nullptr;
        // Fields only: not a progress bar beside buttons (the button grid of the main
        // window has one).
        if (w && (dynamic_cast<wxTextCtrl*>(w) || dynamic_cast<wxChoice*>(w) ||
                  dynamic_cast<wxComboBox*>(w) || dynamic_cast<wxSpinCtrl*>(w) ||
                  dynamic_cast<wxSpinCtrlDouble*>(w) || dynamic_cast<wxPickerBase*>(w) ||
                  dynamic_cast<wxDatePickerCtrl*>(w) || dynamic_cast<wxTimePickerCtrl*>(w)))
          value = true;
      }
      if (!value) continue;
      for (int c = 1; c < cols; c++) {
        auto* b = v[r + c]->IsWindow() ? dynamic_cast<wxButton*>(v[r + c]->GetWindow()) : nullptr;
        QWidget* q = b ? b->GetHandle() : nullptr;
        if (!q || q->property("ocpnios_inlinebtn").toBool() ||
            q->property("ocpnios_morebtn").toBool())
          continue;
        q->setProperty("ocpnios_inlinebtn", true);
        q->setStyleSheet(InlineButtonStyle());
        v[r + c]->SetFlag((v[r + c]->GetFlag() | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL) &
                          ~wxEXPAND);
        b->SetMinSize(wxSize(-1, -1));
        b->InvalidateBestSize();
      }
    }
  });
}

// After layout: an inline button (InlineButtons) that lies over the value beside it goes
// on a line of its own under that value, at the right edge (Weather Routing configuration,
// iPhone mini, large text: "11-12-2026" ran under "GRIB-tijd", 11 Dec 2026). The grid of
// "label | value | button" becomes "label | value" with "- | button" below each row.
static std::set<wxSizer*> g_buttonBelowGrids;
static bool InlineButtonsBelow(wxWindow* root) {
  std::vector<wxFlexGridSizer*> grids;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || g_buttonBelowGrids.count(sz) || fg->GetEffectiveColsCount() != 3) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    if (v.size() % 3) return;
    for (size_t r = 0; r < v.size(); r += 3) {
      wxWindow* val = v[r + 1]->IsWindow() ? v[r + 1]->GetWindow() : nullptr;
      auto* b = v[r + 2]->IsWindow() ? dynamic_cast<wxButton*>(v[r + 2]->GetWindow()) : nullptr;
      if (!val || !b || !b->IsShown() || !b->GetHandle() ||
          !b->GetHandle()->property("ocpnios_inlinebtn").toBool() ||
          val->GetParent() != b->GetParent())
        continue;
      if (b->GetPosition().x < val->GetPosition().x + val->GetSize().x) {
        grids.push_back(fg);
        return;
      }
    }
  });
  for (wxFlexGridSizer* fg : grids) {
    g_buttonBelowGrids.insert(fg);
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    for (int i = 15; i >= 0; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    for (int i = 15; i >= 0; i--)
      if (fg->IsRowGrowable(i)) fg->RemoveGrowableRow(i);
    // From the last row up, so the indexes of the rows before stay valid.
    for (size_t r = v.size(); r >= 3; r -= 3) {
      wxSizerItem* third = v[r - 1];
      if (third->IsWindow()) {
        third->SetFlag((third->GetFlag() | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL) & ~wxEXPAND);
        third->SetProportion(0);
        fg->Insert(r - 1, 0, 0);  // the empty cell under the label
      } else {
        fg->Remove(int(r - 1));
      }
    }
    fg->SetCols(2);
    fg->AddGrowableCol(1, 1);
  }
  return !grids.empty();
}

void ocpnios_PositionFields(wxWindow* root);       // position_field_ios.cpp
void ocpnios_DashboardPrefsEarly(wxWindow* root);  // dashboard_prefs_ios.cpp
static void ForgetSizerEverywhere(wxSizer* sz);  // at the end of this file

// The layout sets here (g_origLayout, g_choiceValueGrids and the "done" sets) are
// keyed by sizer pointer: when a window closes, its sizers leave them all, so a new
// sizer at a reused address (Settings again after a language change) does not get
// the old window's orientation or columns, or is skipped as done. wx sends the
// destroy event before it deletes the window's children and sizers.
static void ForgetSizersOnClose(wxWindow* root) {
  wxWindow* top = wxGetTopLevelParent(root);
  QWidget* q = top ? top->GetHandle() : nullptr;
  if (!q || q->property("ocpnios_forgetsizers").toBool()) return;
  q->setProperty("ocpnios_forgetsizers", true);
  top->Bind(wxEVT_DESTROY, [top](wxWindowDestroyEvent& e) {
    e.Skip();
    if (e.GetEventObject() != top) return;
    ForEachSizer(top, ForgetSizerEverywhere);
  });
}

void ocpnios_FitToWidth(wxWindow* root) {
  if (!root) return;
  ForgetSizersOnClose(root);
  constexpr int kMargin = 6;
  // Eerst terug naar de oorspronkelijke maten: liggend is er meer ruimte dan staand.
  Restore(root);
  RestoreSizers(root);
  ocpnios_PositionFields(root);  // position_field_ios.cpp: boxes for a latitude and longitude
  ocpnios_DashboardPrefsEarly(root);  // dashboard_prefs_ios.cpp: rows before the first pass
  ocpnios_TideWindowForm(root);  // tc_win_ios.cpp: tide window rows over the width
  CenterRowItems(root);
  CollapseStretch(root);
  FlattenInnerScroll(root);
  FieldBoxRows(root);  // "From [0] To [180]", "By [5] degrees" rows: unit rows (UnitGrids)
  PathListNames(root);  // a list of file paths: the file names
  BoxesStacked(root);  // group boxes side by side in a plugin window: one below the other
  RadioGrids(root);  // before wrapping: one radio button per row needs no wrap
  ChoiceValueRows(root);  // "choice | value" rows (Weather Routing plot): side by side
  FileRows(root);    // a "..." beside a text field: a "Choose a file" row
  InlineButtons(root);  // a button beside a value in a grid row: a blue text button
  PairRows(root);    // rows of "label, field" pairs that do not fit: one below the other
  LabelBlocks(root); // "label above value" blocks side by side: form rows
  CheckRows(root);   // radio buttons one below the other as rows with a check mark
  TreeBesideInfo(root);  // a tree with its explanation beside it: one below the other
  HtmlAboveControls(root);  // a text page over controls (GRIB World): a fixed height
  StackGroups(root);     // groups of controls side by side that do not fit: stacked
  GridBagBelow(root);    // a grid-bag column of its own (XyGrib parameters): below
  ValuePairs(root);      // "label value label value" tables: one pair per row
  ocpnios_ValueTableCards(root);  // a table of values on a window: on a card
  SoundPickers(root);    // a sound file picker: its file name, the iOS sound list
  // Opnieuw indelen, van binnen naar buiten.
  std::function<void(wxWindow*)> relayout = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel() && IsContainer(c)) relayout(c);
    // wx onthoudt de beste maat van een paneel; na kleinere kinderen opnieuw rekenen
    // (Dashboard: tabblad-pagina bleef 775 pt terwijl de inhoud 414 paste).
    w->InvalidateBestSize();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(w)) {
      sw->Layout();
      sw->FitInside();
    } else if (w->GetSizer()) {
      w->Layout();
    }
  };
  relayout(root);
  // Posities ten opzichte van het venster zelf (som van GetPosition), niet op het
  // scherm: verborgen tabbladen hebben geen bruikbare schermpositie, maar bepalen wel
  // mee hoe breed het tabblad-element wordt (Dashboard: tab "Lettertypes", 593 pt).
  auto rootRect = [root](wxWindow* c) {
    wxPoint p(0, 0);
    for (wxWindow* w = c; w && w != root; w = w->GetParent()) p += w->GetPosition();
    return wxRect(p, c->GetSize());
  };
  // Grens = rechterrand van het venster minus ruimte voor een schuifbalk. Niet de
  // breedte van de ouder: een paneel kan zelf al te breed zijn (Dashboard: 719 pt).
  const int limit = root->GetClientSize().x - 14;
  bool anyOver = false;
  std::function<void(wxWindow*)> findOver = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel() || !c->IsShown()) continue;
      if (rootRect(c).GetRight() > limit) anyOver = true;
      if (IsContainer(c)) findOver(c);
    }
  };
  findOver(root);
  // Vaste minimumbreedtes van teksten die groter zijn dan nodig (Dashboard: vinkje
  // "Toon dit paneel" 240 pt) bepalen de breedte van een hele kolom: loslaten.
  std::function<void(wxWindow*)> release = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      // Nodige breedte zelf meten: Qt maakt de gevraagde maat gelijk aan het minimum.
      if (IsTextLike(c) && c->GetMinSize().x > 0) {
        int need = 0;
        for (const wxString& line : wxSplit(c->GetLabel(), '\n', '\0'))
          need = std::max(need, TextWidth(c, line));
        if (!dynamic_cast<wxStaticText*>(c)) need += 70;
        if (c->GetMinSize().x > need + 8) SetMinWidth(c, -1);
      }
      // Knoppen met een vaste, te kleine breedte (Tactics: wxSize(20,-1) voor
      // "Toevoegen"): minstens hun tekst plus de opvulling van de iOS-stijl.
      if (auto* b = dynamic_cast<wxButton*>(c)) {
        const int need = TextWidth(b, b->GetLabel()) + 34;
        if (!b->GetLabel().empty() && b->GetSize().x < need) {
          QWidget* q = b->GetHandle();
          if (q && !q->property(kOrigMinProp).isValid())
            q->setProperty(kOrigMinProp, b->GetMinSize().x);
          b->SetMinSize(wxSize(need, b->GetMinSize().y));
          b->InvalidateBestSize();
        }
      }
      // Invulvakken en keuzelijsten met een vaste desktopmaat (Raymarine: 40x20 pt):
      // te laag voor de iOS-opvulling, de tekst viel weg. Minstens Qt's maat.
      if ((dynamic_cast<wxTextCtrl*>(c) || dynamic_cast<wxChoice*>(c)) && c->GetHandle()) {
        const QSize hint = c->GetHandle()->sizeHint();
        const wxSize m = c->GetMinSize();
        const wxSize cur = c->GetSize();
        int h = m.y, w = m.x;
        if (cur.y < hint.height() - 2) h = hint.height();
        if (auto* tc = dynamic_cast<wxTextCtrl*>(c)) {
          // Minstens 4 tekens, en de huidige inhoud moet passen (Raymarine: "$STALK" in
          // een vak van 40 pt toonde "ALK").
          const int need = std::max(4 * GetCharW(c), TextWidth(c, tc->GetValue()) + 24);
          if (cur.x < need && !tc->IsMultiLine()) w = need;
        }
        if (h != m.y || w != m.x) {
          QWidget* q = c->GetHandle();
          if (!q->property(kOrigMinProp).isValid()) q->setProperty(kOrigMinProp, m.x);
          c->SetMinSize(wxSize(w, h));
          c->SetSize(std::max(cur.x, w), std::max(cur.y, h));
        }
      }
      if (IsContainer(c)) release(c);
    }
  };
  // Vaste minimumhoogte van rijen (Raymarine: 40 pt) loslaten: na afbreken is een
  // label hoger en overlapte de keuzelijst ernaast.
  ForEachSizer(root, [](wxSizer* sz) {
    if (sz->GetMinSize().y > 0 && sz->GetMinSize().x <= 0) sz->SetMinSize(wxSize(-1, -1));
  });
  release(root);
  // Knop met een tekst breder dan het scherm: over twee regels op een woordgrens. Qt kan
  // een knoptekst niet zelf afbreken; de knop liep rechts buiten beeld (o-charts
  // Voorkeuren, "Eindgebruikers-licentieovereenkomst (EULA) weergeven", iPhone 11 nov 2026).
  {
    const int maxW = limit - 2 * kMargin - 24;
    std::function<void(wxWindow*)> wrapBtn = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        auto* b = dynamic_cast<wxButton*>(c);
        const wxString lab = b ? b->GetLabel() : wxString();
        // In een raster van twee knopkolommen is de helft beschikbaar (Routebeheer ›
        // Markeringen: "Verstuur naar 2e OpenCPN" maakte de rechterkolom te breed en werd
        // afgesneden, iPhone 12 nov 2026).
        int bw = maxW;
        if (b)
          if (auto* fgs = dynamic_cast<wxFlexGridSizer*>(b->GetContainingSizer()))
            if (fgs->GetCols() == 2) bw = (maxW - 3 * kMargin) / 2;
        if (b && !lab.empty() && !lab.Contains("\n") &&
            TextWidth(b, lab) + 34 > bw) {
          // Breekpunt: de spatie waarbij de langste regel het kortst is.
          size_t best = wxString::npos;
          int bestW = 1 << 30;
          for (size_t i = 0; i < lab.length(); i++) {
            if (lab[i] != ' ') continue;
            const int w1 = std::max(TextWidth(b, lab.Left(i)), TextWidth(b, lab.Mid(i + 1)));
            if (w1 < bestW) { bestW = w1; best = i; }
          }
          if (best != wxString::npos && bestW + 34 <= bw) {
            if (!b->GetName().StartsWith("ocpnios:")) b->SetName("ocpnios:" + lab);
            b->SetLabel(lab.Left(best) + "\n" + lab.Mid(best + 1));
            if (QWidget* q = b->GetHandle())
              if (!q->property(kOrigMinProp).isValid())
                q->setProperty(kOrigMinProp, b->GetMinSize().x);
            b->SetMinSize(wxSize(bestW + 34, -1));
            b->InvalidateBestSize();
          }
        }
        wrapBtn(c);
      }
    };
    wrapBtn(root);
  }
  FitSplitters(root, limit);
  relayout(root);
  if (SwitchGridsToColumn(root, limit)) relayout(root);
  if (InlineButtonsBelow(root)) relayout(root);
  anyOver = false;
  findOver(root);
  if (!anyOver) {
    LockChoiceWidths(root, limit);
    relayout(root);
    ocpnios_SheetLook(root);
    return;
  }
  // Blokken naast elkaar die niet passen: onder elkaar.
  if (ReflowSections(root, limit)) relayout(root);
  // Rijen met knoppen of velden die te breed zijn (vóór het afbreken van teksten:
  // anders braken labels al op een smalle breedte, "Graadverdeli ng") (Route- en
  // markbeheer: "Importeer GPX-bestand…" naast "Exporteer wat zichtbaar is"):
  // onder elkaar.
  bool reflowed = false, shrunk = false;
  std::vector<wxBoxSizer*> toWrap;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (!bs || bs->GetOrientation() != wxHORIZONTAL) return;
    // A row wrapped by an earlier pass (WrapRow) runs on by itself. Fitted again (a
    // change of look or a rotation) it was set upright as a plain row too wide: its
    // items stood in columns (GRIB's buttons on an iPad card, 9 Dec 2026).
    if (dynamic_cast<wxWrapSizer*>(bs)) return;
    // A header bar (Cancel | title | Done, connection editor) stays one row: its title
    // is shortened with "..." instead. Wrapped, Cancel stood alone over the full width
    // and the title with Done on a line below.
    for (wxSizerItem* it : bs->GetChildren())
      if (it->IsWindow() && it->GetWindow()->GetHandle() &&
          it->GetWindow()->GetHandle()->property("ocpnios_nav").toBool())
        return;
    // Werkelijke breedte van de rij (zichtbare elementen), niet CalcMin: wx' minimum
    // van een knop kan veel groter zijn dan wat er staat (Datamonitor: rij van vijf
    // knoppen werd onterecht onder elkaar gezet, 10 nov 2026).
    int rowW = 0;
    for (wxSizerItem* it : bs->GetChildren()) {
      if (!it->IsShown()) continue;
      int bw = 0;
      if (it->GetFlag() & wxLEFT) bw += it->GetBorder();
      if (it->GetFlag() & wxRIGHT) bw += it->GetBorder();
      if (it->IsWindow())
        rowW += it->GetWindow()->GetBestSize().x + bw;
      else if (!it->IsSpacer() || it->GetProportion() == 0)
        rowW += it->CalcMin().x + bw;
    }
    if (rowW <= limit) return;
    // A choice list that asks for more than its longest text needs gives way first: with the
    // 12-hour clock GRIB's Next button stood on a line of its own beside room to spare
    // (iPhone of 402 pt, OCI-159).
    wxChoice* only = nullptr;
    int choices = 0;
    for (wxSizerItem* it : bs->GetChildren())
      if (auto* ch = it->IsWindow() && it->IsShown() ? dynamic_cast<wxChoice*>(it->GetWindow()) : nullptr)
        only = ch, choices++;
    if (choices == 1) {
      int need = 0;
      for (unsigned int k = 0; k < only->GetCount(); k++)
        need = std::max(need, TextWidth(only, only->GetString(k)));
      const int room = only->GetBestSize().x - (rowW - limit);
      if (need > 0 && room >= need + 36) {  // the text and its arrows
        if (only->GetHandle()) {
          only->GetHandle()->setMinimumWidth(room);
          only->GetHandle()->setProperty("ocpnios_fixedw", true);  // LockChoiceWidths
        }
        only->SetMinSize(wxSize(room, only->GetMinSize().y));
        shrunk = true;
        return;
      }
    }
    // A row marked as one segmented control (Polar's View sheet) stays one row:
    // ocpnios_Segments makes its letter smaller instead, as an iOS segmented control
    // does. Wrapped with large text, "Handmatig" stood alone on a second row.
    for (wxSizerItem* it : bs->GetChildren())
      if (it->IsWindow() && it->GetWindow()->GetHandle() &&
          it->GetWindow()->GetHandle()->property("ocpnios_one_row").toBool())
        return;
    int windows = 0;
    for (wxSizerItem* it : bs->GetChildren())
      if (it->IsWindow() && it->GetWindow()->IsShown()) windows++;
    if (windows < 2) return;
    // Veel losse elementen in een gewone rij: laten doorlopen (WrapRow, na de
    // doorloop; de boom niet wijzigen tijdens het doorlopen).
    if (windows >= 3 && !dynamic_cast<wxStaticBoxSizer*>(bs) &&
        !dynamic_cast<wxStdDialogButtonSizer*>(bs) && !dynamic_cast<wxWrapSizer*>(bs)) {
      toWrap.push_back(bs);
      return;
    }
    if (!g_origLayout.count(sz)) g_origLayout[sz] = wxHORIZONTAL;
    bs->SetOrientation(wxVERTICAL);
    reflowed = true;
  });
  for (wxBoxSizer* bs : toWrap) WrapRow(root, bs);
  if (reflowed || shrunk || !toWrap.empty()) relayout(root);
  // Elke pagina van een tabblad-element op de doelbreedte zetten en indelen, zodat ook
  // verborgen pagina's echte posities krijgen.
  std::function<void(wxWindow*)> sizePages = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* book = dynamic_cast<wxBookCtrlBase*>(c)) {
        const int target = limit - rootRect(book).x - 10;
        for (size_t i = 0; i < book->GetPageCount(); i++) {
          wxWindow* page = book->GetPage(i);
          // Ook smallere pagina's: een verborgen pagina stond op 186 pt (nooit door
          // het tabblad-element ingedeeld) en gaf zo geen bruikbare posities.
          if (target > 100 && page->GetSize().x != target) {
            page->SetSize(target, page->GetSize().y);
            page->Layout();
          }
        }
      }
      if (IsContainer(c)) sizePages(c);
    }
  };
  for (int round = 0; round < 6; round++) {
    bool changed = false;
    sizePages(root);
    std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        // Pagina's van een tabblad tellen mee, ook als ze verborgen zijn.
        if (!c->IsShown() && !dynamic_cast<wxBookCtrlBase*>(w)) continue;
        const wxRect r = rootRect(c);
        const int x = std::max(r.x, 0);
        // Tekst die wx in de rij heeft samengeknepen (VDR: "knopen" 2 pt breed,
        // "minuten snelheid onder" 173 van 285 pt) valt niet buiten de rand maar wordt
        // afgekapt. Ook die meenemen.
        int squeeze = 0;
        if (IsTextLike(c) && !c->GetLabel().empty() && c->GetHandle()) {
          // Qt's eigen maat voor de huidige tekst (incl. schakelaar of rondje). Bij een
          // QLabel met woordafbreking is de sizeHint al afgebroken en te smal; dan de
          // langste regel in de Qt-letter (WeatherRouting-importvraag: regels van 399 pt
          // in een kolom van 350, rechts afgekapt, 11 nov 2026).
          int need = c->GetHandle()->sizeHint().width();
          if (dynamic_cast<wxStaticText*>(c))
            for (const wxString& line : wxSplit(c->GetLabel(), '\n', '\0'))
              need = std::max(need, TextWidth(c, line) + 4);
          if (r.width < need - 4) squeeze = need - r.width;
        }
        if (squeeze > 0 && r.GetRight() <= limit - kMargin) {
          // Ruimte tot de rechterrand, min wat er rechts naast staat. Niet de breedte die
          // wx toevallig gaf: die kon klein zijn ("AUTO-COG-fu nctie", Raymarine).
          int rightOf = 0;
          for (wxWindow* sib : c->GetParent()->GetChildren()) {
            if (sib == c || sib->IsTopLevel() || !sib->IsShown()) continue;
            if (dynamic_cast<wxStaticBox*>(sib)) continue;
            const wxRect sr = rootRect(sib);
            if (sr.x >= r.GetRight() - 2 && sr.y < r.GetBottom() && sr.GetBottom() > r.y)
              rightOf = std::max(rightOf, sr.GetRight() - r.GetRight());
          }
          const int room = std::max(r.width, limit - kMargin - std::max(r.x, 0) - rightOf);
          if (room >= 60) {
            changed |= FitText(c, room);
          } else if (c->GetParent()) {
            // Te smal om af te breken: iets links ervan in de rij smaller maken.
            wxWindow* widest = nullptr;
            wxRect wr;
            for (wxWindow* sib : c->GetParent()->GetChildren()) {
              if (sib == c || sib->IsTopLevel() || !sib->IsShown() || IsContainer(sib)) continue;
              const wxRect sr = rootRect(sib);
              if (sr.GetRight() <= r.x + 4 && sr.y < r.GetBottom() && sr.GetBottom() > r.y &&
                  IsTextLike(sib) && (!widest || sr.width > wr.width)) {
                widest = sib;
                wr = sr;
              }
            }
            if (widest) changed |= FitText(widest, wr.width - squeeze);
          }
        }
        if (r.GetRight() > limit - kMargin) {
          const int avail = limit - kMargin - x;
          // Begint het element zo ver rechts dat het niet meer past, dan moet iets links
          // ervan in dezelfde rij smaller (Dashboard: invulvak rechts naast het vinkje
          // "Use internal Sumlog").
          const int needed = IsTextLike(c) ? 130 : std::max(40, OwnTextWidth(c));
          if (avail < needed && c->GetParent()) {
            const int over = r.GetRight() - (limit - kMargin);
            // Laatste redmiddel: het element zelf smaller (invulvak, keuzelijst).
            if (!IsTextLike(c) && !IsContainer(c) && r.width > 80) {
              const int w = std::max(60, r.width - over);
              if (c->GetMinSize().x != w) {
                SetMinWidth(c, w);
                changed = true;
              }
            }
            // Alles links ervan smaller maken, ook op andere rijen: in een raster bepaalt
            // het breedste element de kolom (Dashboard: het vinkje "Gebruik N2K SignalK"
            // op de volgende rij duwde het sumlog-vak buiten beeld).
            for (wxWindow* sib : c->GetParent()->GetChildren()) {
              if (sib == c || sib->IsTopLevel() || !sib->IsShown() || IsContainer(sib)) continue;
              // Alleen in hetzelfde raster: Raymarine hangt alles direct aan de dialoog,
              // en labels op andere rijen werden zo onnodig smal ("AUTO-COG-fu nctie").
              if (sib->GetContainingSizer() != c->GetContainingSizer()) continue;
              const wxRect sr = rootRect(sib);
              if (sr.GetRight() > r.x + 4 || sr.width <= 100) continue;
              const int target = sr.width - over;
              if (IsTextLike(sib))
                changed |= FitText(sib, target);
              else if (target >= 40 && sib->GetMinSize().x != target) {
                SetMinWidth(sib, target);
                changed = true;
              }
            }
          }
          if (IsTextLike(c)) {
            changed |= FitText(c, avail);
          } else if (!IsContainer(c)) {
            // Wat rechts ernaast in dezelfde rij staat (bv. de knoppenkolom naast de
            // instrumentenlijst van Dashboard) moet er ook nog naast passen.
            int rightOf = 0;
            for (wxWindow* sib : c->GetParent()->GetChildren()) {
              if (sib == c || sib->IsTopLevel() || !sib->IsShown()) continue;
              if (dynamic_cast<wxStaticBox*>(sib)) continue;
              const wxRect sr = rootRect(sib);
              if (sr.x >= r.x + r.width / 2 && sr.y < r.GetBottom() && sr.GetBottom() > r.y)
                rightOf = std::max(rightOf, sr.GetRight() - r.GetRight());
            }
            const int w = std::max(avail - std::max(0, rightOf), OwnTextWidth(c));
            if (w >= 40 && c->GetMinSize().x != w) {
              SetMinWidth(c, w);
              changed = true;
            }
          } else {
            // Vaste minimumbreedte van een paneel loslaten; de kinderen bepalen het.
            if (c->GetMinSize().x > 0) {
              SetMinWidth(c, -1);
              changed = true;
            }
          }
        }
        if (IsContainer(c)) visit(c);
      }
    };
    visit(root);
    relayout(root);
    if (!changed) break;
  }
  // A label broken for less room than its column, one that takes the spare room, got in the
  // end: broken again for the column
  // ("Wendsn / elheid" beside free room, the Navico autopilot's settings, OCI-159).
  bool wider = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fs = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fs || fs->GetCols() < 2) return;
    // Not rows with a switch, whose columns stand by the switches (GRIB: the short labels lost
    // their last letter).
    for (wxSizerItem* it : fs->GetChildren())
      if (it->IsWindow() && dynamic_cast<wxCheckBox*>(it->GetWindow())) return;
    const wxArrayInt widths = fs->GetColWidths();
    int k = 0;
    for (wxSizerItem* it : fs->GetChildren()) {
      const int col = k++ % fs->GetCols();
      auto* st = it->IsWindow() && it->IsShown() ? dynamic_cast<wxStaticText*>(it->GetWindow()) : nullptr;
      if (!st || !st->GetLabel().Contains('\n') || col >= int(widths.size()) || !fs->IsColGrowable(col)) continue;
      if (widths[col] > st->GetSize().x + 8) wider |= FitText(st, widths[col]);
    }
  });
  if (wider) relayout(root);
  // Containers die nog te breed zijn (wx rekende voor een Dashboard-pagina 775 pt terwijl
  // de inhoud op 414 paste): breedte vastleggen op wat er is. Een vaste minimumbreedte
  // gaat in wx vóór de berekende "beste" maat.
  std::function<void(wxWindow*)> clamp = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel() || !IsContainer(c)) continue;
      const wxRect r = rootRect(c);
      const int avail = limit - std::max(r.x, 0);
      if (avail > 100 && (r.GetRight() > limit || c->GetBestSize().x > avail))
        SetMinWidth(c, avail);
      clamp(c);
    }
  };
  clamp(root);
  relayout(root);
  LockChoiceWidths(root, limit);
  relayout(root);
  // Niet horizontaal schuiven (op een telefoon onverwacht): terug naar links.
  std::function<void(wxWindow*)> unscroll = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(c)) {
        int vx, vy;
        sw->GetViewStart(&vx, &vy);
        if (vx) sw->Scroll(0, vy);
      }
      unscroll(c);
    }
  };
  unscroll(root);
  ocpnios_EdgeMargins(root);
  // Hoogte van uitgevouwen schuifvlakken opnieuw: na het afbreken van teksten zijn de
  // regels hoger (laatste regel half zichtbaar, WR-instellingen 11 nov 2026).
  FlattenInnerScroll(root);
  relayout(root);
  ocpnios_SheetLook(root);
  // De formulierregels (in SheetLook) veranderen de regelhoogtes nog: daarna de hoogte
  // van uitgevouwen schuifvlakken nog een keer (lege strook onderin, 11 nov 2026).
  FlattenInnerScroll(root);
  ocpnios_TideWindowColumn(root);  // tc_win_ios.cpp: text and list, once stacked
  relayout(root);
}

// ---------------------------------------------------------------------------------
// iOS-secties voor rasters "kop | onderdelen" (Instellingen > Weergaveopties >
// Algemeen, Eenheden): links een label, rechts een groep schakelaars. Op iOS: het label
// als grijze kop, de groep eronder op een witte afgeronde kaart (Xander, 10 nov 2026:
// "twee designstijlen door elkaar"). De kaarten worden achter de onderdelen getekend.
// ---------------------------------------------------------------------------------
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCheckBox>
#include <QRadioButton>
#include <QTabBar>
#include <QTabWidget>
#include <QGroupBox>
#include <QComboBox>
#include <QHeaderView>
#include <QTreeView>
#include <QPushButton>
#include <QPalette>
#include <QEvent>
#include <QMouseEvent>
#include <QStyle>
#include <QStyleOptionButton>
#include <QPainter>
#include <QPainterPath>
#include <QBoxLayout>
#include <QPointer>
#include <QWidget>
#include <QCoreApplication>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QFontMetrics>
#include <QIcon>
#include <QAbstractButton>
#include <QPixmap>
#include <QStyleOptionComboBox>
#include <QLabel>
#include <QStyledItemDelegate>
#include <QImage>
#include <QTimer>
#include <set>
#include <climits>

namespace {

constexpr int kCardSide = 16;   // kaart t.o.v. de rand
constexpr int kCardInner = 14;  // onderdelen t.o.v. de kaart

std::set<wxSizer*> g_sectionGrids;

// True when a sizer (or a sizer in it) holds a window that is shown.
bool AnyShownIn(wxSizer* sz) {
  for (wxSizerItem* it : sz->GetChildren()) {
    if (!it->IsShown()) continue;
    if (it->IsWindow() && it->GetWindow()->IsShown()) return true;
    if (it->IsSizer() && AnyShownIn(it->GetSizer())) return true;
  }
  return false;
}

class CardPainter : public QObject {
 public:
  explicit CardPainter(QWidget* target) : QObject(target), m_target(target) {}
  struct Card {
    wxSizerItem* item = nullptr;  // groep onder een kop
    wxSizer* sizer = nullptr;     // of een heel formulier
    wxWindow* any = nullptr;      // venster erin, voor de coördinaten
    std::vector<wxWindow*> rows;  // schakelaarregels in de groep (lijntjes ertussen)
    // As wide as the item plus the inner margin, not the width of the page (a row in
    // one column of two on the iPad: Weather Routing settings, "Use Local Time").
    bool tight = false;
  };
  std::vector<Card> cards;

  void Watch(wxWindow* w) {
    QWidget* q = w ? w->GetHandle() : nullptr;
    if (!q || m_watched.count(q)) return;
    m_watched.insert(q);
    q->installEventFilter(this);
  }

  bool eventFilter(QObject* obj, QEvent* ev) override {
    // Scrollen verschuift de onderdelen, niet het vlak waarop de kaarten en lijntjes
    // getekend worden; zonder opnieuw tekenen bleven de lijntjes staan en schoof de tekst
    // eroverheen (iPhone, 10 nov 2026). Bij elke verplaatsing van een onderdeel opnieuw.
    if (obj != m_target) {
      if (ev->type() == QEvent::Move) m_target->update();
      return false;
    }
    if (ev->type() != QEvent::Paint) return false;
    for (const auto& c : cards) {
      for (wxWindow* w : c.rows) Watch(w);
      Watch(c.any);
    }
    QPainter p(m_target);
    p.fillRect(m_target->rect(), m_target->palette().window());
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    const QColor card = dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white);
    for (const auto& c : cards) {
      wxWindow* any = c.any;
      if (!any || !any->GetHandle()) continue;
      if (c.item && !c.item->IsShown()) continue;
      // A form whose rows are all hidden (connection editor, Internal GPS: the network
      // fields) keeps its old size and place: no card for it (it showed as a white
      // block under the type card, cut off at the bottom).
      if (!c.item && c.sizer && !AnyShownIn(c.sizer)) continue;
      // Van sizer- naar Qt-coördinaten via een venster in de groep.
      // Verschuiving = waar het venster nu echt staat min waar de sizer het neerzette;
      // na scrollen verschuift alleen het eerste (lijntjes bleven staan bij Eenheden,
      // iPhone 10 nov 2026).
      QPoint off = any->GetHandle()->pos() -
                   QPoint(any->GetPosition().x, any->GetPosition().y);
      if (wxSizer* cs = any->GetContainingSizer())
        if (wxSizerItem* ai = cs->GetItem(any))
          off = any->GetHandle()->mapTo(m_target, QPoint(0, 0)) -
                QPoint(ai->GetRect().x, ai->GetRect().y);
      const wxRect r = c.item ? c.item->GetRect()
                              : wxRect(c.sizer->GetPosition(), c.sizer->GetSize());
      // Groep: de kaart steekt 8 pt boven en onder uit; formulier: de regels hebben al
      // ruimte (rand) binnen het raster.
      const int pad = c.item ? 8 : 14;
      QRectF rr(r.x + off.x() - kCardInner, r.y + off.y() - pad, 0, r.height + 2 * pad);
      if (c.tight) {
        rr.setLeft(r.x + off.x() - kCardInner);
        rr.setRight(r.x + off.x() + r.width + kCardInner);
      } else {
        rr.setRight(m_target->width() - kCardSide);
        rr.setLeft(kCardSide);
      }
      // A form inside a group box card (connection editor: the network fields): that
      // box is the card already. A second card on the page's edges stuck out of it on
      // a narrow iPhone (13 mini).
      if (!c.item) {
        bool inBox = false;
        for (QGroupBox* gb : m_target->findChildren<QGroupBox*>())
          if (gb->isVisible() && QRect(gb->mapTo(m_target, QPoint(0, 0)), gb->size())
                                     .contains(rr.center().toPoint()))
            inBox = true;
        if (inBox) continue;
      }
      QPainterPath path;
      path.addRoundedRect(rr, 24, 24);  // iOS 26 card corners
      p.fillPath(path, card);
      // Groep: lijntje tussen alle regels, ook die met een waarde rechts (Eigen Schip had
      // ze alleen tussen schakelaarregels, review punt 7). Regels uit de sizer van de groep.
      if (c.item && c.item->IsSizer()) {
        std::vector<std::pair<int, int>> bands;
        std::function<void(wxSizer*)> collect = [&](wxSizer* sz) {
          if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sz)) {
            const int cols = std::max(1, fg->GetEffectiveColsCount());
            int i = 0, top = INT_MAX, bot = INT_MIN;
            for (wxSizerItem* it : fg->GetChildren()) {
              if (it->IsShown() && it->GetRect().height > 4) {
                top = std::min(top, it->GetRect().y);
                bot = std::max(bot, it->GetRect().GetBottom());
              }
              if (++i % cols == 0) {
                if (top != INT_MAX) bands.push_back({top, bot});
                top = INT_MAX;
                bot = INT_MIN;
              }
            }
            return;
          }
          auto* bs = dynamic_cast<wxBoxSizer*>(sz);
          if (bs && bs->GetOrientation() == wxVERTICAL) {
            for (wxSizerItem* it : sz->GetChildren()) {
              if (!it->IsShown() || it->GetRect().height <= 4) continue;
              if (it->IsSizer())
                collect(it->GetSizer());
              else if (it->IsWindow())
                bands.push_back({it->GetRect().y, it->GetRect().GetBottom()});
            }
            return;
          }
          bands.push_back({sz->GetPosition().y, sz->GetPosition().y + sz->GetSize().y - 1});
        };
        collect(c.item->GetSizer());
        std::sort(bands.begin(), bands.end());
        p.setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6));
        for (size_t k = 1; k < bands.size(); k++) {
          if (bands[k].first <= bands[k - 1].second) continue;  // same row
          const double ly = (bands[k - 1].second + bands[k].first) / 2.0 + off.y() + 0.5;
          p.drawLine(QPointF(kCardSide + kCardInner, ly), QPointF(rr.right(), ly));
        }
      } else {
        const QPen line(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6);
        QWidget* prev = nullptr;
        for (wxWindow* rw : c.rows) {
          QWidget* q = rw && rw->IsShown() ? rw->GetHandle() : nullptr;
          if (!q || q->parentWidget() != m_target) continue;
          if (prev) {
            const double ly = (prev->geometry().bottom() + q->geometry().top()) / 2.0 + 1;
            p.setPen(line);
            p.drawLine(QPointF(q->geometry().left(), ly), QPointF(rr.right(), ly));
          }
          prev = q;
        }
      }
      // Formulier: dunne lijn tussen de regels, vanaf de tekst (zoals iOS). Per regel de
      // bovenkant en onderkant uit de onderdelen zelf.
      if (auto* fg = dynamic_cast<wxFlexGridSizer*>(c.sizer)) {
        std::vector<std::pair<int, int>> rowsY;  // boven, onder
        const int cols = std::max(1, fg->GetEffectiveColsCount());
        int i = 0, top = INT_MAX, bot = INT_MIN;
        for (wxSizerItem* it : fg->GetChildren()) {
          if (it->IsShown() && it->GetRect().height > 0) {
            top = std::min(top, it->GetRect().y);
            bot = std::max(bot, it->GetRect().GetBottom());
          }
          if (++i % cols == 0) {
            if (top != INT_MAX) rowsY.push_back({top, bot});
            top = INT_MAX;
            bot = INT_MIN;
          }
        }
        p.setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6));
        for (size_t k = 1; k < rowsY.size(); k++) {
          const double ly = (rowsY[k - 1].second + rowsY[k].first) / 2.0 + off.y() + 0.5;
          p.drawLine(QPointF(kCardSide + kCardInner, ly), QPointF(rr.right(), ly));
        }
      }
    }
    return true;
  }

 private:
  QWidget* m_target;
  std::set<QObject*> m_watched;
};

wxWindow* FirstWindowIn(wxSizer* sz) {
  for (wxSizerItem* it : sz->GetChildren()) {
    if (it->IsWindow()) return it->GetWindow();
    if (it->IsSizer())
      if (wxWindow* w = FirstWindowIn(it->GetSizer())) return w;
  }
  return nullptr;
}

// Schakelaarregel zoals de Instellingen-app van iOS: tekst links, schakelaar rechts
// tegen de kaartrand, de hele regel aantikbaar (Xander, 10 nov 2026: "Rechts, zoals
// iOS"). Het stylesheet kan de schakelaar wel rechts zetten, maar laat de tekst dan
// weg (QStyleSheetStyle zet de tekst altijd ná de schakelaar), dus zelf tekenen.
class RowSwitch : public QObject {
 public:
  // De regel mag smaller worden dan tekst + schakelaar op één regel: de tekst breekt in
  // paint() zelf af. Anders werd de pagina breder dan het scherm en schoof Eenheden
  // horizontaal (iPhone, 11 nov 2026).
  explicit RowSwitch(QObject* parent) : QObject(parent) {
    if (auto* q = qobject_cast<QWidget*>(parent)) {
      q->setMinimumWidth(0);
      if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(q))
        w->SetMinSize(wxSize(std::min(w->GetBestSize().x, 120), w->GetMinSize().y));
    }
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* cb = qobject_cast<QCheckBox*>(obj);
    if (!cb) return false;
    switch (ev->type()) {
      case QEvent::Paint: {
        QPainter p(cb);
        QStyleOptionButton opt;
        opt.initFrom(cb);
        opt.state |= cb->isChecked() ? QStyle::State_On : QStyle::State_Off;
        if (cb->isDown()) opt.state |= QStyle::State_Sunken;
        const QRect ind = cb->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &opt, cb);
        const int iw = ind.width() > 0 ? ind.width() : 46;
        const int ih = ind.height() > 0 ? ind.height() : 28;
        opt.rect = QRect(cb->width() - iw - 6, (cb->height() - ih) / 2, iw, ih);
        cb->style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &opt, &p, cb);
        p.setFont(cb->font());
        p.setPen(cb->palette().color(cb->isEnabled() ? QPalette::Active : QPalette::Disabled,
                                     QPalette::WindowText));
        const QRect tr(0, 0, cb->width() - iw - 18, cb->height());
        // Harde regelovergangen van het afbreken (fit_width: WrapWords) weg; hier breekt
        // de tekst zelf af op de breedte naast de schakelaar.
        QString text = cb->text();
        text.replace('\n', ' ');
        // As a check box shows its label: "&&" is one "&", a single "&" marks a mnemonic
        // and is not shown ("Routen && Waypoint Manager" came out with "&&", build 13).
        p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap | Qt::TextHideMnemonic,
                   text);
        return true;
      }
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonDblClick:
        if (cb->isEnabled()) cb->setDown(true);
        return true;
      case QEvent::MouseButtonRelease: {
        const bool was = cb->isDown();
        cb->setDown(false);
        auto* me = static_cast<QMouseEvent*>(ev);
        if (was && cb->isEnabled() && cb->rect().contains(me->position().toPoint()))
          cb->click();
        return true;
      }
      default:
        return false;
    }
  }
};

// Keuzelijst als waarde in een formulierregel: de gekozen waarde rechts, tegen het
// pijltje, zoals de Instellingen-app van iOS. QComboBox zet de tekst altijd links en
// het stylesheet kent geen tekstuitlijning; de lijsten waren elk zo breed als hun
// langste keuze, dus de waarden stonden op wisselende plaatsen (Eenheden, Xander 11 nov
// 2026: "staan niet mooi uitgelijnd"). Zelf tekenen: rand en pijl door de stijl, tekst
// (en pictogram) rechts in het tekstvak.
class FormValueText : public QObject {
 public:
  explicit FormValueText(QObject* parent) : QObject(parent) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* cb = qobject_cast<QComboBox*>(obj);
    if (!cb || ev->type() != QEvent::Paint || cb->isEditable()) return false;
    // Weer een gewone keuzelijst gemaakt (verbindingseditor: label erboven).
    if (!cb->property("ocpnios_formvalue").toBool()) return false;
    QPainter p(cb);
    QStyleOptionComboBox opt;
    opt.initFrom(cb);
    opt.editable = false;
    opt.frame = true;
    opt.subControls = QStyle::SC_All;
    cb->style()->drawComplexControl(QStyle::CC_ComboBox, &opt, &p, cb);
    QRect tr = cb->style()->subControlRect(QStyle::CC_ComboBox, &opt,
                                           QStyle::SC_ComboBoxEditField, cb);
    tr.adjust(0, 0, -4, 0);
    const QIcon icon = cb->itemIcon(cb->currentIndex());
    const QSize is = cb->iconSize();
    const int iconW = icon.isNull() ? 0 : is.width() + 8;
    const QFontMetrics fm(cb->font());
    const QString text = fm.elidedText(cb->currentText(), Qt::ElideRight,
                                       std::max(0, tr.width() - iconW));
    const int tw = fm.horizontalAdvance(text);
    QRect textR(tr.right() - tw + 1, tr.top(), tw, tr.height());
    if (iconW) {
      const QRect ir(textR.left() - iconW, tr.top() + (tr.height() - is.height()) / 2,
                     is.width(), is.height());
      icon.paint(&p, ir);
    }
    p.setFont(cb->font());
    p.setPen(cb->palette().color(cb->isEnabled() ? QPalette::Active : QPalette::Disabled,
                                 QPalette::Text));
    p.drawText(textR, Qt::AlignVCenter | Qt::AlignRight, text);
    return true;
  }
};

void MarkFormValue(QWidget* q) {
  auto* cb = qobject_cast<QComboBox*>(q);
  if (!cb) return;
  if (!cb->property("ocpnios_formvalue").toBool()) {
    cb->setProperty("ocpnios_formvalue", true);
    // The style sheet selects on this property; Qt applies it only on a new polish (a
    // choice marked after it was styled kept its box: Units on an iPad, build 13).
    cb->style()->unpolish(cb);
    cb->style()->polish(cb);
    cb->update();
  }
  if (cb->property("ocpnios_formtext").toBool()) return;
  cb->setProperty("ocpnios_formtext", true);
  cb->installEventFilter(new FormValueText(cb));
  // Vult de kolom (de tekst staat toch rechts): zo staan alle pijltjes onder elkaar.
  // Elke lijst had zijn eigen breedte en Qt kortte sommige in zonder dat wx het wist; de
  // pijltjes sprongen heen en weer (Eenheden, 11 nov 2026).
  if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(cb)) {
    // At least as wide as its longest choice plus the arrows ("Sa..." for Saildocs
    // where the grid around it did not grow, GRIB > Request > E-mail on iPad).
    int longest = 0;
    const QFontMetrics fm(cb->font());
    for (int i = 0; i < cb->count(); i++)
      longest = std::max(longest, fm.horizontalAdvance(cb->itemText(i)));
    w->SetMinSize(wxSize(std::max(80, std::min(longest + 40, 260)), w->GetMinSize().y));
    w->SetMaxSize(wxSize(-1, -1));
    cb->setMinimumWidth(0);
    cb->setMaximumWidth(QWIDGETSIZE_MAX);
    if (wxSizer* cs = w->GetContainingSizer()) {
      if (wxSizerItem* si = cs->GetItem(w))
        si->SetFlag((si->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
      // In a grid the value's column takes the free width; otherwise it kept the 80 pt
      // and the value was cut ("Sa..." for Saildocs, GRIB > Request > E-mail).
      if (auto* fg = dynamic_cast<wxFlexGridSizer*>(cs)) {
        const int cols = std::max(1, fg->GetEffectiveColsCount());
        int ix = 0;
        for (wxSizerItem* it : cs->GetChildren()) {
          if (it->GetWindow() == w) break;
          ix++;
        }
        const int col = ix % cols;
        bool any = false;
        for (int c = 0; c < cols; c++) any |= fg->IsColGrowable(c);
        if (!any) fg->AddGrowableCol(col);
        // And the grid itself over the width of its card, through the one-column grids
        // around it (fgSizer33 in fgSizer9 there).
        wxSizer* inner = cs;
        wxWindow* top = w->GetParent();
        for (int level = 0; level < 3 && inner && top; level++) {
          wxSizer* found = nullptr;
          ForEachSizer(top, [&](wxSizer* outer) {
            if (found) return;
            for (wxSizerItem* o : outer->GetChildren())
              if (o->IsSizer() && o->GetSizer() == inner) {
                o->SetFlag(o->GetFlag() | wxEXPAND);
                found = outer;
                if (auto* ofg = dynamic_cast<wxFlexGridSizer*>(outer)) {
                  if (ofg->GetEffectiveColsCount() == 1) {
                    if (!ofg->IsColGrowable(0)) ofg->AddGrowableCol(0);
                  } else {
                    found = nullptr;  // a real table: leave it
                  }
                }
                break;
              }
          });
          inner = found;
        }
      }
    }
  }
  cb->update();
}

// Rechterrand voor een waarde in een regel binnen sizer `parent` (item `holder` is de
// regel of het raster): de rechterkant van de waarde gelijk aan die van de schakelaars
// in dezelfde groep. Een schakelaarregel tekent de schakelaar 6 pt binnen zijn rand
// (RowSwitch).
int ValueRightBorder(wxSizer* parent, wxSizerItem* holder) {
  int ref = -1;
  for (wxSizerItem* c : parent->GetChildren())
    if (c != holder && c->IsWindow() && dynamic_cast<wxCheckBox*>(c->GetWindow()) &&
        (c->GetFlag() & wxRIGHT)) {
      ref = c->GetBorder();
      break;
    }
  const int own = (holder->GetFlag() & wxRIGHT) ? holder->GetBorder() : 0;
  if (ref < 0) ref = own;
  return std::max(0, 6 + ref - own);
}

// Schakelaars direct in een verticale groep: over de volle breedte, als regel.
void MakeSwitchRows(wxSizer* sz, std::vector<wxWindow*>& rows) {
  auto* bs = dynamic_cast<wxBoxSizer*>(sz);
  auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
  // Een raster met één kolom (op de iPhone smal gemaakt, Routes/markeringspunten) telt
  // ook als regels onder elkaar.
  const bool column = (bs && bs->GetOrientation() == wxVERTICAL) ||
                      (fg && fg->GetEffectiveColsCount() == 1);
  if (!column) return;
  std::vector<wxSizerItem*> items(sz->GetChildren().begin(), sz->GetChildren().end());
  for (wxSizerItem* it : items) {
    if (it->IsSizer()) {
      // Regel "label  [veld]" (Kruissnelheid): over de volle breedte, het veld rechts.
      auto* hs = dynamic_cast<wxBoxSizer*>(it->GetSizer());
      if (hs && hs->GetOrientation() == wxHORIZONTAL && !dynamic_cast<wxStaticBoxSizer*>(hs)) {
        std::vector<wxWindow*> wins;
        bool stretch = false;
        for (wxSizerItem* c : hs->GetChildren()) {
          if (c->IsWindow() && c->IsShown()) wins.push_back(c->GetWindow());
          else if (c->IsSizer()) wins.push_back(nullptr);
          if (c->GetProportion() > 0) stretch = true;
        }
        if (wins.size() == 2 && wins[0] && wins[1] &&
            dynamic_cast<wxStaticText*>(wins[0]) && !dynamic_cast<wxStaticText*>(wins[1]) &&
            !wins[0]->GetHandle()->property("ocpnios_rowlabel").toBool()) {
          wins[0]->GetHandle()->setProperty("ocpnios_rowlabel", true);
          it->SetFlag((it->GetFlag() | wxEXPAND) &
                      ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
          // Regel zo hoog als een schakelaarregel (44 pt) en het label zo hoog als het
          // veld: het lijntje erboven liep door het veld (Kruissnelheid, 11 nov 2026).
          // Het veld rechts gelijk met de schakelaars erboven.
          wins[0]->SetMinSize(wxSize(wins[0]->GetMinSize().x,
                                     std::max({44, wins[1]->GetBestSize().y,
                                               wins[0]->GetBestSize().y})));
          if (auto* ql = qobject_cast<QLabel*>(wins[0]->GetHandle()))
            ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
          for (wxSizerItem* c : hs->GetChildren())
            if (c->IsWindow() && c->GetWindow() == wins[1]) {
              c->SetFlag((c->GetFlag() | wxRIGHT | wxALIGN_CENTER_VERTICAL) &
                         ~(wxLEFT | wxTOP | wxBOTTOM));
              c->SetBorder(ValueRightBorder(sz, it));
            } else if (c->IsWindow() && c->GetWindow() == wins[0]) {
              c->SetFlag(c->GetFlag() | wxALIGN_CENTER_VERTICAL);
            }
          if (wins[1]->GetHandle()) MarkFormValue(wins[1]->GetHandle());
          if (!stretch) hs->Insert(1, 0, 0, 1);
          rows.push_back(wins[0]);
          continue;
        }
      }
      MakeSwitchRows(it->GetSizer(), rows);
      // Blok met schakelaarregels dat zonder wxEXPAND in de kolom staat (Uitgebreid:
      // OpenGL-blok met vlag 0): de regels krimpen dan tot hun minimum en de tekst valt
      // weg ("Hardwarevers", iPhone 11 nov 2026). Het blok over de volle breedte.
      auto* vs = dynamic_cast<wxBoxSizer*>(it->GetSizer());
      if (vs && vs->GetOrientation() == wxVERTICAL && !(it->GetFlag() & wxEXPAND))
        for (wxSizerItem* c : vs->GetChildren())
          if (c->IsWindow() && c->GetWindow()->GetHandle() &&
              c->GetWindow()->GetHandle()->property("ocpnios_row").toBool()) {
            it->SetFlag((it->GetFlag() | wxEXPAND) &
                        ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
            break;
          }
      // Zelfde voor een raster met één kolom (GRIB › Voorkeuren: schakelaars in een
      // wxFlexGridSizer(0, 1)): zonder meegroeiende kolom bleef die op het minimum van
      // de regels (120 pt) en brak de tekst per woord af ("Gebru/hoge/grafisc", iPad
      // 11 nov 2026). Kolom laten groeien en het raster over de volle breedte.
      auto* cg = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
      if (cg && cg->GetEffectiveColsCount() == 1)
        for (wxSizerItem* c : cg->GetChildren())
          if (c->IsWindow() && c->GetWindow()->GetHandle() &&
              c->GetWindow()->GetHandle()->property("ocpnios_row").toBool()) {
            if (!cg->IsColGrowable(0)) cg->AddGrowableCol(0);
            it->SetFlag((it->GetFlag() | wxEXPAND) &
                        ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
            break;
          }
      continue;
    }
    auto* cb = it->IsWindow() ? dynamic_cast<wxCheckBox*>(it->GetWindow()) : nullptr;
    QWidget* q = cb ? cb->GetHandle() : nullptr;
    if (!q || q->property("ocpnios_row").toBool()) continue;
    q->setProperty("ocpnios_row", true);
    // Vaste maximale breedte (Raymarine: 680) laat de regel niet over de volle breedte
    // lopen; de schakelaar stond dan halverwege.
    if (cb->GetMaxSize().x > 0) cb->SetMaxSize(wxSize(-1, cb->GetMaxSize().y));
    q->setMaximumWidth(QWIDGETSIZE_MAX);
    // Vaste regelhoogte zoals iOS (44 pt): in de nachtstand werden de regels na het
    // wisselen van stylesheet lager dan overdag (Instellingen, 5.14.2, 10 nov 2026).
    cb->SetMinSize(wxSize(cb->GetMinSize().x, std::max(cb->GetMinSize().y, 44)));
    q->installEventFilter(new RowSwitch(q));
    q->style()->unpolish(q);
    q->style()->polish(q);
    it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
    rows.push_back(cb);
  }
}

}  // namespace

// For other iOS files (dashboard_prefs_ios.cpp): a choice as a form value (grey, on the
// right, no frame), as the form rows here make it.
void ocpnios_MarkFormValueQt(QWidget* q) { MarkFormValue(q); }

// A single switch row straight on a sheet (Weather Routing settings: "Use Local Time"
// under the column list), or a table of values (ocpnios_ValueTableCards): a card of its
// own behind it. The card goes on the widget the
// row is in at the time, and again when the sheet moves its rows into a scroll area.
namespace {
void AddLooseCard(wxSizerItem* it, wxWindow* w) {
  QWidget* q = w ? w->GetHandle() : nullptr;
  QWidget* target = q ? q->parentWidget() : nullptr;
  if (!target) return;
  auto* painter =
      static_cast<CardPainter*>(target->property("ocpnios_cards").value<QObject*>());
  if (!painter) {
    painter = new CardPainter(target);
    target->installEventFilter(painter);
    target->setProperty("ocpnios_cards", QVariant::fromValue<QObject*>(painter));
  }
  for (const auto& c : painter->cards)
    if (c.item == it) return;
  CardPainter::Card card{it, nullptr, w, {}};
  card.tight = true;
  painter->cards.push_back(card);
  target->update();
}

class LooseCardFollow : public QObject {
 public:
  LooseCardFollow(QWidget* q, wxSizerItem* it, wxWindow* w) : QObject(q), m_it(it), m_w(w) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::ParentChange) AddLooseCard(m_it, m_w);
    return false;
  }

 private:
  wxSizerItem* m_it;
  wxWindow* m_w;
};
}  // namespace

void ocpnios_LooseSwitchCard(wxSizerItem* it, wxWindow* w) {
  QWidget* q = w ? w->GetHandle() : nullptr;
  if (!q) return;
  if (!q->property("ocpnios_loosecard").toBool()) {
    q->setProperty("ocpnios_loosecard", true);
    q->installEventFilter(new LooseCardFollow(q, it, w));
  }
  AddLooseCard(it, w);
}

// Whether a window is already on a card painted here (a group under a heading, a form,
// a page card), by the sizers of those cards.
bool ocpnios_OnCard(wxWindow* w) {
  QWidget* q = w ? w->GetHandle() : nullptr;
  for (QWidget* t = q ? q->parentWidget() : nullptr; t; t = t->parentWidget()) {
    auto* painter = static_cast<CardPainter*>(t->property("ocpnios_cards").value<QObject*>());
    if (!painter) continue;
    std::function<bool(wxSizer*)> holds = [&](wxSizer* sz) {
      for (wxSizerItem* c : sz->GetChildren()) {
        if (c->IsWindow() && c->GetWindow() == w) return true;
        if (c->IsSizer() && holds(c->GetSizer())) return true;
      }
      return false;
    };
    for (const auto& c : painter->cards) {
      if (c.tight && c.any == w) return false;  // its own card (this rule) counts not
      wxSizer* sz = c.item && c.item->IsSizer() ? c.item->GetSizer() : c.sizer;
      if (sz && holds(sz)) return true;
      if (c.item && c.item->IsWindow() && c.item->GetWindow() == w) return true;
    }
  }
  return false;
}

// Voor plugincode: een keuzelijst als waarde in een formulierregel (grijze tekst rechts,
// geen kader), zoals fit_width dat zelf doet bij "label | keuze" (GRIB Verwachtingsduur:
// op de iPad anders een breed wit vak, 13 nov 2026).
void ocpnios_MarkFormValue(wxWindow* w) {
  if (w && w->GetHandle()) MarkFormValue(w->GetHandle());
}

void ocpnios_GroupBoxCards(wxWindow* root);
void ocpnios_FitRowHeights(wxWindow* root);
void ocpnios_Segments(wxWindow* root);
void ocpnios_FixControls(wxWindow* root);
void ocpnios_WatchdogAlarmForm(wxWindow* root);  // watchdog_ios.cpp
int ocpnios_OwnCols(wxFlexGridSizer* g) {
  const auto it = g_origLayout.find(g);
  return it != g_origLayout.end() && it->second > 0 ? it->second : g->GetCols();
}
void ocpnios_DashboardPrefsForm(wxWindow* root);   // dashboard_prefs_ios.cpp
void ocpnios_PlainPageCard(wxWindow* root);
void ocpnios_FormGrids(wxWindow* root);

// Rasters "schakelaar | waarde" (AIS-objecten: "Geen CPA-waarschuwingen als ... |
// [20.0]", "Gebruik WPL ... | [keuzelijst]", "Speel geluid ... | [Test]"). Naast elkaar
// werd de tekst per woord afgebroken of overschreven door de waarde ernaast (Xander,
// 24 nov 2026). Zoals iOS: de schakelaar als regel over de volle breedte (tekst links,
// schakelaar rechts), de waarde op een eigen regel eronder rechts; een knop als eigen
// blauwe actieregel. Alleen plaatsen veranderen, de onderdelen blijven die van OpenCPN.
static std::set<wxSizer*> g_checkValueGrids;
void ocpnios_CheckValueGrids(wxWindow* root) {
  std::vector<wxFlexGridSizer*> grids;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || g_checkValueGrids.count(sz) || fg->GetCols() != 2) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    if (v.size() < 2 || v.size() % 2) return;
    bool any = false;
    for (size_t i = 0; i + 1 < v.size(); i += 2) {
      wxWindow* l = v[i]->GetWindow();
      wxWindow* r = v[i + 1]->GetWindow();
      if (!l || !r) return;
      const bool check = dynamic_cast<wxCheckBox*>(l) != nullptr;
      const bool empty = dynamic_cast<wxStaticText*>(r) && r->GetLabel().Strip(wxString::both).empty();
      const bool value = dynamic_cast<wxTextCtrl*>(r) || dynamic_cast<wxChoice*>(r) ||
                         dynamic_cast<wxSpinCtrl*>(r) || dynamic_cast<wxButton*>(r);
      const bool emptyL = dynamic_cast<wxStaticText*>(l) && l->GetLabel().Strip(wxString::both).empty();
      if (check && (value || empty)) {
        if (value) any = true;
      } else if (!(emptyL && empty)) {
        return;  // another kind of row: not this pattern
      }
    }
    if (any) grids.push_back(fg);
  });
  for (wxFlexGridSizer* fg : grids) {
    g_checkValueGrids.insert(fg);
    std::vector<wxWindow*> wins;
    for (wxSizerItem* it : fg->GetChildren()) wins.push_back(it->GetWindow());
    for (wxWindow* w : wins) fg->Detach(w);
    fg->Clear(false);
    if (fg->IsColGrowable(1)) fg->RemoveGrowableCol(1);
    fg->SetCols(1);
    if (!fg->IsColGrowable(0)) fg->AddGrowableCol(0);
    for (size_t i = 0; i + 1 < wins.size(); i += 2) {
      wxWindow* l = wins[i];
      wxWindow* r = wins[i + 1];
      const bool emptyR = dynamic_cast<wxStaticText*>(r) && r->GetLabel().Strip(wxString::both).empty();
      if (!dynamic_cast<wxCheckBox*>(l)) {  // empty filler row
        l->Hide();
        r->Hide();
        continue;
      }
      fg->Add(l, 0, wxEXPAND | wxALL, 4);
      if (emptyR) {
        r->Hide();
      } else if (auto* b = dynamic_cast<wxButton*>(r)) {
        // An action of its own: a row over the full width, in the label colour.
        b->SetMinSize(wxSize(-1, 44));
        b->SetMaxSize(wxSize(-1, -1));
        if (QWidget* q = b->GetHandle()) {
          q->setProperty("ocpnios_checkvaluebtn", true);
          q->setStyleSheet(CheckValueButtonStyle());
        }
        fg->Add(b, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
      } else if (dynamic_cast<wxChoice*>(r)) {
        // A choice under its switch over the full width ("APRS positierappc...").
        r->SetMinSize(wxSize(-1, r->GetMinSize().y));
        r->SetMaxSize(wxSize(-1, -1));
        fg->Add(r, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
      } else {
        // The value under its switch, on the right, as a form value.
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        row->AddStretchSpacer(1);
        r->SetMaxSize(wxSize(-1, -1));
        row->Add(r, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        fg->Add(row, 0, wxEXPAND | wxBOTTOM, 6);
      }
    }
  }
}

// Grids of radio buttons side by side (MMSI edit window: "Default tracking | Always
// track | Never track | Persistent", three columns): wider than a phone, the labels were
// wrapped and ran over the next radio button (Xander, 24 Nov 2026). When the row does
// not fit, one item per row.
static void RadioGrids(wxWindow* root) {
  const int room = root->GetClientSize().x;
  if (room < 100) return;
  bool changed = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* gs = dynamic_cast<wxGridSizer*>(sz);
    if (!gs || dynamic_cast<wxFlexGridSizer*>(sz) || gs->GetCols() < 2) return;
    int radios = 0, width = 0, cols = gs->GetCols(), i = 0, rowW = 0;
    for (wxSizerItem* it : sz->GetChildren()) {
      wxWindow* w = it->IsWindow() ? it->GetWindow() : nullptr;
      if (!w) return;
      if (dynamic_cast<wxRadioButton*>(w)) radios++;
      else if (!dynamic_cast<wxCheckBox*>(w)) return;
      rowW += w->GetBestSize().x + 2 * it->GetBorder();
      if (++i % cols == 0) {
        width = std::max(width, rowW);
        rowW = 0;
      }
    }
    width = std::max(width, rowW);
    if (radios < 2 || width <= room - 40) return;
    gs->SetCols(1);
    gs->SetRows(0);
    for (wxSizerItem* it : sz->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
    changed = true;
  });
  if (changed) root->Layout();
}

// A page is about to be rebuilt (Options > Toolbar, toolbar_ios.cpp): forget the cards
// and grids this file noted for it. The card painter kept pointers to the old windows and
// sizers, and painting the rebuilt page crashed (CardPainter::Watch, simulator 26 Nov
// 2026).
// Part of a page made again (Settings > Screen: the card of toolbar buttons): forget
// what points into that part only; the rest of the page keeps its layout.
void ocpnios_ForgetSizer(wxWindow* host, wxSizer* root) {
  if (!host || !root) return;
  std::set<wxSizer*> sizers;
  std::set<wxSizerItem*> items;
  std::set<wxWindow*> windows;
  std::function<void(wxSizer*)> collect = [&](wxSizer* sz) {
    sizers.insert(sz);
    for (wxSizerItem* it : sz->GetChildren()) {
      items.insert(it);
      if (it->GetWindow()) windows.insert(it->GetWindow());
      if (it->GetSizer()) collect(it->GetSizer());
    }
  };
  collect(root);
  for (wxSizer* sz : sizers) g_sectionGrids.erase(sz);
  if (QWidget* q = host->GetHandle()) {
    QList<QWidget*> all = q->findChildren<QWidget*>();
    all.prepend(q);
    for (QWidget* t : all) {
      auto* painter = static_cast<CardPainter*>(t->property("ocpnios_cards").value<QObject*>());
      if (!painter) continue;
      auto& cards = painter->cards;
      cards.erase(std::remove_if(cards.begin(), cards.end(),
                                 [&](const CardPainter::Card& c) {
                                   return items.count(c.item) || sizers.count(c.sizer) ||
                                          windows.count(c.any);
                                 }),
                  cards.end());
    }
  }
}

void ocpnios_ForgetPage(wxWindow* root) {
  if (!root) return;
  ForEachSizer(root, [](wxSizer* sz) { g_sectionGrids.erase(sz); });
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    if (QWidget* q = w->GetHandle()) {
      QList<QWidget*> all = q->findChildren<QWidget*>();
      all.prepend(q);
      for (QWidget* t : all) {
        QObject* painter = t->property("ocpnios_cards").value<QObject*>();
        if (!painter) continue;
        t->removeEventFilter(painter);
        t->setProperty("ocpnios_cards", QVariant());
        delete painter;
      }
    }
  };
  walk(root);
}

// OpenCPN's FormGrid (libs/gui/form_grid.cpp) is one column on iOS: each label above its
// field, the switch "Show waypoint name" on a line of its own under its label (review
// point 7, Markeringspunt-eigenschappen). As in the iOS Settings app: two columns, the
// label on the left, the field, choice or switch on the right of the same row.
static std::set<wxSizer*> g_formRows;
static void FormGridRows(wxWindow* root) {
  std::vector<FormGrid*> grids;
  ForEachSizer(root, [&](wxSizer* sz) {
    if (auto* fg = dynamic_cast<FormGrid*>(sz))
      if (fg->GetCols() == 1 && !g_formRows.count(fg)) grids.push_back(fg);
  });
  for (FormGrid* fg : grids) {
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    if (v.size() < 2 || v.size() % 2) continue;
    bool pairs = true;
    for (size_t i = 0; i < v.size(); i += 2)
      if (!v[i]->IsWindow() || !dynamic_cast<wxStaticText*>(v[i]->GetWindow())) pairs = false;
    if (!pairs) continue;
    g_formRows.insert(fg);
    if (fg->IsColGrowable(0)) fg->RemoveGrowableCol(0);
    fg->SetCols(2);
    fg->AddGrowableCol(1, 1);
    fg->SetVGap(std::max(fg->GetVGap(), 10));
    fg->SetHGap(16);
    for (size_t i = 0; i < v.size(); i += 2) {
      v[i]->SetFlag(wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
      if (auto* ql = qobject_cast<QLabel*>(v[i]->GetWindow()->GetHandle()))
        ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      wxWindow* w = v[i + 1]->IsWindow() ? v[i + 1]->GetWindow() : nullptr;
      if (dynamic_cast<wxCheckBox*>(w)) {
        v[i + 1]->SetFlag(wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
      } else if ((dynamic_cast<wxChoice*>(w) || dynamic_cast<wxComboBox*>(w)) && w->GetHandle()) {
        // As in Options: the value on the right with a chevron, no box.
        v[i + 1]->SetFlag(wxEXPAND | wxALIGN_CENTER_VERTICAL);
        w->GetHandle()->setProperty("ocpnios_formlabel", v[i]->GetWindow()->GetBestSize().x);
        MarkFormValue(w->GetHandle());
        w->GetHandle()->style()->unpolish(w->GetHandle());
        w->GetHandle()->style()->polish(w->GetHandle());
      } else {
        v[i + 1]->SetFlag(wxEXPAND | wxALIGN_CENTER_VERTICAL);
        // The field takes the room the label leaves: no width of its own (a text field
        // asked ~200 pt and the page became wider than the screen).
        if (w) {
          auto narrow = [](wxWindow* k) {
            k->SetMinSize(wxSize(80, k->GetMinSize().y));
            k->SetMaxSize(wxSize(-1, k->GetMaxSize().y));
            k->InvalidateBestSize();
          };
          narrow(w);
          // A TextField is a panel with the text field in it (libs/gui/field_text.cpp);
          // not the inside of a composite control (icon choice).
          if (dynamic_cast<wxPanel*>(w) && !dynamic_cast<wxControl*>(w))
            for (wxWindow* c : w->GetChildren())
              if (dynamic_cast<wxTextCtrl*>(c)) narrow(c);
        }
      }
    }
    // The label column no wider than the row needs, the field gets the rest.
    if (wxWindow* holder = fg->GetContainingWindow()) {
      holder->SetMinSize(wxSize(-1, -1));
      holder->InvalidateBestSize();
      holder->Layout();
    }
  }
  if (!grids.empty()) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) {
      sw->FitInside();
      int vx, vy;
      sw->GetViewStart(&vx, &vy);
      if (vx) sw->Scroll(0, vy);
    }
  }
}

// A "..." button that opens more text (description of a mark): on iOS a quiet chevron,
// not a large blue filled button (review point 7).
static void MoreButtons(wxWindow* root) {
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      auto* b = dynamic_cast<wxButton*>(c);
      QWidget* q = b ? b->GetHandle() : nullptr;
      const wxString l = b ? b->GetLabel().Strip(wxString::both) : wxString();
      if (q && (l == "..." || l == wxString::FromUTF8("\u2026")) &&
          !q->property("ocpnios_morebtn").toBool()) {
        q->setProperty("ocpnios_morebtn", true);
        b->SetLabel(wxString::FromUTF8("\u203a"));
        q->setStyleSheet("QPushButton { border: none; background: transparent; color: #8e8e93;"
                         " font-size: 24px; padding: 0px; }");
        b->SetMinSize(wxSize(28, -1));
      }
      visit(c);
    }
  };
  visit(root);
}

// Labels without a trailing colon, as in iOS forms ("Type scheepspictogram:", review
// point 7). Not after a digit ("kleiner dan 1:" is followed by its value).
static void LabelColons(wxWindow* root) {
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      // Also a switch text ("... Filter period:", the value on the next row).
      wxControl* st = dynamic_cast<wxStaticText*>(c);
      if (!st) st = dynamic_cast<wxCheckBox*>(c);
      if (st) {
        wxString l = st->GetLabel();
        wxString t = l;
        t.Trim(true);
        if (t.length() > 2 && t.EndsWith(":") && !wxIsdigit(t[t.length() - 2])) {
          t.RemoveLast();
          t.Trim(true);
          st->SetLabel(t);
          st->InvalidateBestSize();
        }
      }
      visit(c);
    }
  };
  visit(root);
}

// Radio buttons one below the other ("Upload format": Generic NMEA 0183 / Garmin /
// Furuno) as an iOS list of choices: the text left and a blue check mark on the right
// of the chosen row, no round buttons (review point 12; the HIG only knows radio buttons
// on macOS). The whole row is the tap area. Painted here; the button keeps its handlers.
class RowCheck : public QObject {
 public:
  explicit RowCheck(QObject* parent) : QObject(parent) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* rb = qobject_cast<QRadioButton*>(obj);
    if (!rb) return false;
    switch (ev->type()) {
      case QEvent::Paint: {
        QPainter p(rb);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor fg = rb->palette().color(
            rb->isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
        p.setFont(rb->font());
        p.setPen(fg);
        QString text = rb->text();
        text.replace('\n', ' ');
        p.drawText(QRect(0, 0, rb->width() - 34, rb->height()),
                   Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap | Qt::TextHideMnemonic,
                   text);
        if (rb->isChecked()) {
          // A check mark as in the Settings app: two strokes in the accent colour.
          QPen pen(rb->isEnabled() ? QColor(QString(ocpnios_Accent())) : fg);
          pen.setWidthF(2.2);
          pen.setCapStyle(Qt::RoundCap);
          pen.setJoinStyle(Qt::RoundJoin);
          p.setPen(pen);
          const qreal x = rb->width() - 22, y = rb->height() / 2.0;
          QPainterPath path;
          path.moveTo(x - 6, y);
          path.lineTo(x - 1.5, y + 4.5);
          path.lineTo(x + 7, y - 5);
          p.drawPath(path);
        }
        return true;
      }
      case QEvent::Resize: {
        // As high as the text needs at this width: a choice of three lines in a row of
        // two was cut off at the top and bottom (GRIB > Settings > GUI, iPhone; tester
        // in #5538: "panels in the grib plugin seem to be cut off").
        QString text = rb->text();
        text.replace('\n', ' ');
        const int w = rb->width() - 34;
        if (w < 60) return false;
        const int need = QFontMetrics(rb->font())
                             .boundingRect(QRect(0, 0, w, 10000),
                                           Qt::TextWordWrap | Qt::TextHideMnemonic, text)
                             .height() + 16;
        const int want = std::max(44, need);
        wxWindow* ww = wxWindow::QtRetrieveWindowPointer(rb);
        if (!ww || ww->GetMinSize().y == want) return false;
        ww->SetMinSize(wxSize(ww->GetMinSize().x, want));
        wxWeakRef<wxWindow> parent(ww->GetParent());
        QTimer::singleShot(0, qApp, [parent]() {
          for (wxWindow* p = parent.get(); p; p = p->GetParent()) {
            p->InvalidateBestSize();
            p->Layout();
            if (auto* sw = dynamic_cast<wxScrolledWindow*>(p)) {
              sw->FitInside();
              break;
            }
            if (p->IsTopLevel()) break;
          }
        });
        return false;
      }
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonDblClick:
        if (rb->isEnabled()) rb->setDown(true);
        return true;
      case QEvent::MouseButtonRelease: {
        const bool was = rb->isDown();
        rb->setDown(false);
        auto* me = static_cast<QMouseEvent*>(ev);
        if (was && rb->isEnabled() && rb->rect().contains(me->position().toPoint()) &&
            !rb->isChecked())
          rb->click();
        return true;
      }
      default:
        return false;
    }
  }
};

wxBitmap ocpnios_PluginSymbol(const char* symbol, int pointSize);  // below

// A switch with an info button before it (Connections: "(i)  Always send RMB and RMC"):
// on iOS the text first, the (i) right after it and the switch at the right edge, as
// one row. The button keeps its handler (it opens the explanation).
static void InfoRows(wxWindow* root) {
  bool changed = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* hs = dynamic_cast<wxBoxSizer*>(sz);
    if (!hs || hs->GetOrientation() != wxHORIZONTAL || dynamic_cast<wxStaticBoxSizer*>(sz))
      return;
    wxButton* info = nullptr;
    wxCheckBox* cb = nullptr;
    int windows = 0;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsWindow()) continue;
      windows++;
      if (auto* b = dynamic_cast<wxButton*>(it->GetWindow()))
        if (b->GetLabel().empty() && b->GetBitmap().IsOk()) info = b;
      if (auto* c = dynamic_cast<wxCheckBox*>(it->GetWindow())) cb = c;
    }
    if (!info || !cb || windows != 2 || cb->GetLabel().empty()) return;
    QWidget* qb = info->GetHandle();
    if (!qb || qb->property("ocpnios_inforow").toBool()) return;
    qb->setProperty("ocpnios_inforow", true);
    wxWindow* parent = cb->GetParent();
    // Wrapped here to the room beside the (i) and the switch: the other wrap code leaves
    // it alone (nowrap below), and on one line with large text the row was wider than
    // the screen and got stacked (text, (i), switch below each other, iPhone 27 Nov 2026).
    wxString text = cb->GetLabel();
    // Not wider than the sheet: a page that is not fitted yet can be wider than the
    // screen (489 pt on a 402 pt iPhone), and at normal text size the label then stayed
    // on one line and the row was stacked.
    int width = root->GetClientSize().x;
    if (wxWindow* tlw = wxGetTopLevelParent(root)) {
      const int sheet = tlw->GetClientSize().x;
      if (sheet > 200 && (width < 200 || sheet < width)) width = sheet;
    }
    const int room = width - 2 * (kCardSide + 16) - 32 - 4 - 60 - 8;
    const wxString plain = text;
    if (room > 100) text = WrapWords(cb, text, room);
    auto* label = new wxStaticText(parent, wxID_ANY, text);
    label->SetName("ocpnios:" + plain);  // its text before wrapping (ocpnios_OrigLabel)
    label->SetMinSize(wxSize(-1, 44));
    if (auto* ql = qobject_cast<QLabel*>(label->GetHandle())) {
      ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      ql->setProperty("ocpnios_nowrap", true);  // it has the row (options_ios.cpp)
    }
    cb->SetLabel("");
    // The switch (46 pt) 6 pt from the right edge, as RowSwitch draws the others.
    cb->SetMinSize(wxSize(52, 44));
    info->SetBitmap(ocpnios_PluginSymbol("info.circle", 20));
    qb->setStyleSheet("QPushButton { border: none; background: transparent; padding: 0px; }");
    qb->setProperty("ocpnios_tinticon", true);  // ocpnios_RetintIconButtons, after a switch
    info->SetMinSize(wxSize(32, 32));
    while (hs->GetItemCount() > 0) hs->Detach(0);
    hs->Add(label, 1, wxALIGN_CENTER_VERTICAL);
    hs->Add(info, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 4);
    hs->Add(cb, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
    // As high as its lines (a wrapped label was cut off at 44 pt), and the panels
    // around it measure again (the card kept its old height).
    if (QWidget* lq = label->GetHandle()) {
      const QFontMetrics fm(lq->font());
      const int lines = static_cast<int>(text.Freq('\n')) + 1;
      label->SetMinSize(wxSize(-1, std::max(44, lines * fm.lineSpacing() + 12)));
    }
    for (wxWindow* p = parent; p && p != root; p = p->GetParent()) {
      p->InvalidateBestSize();
      if (p->GetMinSize().y > 0) p->SetMinSize(wxSize(p->GetMinSize().x, -1));
    }
    changed = true;
  });
  if (changed) root->Layout();
}

// A one-line text field set to a fixed small size by its dialog (Connections: Talker
// ID, 4 x 3 characters): lower than the text and the finger. At least as high as the
// other fields and wide enough for a short value.
static void SmallFields(wxWindow* root) {
  bool changed = false;
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      auto* tc = dynamic_cast<wxTextCtrl*>(c);
      if (tc && !tc->IsMultiLine() && tc->GetMinSize().y > 0 && tc->GetMinSize().y < 30) {
        tc->SetMinSize(wxSize(std::max(tc->GetMinSize().x, 64), 34));
        tc->SetSize(wxSize(std::max(tc->GetSize().x, 64), 34));
        if (QWidget* q = tc->GetHandle()) q->setMinimumHeight(34);
        tc->InvalidateBestSize();
        for (wxWindow* p = tc->GetParent(); p && p != root; p = p->GetParent()) {
          p->InvalidateBestSize();
          if (p->GetSizer()) {
            p->SetMinSize(wxSize(-1, -1));
            p->Layout();
          }
        }
        changed = true;
      }
      visit(c);
    }
  };
  visit(root);
  if (changed) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
}

// A horizontal row that does not fit and holds "label, field" pairs (Track properties:
// "From [ ] To [ ]"; "Show on chart  Colour [ ] Style [ ] Width [ ]") or a label with
// three or more choices ("Time shown as  UTC  Local  LMT  Global"): one below the
// other, each pair as a form row (label left, value right); the choices as a list
// with a check mark under their label (CheckRows).
static std::set<wxSizer*> g_pairRows;
static void PairRows(wxWindow* root) {
  const int room = root->GetClientSize().x - 40;
  if (room < 100) return;
  std::vector<wxBoxSizer*> rows;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* hs = dynamic_cast<wxBoxSizer*>(sz);
    if (hs && hs->GetOrientation() == wxHORIZONTAL && !g_pairRows.count(sz) &&
        !dynamic_cast<wxStaticBoxSizer*>(sz) && hs->GetItemCount() >= 4)
      rows.push_back(hs);
    if (auto* sb = dynamic_cast<wxStaticBoxSizer*>(sz))
      if (sb->GetOrientation() == wxHORIZONTAL && !g_pairRows.count(sz)) rows.push_back(sb);
  });
  bool changed = false;
  for (wxBoxSizer* hs : rows) {
    std::vector<wxWindow*> wins;
    int width = 0;
    bool other = false;
    for (wxSizerItem* it : hs->GetChildren()) {
      if (it->IsSpacer()) continue;
      if (!it->IsWindow()) { other = true; break; }
      if (!it->IsShown()) continue;
      wins.push_back(it->GetWindow());
      width += it->GetWindow()->GetBestSize().x + 2 * it->GetBorder();
    }
    if (other || wins.size() < 3 || width <= room) continue;
    // Which kind: a label followed only by radio buttons, or label/control pairs.
    size_t radios = 0;
    for (wxWindow* w : wins) if (dynamic_cast<wxRadioButton*>(w)) radios++;
    const bool choiceRow = dynamic_cast<wxStaticText*>(wins[0]) && radios + 1 == wins.size() &&
                           radios >= 3;
    bool pairs = true;
    size_t start = dynamic_cast<wxCheckBox*>(wins[0]) ? 1 : 0;
    if ((wins.size() - start) % 2) pairs = false;
    for (size_t i = start; pairs && i + 1 < wins.size(); i += 2)
      if (!dynamic_cast<wxStaticText*>(wins[i]) || dynamic_cast<wxStaticText*>(wins[i + 1]) ||
          dynamic_cast<wxRadioButton*>(wins[i + 1]))
        pairs = false;
    if (!choiceRow && !pairs) continue;
    g_pairRows.insert(hs);
    // Take everything out, then build the column.
    std::vector<wxWindow*> all;
    for (wxSizerItem* it : hs->GetChildren())
      if (it->IsWindow()) all.push_back(it->GetWindow());
    while (hs->GetItemCount() > 0) hs->Detach(0);
    hs->SetOrientation(wxVERTICAL);
    if (choiceRow) {
      for (wxWindow* w : all) {
        if (auto* st = dynamic_cast<wxStaticText*>(w)) {
          st->SetForegroundColour(wxColour(0x6d, 0x6d, 0x72));
          ocpnios_KeepColour(st->GetHandle(), QColor(0x6d, 0x6d, 0x72));  // past DimeControl
          hs->Add(st, 0, wxLEFT | wxTOP, 4);
        } else {
          hs->Add(w, 0, wxEXPAND);
        }
      }
    } else {
      size_t i = 0;
      if (start) hs->Add(all[i++], 0, wxEXPAND);  // the switch: a row of its own
      for (; i + 1 < all.size(); i += 2) {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        wxWindow* label = all[i];
        wxWindow* value = all[i + 1];
        label->SetMinSize(wxSize(-1, std::max(44, label->GetBestSize().y)));
        if (auto* ql = qobject_cast<QLabel*>(label->GetHandle()))
          ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        const bool field = dynamic_cast<wxTextCtrl*>(value) != nullptr;
        row->Add(label, field ? 0 : 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        value->SetMinSize(wxSize(std::min(value->GetMinSize().x, 120), value->GetMinSize().y));
        if (QWidget* q = value->GetHandle()) {
          q->setMinimumWidth(0);
          if (!field) MarkFormValue(q);
        }
        row->Add(value, field ? 1 : 0, wxALIGN_CENTER_VERTICAL | (field ? 0 : wxRIGHT), 6);
        hs->Add(row, 0, wxEXPAND);
      }
    }
    // The column over the full width of whatever holds it.
    ForEachSizer(root, [&](wxSizer* outer) {
      for (wxSizerItem* o : outer->GetChildren())
        if (o->IsSizer() && o->GetSizer() == hs)
          o->SetFlag((o->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
    });
    changed = true;
  }
  if (changed) root->Layout();
}

// Blocks "label above its value" side by side in a row (Route properties: Distance,
// Plan speed, Time enroute, Departure, Time zone, Colour, Style, Width in a wrap sizer):
// each block a form row, label left and value right, one row per line. A table that
// got almost no height under them (the route's waypoints) keeps room for a few rows.
static std::set<wxSizer*> g_labelBlocks;
static void LabelBlocks(wxWindow* root) {
  const int room = root->GetClientSize().x - 40;
  if (room < 100) return;
  bool changed = false;
  std::vector<wxBoxSizer*> rows;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (bs && bs->GetOrientation() == wxHORIZONTAL && !g_labelBlocks.count(sz) &&
        !dynamic_cast<wxStaticBoxSizer*>(sz))
      rows.push_back(bs);
  });
  for (wxBoxSizer* row : rows) {
    std::vector<wxSizerItem*> blocks;
    bool ok = true;
    for (wxSizerItem* it : row->GetChildren()) {
      if (it->IsSpacer()) continue;
      auto* vb = it->IsSizer() ? dynamic_cast<wxBoxSizer*>(it->GetSizer()) : nullptr;
      if (!vb || vb->GetOrientation() != wxVERTICAL || vb->GetItemCount() < 2) { ok = false; break; }
      wxSizerItem* first = vb->GetItem((size_t)0);
      if (!first->IsWindow() || !dynamic_cast<wxStaticText*>(first->GetWindow())) { ok = false; break; }
      blocks.push_back(it);
    }
    if (!ok || blocks.size() < 2) continue;
    g_labelBlocks.insert(row);
    for (wxSizerItem* it : blocks) {
      auto* vb = static_cast<wxBoxSizer*>(it->GetSizer());
      vb->SetOrientation(wxHORIZONTAL);
      wxSizerItem* label = vb->GetItem((size_t)0);
      label->SetProportion(1);
      label->SetFlag((label->GetFlag() | wxALIGN_CENTER_VERTICAL) & ~wxEXPAND);
      label->GetWindow()->SetMinSize(wxSize(-1, std::max(44, label->GetWindow()->GetBestSize().y)));
      if (auto* ql = qobject_cast<QLabel*>(label->GetWindow()->GetHandle()))
        ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      for (size_t k = 1; k < vb->GetItemCount(); k++) {
        wxSizerItem* v = vb->GetItem(k);
        v->SetFlag((v->GetFlag() | wxALIGN_CENTER_VERTICAL) & ~(wxEXPAND | wxTOP | wxBOTTOM));
        if (v->IsWindow() && v->GetWindow()->GetHandle())
          if (dynamic_cast<wxChoice*>(v->GetWindow())) MarkFormValue(v->GetWindow()->GetHandle());
      }
      // One block per line: as wide as the row.
      vb->SetMinSize(wxSize(room, -1));  // on a sizer item the sizer's own minimum counts
      it->SetFlag(it->GetFlag() | wxEXPAND);
    }
    changed = true;
  }
  std::function<void(wxWindow*)> tables = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (dynamic_cast<wxDataViewCtrl*>(c) && c->GetMinSize().y < 200) {
        c->SetMinSize(wxSize(c->GetMinSize().x, 220));
        changed = true;
      }
      tables(c);
    }
  };
  tables(root);
  if (changed) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
}

// A tree and an HTML explanation side by side (GRIB > Request > Local models): on a
// phone both were cut off ("OpenSkir...RF Light", "GRIB-we"; tester in #5538: "panels
// in the grib plugin seem to be cut off"). Narrower than both need: the tree on top,
// the explanation under it.
static void TreeBesideInfo(wxWindow* root) {
  if (root->GetClientSize().x >= 700) return;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* hs = dynamic_cast<wxBoxSizer*>(sz);
    if (!hs || hs->GetOrientation() != wxHORIZONTAL || dynamic_cast<wxStaticBoxSizer*>(sz))
      return;
    wxWindow *tree = nullptr, *info = nullptr;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsWindow()) continue;
      wxWindow* w = it->GetWindow();
      if (dynamic_cast<wxTreeCtrl*>(w)) tree = w;
      else if (w->GetClassInfo() && wxString(w->GetClassInfo()->GetClassName()) == "wxHtmlWindow")
        info = w;
    }
    if (!tree || !info) return;
    hs->SetOrientation(wxVERTICAL);
    tree->SetMinSize(wxSize(-1, 260));
    info->SetMinSize(wxSize(-1, 220));
  });
}

// A text page (wxHtmlWindow) that stretches over a column with controls below it (GRIB >
// Request > World: the ECMWF text, then length, model and Download): on a phone the text
// took the whole sheet and the controls never came into view (a swipe scrolled only the
// text). The text gets a fixed height there, as the tree's explanation above; the rest
// of the column fits below it.
// The book around such a page (GRIB > Request: World, Local models, E-mail, XyGrib) is
// as high as its highest page, so World ended in a long empty stretch under Download.
// On a phone the book takes the height of the page that is shown, as an iOS segmented
// view does, and the sheet scrolls only as far as there is something.
static void BookHeightOfPage(wxBookCtrlBase* book) {
  wxWindow* page = book->GetCurrentPage();
  if (!page) return;
  const int pageH = page->GetSizer() ? page->GetSizer()->GetMinSize().y : page->GetBestSize().y;
  const int tabs = std::max(0, book->GetSize().y - page->GetSize().y);
  const int want = pageH + tabs + 24;  // room above the home indicator
  if (book->GetMinSize().y == want) return;
  book->SetMinSize(wxSize(-1, want));
  wxWindow* top = wxGetTopLevelParent(book);
  if (!top) return;
  top->Layout();
  if (QWidget* q = top->GetHandle()) ocpnios_UpdateSheetScroll(q);
}
static void BookFollowsPage(wxWindow* inPage) {
  wxWindow* w = inPage;
  while (w && !dynamic_cast<wxBookCtrlBase*>(w->GetParent())) w = w->GetParent();
  auto* book = w ? dynamic_cast<wxBookCtrlBase*>(w->GetParent()) : nullptr;
  if (!book || !book->GetHandle()) return;
  if (!book->GetHandle()->property("ocpnios_bookheight").toBool()) {
    book->GetHandle()->setProperty("ocpnios_bookheight", true);
    book->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [book](wxBookCtrlEvent& e) {
      e.Skip();
      book->CallAfter([book] { BookHeightOfPage(book); });
    });
  }
  book->CallAfter([book] { BookHeightOfPage(book); });
}

static void HtmlAboveControls(wxWindow* root) {
  if (root->GetClientSize().x >= 700) return;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* vs = dynamic_cast<wxBoxSizer*>(sz);
    if (!vs || vs->GetOrientation() != wxVERTICAL) return;
    wxSizerItem* html = nullptr;
    bool controlsBelow = false;
    for (wxSizerItem* it : sz->GetChildren()) {
      wxWindow* w = it->GetWindow();
      if (w && w->GetClassInfo() && wxString(w->GetClassInfo()->GetClassName()) == "wxHtmlWindow" &&
          it->GetProportion() > 0) {
        html = it;
        continue;
      }
      // Not the dialog's OK/Cancel row: on iOS it is Done in the header. With it the
      // authors and license sheets were 220 pt of text in an empty sheet (Xander, 12.1).
      if (it->IsSizer() && dynamic_cast<wxStdDialogButtonSizer*>(it->GetSizer())) continue;
      if (html && it->IsShown() &&
          (it->IsSizer() || (w && (dynamic_cast<wxButton*>(w) || dynamic_cast<wxChoice*>(w)))))
        controlsBelow = true;
    }
    if (!html || !controlsBelow) return;
    html->SetProportion(0);
    html->GetWindow()->SetMinSize(wxSize(-1, 220));
    html->SetMinSize(wxSize(-1, 220));
    BookFollowsPage(html->GetWindow());
  });
}

// Groups of controls side by side (GRIB > Request > XyGrib: settings and parameter
// switches; E-mail: profile and parameters) that together are wider than the screen:
// the right one went off screen. On a phone one below the other.
static int CountWindows(wxSizer* sz) {
  int n = 0;
  for (wxSizerItem* it : sz->GetChildren()) {
    if (!it->IsShown()) continue;
    if (it->IsWindow()) n++;
    else if (it->IsSizer()) n += CountWindows(it->GetSizer());
  }
  return n;
}
static void StackedOnce(wxSizer*) {}
static bool HasGroupBox(wxSizer* sz) {
  for (wxSizerItem* it : sz->GetChildren())
    if (it->IsSizer() && (dynamic_cast<wxStaticBoxSizer*>(it->GetSizer()) ||
                          HasGroupBox(it->GetSizer())))
      return true;
  return false;
}
static void StackGroups(wxWindow* root) {
  const int width = root->GetClientSize().x;
  if (width < 100) return;  // only when it does not fit (checked below)
  // Grids of one column around groups (GRIB > Request > E-mail: "Profile" and "Data
  // selection" as narrow as their widest row, "Sa..." cut off): the full width.
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || fg->GetEffectiveColsCount() != 1) return;
    // Or around a scrolled pane that holds them (the E-mail page's scroll area).
    bool pane = false;
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsWindow() && dynamic_cast<wxScrolledWindow*>(it->GetWindow()) &&
          it->GetWindow()->GetSizer() && HasGroupBox(it->GetWindow()->GetSizer()))
        pane = true;
    if (!pane && !HasGroupBox(sz)) return;
    if (!fg->IsColGrowable(0)) fg->AddGrowableCol(0);
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsSizer() || (it->IsWindow() && dynamic_cast<wxScrolledWindow*>(it->GetWindow())))
        it->SetFlag(it->GetFlag() | wxEXPAND);
    ForEachSizer(root, [&](wxSizer* outer) {
      for (wxSizerItem* o : outer->GetChildren())
        if (o->IsSizer() && o->GetSizer() == sz) o->SetFlag(o->GetFlag() | wxEXPAND);
    });
  });
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    // A plain grid of switches (XyGrib parameters, two per row) too wide: one column.
    if (auto* gs = dynamic_cast<wxGridSizer*>(sz); gs && !fg && gs->GetEffectiveColsCount() > 1) {
      bool switches = sz->GetItemCount() > 0;
      for (wxSizerItem* it : sz->GetChildren())
        if (!it->IsWindow() || !dynamic_cast<wxCheckBox*>(it->GetWindow())) switches = false;
      if (switches && sz->CalcMin().x > width - 40) {
        gs->SetRows(0);
        gs->SetCols(1);
      }
      return;
    }
    auto* hs = fg ? nullptr : dynamic_cast<wxBoxSizer*>(sz);
    const bool horiz = hs && hs->GetOrientation() == wxHORIZONTAL;
    const int cols = fg ? fg->GetEffectiveColsCount() : 0;
    if (!horiz && cols < 2) return;
    int groups = 0, others = 0;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsShown() || it->IsSpacer()) continue;
      if (it->IsSizer() && CountWindows(it->GetSizer()) >= 2) groups++;
      else others++;
    }
    if (groups < 2 || others > 0) return;
    if (sz->CalcMin().x <= width - 20) return;
    StackedOnce(sz);
    if (horiz) {
      hs->SetOrientation(wxVERTICAL);
    } else {
      for (int c = 1; c < cols; c++)
        if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
      fg->SetRows(0);
      fg->SetCols(1);
      if (!fg->IsColGrowable(0)) fg->AddGrowableCol(0);
    }
    for (wxSizerItem* it : sz->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
  });
}

// A grid bag whose third column holds a block over several rows (GRIB > Request >
// XyGrib: the parameter tabs beside the model choices) and is wider than the screen:
// that block under the rest, over the first two columns.
static void GridBagBelow(wxWindow* root) {
  const int width = root->GetClientSize().x;
  if (width < 100) return;  // only when it does not fit (checked below)
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* gb = dynamic_cast<wxGridBagSizer*>(sz);
    if (!gb || gb->CalcMin().x <= width - 20) return;
    int lastRow = 0;
    for (wxSizerItem* it : gb->GetChildren())
      if (auto* gi = dynamic_cast<wxGBSizerItem*>(it))
        lastRow = std::max(lastRow, gi->GetPos().GetRow() + gi->GetSpan().GetRowspan() - 1);
    std::vector<wxGBSizerItem*> move;
    for (wxSizerItem* it : gb->GetChildren())
      if (auto* gi = dynamic_cast<wxGBSizerItem*>(it))
        if (gi->GetPos().GetCol() >= 2 && gi->GetSpan().GetRowspan() > 1) move.push_back(gi);
    (void)lastRow;
    for (wxGBSizerItem* gi : move) {
      // Right under the rows it stood beside (the Download button stays last): the rows
      // below move down one, from the bottom up so no two items meet.
      const int below = gi->GetPos().GetRow() + gi->GetSpan().GetRowspan();
      gi->SetSpan(wxGBSpan(1, 1));
      std::vector<wxGBSizerItem*> lower;
      for (wxSizerItem* it : gb->GetChildren())
        if (auto* o = dynamic_cast<wxGBSizerItem*>(it))
          if (o != gi && o->GetPos().GetRow() >= below) lower.push_back(o);
      std::sort(lower.begin(), lower.end(), [](wxGBSizerItem* a, wxGBSizerItem* b) {
        return a->GetPos().GetRow() > b->GetPos().GetRow();
      });
      for (wxGBSizerItem* o : lower)
        o->SetPos(wxGBPosition(o->GetPos().GetRow() + 1, o->GetPos().GetCol()));
      gi->SetPos(wxGBPosition(below, 0));
      gi->SetSpan(wxGBSpan(1, 2));
      gi->SetFlag(gi->GetFlag() | wxEXPAND);
    }
    // Items that reached into the third column: the first two only.
    for (wxSizerItem* it : gb->GetChildren())
      if (auto* gi = dynamic_cast<wxGBSizerItem*>(it)) {
        if (gi->GetPos().GetCol() >= 2 && gi->GetSpan().GetRowspan() == 1) {
          // A value in column 3 (size estimate) moves to column 2 when that is free.
          const wxGBPosition left(gi->GetPos().GetRow(), 1);
          if (!gb->FindItemAtPosition(left)) gi->SetPos(left);
        } else if (gi->GetPos().GetCol() + gi->GetSpan().GetColspan() > 2) {
          gi->SetSpan(wxGBSpan(gi->GetSpan().GetRowspan(), 2 - gi->GetPos().GetCol()));
        }
      }
    if (!gb->IsColGrowable(1)) gb->AddGrowableCol(1);
  });
}

// A table of texts in label/value pairs, two or more pairs per row (Weather Routing's
// statistics: "Status  Stopped  Isochrones  0"): on a phone one pair per row, the
// value on the right, as a form in the Settings app.
static void ValuePairsFor(wxWindow* root, int width);
static void ValuePairs(wxWindow* root) { ValuePairsFor(root, root->GetClientSize().x); }
static void ValuePairsFor(wxWindow* root, int width) {
  if (width < 100 || width >= 700) return;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* gs = dynamic_cast<wxGridSizer*>(sz);
    if (!gs) return;
    const int cols = gs->GetEffectiveColsCount();
    if (cols < 2 || cols % 2) return;
    int n = 0;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsWindow() || !dynamic_cast<wxStaticText*>(it->GetWindow())) return;
      // Two columns (Weather Routing statistics, "Overall: Run Time | 0"): only a short
      // value on the right ("Select 1 configuration" is one), not two columns of text.
      if (cols == 2 && n % 2 && it->GetWindow()->GetLabel().length() > 40) return;
      n++;
    }
    if (n < cols) return;
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (fg)
      for (int c = 0; c < cols; c++)
        if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
    gs->SetRows(0);
    gs->SetCols(2);
    if (fg) fg->AddGrowableCol(0);
    int i = 0;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (i++ % 2) {
        it->SetFlag((it->GetFlag() | wxALIGN_RIGHT) & ~wxALIGN_CENTER_HORIZONTAL);
        if (QWidget* q = it->GetWindow()->GetHandle())
          if (auto* l = qobject_cast<QLabel*>(q)) {
            l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            // The plugin sets a new value and calls Fit() on the label only (Weather
            // Routing's cursor position): the label shrank to its text at the left of
            // its cell. Lay out the row again, then it is on the right.
            if (!l->property("ocpnios_valuerelayout").toBool()) {
              l->setProperty("ocpnios_valuerelayout", true);
              struct Relayout : QObject {
                wxWindow* w;
                bool pending = false;
                Relayout(QObject* p, wxWindow* ww) : QObject(p), w(ww) {}
                bool eventFilter(QObject*, QEvent* e) override {
                  if (e->type() == QEvent::Resize) Schedule();
                  return false;
                }
                void Schedule() {
                  if (pending) return;
                  pending = true;
                  {
                    QTimer::singleShot(0, this, [this]() {
                      pending = false;
                      // As wide as Qt draws the text (wx measures with its own font
                      // and the "K" of "Kies 1 configuratie" fell off). A long value
                      // (route position) takes at most 45% of the window, on more
                      // lines; the labels beside it break when they need the room.
                      if (auto* ql = qobject_cast<QLabel*>(parent())) {
                        wxWindow* win = w->GetParent();
                        const int cw = win ? win->GetClientSize().x : 0;
                        ql->setWordWrap(false);
                        const int need = ql->sizeHint().width();
                        const int cap = cw * 45 / 100;
                        int vw = need;
                        if (cap > 60 && need > cap) {
                          vw = cap;
                          ql->setWordWrap(true);
                          w->SetMinSize(wxSize(vw, ql->heightForWidth(vw)));
                        } else {
                          w->SetMinSize(wxSize(need, -1));
                        }
                        auto* fs = dynamic_cast<wxFlexGridSizer*>(w->GetContainingSizer());
                        if (fs && cw > 0) {
                          int outerB = 0;
                          ForEachSizer(win, [&](wxSizer* o) {
                            for (wxSizerItem* oi : o->GetChildren())
                              if (oi->IsSizer() && oi->GetSizer() == fs) outerB = oi->GetBorder();
                          });
                          const int room = cw - 2 * outerB - vw - 4 * 5 - 8;
                          int k = 0;
                          for (wxSizerItem* c : fs->GetChildren()) {
                            auto* lab = (k++ % 2 == 0 && c->IsWindow())
                                            ? dynamic_cast<wxStaticText*>(c->GetWindow())
                                            : nullptr;
                            auto* lq = lab ? qobject_cast<QLabel*>(lab->GetHandle()) : nullptr;
                            if (!lq || room < 60) continue;
                            lq->setWordWrap(false);
                            const int lw = lq->sizeHint().width();
                            if (lw > room) {
                              lq->setWordWrap(true);
                              lab->SetMinSize(wxSize(room, lq->heightForWidth(room)));
                            } else {
                              lab->SetMinSize(wxSize(lw, -1));
                            }
                          }
                        }
                      }
                      if (w->GetParent()) w->GetParent()->Layout();
                      if (auto* q2 = qobject_cast<QLabel*>(parent()))
                        if (QWidget* pw = q2->parentWidget()) pw->update();  // the card
                    });
                  }
                }
              };
              auto* rl = new Relayout(l, it->GetWindow());
              l->installEventFilter(rl);
              rl->Schedule();  // a value already there when the window opens
            }
          }
      }
    }
    // The table over the width of its card.
    ForEachSizer(root, [&](wxSizer* outer) {
      for (wxSizerItem* o : outer->GetChildren())
        if (o->IsSizer() && o->GetSizer() == sz) o->SetFlag(o->GetFlag() | wxEXPAND);
    });
  });
}

QString ocpnios_SoundDisplayName(const QString& path);  // file_picker.mm
void ocpnios_ChooseSoundAsync(const QString& dir, std::function<void(const QString&)> done,
                              const QString& current);  // file_picker.mm

// A file picker for a sound (Watchdog's alarm actions: "*.wav"): the text field showed
// the whole path in the app's container ("/Users/.../CoreSimulator/..."), and Browse
// opened Files. On iOS the button shows the sound's file name and opens the list of
// built-in sounds (file_picker.mm), as OpenCPN's own alarm sounds do. The picker keeps
// the full path.
static void SoundPickers(wxWindow* root) {
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      auto* fp = dynamic_cast<wxFilePickerCtrl*>(c);
      if (fp && fp->GetHandle() && !fp->GetHandle()->property("ocpnios_soundpick").toBool()) {
        wxButton* b = dynamic_cast<wxButton*>(fp->GetPickerCtrl());
        if (b && fp->GetPath().Lower().EndsWith(".wav")) {
          fp->GetHandle()->setProperty("ocpnios_soundpick", true);
          if (fp->GetTextCtrl()) fp->GetTextCtrl()->Hide();
          // The button over the width of the row, on the card colour.
          if (wxSizer* ps = fp->GetSizer())
            if (wxSizerItem* bi = ps->GetItem(b)) {
              bi->SetProportion(1);
              bi->SetFlag(bi->GetFlag() | wxEXPAND);
            }
          if (QWidget* pq = fp->GetHandle()) {
            pq->setAutoFillBackground(false);
            pq->setAttribute(Qt::WA_TranslucentBackground, true);
            if (pq->objectName().isEmpty()) pq->setObjectName("ocpnios_soundpicker");
            pq->setStyleSheet(QString("QWidget#%1 { background: transparent; }").arg(pq->objectName()));
          }
          wxWeakRef<wxFilePickerCtrl> wf(fp);
          auto label = [wf]() {
            if (!wf) return;
            if (auto* bb = dynamic_cast<wxButton*>(wf->GetPickerCtrl()))
              bb->SetLabel(wxString::FromUTF8(
                  ocpnios_SoundDisplayName(QString::fromUtf8(wf->GetPath().utf8_str().data()))
                      .toUtf8()
                      .constData()));
          };
          label();
          fp->Bind(wxEVT_FILEPICKER_CHANGED, [label](wxFileDirPickerEvent& e) {
            e.Skip();
            label();
          });
          // The list without waiting for it (inside the plugin's modal window a waiting
          // loop tripped Qt's assertion and the app stopped); the choice is set in the
          // picker afterwards, as the file dialog would have done.
          b->Bind(wxEVT_BUTTON, [wf, label](wxCommandEvent&) {
            const wxString dir = g_Platform->GetSharedDataDir() + "sounds";
            ocpnios_ChooseSoundAsync(QString::fromUtf8(dir.utf8_str().data()),
                                     [wf, label](const QString& path) {
              if (!wf || path.isEmpty()) return;
              wf->SetPath(wxString::FromUTF8(path.toUtf8().constData()));
              wxFileDirPickerEvent ev(wxEVT_FILEPICKER_CHANGED, wf.get(), wf->GetId(),
                                      wf->GetPath());
              wf->GetEventHandler()->ProcessEvent(ev);
              label();
            }, wf ? QString::fromUtf8(wf->GetPath().utf8_str().data()) : QString());
          });
          fp->Layout();
        }
      }
      visit(c);
    }
  };
  visit(root);
}

static void CheckRows(wxWindow* root) {
  bool changed = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    auto* gs = dynamic_cast<wxGridSizer*>(sz);  // also a plain grid made one column
    const bool column = (bs && bs->GetOrientation() == wxVERTICAL) ||
                        (gs && gs->GetEffectiveColsCount() == 1);
    if (!column) return;
    std::vector<wxSizerItem*> radios;
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsWindow() && dynamic_cast<wxRadioButton*>(it->GetWindow()))
        radios.push_back(it);
    if (radios.size() < 2) return;
    for (wxSizerItem* it : radios) {
      wxWindow* w = it->GetWindow();
      QWidget* q = w->GetHandle();
      if (!q || q->property("ocpnios_segment").toBool() ||
          q->property("ocpnios_checkrow").toBool())
        continue;
      q->setProperty("ocpnios_checkrow", true);
      q->installEventFilter(new RowCheck(q));
      q->setMinimumWidth(0);
      w->SetMinSize(wxSize(std::min(w->GetBestSize().x, 120),
                           std::max(44, w->GetMinSize().y)));
      it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
      if (fg && !fg->IsColGrowable(0)) fg->AddGrowableCol(0);
      // The containing column over the full width of its card, also through grids of
      // one column around it (GRIB > Request: "Current View" / "Manual Selection" stayed
      // as narrow as their text, the check mark halfway and the text wrapped).
      wxSizer* inner = sz;
      for (int level = 0; level < 3 && inner; level++) {
        wxSizer* found = nullptr;
        ForEachSizer(root, [&](wxSizer* outer) {
          if (found) return;
          int ix = 0;
          for (wxSizerItem* o : outer->GetChildren()) {
            if (o->IsSizer() && o->GetSizer() == inner) {
              o->SetFlag((o->GetFlag() | wxEXPAND) &
                         ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
              found = outer;
              if (auto* ofg = dynamic_cast<wxFlexGridSizer*>(outer)) {
                const int cols = std::max(1, ofg->GetEffectiveColsCount());
                if (cols == 1 && !ofg->IsColGrowable(0)) ofg->AddGrowableCol(0);
                else if (cols > 1 && level == 0) found = nullptr;  // a real table: stop
                (void)ix;
              }
              break;
            }
            ix++;
          }
        });
        inner = found;
      }
      q->update();
      changed = true;
    }
  });
  // A radio button alone on a row of its own, with another one like it in the same
  // window (connection editor: "Network" and "Internal GPS", each in its own row, the
  // other choices of those rows hidden): the same check-mark rows.
  {
    std::map<wxWindow*, std::vector<std::pair<wxSizerItem*, wxSizerItem*>>> alone;
    ForEachSizer(root, [&](wxSizer* outer) {
      for (wxSizerItem* row : outer->GetChildren()) {
        auto* hs = row->IsSizer() ? dynamic_cast<wxBoxSizer*>(row->GetSizer()) : nullptr;
        if (!hs || hs->GetOrientation() != wxHORIZONTAL || !row->IsShown()) continue;
        wxSizerItem* only = nullptr;
        int shown = 0;
        for (wxSizerItem* c : hs->GetChildren()) {
          if (!c->IsShown() || c->IsSpacer()) continue;
          shown++;
          if (c->IsWindow() && dynamic_cast<wxRadioButton*>(c->GetWindow())) only = c;
        }
        if (shown == 1 && only) alone[only->GetWindow()->GetParent()].push_back({row, only});
      }
    });
    for (auto& [parent, list] : alone) {
      if (list.size() < 2) continue;
      for (auto& [row, it] : list) {
        wxWindow* w = it->GetWindow();
        QWidget* q = w->GetHandle();
        if (!q || q->property("ocpnios_segment").toBool() ||
            q->property("ocpnios_checkrow").toBool())
          continue;
        q->setProperty("ocpnios_checkrow", true);
        q->installEventFilter(new RowCheck(q));
        q->setMinimumWidth(0);
        w->SetMinSize(wxSize(std::min(w->GetBestSize().x, 120), std::max(44, w->GetMinSize().y)));
        it->SetProportion(1);
        it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
        row->SetFlag((row->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
        q->update();
        changed = true;
      }
    }
  }
  // The choices of a radio box (Connections: Upload format) the same way.
  std::function<void(wxWindow*)> boxes = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* rbx = dynamic_cast<wxRadioBox*>(c)) {
        QWidget* g = rbx->GetHandle();
        if (!g || g->property("ocpnios_checkrows").toBool()) continue;
        g->setProperty("ocpnios_checkrows", true);
        for (QRadioButton* r : g->findChildren<QRadioButton*>()) {
          r->installEventFilter(new RowCheck(r));
          r->setMinimumHeight(44);
          r->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        }
        // wxQt puts the choices in a grid with a stretch to its right
        // (src/qt/radiobox.cpp): the rows stayed as narrow as their text. The grid
        // takes the width, the stretch none; rows start at the text of the card.
        if (auto* hl = qobject_cast<QBoxLayout*>(g->layout())) {
          if (hl->count() > 1) {
            hl->setStretch(0, 1);
            hl->setStretch(1, 0);
          }
          QMargins m = hl->contentsMargins();
          hl->setContentsMargins(0, m.top(), 0, m.bottom());
        }
        rbx->InvalidateBestSize();
        if (wxSizer* cs = rbx->GetContainingSizer())
          if (wxSizerItem* si = cs->GetItem(rbx))
            si->SetFlag((si->GetFlag() | wxEXPAND) &
                        ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
        changed = true;
        continue;
      }
      boxes(c);
    }
  };
  boxes(root);
  if (changed) root->Layout();
}

// Row "label  [slider]  value" as in iOS: the slider takes the room between the label and
// its value; the value follows the slider (review point 7: narrow sliders without a
// value, Display › Advanced). Returns the row.
static wxBoxSizer* SliderRow(wxStaticText* label, wxSlider* sl) {
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  wxWindow* parent = sl->GetParent();
  label->SetMinSize(wxSize(-1, std::max(44, label->GetBestSize().y)));
  if (auto* ql = qobject_cast<QLabel*>(label->GetHandle()))
    ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  row->Add(label, 0, wxALIGN_CENTER_VERTICAL);
  sl->SetMinSize(wxSize(100, -1));
  sl->SetMaxSize(wxSize(-1, -1));
  if (QWidget* q = sl->GetHandle()) {
    q->setMinimumWidth(0);
    q->setMaximumWidth(QWIDGETSIZE_MAX);
  }
  row->Add(sl, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, 16);
  auto* value = new wxStaticText(parent, wxID_ANY, wxString::Format("%d", sl->GetValue()),
                                 wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT);
  value->SetForegroundColour(wxColour(0x8e, 0x8e, 0x93));
  ocpnios_KeepColour(value->GetHandle(), QColor(0x8e, 0x8e, 0x93));
  value->SetMinSize(wxSize(TextWidth(value, "-88") + 4, -1));
  row->Add(value, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
  auto* qs = qobject_cast<QSlider*>(sl->GetHandle());
  auto* qv = value->GetHandle();
  if (qs && qv) {
    // Also when Options sets the stored value after the page was built.
    wxWeakRef<wxSlider> ws(sl);
    wxWeakRef<wxStaticText> wv(value);
    QObject::connect(qs, &QSlider::valueChanged, qv, [ws, wv](int) {
      if (ws && wv) wv->SetLabel(wxString::Format("%d", ws->GetValue()));
    });
  }
  return row;
}

// Row "label  ...  value" for a value that is a group of its own (field and unit).
static wxBoxSizer* ValueRow(wxStaticText* label, wxSizer* value, wxWindow* valueWin) {
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  label->SetMinSize(wxSize(-1, std::max(44, label->GetBestSize().y)));
  if (auto* ql = qobject_cast<QLabel*>(label->GetHandle()))
    ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  row->Add(label, 1, wxALIGN_CENTER_VERTICAL);
  if (value) row->Add(value, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
  else if (valueWin) row->Add(valueWin, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
  return row;
}

bool HasCheckBox(wxSizer* sz) {
  for (wxSizerItem* it : sz->GetChildren()) {
    if (it->IsWindow() && dynamic_cast<wxCheckBox*>(it->GetWindow())) return true;
    if (it->IsSizer() && HasCheckBox(it->GetSizer())) return true;
  }
  return false;
}

// A two-column grid "label | group" that mixes groups of switches with value rows
// (Display › Advanced on iPad: "Chart Display | [switch with text]", "Raster | slider",
// an explanation in the right column). Laid out as label, switch text and switch side by
// side it read as three columns (review point 7). Rebuilt as iOS groups: a header above a
// card of switch rows; value rows ("label ... value", sliders) together in a card; an
// explanation as grey text under its card. The section code below then draws the cards.
static std::set<wxSizer*> g_mixedGrids;
static void MixedGrids(wxWindow* root) {
  std::vector<wxFlexGridSizer*> grids;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || dynamic_cast<FormGrid*>(sz) || g_mixedGrids.count(sz) || fg->GetCols() != 2)
      return;
    bool switches = false, values = false;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    for (size_t i = 0; i + 1 < v.size(); i += 2) {
      if (!v[i]->IsWindow() || !dynamic_cast<wxStaticText*>(v[i]->GetWindow())) continue;
      if (v[i + 1]->IsSizer() && HasCheckBox(v[i + 1]->GetSizer())) switches = true;
      if (v[i + 1]->IsWindow() && dynamic_cast<wxSlider*>(v[i + 1]->GetWindow())) values = true;
    }
    if (switches && values) grids.push_back(fg);
  });
  for (wxFlexGridSizer* fg : grids) {
    g_mixedGrids.insert(fg);
    struct Cell {
      wxWindow* w = nullptr;
      wxSizer* s = nullptr;
    };
    std::vector<Cell> cells;
    for (wxSizerItem* it : fg->GetChildren()) {
      Cell c;
      if (it->IsWindow()) c.w = it->GetWindow();
      else if (it->IsSizer()) c.s = it->GetSizer();
      cells.push_back(c);
    }
    while (fg->GetItemCount() > 0) fg->Detach(0);
    for (int i = fg->GetCols() - 1; i >= 0; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    auto emptyCell = [](const Cell& c) {
      if (c.s) return c.s->GetItemCount() == 0;
      if (!c.w) return true;
      auto* st = dynamic_cast<wxStaticText*>(c.w);
      return st && st->GetLabel().empty();
    };
    // Output as pairs, so the grid keeps the "label | group" shape the section code
    // looks for: (header or spacer | card), (explanation | spacer).
    wxBoxSizer* card = nullptr;
    wxWindow* pendingHeader = nullptr;
    std::map<wxBoxSizer*, std::vector<wxStaticText*>> sliderLabels;
    auto openCard = [&](wxWindow* header) {
      card = new wxBoxSizer(wxVERTICAL);
      if (header) fg->Add(header);
      else fg->Add(0, 0);
      fg->Add(card);
    };
    for (size_t i = 0; i + 1 < cells.size(); i += 2) {
      Cell l = cells[i], r = cells[i + 1];
      auto* label = dynamic_cast<wxStaticText*>(l.w);
      const bool hasLabel = label && !label->GetLabel().empty();
      if (emptyCell(l) && emptyCell(r)) {  // gap: the next rows start a new card
        for (const Cell& c : {l, r})
          if (c.w) c.w->Hide();
        card = nullptr;
        continue;
      }
      if (hasLabel && emptyCell(r)) {  // header of the rows that follow
        if (pendingHeader) pendingHeader->Hide();
        pendingHeader = label;
        if (r.w) r.w->Hide();
        card = nullptr;
        continue;
      }
      if (!hasLabel && r.w && dynamic_cast<wxStaticText*>(r.w)) {  // explanation
        if (l.w) l.w->Hide();
        if (!card) openCard(pendingHeader);
        pendingHeader = nullptr;
        // Under the card, as an iOS group footer. The card is already in the grid; the
        // rows that follow still go into it, so the text ends up below them.
        r.w->SetForegroundColour(wxColour(0x6d, 0x6d, 0x72));
        ocpnios_KeepColour(r.w->GetHandle(), QColor(0x6d, 0x6d, 0x72));
        fg->Add(r.w);
        fg->Add(0, 0);
        continue;
      }
      if (hasLabel && r.s && HasCheckBox(r.s)) {  // switches: own group with header
        if (pendingHeader) pendingHeader->Hide();
        pendingHeader = nullptr;
        if (auto* bs = dynamic_cast<wxBoxSizer*>(r.s))
          if (bs->GetOrientation() == wxHORIZONTAL && !dynamic_cast<wxStaticBoxSizer*>(bs))
            bs->SetOrientation(wxVERTICAL);  // switch with its options button below
        fg->Add(label);
        fg->Add(r.s);
        card = nullptr;
        continue;
      }
      // A value row.
      if (!card) openCard(pendingHeader);
      pendingHeader = nullptr;
      if (hasLabel && r.w && dynamic_cast<wxSlider*>(r.w)) {
        card->Add(SliderRow(label, static_cast<wxSlider*>(r.w)), 0, wxEXPAND);
        sliderLabels[card].push_back(label);
      } else if (hasLabel) {
        card->Add(ValueRow(label, r.s, r.w), 0, wxEXPAND);
      } else {
        if (l.w) l.w->Hide();
        if (r.s) card->Add(r.s, 0, wxEXPAND);
        else if (r.w) card->Add(r.w, 0, wxEXPAND);
      }
    }
    if (pendingHeader) pendingHeader->Hide();
    // Sliders in one card start at the same place.
    for (auto& [c, labels] : sliderLabels) {
      int w = 0;
      for (wxStaticText* l : labels) w = std::max(w, l->GetBestSize().x);
      for (wxStaticText* l : labels) l->SetMinSize(wxSize(w, l->GetMinSize().y));
    }
  }
  if (!grids.empty()) root->Layout();
}

// The same on a narrow page (iPhone: Options builds Advanced as one column with each
// label above its slider or field): "label" followed by a slider, or by a field with its
// unit, becomes one row.
static std::set<wxSizer*> g_sliderCols;
static void ColumnValueRows(wxWindow* root) {
  std::vector<wxBoxSizer*> cols;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (bs && bs->GetOrientation() == wxVERTICAL && !dynamic_cast<wxStaticBoxSizer*>(sz) &&
        !g_sliderCols.count(sz))
      cols.push_back(bs);
  });
  bool changed = false;
  auto isField = [](wxSizer* sz) {
    auto* hs = dynamic_cast<wxBoxSizer*>(sz);
    return hs && hs->GetOrientation() == wxHORIZONTAL && hs->GetItemCount() == 2 &&
           hs->GetItem((size_t)0)->IsWindow() &&
           dynamic_cast<wxTextCtrl*>(hs->GetItem((size_t)0)->GetWindow()) &&
           hs->GetItem(1)->IsWindow() && dynamic_cast<wxStaticText*>(hs->GetItem(1)->GetWindow());
  };
  for (wxBoxSizer* bs : cols) {
    g_sliderCols.insert(bs);
    for (size_t i = 0; i < bs->GetItemCount(); i++) {
      wxSizerItem* it = bs->GetItem(i);
      auto* hs = it->IsSizer() ? dynamic_cast<wxBoxSizer*>(it->GetSizer()) : nullptr;
      if (!hs || hs->GetOrientation() != wxHORIZONTAL || dynamic_cast<wxStaticBoxSizer*>(hs))
        continue;
      // A switch alone in a horizontal group (Advanced › Chart Bar): a row like the
      // others, text left and switch right, instead of the switch before its text.
      if (hs->GetItemCount() == 1 && hs->GetItem((size_t)0)->IsWindow() &&
          dynamic_cast<wxCheckBox*>(hs->GetItem((size_t)0)->GetWindow())) {
        hs->SetOrientation(wxVERTICAL);
        it->SetFlag((it->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
        changed = true;
        continue;
      }
      // Choice buttons followed by the field they enable on a line of its own (Advanced ›
      // Physical Screen Width: Auto | Manual, then "[mm] mm"): on one line, as on iPad.
      bool radios = false;
      for (wxSizerItem* c : hs->GetChildren())
        if (c->IsWindow() && dynamic_cast<wxRadioButton*>(c->GetWindow())) radios = true;
      if (radios && i + 1 < bs->GetItemCount() && bs->GetItem(i + 1)->IsSizer() &&
          isField(bs->GetItem(i + 1)->GetSizer())) {
        wxSizer* f = bs->GetItem(i + 1)->GetSizer();
        std::vector<wxWindow*> ws;
        for (wxSizerItem* c : f->GetChildren()) ws.push_back(c->GetWindow());
        for (wxWindow* w : ws) f->Detach(w);
        bs->Remove(i + 1);  // the field group, now empty
        hs->AddStretchSpacer(1);
        for (wxWindow* w : ws) hs->Add(w, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
        it->SetFlag((it->GetFlag() | wxEXPAND | wxBOTTOM) &
                    ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxTOP));
        it->SetBorder(16);
        changed = true;
      }
    }
    std::vector<wxStaticText*> run;  // labels of consecutive slider rows
    auto alignRun = [&]() {
      int w = 0;
      for (wxStaticText* l : run) w = std::max(w, l->GetBestSize().x);
      for (wxStaticText* l : run) l->SetMinSize(wxSize(w, l->GetMinSize().y));
      run.clear();
    };
    for (size_t i = 0; i + 1 < bs->GetItemCount(); i++) {
      wxSizerItem* a = bs->GetItem(i);
      wxSizerItem* b = bs->GetItem(i + 1);
      auto* label = a->IsWindow() ? dynamic_cast<wxStaticText*>(a->GetWindow()) : nullptr;
      if (!label || label->GetLabel().empty() || !label->IsShown()) continue;
      wxSlider* sl = b->IsWindow() ? dynamic_cast<wxSlider*>(b->GetWindow()) : nullptr;
      wxBoxSizer* field = nullptr;
      if (b->IsSizer() && isField(b->GetSizer())) field = static_cast<wxBoxSizer*>(b->GetSizer());
      if (!sl && !field) continue;
      bs->Detach(i + 1);
      bs->Detach(i);
      wxBoxSizer* row = sl ? SliderRow(label, sl) : ValueRow(label, field, nullptr);
      if (field)
        for (wxSizerItem* c : field->GetChildren()) {
          c->SetFlag((c->GetFlag() & ~(wxTOP | wxBOTTOM)) | wxALIGN_CENTER_VERTICAL);
        }
      bs->Insert(i, row, 0, wxEXPAND);
      changed = true;
      if (sl) run.push_back(label);
      else alignRun();
    }
    alignRun();
  }
  if (changed) root->Layout();
}

void ocpnios_SectionGrids(wxWindow* root) {
  LabelColons(root);
  MixedGrids(root);
  ColumnValueRows(root);
  FormGridRows(root);
  MoreButtons(root);
  RadioGrids(root);
  CheckRows(root);
  InfoRows(root);
  SmallFields(root);
  ocpnios_CheckValueGrids(root);
  std::vector<wxFlexGridSizer*> grids;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || g_sectionGrids.count(sz) || fg->GetCols() != 2) return;
    // Minstens één rij "label | sizer met onderdelen".
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    bool pattern = false;
    for (size_t i = 0; i + 1 < v.size(); i += 2)
      if (v[i]->IsWindow() && dynamic_cast<wxStaticText*>(v[i]->GetWindow()) &&
          !v[i]->GetWindow()->GetLabel().empty() && v[i + 1]->IsSizer())
        pattern = true;
    if (pattern) grids.push_back(fg);
  });
  auto painterFor = [](wxWindow* any) -> CardPainter* {
    QWidget* target = any && any->GetHandle() ? any->GetHandle()->parentWidget() : nullptr;
    if (!target) return nullptr;
    auto* painter =
        static_cast<CardPainter*>(target->property("ocpnios_cards").value<QObject*>());
    if (!painter) {
      painter = new CardPainter(target);
      target->installEventFilter(painter);
      target->setProperty("ocpnios_cards", QVariant::fromValue<QObject*>(painter));
    }
    return painter;
  };
  for (wxFlexGridSizer* fg : grids) {
    g_sectionGrids.insert(fg);
    // Formulier: regels "label | keuzelijst/veld" (Eenheden). Zoals iOS: één kaart, label
    // links, waarde rechts; lege opvulregels weg.
    std::vector<wxSizerItem*> rows(fg->GetChildren().begin(), fg->GetChildren().end());
    bool form = false;
    for (size_t i = 0; i + 1 < rows.size(); i += 2)
      if (rows[i]->IsWindow() && dynamic_cast<wxStaticText*>(rows[i]->GetWindow()) &&
          !rows[i]->GetWindow()->GetLabel().empty() && rows[i + 1]->IsWindow() &&
          !dynamic_cast<wxStaticText*>(rows[i + 1]->GetWindow()))
        form = true;
    if (form) {
      wxWindow* any = nullptr;
      for (size_t i = 0; i + 1 < rows.size(); i += 2) {
        wxSizerItem* l = rows[i];
        wxSizerItem* r = rows[i + 1];
        const bool emptyL = l->IsSpacer() || (l->IsWindow() && dynamic_cast<wxStaticText*>(l->GetWindow()) &&
                                              l->GetWindow()->GetLabel().empty());
        const bool emptyR = r->IsSpacer() || (r->IsWindow() && dynamic_cast<wxStaticText*>(r->GetWindow()) &&
                                              r->GetWindow()->GetLabel().empty());
        if (emptyL && emptyR) {
          for (wxSizerItem* e : {l, r}) {
            if (e->IsWindow()) e->GetWindow()->Hide();
            else { e->SetFlag(0); e->SetMinSize(wxSize(0, 0)); }
          }
          continue;
        }
        // wx kent één randmaat per onderdeel: alleen links/rechts; de afstand tussen de
        // regels komt van VGap (met alle vier de kanten werden de regels 100 pt hoog).
        l->SetFlag(wxLEFT | wxALIGN_CENTER_VERTICAL);
        l->SetBorder(kCardSide + kCardInner);
        r->SetFlag(wxRIGHT | wxALIGN_CENTER_VERTICAL | wxALIGN_RIGHT);
        r->SetBorder(kCardSide + kCardInner);
        // Waarde in een formulierregel: het label gaat voor (options.cpp, fitChoices).
        if (r->IsWindow() && r->GetWindow()->GetHandle() && l->IsWindow()) {
          r->GetWindow()->GetHandle()->setProperty("ocpnios_formvalue", true);
          r->GetWindow()->GetHandle()->setProperty(
              "ocpnios_formlabel", l->GetWindow()->GetBestSize().x);
          // Stijl opnieuw: keuzelijst als iOS-menu (grijze waarde, geen kader).
          QWidget* fv = r->GetWindow()->GetHandle();
          MarkFormValue(fv);
          fv->style()->unpolish(fv);
          fv->style()->polish(fv);
        }
        if (!any && l->IsWindow()) any = l->GetWindow();
        // Schakelaar als waarde (Eenheden › Peilingen op de iPhone): als regel, tekst
        // links, schakelaar rechts.
        if (r->IsWindow() && dynamic_cast<wxCheckBox*>(r->GetWindow())) {
          QWidget* q = r->GetWindow()->GetHandle();
          if (q && !q->property("ocpnios_row").toBool()) {
            q->setProperty("ocpnios_row", true);
            q->installEventFilter(new RowSwitch(q));
            q->style()->unpolish(q);
            q->style()->polish(q);
          }
          r->SetFlag((r->GetFlag() | wxEXPAND | wxRIGHT) &
                     ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
          r->SetBorder(kCardSide + kCardInner);
        }
        // Schakelaars in de rechterkolom (Eenheden › Peilingen): ook als regel.
        if (r->IsSizer()) {
          std::vector<wxWindow*> dummy;
          MakeSwitchRows(r->GetSizer(), dummy);
          // Ook als de regels al eerder gemaakt waren (Vectorkaartweergave op de iPad:
          // "Kaartinf objecte" afgekapt in een smalle kolom, 11 nov 2026).
          for (wxSizerItem* c : r->GetSizer()->GetChildren())
            if (c->IsWindow() && c->GetWindow()->GetHandle() &&
                c->GetWindow()->GetHandle()->property("ocpnios_row").toBool())
              dummy.push_back(c->GetWindow());
          if (!dummy.empty()) {
            r->SetFlag((r->GetFlag() | wxEXPAND) &
                       ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
            r->SetBorder(kCardSide + kCardInner);
          }
        }
      }
      for (int i = fg->GetCols() - 1; i >= 0; i--)
        if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
      fg->AddGrowableCol(1);
      fg->SetVGap(16);
      {
        // Het raster zelf over de volle breedte, met wat ruimte boven en onder.
        ForEachSizer(root, [&](wxSizer* sz) {
          bool contains = false;
          for (wxSizerItem* it : sz->GetChildren())
            if (it->IsSizer() && it->GetSizer() == fg) contains = true;
          if (!contains) return;
          for (wxSizerItem* it : sz->GetChildren()) {
            if (it->IsSizer() && it->GetSizer() == fg) {
              // Niet links/rechts: de rand van 28 kwam dan bij de 30 van de regels (labels
              // op 62 pt in plaats van 30, Eenheden iPhone 11 nov 2026).
              it->SetFlag((it->GetFlag() | wxEXPAND | wxTOP | wxBOTTOM) &
                          ~(wxALIGN_CENTER | wxLEFT | wxRIGHT));
              it->SetBorder(28);
            } else if (it->IsSpacer()) {
              it->SetMinSize(wxSize(0, 0));  // lege band boven het formulier
            }
          }
        });
      }
      if (CardPainter* painter = painterFor(any)) {
        painter->cards.push_back({nullptr, fg, any});
        static_cast<QWidget*>(painter->parent())->update();
      }
      continue;
    }
    for (int i = fg->GetCols() - 1; i >= 0; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    fg->SetCols(1);
    fg->AddGrowableCol(0);
    // Het raster over de volle breedte: anders bleven schakelaarregels zo smal als de
    // langste tekst en stond de schakelaar halverwege de kaart (iPad, 10 nov 2026).
    ForEachSizer(root, [&](wxSizer* sz) {
      for (wxSizerItem* it : sz->GetChildren())
        if (it->IsSizer() && it->GetSizer() == fg)
          it->SetFlag((it->GetFlag() | wxEXPAND) &
                      ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
    });
    QWidget* target = nullptr;
    CardPainter* painter = nullptr;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    for (size_t i = 0; i < v.size(); i++) {
      wxSizerItem* it = v[i];
      if (it->IsWindow() && dynamic_cast<wxStaticText*>(it->GetWindow())) {
        wxWindow* lab = it->GetWindow();
        if (lab->GetLabel().empty()) {  // lege opvulregel
          lab->Hide();
          continue;
        }
        lab->SetForegroundColour(wxColour(0x6d, 0x6d, 0x72));
        ocpnios_KeepColour(lab->GetHandle(), QColor(0x6d, 0x6d, 0x72));
        it->SetFlag(wxLEFT | wxTOP | wxALIGN_LEFT);
        it->SetBorder(kCardSide + 4);
        continue;
      }
      if (it->IsSizer() && it->GetSizer()->GetItemCount() > 0) {
        it->SetFlag(wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM);
        it->SetBorder(kCardSide + kCardInner);
        wxWindow* any = FirstWindowIn(it->GetSizer());
        if (!any || !any->GetHandle()) continue;
        if (!target) {
          target = any->GetHandle()->parentWidget();
          if (!target) continue;
          painter = static_cast<CardPainter*>(
              target->property("ocpnios_cards").value<QObject*>());
          if (!painter) {
            painter = new CardPainter(target);
            target->installEventFilter(painter);
            target->setProperty("ocpnios_cards", QVariant::fromValue<QObject*>(painter));
          }
        }
        CardPainter::Card card{it, nullptr, any, {}};
        MakeSwitchRows(it->GetSizer(), card.rows);
        painter->cards.push_back(card);
      } else if (it->IsSpacer()) {
        it->SetFlag(0);
        it->SetMinSize(wxSize(0, 0));  // opvulling tussen groepen: de kop geeft al ruimte
      }
    }
    if (target) target->update();
  }
  if (!grids.empty()) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
  ocpnios_GroupBoxCards(root);
  ocpnios_FormGrids(root);
  ocpnios_Segments(root);
  ocpnios_PlainPageCard(root);
  ocpnios_FixControls(root);
}

// Rasters "label | keuzelijst/veld" in een groepsvak (Eigen Schip: Type
// scheepspictogram, afstandscirkels, Stijl, Kleur; Routes: standaardpictogram) als
// iOS-formulierregels: label links, waarde rechts tegen dezelfde rand als de
// schakelaars, keuzelijsten als grijze waarde met pijltje. Elk raster had eigen randen
// en uitlijning, de waarden stonden op vier verschillende plaatsen (Xander, 11 nov 2026).
// Buttons as iOS action rows: blue text on the card, left aligned with the other texts,
// no filled button; an add action with a "+", a removal in red. kind() returns 0
// (action), 1 (add) or 2 (destructive) for each button. Labels lose the desktop
// "...". Buttons with a style of their own (header, connection rows) are left alone.
// Buttons that only share a row with each other ("Select All | Clear All") get one row
// each.
void ocpnios_ActionRows(wxWindow* root, const std::function<int(wxButton*)>& kind) {
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  // Action rows in the label colour, not blue (Xander, 28 Nov 2026); red when destructive.
  const QString blue = ocpnios_ButtonText();
  const QString red = ocpnios_Destructive();
  const QString grey = dark ? "#636366" : "#c7c7cc";
  bool changed = false;
  std::set<wxBoxSizer*> rows;
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      visit(c);
      auto* b = dynamic_cast<wxButton*>(c);
      QWidget* q = b ? b->GetHandle() : nullptr;
      // Already a row: only its colours again (they follow the look: blue, red at night).
      if (q && q->property("ocpnios_actionrow").toBool()) {
        const int k = q->property("ocpnios_actionkind").toInt();
        q->setStyleSheet(QString("QPushButton { background: transparent; color: %1; border: none;"
                                 " text-align: left; padding: 10px 0px; font-weight: normal; }"
                                 "QPushButton:pressed { color: %2; }"
                                 "QPushButton:disabled { color: %3; }")
                             .arg(k == 2 ? red : blue, dark ? "#8d8d93" : "#6d6d72", grey));
        continue;
      }
      if (!q || b->GetLabel().empty() ||
          q->property("ocpnios_nav").toBool() || q->property("ocpnios_plainbtn").toBool() ||
          q->property("ocpnios_colored").toBool() || !q->styleSheet().isEmpty() ||
          b->GetId() == wxID_OK || b->GetId() == wxID_CANCEL || b->GetId() == wxID_APPLY)
        continue;
      const int k = kind(b);
      q->setProperty("ocpnios_actionkind", k);
      wxString label = b->GetLabel();
      label.Trim();
      while (label.EndsWith(".") || label.EndsWith(wxString::FromUTF8("\u2026")))
        label.RemoveLast();
      label.Trim();
      if (k == 1) label = "+  " + label;
      if (label != b->GetLabel()) b->SetLabel(label);
      q->setProperty("ocpnios_actionrow", true);
      q->setStyleSheet(QString("QPushButton { background: transparent; color: %1; border: none;"
                               " text-align: left; padding: 10px 0px; font-weight: normal; }"
                               "QPushButton:pressed { color: %2; }"
                               "QPushButton:disabled { color: %3; }")
                           .arg(k == 2 ? red : blue, dark ? "#8d8d93" : "#6d6d72", grey));
      b->SetMinSize(wxSize(-1, 44));
      b->SetMaxSize(wxSize(-1, -1));
      b->InvalidateBestSize();
      if (wxSizer* cs = b->GetContainingSizer()) {
        auto* bs = dynamic_cast<wxBoxSizer*>(cs);
        if (bs && bs->GetOrientation() == wxHORIZONTAL) {
          bool onlyButtons = true;
          for (wxSizerItem* it : bs->GetChildren())
            if (!it->IsSpacer() && !(it->IsWindow() && dynamic_cast<wxButton*>(it->GetWindow())))
              onlyButtons = false;
          if (onlyButtons) rows.insert(bs);
        } else if (wxSizerItem* it = cs->GetItem(b)) {
          // The 44 pt row is the spacing; no extra border above and below.
          it->SetFlag((it->GetFlag() | wxEXPAND) &
                      ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT | wxTOP | wxBOTTOM));
          it->SetProportion(0);
          // A column of only buttons (Chart Files: Add, Remove, Compress): no spacers
          // between the rows either.
          bool onlyButtons = true;
          for (wxSizerItem* x : cs->GetChildren())
            if (!x->IsSpacer() && !(x->IsWindow() && dynamic_cast<wxButton*>(x->GetWindow())))
              onlyButtons = false;
          if (onlyButtons)
            for (wxSizerItem* x : cs->GetChildren())
              if (x->IsSpacer()) {
                x->SetMinSize(wxSize(0, 0));
                x->SetProportion(0);
              }
        }
      }
      changed = true;
    }
  };
  visit(root);
  for (wxBoxSizer* bs : rows) {
    bs->SetOrientation(wxVERTICAL);
    for (wxSizerItem* it : bs->GetChildren()) {
      it->SetProportion(0);
      it->SetFlag((it->GetFlag() | wxEXPAND) &
                  ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT | wxTOP | wxBOTTOM));
    }
    // The row itself over the full width of its card.
    std::function<void(wxSizer*)> widen = [&](wxSizer* sz) {
      for (wxSizerItem* it : sz->GetChildren()) {
        if (!it->IsSizer()) continue;
        if (it->GetSizer() == bs) it->SetFlag(it->GetFlag() | wxEXPAND);
        else widen(it->GetSizer());
      }
    };
    if (root->GetSizer()) widen(root->GetSizer());
  }
  if (changed) root->Layout();
}

// Grids "label | field | unit" (Vector Chart Display: Shallow Depth [6.56] feet): the
// field stood in the middle of the row and the unit at the far right. As an iOS form
// row: label left, field and unit together on the right.
static std::set<wxSizer*> g_unitGrids;
static void UnitGrids(wxWindow* root) {
  std::vector<std::pair<wxSizer*, wxSizerItem*>> grids;
  auto isField = [](wxSizerItem* it) {
    wxWindow* w = it->IsWindow() ? it->GetWindow() : nullptr;
    return w && (dynamic_cast<wxTextCtrl*>(w) || dynamic_cast<wxSpinCtrl*>(w) ||
                 // Weather Routing constraints: "Max Swell [20.0] meters"
                 dynamic_cast<wxSpinCtrlDouble*>(w));
  };
  auto isText = [](wxSizerItem* it) {
    return it->IsWindow() && dynamic_cast<wxStaticText*>(it->GetWindow());
  };
  // One row "text [field] text [field] text" (Weather Routing cyclones: "Within [1]
  // months [0] days") ran off the screen: two unit rows, the second without a label.
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!fg || g_unitGrids.count(fg) || fg->GetCols() != 5 || fg->GetItemCount() != 5) return;
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    if (!isText(v[0]) || !isField(v[1]) || !isText(v[2]) || !isField(v[3]) || !isText(v[4]))
      return;
    std::vector<wxWindow*> w;
    for (wxSizerItem* it : v) w.push_back(it->GetWindow());
    const int flag = v[0]->GetFlag(), border = v[0]->GetBorder();
    fg->Clear(false);
    fg->SetCols(3);
    auto* blank = new wxStaticText(w[0]->GetParent(), wxID_ANY, wxEmptyString);
    for (wxWindow* x : {w[0], w[1], w[2], static_cast<wxWindow*>(blank), w[3], w[4]})
      fg->Add(x, 0, flag | wxALIGN_CENTER_VERTICAL, border);
  });
  ForEachSizer(root, [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      auto* fg = it->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(it->GetSizer()) : nullptr;
      if (!fg || g_unitGrids.count(fg)) continue;
      // Also one row with a growing number of columns (Weather Routing options: each
      // "Tacking Time [0] seconds" a grid of its own).
      // Possibly already spread over more rows by ReflowSections (its marker -1000).
      const auto orig = g_origLayout.find(fg);
      const bool oneRow = (fg->GetRows() == 1 && fg->GetCols() == 0) ||
                          (orig != g_origLayout.end() && orig->second == -1000);
      if (oneRow && fg->GetItemCount() == 3) {
        std::vector<wxSizerItem*> r(fg->GetChildren().begin(), fg->GetChildren().end());
        if (isText(r[0]) && isField(r[1]) && isText(r[2])) {
          for (int c = 2; c >= 0; c--)
            if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
          fg->SetRows(0);
          fg->SetCols(3);
          if (orig != g_origLayout.end()) g_origLayout.erase(orig);  // stays a unit row
        }
      }
      if (fg->GetCols() != 3) continue;
      std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
      if (v.empty() || v.size() % 3) continue;
      bool ok = true;
      // A row without unit has an empty cell there (Weather Routing: "Wind vs Current"),
      // a second row of the same label none in front (batch: "For [0] days / [0]
      // hours"), and a value shown as text is a row too (batch: "Starting | N/A").
      int fields = 0;
      for (size_t i = 0; ok && i < v.size(); i += 3) {
        ok = (isText(v[i]) || v[i]->IsSpacer()) && (isField(v[i + 1]) || isText(v[i + 1])) &&
             (isText(v[i + 2]) || v[i + 2]->IsSpacer());
        if (ok && isField(v[i + 1])) fields++;
      }
      if (fields == 0) ok = false;
      if (ok) grids.push_back({sz, it});
    }
  });
  // One unit width for the window: the fields of all unit rows one below the other.
  int unitAll = 0;
  for (auto& [parent, gi] : grids) {
    size_t k = 0;
    for (wxSizerItem* c : gi->GetSizer()->GetChildren())
      if (k++ % 3 == 2 && c->IsWindow()) unitAll = std::max(unitAll, c->GetWindow()->GetBestSize().x);
  }
  for (auto& [parent, gi] : grids) {
    auto* fg = static_cast<wxFlexGridSizer*>(gi->GetSizer());
    g_unitGrids.insert(fg);
    g_sectionGrids.insert(fg);  // done here, FormGrids leaves it alone
    gi->SetFlag((gi->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
    // The column the rows are in grows with the card (Weather Routing options: with
    // broken labels the block became narrower than its card, the switches moved in).
    if (auto* pg = dynamic_cast<wxFlexGridSizer*>(parent))
      if (pg->GetEffectiveColsCount() == 1 && !pg->IsColGrowable(0)) pg->AddGrowableCol(0);
    // Beside a column of buttons (Weather Routing batch: "Once, Daily, Weekly,
    // Monthly"): on a phone the rows over the width and the buttons below them, each
    // as wide as the column.
    if (auto* pg = dynamic_cast<wxFlexGridSizer*>(parent);
        pg && pg->GetCols() == 2 && pg->GetItemCount() == 2 && root->GetClientSize().x > 0 &&
        root->GetClientSize().x < 600) {
      wxSizerItem* other = pg->GetItem((size_t)1) == gi ? pg->GetItem((size_t)0)
                                                        : pg->GetItem((size_t)1);
      auto* bf = other && other->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(other->GetSizer())
                                           : nullptr;
      bool buttons = bf && bf->GetEffectiveColsCount() == 1 && bf->GetItemCount() > 0;
      if (buttons)
        for (wxSizerItem* b : bf->GetChildren())
          if (!b->IsWindow() || !dynamic_cast<wxButton*>(b->GetWindow())) buttons = false;
      if (buttons) {
        for (int c = 1; c >= 0; c--)
          if (pg->IsColGrowable(c)) pg->RemoveGrowableCol(c);
        pg->SetCols(1);
        pg->AddGrowableCol(0);
        for (wxSizerItem* k : pg->GetChildren()) k->SetFlag(k->GetFlag() | wxEXPAND);
        if (!bf->IsColGrowable(0)) bf->AddGrowableCol(0);
        for (wxSizerItem* b : bf->GetChildren()) b->SetFlag(b->GetFlag() | wxEXPAND);
        // On the edges of the card above them (the buttons keep their own 5).
        other->SetFlag(other->GetFlag() | wxLEFT | wxRIGHT);
        other->SetBorder(std::max(0, kCardSide - 5));
      }
    }
    const int vb = ValueRightBorder(parent, gi);
    std::vector<wxWindow*> wins;
    // The labels keep their own left border (Weather Routing constraints: 5): without
    // it they stood closer to the card edge than the rows of the other cards.
    int labelB = 0;
    {
      wxSizerItem* first = fg->GetItem((size_t)0);
      if (first && (first->GetFlag() & wxLEFT)) labelB = first->GetBorder();
    }
    for (wxSizerItem* it : fg->GetChildren()) wins.push_back(it->GetWindow());
    fg->Clear(false);  // windows stay; the empty cells (spacers) go
    for (size_t i = 0; i < wins.size(); i += 3) {
      wxWindow* any = wins[i + 1];
      if (!wins[i]) wins[i] = new wxStaticText(any->GetParent(), wxID_ANY, wxEmptyString);
      if (!wins[i + 2]) wins[i + 2] = new wxStaticText(any->GetParent(), wxID_ANY, wxEmptyString);
    }
    for (int c = fg->GetCols() - 1; c >= 0; c--)
      if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
    fg->SetCols(2);
    fg->AddGrowableCol(0);
    int fieldW = 0;
    for (size_t i = 1; i < wins.size(); i += 3) {
      if (dynamic_cast<wxStaticText*>(wins[i])) continue;  // a value as text keeps its size
      wins[i]->SetMinSize(wxSize(-1, wins[i]->GetMinSize().y));
      wins[i]->SetMaxSize(wxSize(-1, -1));
      wins[i]->InvalidateBestSize();
      fieldW = std::max(fieldW, wins[i]->GetBestSize().x);
    }
    fieldW = std::min(std::max(fieldW, 70), 84);
    // Units equally wide ("degrees", "knots", "meters"): the fields one below the other.
    int unitW = unitAll;
    for (size_t i = 2; i < wins.size(); i += 3) unitW = std::max(unitW, wins[i]->GetBestSize().x);
    for (size_t i = 0; i + 2 < wins.size(); i += 3) {
      // The label was broken while the field was still wide (Weather Routing
      // constraints: "Max. / ware / wind"): from its original text again, broken only
      // where the room left of field and unit asks for it.
      {
        if (wins[i]->GetName().StartsWith("ocpnios:")) {
          wins[i]->SetLabel(ocpnios_OrigLabel(wins[i]));
          wins[i]->InvalidateBestSize();
        }
        const int client = root->GetClientSize().x;
        const int room = client - 2 * (kCardSide + kCardInner) - fieldW - unitW - 8 - vb -
                         labelB - 12;
        // As wide as Qt draws it (the wx measure is the desktop letter).
        const int need = wins[i]->GetHandle() ? wins[i]->GetHandle()->sizeHint().width()
                                              : wins[i]->GetBestSize().x;
        if (client > 0 && room >= 60 && need > room) FitText(wins[i], room);
      }
      fg->Add(wins[i], 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | (labelB ? wxLEFT : 0), labelB);
      if (auto* ql = qobject_cast<QLabel*>(wins[i]->GetHandle()))
        ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      // A value as text without unit ("Starting | N/A"): at the end of the row, no room
      // for a unit.
      const bool textValue = dynamic_cast<wxStaticText*>(wins[i + 1]) &&
                             wins[i + 2]->GetLabel().empty();
      wins[i + 2]->SetMinSize(wxSize(textValue ? 0 : unitW, -1));
      auto* row = new wxBoxSizer(wxHORIZONTAL);
      if (!dynamic_cast<wxStaticText*>(wins[i + 1])) {
        wins[i + 1]->SetMinSize(wxSize(fieldW, wins[i + 1]->GetMinSize().y));
        wins[i + 1]->SetMaxSize(wxSize(fieldW, -1));
      }
      row->Add(wins[i + 1], 0, wxALIGN_CENTER_VERTICAL);
      row->Add(wins[i + 2], 0, wxALIGN_CENTER_VERTICAL | wxLEFT, textValue ? 0 : 8);
      fg->Add(row, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL | wxRIGHT, vb);
      row->GetItem((size_t)0)->SetFlag(wxALIGN_CENTER_VERTICAL | wxTOP | wxBOTTOM);
      row->GetItem((size_t)0)->SetBorder(4);
    }
  }
  // Unit rows straight on a page, not in a group box (Weather Routing batch: "For [0]
  // days"): a card of their own, as the other rows on iOS. Not in Settings, whose
  // pages draw their own section cards.
  const wxWindow* optionsWin = reinterpret_cast<wxWindow*>(g_options);  // wxDialog first base
  for (auto& [parent, gi] : grids) {
    wxWindow* any = FirstWindowIn(gi->GetSizer());
    if (!any || dynamic_cast<wxStaticBox*>(any->GetParent()) ||
        wxGetTopLevelParent(any) == optionsWin)
      continue;
    gi->SetFlag(wxEXPAND | wxALL);
    gi->SetBorder(kCardSide + kCardInner);
    ocpnios_LooseSwitchCard(gi, any);
  }
  if (!grids.empty()) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
}

void ocpnios_FormGrids(wxWindow* root) {
  UnitGrids(root);
  auto isValue = [](wxSizerItem* it) {
    if (!it || !it->IsWindow() || !it->IsShown()) return false;
    wxWindow* w = it->GetWindow();
    if (dynamic_cast<wxStaticText*>(w) || dynamic_cast<wxCheckBox*>(w)) return false;
    if (!w->GetHandle() || w->GetBestSize().y > 60) return false;
    // Kleurkiezer (WR-instellingen "Kleur cursorroute"): ook een waarde rechts.
    return dynamic_cast<wxChoice*>(w) || dynamic_cast<wxTextCtrl*>(w) ||
           dynamic_cast<wxSpinCtrl*>(w) || dynamic_cast<wxButton*>(w) ||
           dynamic_cast<wxComboBox*>(w) || dynamic_cast<wxPickerBase*>(w);
  };
  auto isLabel = [](wxSizerItem* it) {
    return it && it->IsWindow() && dynamic_cast<wxStaticText*>(it->GetWindow()) &&
           !it->GetWindow()->GetLabel().Strip(wxString::both).empty();
  };
  // Raster → (oudersizer, item) om de rand van het raster te kennen.
  std::vector<std::pair<wxSizer*, wxSizerItem*>> grids;
  ForEachSizer(root, [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      auto* fg = it->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(it->GetSizer()) : nullptr;
      if (!fg || g_sectionGrids.count(fg)) continue;
      const int cols = fg->GetEffectiveColsCount();
      if (cols != 1 && cols != 2) continue;
      std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
      bool any = false;
      for (size_t i = 0; i + 1 < v.size(); i += cols == 2 ? 2 : 1)
        if (isLabel(v[i]) && isValue(v[i + 1])) any = true;
      if (any) grids.push_back({sz, it});
    }
  });
  // Switches in a one-column grid that keep their desktop side border (Weather Routing
  // settings: "Display Cursor Route" etc. with wxALL 5 under the colour and thickness
  // rows) sit at a larger card inset than the form rows; the labels and values stood
  // 6 pt outside them. All form rows and check lists on that sheet take the same inset.
  // (Dropping the switch border instead let the edge margins pass push the switches
  // further in.)
  int sheetIndent = 0;
  for (auto& [parent, gi] : grids)
    for (wxSizerItem* o : parent->GetChildren()) {
      auto* og = (o != gi && o->IsSizer()) ? dynamic_cast<wxFlexGridSizer*>(o->GetSizer()) : nullptr;
      if (!og || og->GetEffectiveColsCount() != 1 || og->GetItemCount() == 0) continue;
      bool all = true;
      int b = 0;
      for (wxSizerItem* c : og->GetChildren()) {
        if (!c->IsWindow() || !dynamic_cast<wxCheckBox*>(c->GetWindow()) ||
            !(c->GetFlag() & wxLEFT)) { all = false; break; }
        b = c->GetBorder();
      }
      if (all && b > 0) sheetIndent = std::max(sheetIndent, b);
    }
  if (sheetIndent > 0) {
    std::function<void(wxWindow*)> lists = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (dynamic_cast<wxCheckListBox*>(c))
          if (auto* lw = qobject_cast<QListWidget*>(c->GetHandle()))
            if (!lw->property("ocpnios_sheetindent").toBool()) {
              lw->setProperty("ocpnios_sheetindent", true);
              // The list draws its own card: on the same edges as the other cards
              // (it stood 7 pt wider on each side), its rows at the sheet's inset.
              int x = 0;
              for (wxWindow* a = c; a && a != root; a = a->GetParent()) x += a->GetPosition().x;
              wxSizer* cs = c->GetContainingSizer();
              wxSizerItem* ci = cs ? cs->GetItem(c) : nullptr;
              int shift = 0;
              if (ci && x < kCardSide) {
                shift = kCardSide - x;
                const int b = SideBorderOf(ci);
                ci->SetFlag(ci->GetFlag() | wxLEFT | wxRIGHT);
                ci->SetBorder(b + shift);
              }
              lw->setStyleSheet(lw->styleSheet() +
                                QString("QListWidget::item { padding-left: %1px; }")
                                    .arg(std::max(4, 12 + sheetIndent - shift)));
            }
        lists(c);
      }
    };
    lists(root);
  }
  bool changed = false;
  for (auto& [parent, gi] : grids) {
    auto* fg = static_cast<wxFlexGridSizer*>(gi->GetSizer());
    if (!g_sectionGrids.insert(fg).second) continue;
    const int cols = fg->GetEffectiveColsCount();
    gi->SetFlag((gi->GetFlag() | wxEXPAND) & ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT));
    int vb = ValueRightBorder(parent, gi);
    // Schakelaarregels in dezelfde groep tekenen hun tekst 6 pt binnen de rand
    // (RowSwitch): labels van invulregels even ver inspringen, anders stonden ze ernaast
    // net verschoven (WR-instellingen, 11 nov 2026).
    std::function<bool(wxSizer*)> hasSwitch = [&](wxSizer* sz) {
      for (wxSizerItem* c : sz->GetChildren()) {
        if (c->IsWindow() && dynamic_cast<wxCheckBox*>(c->GetWindow())) return true;
        if (c->IsSizer() && c->GetSizer() != fg && hasSwitch(c->GetSizer())) return true;
      }
      return false;
    };
    // RowSwitch tekent zijn tekst op x = 0 van de schakelaar (niet meer 6 pt binnen de
    // rand): de labels stonden 6 pt rechts van de schakelaarteksten (Eigen Schip, AIS,
    // Routes; Xander 24 nov 2026 "niet goed uitgelijnd").
    const int labelIndent = sheetIndent;
    vb += sheetIndent;
    // A grid with a left border only (Weather Routing: the thread count) on such a
    // sheet: the same room on the right, so its value lines up with the others.
    if (sheetIndent && (gi->GetFlag() & wxLEFT) && !(gi->GetFlag() & wxRIGHT))
      vb += gi->GetBorder();
    (void)hasSwitch;
    std::vector<wxWindow*> fields;  // invulvakjes: even breed
    std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
    // Eén regel "label | tekstveld" (Filter in Routebeheer): een zoekregel, het veld vult
    // de rest van de breedte. Rechts op eigen breedte was het een vakje van 40 pt
    // (Markeringen, iPhone 12 nov 2026).
    // Alleen bij een kort label: "Toon markeringspunten alleen bij kaartschaal kleiner
    // dan 1:" en "Straal van aankomstcirkel" zijn invulregels met de waarde rechts (het
    // veld stond midden in de regel, Xander 24 nov 2026).
    const bool searchRow = cols == 2 && v.size() == 2 && isLabel(v[0]) &&
                           dynamic_cast<wxTextCtrl*>(v[1]->GetWindow()) &&
                           !dynamic_cast<wxSpinCtrl*>(v[1]->GetWindow()) &&
                           v[0]->GetWindow()->GetBestSize().x < 120;
    // Eén regel "lang label | veld" (Toon markeringspunten alleen bij kaartschaal kleiner
    // dan 1: [0]): naast het veld brak het label per woord af. Het label over de volle
    // breedte, het veld eronder rechts, zoals de regel met schakelaar erboven.
    if (cols == 2 && v.size() == 2 && !searchRow && isLabel(v[0]) && isValue(v[1]) &&
        !dynamic_cast<wxChoice*>(v[1]->GetWindow()) && root->GetClientSize().x > 0 &&
        v[0]->GetWindow()->GetBestSize().x > root->GetClientSize().x * 55 / 100) {
      wxWindow* lw = v[0]->GetWindow();
      wxWindow* rw = v[1]->GetWindow();
      fg->Detach(lw);
      fg->Detach(rw);
      if (fg->IsColGrowable(1)) fg->RemoveGrowableCol(1);
      fg->SetCols(1);
      if (!fg->IsColGrowable(0)) fg->AddGrowableCol(0);
      fg->Add(lw, 0, wxEXPAND | wxLEFT, labelIndent);
      fg->Add(rw, 0, wxALIGN_RIGHT | wxRIGHT | wxTOP, vb);
      changed = true;
      continue;
    }
    for (size_t i = 0; i + 1 < v.size(); i += cols == 2 ? 2 : 1) {
      if (!isLabel(v[i]) || !isValue(v[i + 1])) continue;
      wxSizerItem* l = v[i];
      wxSizerItem* r = v[i + 1];
      l->SetFlag(wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | (labelIndent ? wxLEFT : 0));
      l->SetBorder(labelIndent);
      if (!searchRow &&
          (dynamic_cast<wxSpinCtrl*>(r->GetWindow()) || dynamic_cast<wxTextCtrl*>(r->GetWindow())))
        fields.push_back(r->GetWindow());
      l->SetProportion(0);
      // Geen vaste regelhoogte op het label: lange labels worden later afgebroken
      // (FitToWidth) en een vaste hoogte kapte de derde regel af (MMSI, 11 nov 2026).
      if (cols == 2) {
        if (auto* ql = qobject_cast<QLabel*>(l->GetWindow()->GetHandle()))
          ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      }
      r->SetFlag(searchRow ? (wxEXPAND | wxALIGN_CENTER_VERTICAL | wxRIGHT | wxLEFT)
                           : (wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL | wxRIGHT));
      r->SetBorder(searchRow ? std::max(vb, 8) : vb);
      r->SetProportion(0);
      if (searchRow) {
        r->GetWindow()->SetMinSize(wxSize(120, r->GetWindow()->GetMinSize().y));
        r->GetWindow()->SetMaxSize(wxSize(-1, -1));
      }
      // Kleurkiezer: geen grijs vlak om het kleurstaal en een regelhoogte zoals de
      // andere regels (WR-instellingen, 11 nov 2026).
      if (auto* pk = dynamic_cast<wxPickerBase*>(r->GetWindow())) {
        // wx tekent de achtergrond van de kiezer en zijn knop zelf (systeemgrijs).
        const bool dark = QCoreApplication::instance() &&
                          QCoreApplication::instance()->property("ocpnios_dark").toBool();
        const wxColour card = dark ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE;
        pk->SetBackgroundColour(card);
        for (wxWindow* k : pk->GetChildren()) k->SetBackgroundColour(card);
        pk->SetMinSize(wxSize(pk->GetMinSize().x, std::max(pk->GetMinSize().y, 40)));
      }
      if (QWidget* q = r->GetWindow()->GetHandle()) {
        if (qobject_cast<QComboBox*>(q)) {
          q->setProperty("ocpnios_formlabel", l->GetWindow()->GetBestSize().x);
          MarkFormValue(q);
          q->style()->unpolish(q);
          q->style()->polish(q);
        }
      }
      changed = true;
    }
    // Invulvakjes in één raster even breed (Lijndikte 4/2/0 en Windpijlen 2 waren
    // verschillend breed, WR-instellingen 11 nov 2026).
    int fieldWidth = 0;
    if (fields.size() > 1) {
      int w = 0;
      for (wxWindow* f : fields) {
        f->SetMinSize(wxSize(-1, f->GetMinSize().y));
        f->SetMaxSize(wxSize(-1, -1));
        f->InvalidateBestSize();
        w = std::max(w, f->GetBestSize().x);
      }
      w = std::min(w, 120);
      if (w > 0)
        for (wxWindow* f : fields) {
          f->SetMinSize(wxSize(w, f->GetMinSize().y));
          f->SetMaxSize(wxSize(w, -1));
        }
      fieldWidth = w;
    }
    // A colour picker as wide as the fields under it (Weather Routing settings): its
    // desktop width made the value column, and so the whole grid, wider than the card
    // left room for, and the rows lost their card inset.
    if (fieldWidth > 0)
      for (wxSizerItem* it : fg->GetChildren())
        if (auto* pk = it->IsWindow() ? dynamic_cast<wxPickerBase*>(it->GetWindow()) : nullptr) {
          pk->SetMinSize(wxSize(fieldWidth, pk->GetMinSize().y));
          pk->SetMaxSize(wxSize(fieldWidth, -1));
          if (wxControl* pc = pk->GetPickerCtrl()) {
            pc->SetMinSize(wxSize(fieldWidth, pc->GetMinSize().y));
            pc->SetMaxSize(wxSize(fieldWidth, -1));
          }
        }
    for (int c = fg->GetCols() - 1; c >= 0; c--)
      if (fg->IsColGrowable(c)) fg->RemoveGrowableCol(c);
    fg->AddGrowableCol(cols - 1);
    // Room between the rows for the separator line (it went through the text).
    if (fg->GetVGap() < 10) fg->SetVGap(10);
  }
  if (changed) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }

}

// Pagina zonder groepen of secties (Instellingen › Uitgebreid): alles op één witte kaart
// met de gewone marges, zoals de andere pagina's (Xander, 10 nov 2026: nog desktop).
void ocpnios_PlainPageCard(wxWindow* root) {
  auto* sw = dynamic_cast<wxScrolledWindow*>(root);
  wxSizer* top = root->GetSizer();
  if (!sw || !top) return;
  // Een pagina met een tabbladvenster (Kaart-downloader van een plugin) niet: de kaart om
  // de buitenste sizer maakte die breder dan het scherm.
  // Ook dieper (Kaart-downloader: het tabbladvenster zit in het pluginpaneel; de kaart gaf
  // een witte rand om een grijs paneel, iPhone 11 nov 2026).
  // Ook niet bij een eigen schuiflijst in de pagina (Plugins: de pluginlijst tekent zelf
  // iOS-kaarten op grijs; de kaart eromheen gaf een witte rand, iPhone 11 nov 2026).
  std::function<bool(wxWindow*)> hasBook = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      // A list inside a group box (Vector Chart Display: "User Standard Objects") is
      // already a card; it kept the switches and depth fields above it off a card.
      const bool boxedList = dynamic_cast<wxScrolledWindow*>(c) &&
                             dynamic_cast<wxStaticBoxSizer*>(c->GetContainingSizer());
      if (dynamic_cast<wxBookCtrlBase*>(c) ||
          (dynamic_cast<wxScrolledWindow*>(c) && !boxedList) ||
          (!c->IsTopLevel() && hasBook(c)))
        return true;
    }
    return false;
  };
  if (hasBook(root)) return;
  wxWindow* any = FirstWindowIn(top);
  // Het tekenvlak is de ouder van de onderdelen (bij wxQt het binnenvlak van het
  // schuifvenster, niet het venster zelf).
  QWidget* q = any && any->GetHandle() ? any->GetHandle()->parentWidget() : nullptr;
  if (!q || q->property("ocpnios_plaincard").toBool()) return;
  // Al kaarten of groepsvakken: niets doen.
  if (q->property("ocpnios_cards").isValid()) return;
  bool hasBox = false;
  for (QWidget* c : q->findChildren<QWidget*>()) {
    if (c->property("ocpnios_cards").isValid()) return;
    if (qobject_cast<QGroupBox*>(c) && c->isVisibleTo(q)) hasBox = true;
  }
  if (hasBox) {
    // Losse instellingen naast een groepsvak (Vectorkaartweergave: schakelaars en keuzes
    // boven "Gebruikers voorkeur Objecten", 11 nov 2026 nog zonder kaart). Het groepsvak
    // is al een kaart; de rest per blok (tussen twee witregels) een eigen kaart, zoals de
    // secties in de Instellingen-app.
    std::function<bool(wxSizer*)> hasStatic = [&](wxSizer* x) {
      for (wxSizerItem* c : x->GetChildren())
        if (c->IsSizer() && (dynamic_cast<wxStaticBoxSizer*>(c->GetSizer()) ||
                             hasStatic(c->GetSizer())))
          return true;
      return false;
    };
    // De verticale sizer waarin het groepsvak tussen de losse onderdelen staat.
    wxBoxSizer* col = nullptr;
    for (wxSizer* x = top; x;) {
      auto* bs = dynamic_cast<wxBoxSizer*>(x);
      if (bs && bs->GetOrientation() == wxVERTICAL && !dynamic_cast<wxStaticBoxSizer*>(x)) {
        col = bs;
        break;
      }
      wxSizer* next = nullptr;
      for (wxSizerItem* c : x->GetChildren())
        if (c->IsSizer() && hasStatic(c->GetSizer()) &&
            !dynamic_cast<wxStaticBoxSizer*>(c->GetSizer()))
          next = c->GetSizer();
      x = next;
    }
    if (!col) return;
    auto isBreak = [&](wxSizerItem* it) {
      if (it->IsSpacer() || !it->IsShown()) return true;
      // A note under a card (ocpnios_footnote) is grey text on the page, not a card of
      // its own (Display > Advanced: the notes looked like cards overlapping the others).
      if (it->IsWindow() && it->GetWindow()->GetHandle() &&
          (it->GetWindow()->GetHandle()->property("ocpnios_footnote").toBool() ||
           // A list that draws its own card (Charts and Tides: the rows to the other
           // pages, nav_list.cpp): no second card around it.
           it->GetWindow()->GetHandle()->property("ocpnios_owncard").toBool()))
        return true;
      // Een paneel met een eigen groepsvak (Geluiden: per alarm een paneel) is zelf al
      // een kaart; een witte kaart eromheen gaf kaarten in kaarten (iPhone 11 nov 2026).
      if (it->IsWindow() && it->GetWindow()->GetHandle())
        for (QGroupBox* gb : it->GetWindow()->GetHandle()->findChildren<QGroupBox*>())
          if (gb->isVisibleTo(it->GetWindow()->GetHandle())) return true;
      if (it->IsSizer())
        return dynamic_cast<wxStaticBoxSizer*>(it->GetSizer()) != nullptr ||
               hasStatic(it->GetSizer());
      return false;
    };
    // Blokken verzamelen: opeenvolgende onderdelen zonder witregel of groepsvak.
    std::vector<std::vector<wxSizerItem*>> runs;
    std::vector<wxSizerItem*> cur;
    for (wxSizerItem* it : col->GetChildren()) {
      if (isBreak(it)) {
        if (!cur.empty()) runs.push_back(cur);
        cur.clear();
        continue;
      }
      // Lege tekst (de lege labelkolom van het oorspronkelijke raster): weg.
      if (it->IsWindow())
        if (auto* st = dynamic_cast<wxStaticText*>(it->GetWindow()))
          if (st->GetLabel().Strip(wxString::both).empty()) {
            st->Hide();
            continue;
          }
      cur.push_back(it);
    }
    if (!cur.empty()) runs.push_back(cur);
    if (runs.empty()) return;
    // Ruimte boven de eerste kaart (de lege kopregel is weg; de kaart plakte aan de titel).
    col->Insert(0, 0, 16);
    q->setProperty("ocpnios_plaincard", true);
    auto* painter = new CardPainter(q);
    q->installEventFilter(painter);
    q->setProperty("ocpnios_cards", QVariant::fromValue<QObject*>(painter));
    const int side = kCardSide + kCardInner - 6;
    for (auto& run : runs) {
      wxSizer* cardSizer = nullptr;
      std::vector<wxWindow*> rows;
      auto collectRows = [&](wxSizerItem* it) {
        if (it->IsWindow() && dynamic_cast<wxCheckBox*>(it->GetWindow()))
          rows.push_back(it->GetWindow());
        else if (it->IsSizer() && !dynamic_cast<wxFlexGridSizer*>(it->GetSizer()))
          for (wxSizerItem* c : it->GetSizer()->GetChildren())
            if (c->IsWindow() && c->IsShown() && dynamic_cast<wxCheckBox*>(c->GetWindow()))
              rows.push_back(c->GetWindow());
      };
      for (wxSizerItem* it : run) collectRows(it);
      if (run.size() == 1 && run[0]->IsSizer()) {
        // Eén raster of blok: zelf de kaart (raster houdt zijn lijntjes per regel).
        run[0]->SetFlag(run[0]->GetFlag() | wxLEFT | wxRIGHT | wxEXPAND);
        run[0]->SetBorder(side);
        cardSizer = run[0]->GetSizer();
      } else {
        // Meer onderdelen: samen in een nieuwe verticale sizer op dezelfde plaats.
        int pos = 0;
        for (wxSizerItem* c : col->GetChildren()) {
          if (c == run[0]) break;
          pos++;
        }
        auto* box = new wxBoxSizer(wxVERTICAL);
        for (wxSizerItem* it : run) {
          const int prop = it->GetProportion(), flag = it->GetFlag(), border = it->GetBorder();
          if (it->IsWindow()) {
            wxWindow* w = it->GetWindow();
            col->Detach(w);
            box->Add(w, prop, flag | wxEXPAND, border);
          } else {
            wxSizer* x = it->GetSizer();
            col->Detach(x);
            box->Add(x, prop, flag | wxEXPAND, border);
          }
        }
        col->Insert(pos, box, 0, wxLEFT | wxRIGHT | wxEXPAND, side);
        cardSizer = box;
      }
      painter->cards.push_back({nullptr, cardSizer, FirstWindowIn(cardSizer), rows});
    }
    root->Layout();
    sw->FitInside();
    q->update();
    return;
  }
  q->setProperty("ocpnios_plaincard", true);
  // Marge alleen links en rechts: de hele pagina in een omhullende sizer (een grotere
  // rand per onderdeel gold ook boven en onder; de regels liepen ver uit elkaar).
  auto* wrap = new wxBoxSizer(wxVERTICAL);
  root->SetSizer(wrap, false);
  wrap->AddSpacer(16);  // ruimte tussen titel en kaart (Uitgebreid: kaart plakte aan titel)
  wrap->Add(top, 1, wxEXPAND | wxLEFT | wxRIGHT, kCardSide + kCardInner - 6);
  auto* painter = new CardPainter(q);
  q->installEventFilter(painter);
  q->setProperty("ocpnios_cards", QVariant::fromValue<QObject*>(painter));
  painter->cards.push_back({nullptr, top, any, {}});
  root->Layout();
  sw->FitInside();
  q->update();
}

// Keuzerondjes naast elkaar ("Locale Tijd ○ UTC") als iOS-segmentknop: grijze strook,
// gekozen deel wit (Xander, 10 nov 2026: iOS-stijl overal).
void ocpnios_Segments(wxWindow* root) {
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  bool changed = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (!bs || bs->GetOrientation() != wxHORIZONTAL) return;
    std::vector<wxSizerItem*> radios;
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsWindow() && dynamic_cast<wxRadioButton*>(it->GetWindow()) && it->IsShown())
        radios.push_back(it);
    if (radios.size() < 2 || radios.size() > 5) return;
    // Room around each text: less when the texts together need the width of the card
    // (Weather Routing "Start from boat | Start position" in English with large text:
    // "Start positior").
    int pad = radios.size() >= 4 ? 6 : 16;
    int fontPx = 0;  // 0: the font of the style sheet
    int baseFontPx = 0;
    {
      int texts = 0;
      for (wxSizerItem* it : radios)
        if (QWidget* q = it->GetWindow()->GetHandle()) {
          q->ensurePolished();  // the font of the style sheet (Dynamic Type)
          // Measured in the letter before any shrinking here (kept on the button), else
          // the next pass found it fitting and made it large again.
          QFont f = q->font();
          int base = q->property("ocpnios_segbasepx").toInt();
          if (base <= 0) {
            base = QFontInfo(f).pixelSize();
            q->setProperty("ocpnios_segbasepx", base);
          }
          f.setPixelSize(base);
          baseFontPx = base;
          texts += QFontMetrics(f).horizontalAdvance(
              QString::fromUtf8(it->GetWindow()->GetLabel().utf8_str().data()));
        }
      const int n = static_cast<int>(radios.size());
      // In a group box: its width (the box is the card), else the card in the page.
      wxWindow* par = radios[0]->GetWindow()->GetParent();
      // The margin in the box: where the first segment starts (as much on the right).
      int margin = radios[0]->GetWindow()->GetPosition().x;
      if (margin <= 0 || margin > 60) margin = 12;
      // 6 per segment: the 4 + 2 that the width set below adds to text and padding (with
      // 4 the last segment lost a few pixels when the row was tight: "Bereik" with large
      // text in Polar's Filter page).
      const int avail = dynamic_cast<wxStaticBox*>(par) && par->GetClientSize().x > 0
                            ? par->GetClientSize().x - 2 * margin - 6 * n
                            : root->GetClientSize().x - 2 * (kCardSide + kCardInner) - 6 * n;
      if (root->GetClientSize().x > 0 && texts > 0)
        pad = std::max(3, std::min(pad, (avail - texts) / (2 * n)));
      // Still too wide with the least room: a smaller letter, as an iOS segmented
      // control does (at most down to 75%).
      if (texts > 0 && avail > 0 && texts + 2 * n * pad > avail) {
        const double f = std::max(0.75, double(avail - 2 * n * pad) / texts);
        if (baseFontPx > 0) fontPx = std::max(9, int(baseFontPx * f));
      }
    }
    for (size_t i = 0; i < radios.size(); i++) {
      wxSizerItem* it = radios[i];
      QWidget* q = it->GetWindow()->GetHandle();
      if (!q) continue;
      const bool first = i == 0, last = i + 1 == radios.size();
      const QString strip = dark ? "#2c2c2e" : "#e3e3e8";
      const QString sel = dark ? "#636366" : "#ffffff";
      const QString text = dark ? "#ffffff" : "#000000";
      const QString ss =
          QString("QRadioButton { background: %1; color: %3; border: 2px solid %1;"
                  " padding: 5px %6px; spacing: 0px;"
                  " border-top-left-radius: %4px; border-bottom-left-radius: %4px;"
                  " border-top-right-radius: %5px; border-bottom-right-radius: %5px; }"
                  "QRadioButton:checked { background: %2; border-radius: 8px; }"
                  "QRadioButton::indicator { width: 0px; height: 0px; image: none;"
                  " border: none; background: transparent; margin: 0px; }%7")
              .arg(strip, sel, text, first ? "9" : "0", last ? "9" : "0")
              // Four or five parts: less room around each text, so "Signal K" fits on
              // a narrow iPhone (13 mini) beside TCP, UDP and GPSD.
              .arg(pad)
              .arg(fontPx ? QString("QRadioButton { font-size: %1px; }").arg(fontPx) : QString());
      q->setProperty("ocpnios_segment", true);
      // A segment is one line: the wrap code may have broken it before it became a
      // segment ("Dit / apparaat" with large text, Own Ship, iPhone 27 Nov 2026).
      if (it->GetWindow()->GetLabel().Contains("\n")) {
        it->GetWindow()->SetLabel(ocpnios_OrigLabel(it->GetWindow()));
        changed = true;
      }
      if (q->styleSheet() != ss) {
        q->setStyleSheet(ss);
        changed = true;
      }
      // Segmenten tegen elkaar aan (CenterRowItems zette er 16 pt tussen).
      it->SetFlag(it->GetFlag() & ~(wxLEFT | wxRIGHT));
      // As wide as its text in the letter of the style sheet plus the room around it:
      // wx took the size from before the style sheet ("Start positior").
      if (baseFontPx > 0) {
        QFont f = q->font();
        f.setPixelSize(fontPx ? fontPx : baseFontPx);
        const int need =
            QFontMetrics(f).horizontalAdvance(
                QString::fromUtf8(it->GetWindow()->GetLabel().utf8_str().data())) +
            2 * pad + 4 + 2;
        it->GetWindow()->SetMinSize(wxSize(need, it->GetWindow()->GetMinSize().y));
      }
      it->GetWindow()->InvalidateBestSize();
    }
  });
  if (changed) root->Layout();
}

// Groepsvakken (wxStaticBox, op iOS een QGroupBox die als witte kaart getekend wordt):
// links en rechts op dezelfde afstand van de rand als de andere kaarten (16 pt); stonden
// op 5 pt (Schermindeling, iPad 10 nov 2026). Schakelaars erin als iOS-regels met een
// lijntje ertussen.
namespace {

// A thin separator line (iOS: one pixel) on top of the rows of a card.
class HairLine : public QWidget {
 public:
  explicit HairLine(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    p.setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6));
    p.drawLine(QPointF(0, 0.5), QPointF(width(), 0.5));
  }
};

// A group box card one row high (Weather Routing statistics: "Overall: Run Time"):
// Qt drops the rounding of a style sheet border radius larger than half the box, and
// the card became a square white band. A radius that fits.
class BoxRadius : public QObject {
 public:
  explicit BoxRadius(QGroupBox* box) : QObject(box), m_box(box) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize || ev->type() == QEvent::Show) Fit();
    return false;
  }
  void Fit() {
    // Only its own part of the box's style sheet: replacing all of it also removed the
    // "margin-top: 0" of a card without a heading (options_ios.cpp PlainCard, Watchdog,
    // Climatology), and the card's frame dropped 30 pt below its rows (Settings > Screen:
    // the Language row stood above an empty strip, Xander 28 Nov 2026).
    QString ss = m_box->styleSheet();
    const bool plain = ss.contains("margin-top: 0px");
    const int top = plain ? 0 : std::max(30, ocpnios_TextPx(17) + 13);  // the sheet style
    const int body = m_box->height() - top;
    const int r = body > 0 ? std::min(24, body / 2 - 1) : 24;
    if (r == m_r) return;
    m_r = r;
    const int cut = ss.indexOf("/*ocpnios-radius*/");
    if (cut >= 0) {
      const int end = ss.indexOf("}", cut);
      ss.remove(cut, end >= 0 ? end - cut + 1 : ss.size() - cut);
    }
    if (r < 24) ss += QString("/*ocpnios-radius*/QGroupBox { border-radius: %1px; }").arg(r);
    m_box->setStyleSheet(ss);
  }

 private:
  QGroupBox* m_box;
  int m_r = 24;
};

void FitBoxRadii(QWidget* q) {
  for (QGroupBox* gb : q->findChildren<QGroupBox*>()) {
    if (gb->property("ocpnios_boxradius").toBool()) continue;
    gb->setProperty("ocpnios_boxradius", true);
    auto* br = new BoxRadius(gb);
    gb->installEventFilter(br);
    br->Fit();
  }
}

class BoxLines : public QObject {
 public:
  BoxLines(QWidget* box, std::vector<wxWindow*> rows, wxStaticBoxSizer* sb = nullptr)
      : QObject(box), m_rows(std::move(rows)), m_sb(sb) {}
  // Its lines are on the page, not in the card: they go with it (Settings > Plugins
  // makes its cards again; the old lines stayed on the plugin's page).
  ~BoxLines() override {
    for (auto& l : m_lines)
      if (l) l->deleteLater();
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Paint || m_busy) return false;
    auto* box = static_cast<QWidget*>(obj);
    m_busy = true;
    QCoreApplication::sendEvent(box, ev);  // eerst de kaart zelf
    m_busy = false;
    QPainter p(box);
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    p.setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6));
    // All rows of the group, also those with a value on the right (review point 7: Eigen
    // Schip had lines only between switches).
    if (m_sb && m_sb->GetStaticBox() && m_sb->GetStaticBox()->GetHandle() == box) {
      // Rows from where their widgets are on screen now (host coordinates), not from the
      // sizer: the sizer does not know the page scrolled, nor a label that wraps to two
      // lines. Widgets that overlap vertically are one row.
      QWidget* host = box->parentWidget();
      std::vector<std::pair<int, int>> spans;
      std::function<void(wxSizer*)> collect = [&](wxSizer* sz) {
        for (wxSizerItem* it : sz->GetChildren()) {
          if (!it->IsShown()) continue;
          if (it->IsSizer()) {
            // Lines that belong together (Settings > About: the version and below it the
            // port's commit): one row, no line between them.
            wxWindow* f = FirstWindowIn(it->GetSizer());
            QWidget* fq = f ? f->GetHandle() : nullptr;
            if (fq && fq->property("ocpnios_onerow").toBool() && host && fq->isVisible()) {
              // Also what is in a group inside it (Chart Display: a label above a slider
              // and its value).
              int top = INT_MAX, bot = INT_MIN;
              std::function<void(wxSizer*)> span = [&](wxSizer* g) {
                for (wxSizerItem* c : g->GetChildren()) {
                  if (c->IsSizer()) span(c->GetSizer());
                  if (!c->IsWindow() || !c->GetWindow()->GetHandle() ||
                      !c->GetWindow()->GetHandle()->isVisible())
                    continue;
                  QWidget* cq = c->GetWindow()->GetHandle();
                  const QPoint tl = cq->mapTo(host, QPoint(0, 0));
                  top = std::min(top, tl.y());
                  bot = std::max(bot, tl.y() + cq->height() - 1);
                }
              };
              span(it->GetSizer());
              if (top < bot) spans.push_back({top, bot});
              continue;
            }
            collect(it->GetSizer());
          } else if (it->IsWindow()) {
            QWidget* q = it->GetWindow()->GetHandle();
            // A container taller than two rows (a panel around several controls) is not
            // a row: it joined the rows it covers into one, without lines between them.
            // A control is a row however tall: with large text a switch or a label of
            // three lines is over 90 pt, and lines were drawn through it.
            const bool container = !dynamic_cast<wxControl*>(it->GetWindow());
            if (!q || !q->isVisible() || q->height() <= 4 || (container && q->height() > 90) ||
                !host)
              continue;
            const QPoint tl = q->mapTo(host, QPoint(0, 0));
            spans.push_back({tl.y(), tl.y() + q->height() - 1});
          }
        }
      };
      collect(m_sb);
      std::sort(spans.begin(), spans.end());
      std::vector<std::pair<int, int>> rows;
      for (const auto& sp : spans) {
        if (!rows.empty() && sp.first < rows.back().second - 4)
          rows.back().second = std::max(rows.back().second, sp.second);
        else
          rows.push_back(sp);
      }
      size_t used = 0;
      const int left = box->mapTo(host ? host : box, QPoint(16, 0)).x();
      for (size_t k = 1; host && k < rows.size(); k++) {
        const int ly = (rows[k - 1].second + rows[k].first + 1) / 2;
        if (used == m_lines.size()) {
          auto* l = new HairLine(host);
          m_lines.push_back(l);
        }
        QWidget* l = m_lines[used++];
        if (!l) continue;
        // To the front only when it is behind its card: raise() on every paint of the
        // card made Qt paint the card again, without end (iPad, 28 Nov 2026: Settings at
        // 100 % CPU while a long page was open).
        const QRect g(left, ly, box->width() - 16 - 6, 1);
        if (l->geometry() != g) l->setGeometry(g);
        if (l->isHidden()) l->show();
        const QObjectList& order = host->children();
        if (order.indexOf(l) < order.indexOf(box)) l->raise();
      }
      for (size_t k = used; k < m_lines.size(); k++)
        if (m_lines[k]) m_lines[k]->hide();
      if (used) return true;
    }
    QWidget* prev = nullptr;
    for (wxWindow* rw : m_rows) {
      QWidget* q = rw && rw->IsShown() ? rw->GetHandle() : nullptr;
      if (!q) continue;
      if (prev) {
        const QPoint a = box->mapFrom(box->window(), prev->mapTo(box->window(),
                                                                 QPoint(0, prev->height())));
        const QPoint b = box->mapFrom(box->window(), q->mapTo(box->window(), QPoint(0, 0)));
        // Staat er iets tussen de twee regels (Routes: veld en label tussen twee
        // schakelaars), dan de lijn vlak boven de volgende regel; midden ertussen liep
        // hij door dat label (11 nov 2026).
        const double ly = b.y() - a.y() > 24 ? b.y() - 3 : (a.y() + b.y()) / 2.0 + 1;
        p.drawLine(QPointF(b.x(), ly), QPointF(box->width() - 6, ly));
      }
      prev = q;
    }
    return true;
  }

 private:
  std::vector<wxWindow*> m_rows;
  wxStaticBoxSizer* m_sb = nullptr;
  std::vector<QPointer<QWidget>> m_lines;
  bool m_busy = false;
};
}  // namespace

// Rand die links/rechts al echt gold. Een plugin geeft soms een rand zonder zijde op
// (o-charts: Add(knop, 0, wxALIGN_CENTER_HORIZONTAL, 50)); die telt niet. Met die 50 erbij
// werd de inhoud 558 pt breed op een scherm van 440 (o-charts Voorkeuren, 11 nov 2026).
int SideBorder(wxSizerItem* it) {
  return (it->GetFlag() & (wxLEFT | wxRIGHT)) ? it->GetBorder() : 0;
}

void ocpnios_GroupBoxCards(wxWindow* root) {
  root->Layout();
  bool changed = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      // Keuzerondjesvak (wxRadioBox, op iOS ook een QGroupBox-kaart): zelfde marge als
      // de andere kaarten; stond op 5 pt van de rand (GRIB › Voorkeuren, 11 nov 2026).
      if (auto* rb = it->IsWindow() ? dynamic_cast<wxRadioBox*>(it->GetWindow()) : nullptr) {
        QWidget* rq = rb->GetHandle();
        if (rq && !rq->property("ocpnios_boxcard").toBool()) {
          rq->setProperty("ocpnios_boxcard", true);
          // Elk keuzerondje minstens zo breed als zijn tekst: wx rekent de kolombreedte
          // met de Engelse tekst of de desktopletter, en "Algemeen NMEA 0183" werd
          // afgekapt (Verbindingen › Uploadformaat, iPhone 12 nov 2026).
          bool grew = false;
          for (QRadioButton* r : rq->findChildren<QRadioButton*>()) {
            const int need = r->sizeHint().width();
            if (r->width() < need) { r->setMinimumWidth(need); grew = true; }
            // Ook de hoogte: anders vielen de staarten van g, y en p weg ("Sianal",
            // "Mavara" in het zoekvenster van mayara_pi, 24 nov 2026).
            const int needH = r->sizeHint().height();
            if (r->height() < needH) { r->setMinimumHeight(needH); grew = true; }
          }
          if (grew) { rb->InvalidateBestSize(); changed = true; }
          const int x = rb->GetPosition().x;
          if (x >= 0 && x < kCardSide && (it->GetFlag() & wxEXPAND)) {
            it->SetBorder(SideBorder(it) + (kCardSide - x));
            it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT);
            changed = true;
          }
        }
        continue;
      }
      auto* sb = it->IsSizer() ? dynamic_cast<wxStaticBoxSizer*>(it->GetSizer()) : nullptr;
      // A panel whose own sizer is the group (Watchdog's alarm panel in "Edit alarm"):
      // the panel's item gets the margin.
      const bool panelGroup = !sb && it->IsWindow() && it->GetWindow()->GetSizer() &&
                              dynamic_cast<wxStaticBoxSizer*>(it->GetWindow()->GetSizer());
      if (panelGroup) sb = static_cast<wxStaticBoxSizer*>(it->GetWindow()->GetSizer());
      if (!sb || !sb->GetStaticBox()) continue;
      wxStaticBox* box = sb->GetStaticBox();
      QWidget* q = box->GetHandle();
      if (!q || q->property("ocpnios_boxcard").toBool()) continue;
      q->setProperty("ocpnios_boxcard", true);

      // Alleen vakken die tegen de rand van hun pagina staan (niet een vak in een vak).
      if (!dynamic_cast<wxStaticBox*>(box->GetParent())) {
        const int x = panelGroup ? it->GetWindow()->GetPosition().x : box->GetPosition().x;
        if (x >= 0 && x < kCardSide) {
          it->SetBorder(SideBorder(it) + (kCardSide - x));
          it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT | wxEXPAND);
          // Een eerdere ronde (clamp) zette de minimumbreedte op de volle breedte vanaf
          // de rand; met de marge erbij werd het vak te breed (o-charts
          // Systeemidentificatie: 426 + 2x16 op 440, 11 nov 2026). Het vak vult toch.
          if (box->GetMinSize().x > 0) SetMinWidth(box, -1);
          changed = true;
        }
      }
      std::vector<wxWindow*> rows;
      if (sb->GetOrientation() == wxVERTICAL) {
        MakeSwitchRows(sb, rows);
        q->installEventFilter(new BoxLines(q, rows, sb));
        if (!rows.empty()) changed = true;
      } else if (sb->GetItemCount() == 1 && sb->GetItem((size_t)0)->IsSizer() &&
                 dynamic_cast<wxFlexGridSizer*>(sb->GetItem((size_t)0)->GetSizer())) {
        // A horizontal box around one grid of rows (AIS Targets > Display): lines
        // between its rows as in the other cards.
        q->installEventFilter(new BoxLines(q, rows, sb));
      }
    }
  });
  if (changed) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
}

// Schakelaars in de nachtstand: gedempte afbeeldingen (ui/switch_*_dark.svg) in plaats
// van fel wit en groen. Ook gebruikt door Instellingen (options.cpp).
QString ocpnios_DarkSwitchStyle() {
  const QString ui = QCoreApplication::applicationDirPath() + "/SharedSupport/uidata/ios/";
  // Dark mode (Day scheme, system dark): iOS's green switch; dusk and night: dimmed red.
  const QString kind = ocpnios_UiNight() ? "dark" : "darkmode";
  // Sliders: a dark track, the accent colour, and at dusk and night a grey knob
  // instead of a white one (the app's light slider is in touch_ui.cpp).
  const bool night = ocpnios_UiNight();
  return QString("QCheckBox::indicator { image: url(%1switch_off_%2.svg); }"
                 "QCheckBox::indicator:checked { image: url(%1switch_on_%2.svg); }"
                 "QSlider::groove:horizontal { height: 4px; background: #48484a;"
                 "  border-radius: 2px; }"
                 "QSlider::sub-page:horizontal { background: %3; border-radius: 2px; }"
                 "QSlider::handle:horizontal { width: 26px; height: 26px; margin: -11px 0px;"
                 "  border-radius: 13px; background: %4; border: 1px solid %5; }")
      .arg(ui, kind, ocpnios_Accent(), night ? "#636366" : "#ffffff",
           night ? "#48484a" : "#636366");
}

// Lijsten met kolommen die samen breder zijn dan de lijst passend maken.
void ocpnios_FitColumns(QWidget* q) {
  // Lijst met kolommen die samen breder zijn dan de lijst (Routebeheer op de iPhone:
  // "Van <-> Naar" half buiten de kaart en een horizontale schuifbalk): de breedste
  // kolom smaller, niet smaller dan zijn kop.
  for (QTreeView* tv : q->findChildren<QTreeView*>()) {
    QHeaderView* h = tv->header();
    if (!h || h->isHidden() || h->count() < 2) continue;
    int total = 0, widest = -1;
    for (int i = 0; i < h->count(); i++) {
      if (h->isSectionHidden(i)) continue;
      total += h->sectionSize(i);
      if (widest < 0 || h->sectionSize(i) > h->sectionSize(widest)) widest = i;
    }
    const int room = tv->viewport()->width();
    if (room < 100 || total <= room || widest < 0) continue;
    const QString head = h->model()->headerData(widest, Qt::Horizontal).toString();
    const int minW = QFontMetrics(h->font()).horizontalAdvance(head) + 24;
    const int newW = std::max(minW, h->sectionSize(widest) - (total - room));
    h->resizeSection(widest, newW);
    if (total - h->sectionSize(widest) + newW <= room)
      tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  }
}

// Knoppen in bladen en Instellingen: losse blauwe tekst oogde niet als knop (Xander,
// 10 nov 2026). Getint (lichtblauw vlak, blauwe tekst) of gevuld (blauw vlak, witte
// tekst). Keuze Xander: gevuld. Getint blijft beschikbaar met OCPNIOS_BUTTONS=tinted.
QString ocpnios_ButtonStyle(bool dark) {
  const char* env = std::getenv("OCPNIOS_BUTTONS");
  const bool filled = !(env && std::string(env) == "tinted");
  // Kopbalkknoppen (Annuleren, Toepassen, ‹ Terug) blijven tekstknoppen, niet vet;
  // "Gereed" zet zijn eigen vette stijl.
  const QString nav =
      "QPushButton[ocpnios_nav=\"true\"] { background: transparent; font-weight: normal; }"
      "QPushButton[ocpnios_nav=\"true\"]:default { font-weight: 600; }"
      // Knop zonder tekst (kleurkiezer "Markeerkleur", info-knop): geen blauw vlak, het
      // pictogram of de kleur is de knop.
      "QPushButton[ocpnios_plainbtn=\"true\"] { background: transparent; padding: 4px; }";
  (void)filled;
  // iOS 26 glass (Xander, 28 Nov 2026: no filled blue, "alle knoppen"): a translucent
  // grey capsule with the text in the standard label colour; a destructive action in red.
  return QString("QPushButton { background-color: %1; color: %2; border: none;"
                 "  border-radius: 20px; padding: 10px 16px; font-weight: 600; }"
                 "QPushButton:pressed { background-color: %3; }"
                 "QPushButton:disabled { background-color: %1; color: %4; }"
                 "QPushButton[ocpnios_destructive=\"true\"] { color: %5; }")
             .arg(ocpnios_ButtonFill(), ocpnios_ButtonText(), ocpnios_ButtonPressed(),
                  dark ? "#636366" : "#a0a0a5", ocpnios_Destructive()) +
         nav;
}

// Stylesheet voor een blad of melding in iOS-stijl (zie ocpnios_SheetLook).
int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)
QString ocpnios_SheetStyle(bool dark) {
  QString ss = QString(
         "/*ocpnios-sheetlook*/"
         "QDialog, QMainWindow { background-color: %8; }"
         // Schuifvlak van een hoog blad (window_fit.cpp): via het stijlblad, een palet
         // werd weer overschreven en de GRIB-balk bleef in de schemerstand lichtgrijs
         // onder een zwarte kopbalk (iPhone, 13 nov 2026).
         "QWidget#ocpnios_sheet_content { background-color: %8; }"
         "QGroupBox { background-color: %1; border: none; border-radius: 24px;"
         "  margin-top: " + QString::number(std::max(30, ocpnios_TextPx(17) + 13)) + "px; padding: 10px 6px 6px 6px; }"
         "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;"
         "  left: 6px; top: 4px; color: %2; }"
         // Buttons in a sheet: iOS 26 glass, text in the label colour (no blue).
         // Knoppen met een eigen kleur (Raymarine Auto/Standby) hebben een eigen
         // stylesheet en blijven zo. De kopbalkknoppen (ocpnios_nav) ongemoeid.
         "QPushButton { background-color: BTNFILL; color: BTNTEXT; border: none;"
         "  border-radius: 20px; padding: 10px 16px; }"
         // (%3 must stay in this text: the arg() below numbers the colours in order.)
         "QPushButton:pressed { background-color: BTNPRESSED; border-color: %3; }"
         "QPushButton:disabled { color: %2; }"
         "QPushButton:default { font-weight: 600; border: none; }"
         "QPushButton[ocpnios_nav=\"true\"] { border: none; background: transparent;"
         "  color: BTNTEXT; font-size: 18px; padding: 12px 14px; }"
         "QPushButton[ocpnios_nav=\"true\"]:pressed { color: %2; }"
         // Knop met een eigen kleur (Raymarine Auto rood, Standby groen): tekst in de
         // kleur die de plugin koos, niet blauw.
         "QPushButton[ocpnios_colored=\"true\"] { color: palette(button-text); }"
         "QPushButton[ocpnios_onwhite=\"true\"] { background-color: %4; }"
         // Tabbladen als iOS-segmentknop: grijze strook, gekozen deel wit.
         "QTabWidget::pane { border: none; }"
         "QTabWidget::tab-bar { alignment: center; }"
         "QTabBar::tab { background: %4; color: %5; border: 2px solid %4;"
         "  padding: 6px 16px; margin: 0px; }"
         "QTabBar::tab:first { border-top-left-radius: 9px;"
         "  border-bottom-left-radius: 9px; }"
         "QTabBar::tab:last { border-top-right-radius: 9px;"
         "  border-bottom-right-radius: 9px; }"
         "QTabBar::tab:selected { background: %6; border-radius: 8px;"
         "  font-weight: 600; }"
         // Lijsten en tabellen als kaart, kopregel in grijs zonder lijnen.
         "QTreeView, QListView, QTableView { background: %1; border: none;"
         "  border-radius: 24px; }"
         "QHeaderView { background: transparent; border: none; }"
         // Tekstvakken (licentietekst, logboeken) als kaart, zonder grijze rand.
         "QTextEdit, QPlainTextEdit, QTextBrowser { background: %1; border: none;"
         "  border-radius: 24px; padding: 6px; }"
         "QScrollArea { border: none; }"
         // Invulvakken en keuzelijsten: tekst leesbaar op de ondergrond (in de
         // nachtstand bleef de tekst zwart op donker).
         // Ook de achtergrond: in de schemerstand stond lichte tekst op een wit vak (GRIB-
         // tijd onleesbaar, iPhone 13 nov 2026).
         "QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox { color: %5; background-color: %1; }"
         // As iOS fields: a filled grey area without a frame. The desktop frame was a
         // white line round every field in the dark look (visual review build 13, I2).
         "QLineEdit, QSpinBox, QDoubleSpinBox { border: none; border-radius: 8px;"
         "  background-color: FIELDFILL; }"
         "QComboBox:!editable { border: none; border-radius: 8px;"
         "  background-color: FIELDFILL; }"
         // Schuifregelaar in de actiekleur (in de nachtstand rood, zie hieronder).
         "QSlider::sub-page:horizontal { background: #007aff; border-radius: 2px; }"
         // Tekst naast schakelaars en keuzerondjes: in de schemerstand bleef die zwart op
         // het donkere paneel (GRIB-cursorgegevens "Wind", iPhone 13 nov 2026).
         "QCheckBox, QRadioButton { color: %5; }"
         "QCheckBox:disabled, QRadioButton:disabled { color: %2; }"
         // Keuzelijst als waarde in een formulierregel: grijze waarde zonder kader.
         "QComboBox[ocpnios_formvalue=\"true\"] { border: none; background: transparent;"
         "  color: %2; }"
         "QHeaderView::section { background: %1; color: %2; border: none;"
         "  border-bottom: 1px solid %7; padding: 6px 8px; }"
         // Divider lines (wxStaticLine) in the separator colour; drawn in the text
         // colour they were a bright line across a dark sheet (Route manager, dusk).
         "QFrame[frameShape=\"4\"] { border: none; background: %7; max-height: 1px; }"
         "QFrame[frameShape=\"5\"] { border: none; background: %7; max-width: 1px; }")
         .arg(dark ? "#1c1c1e" : "#ffffff", dark ? "#8d8d93" : "#6d6d72",
              dark ? "#2c2c2e" : "#d1d1d6", dark ? "#2c2c2e" : "#e3e3e8",
              dark ? "#ffffff" : "#000000", dark ? "#636366" : "#ffffff",
              dark ? "#38383a" : "#c6c6c8")
         .arg(dark ? "#000000" : "#f2f2f7");
  // Nachtstand: actiekleur gedempt rood zoals de kopbalkknoppen (window_fit.cpp); fel
  // blauw verstoort het nachtzicht.
  if (dark) {
    ss.replace("#007aff", ocpnios_Accent());
    if (ocpnios_UiNight()) ss.replace("#66aaff", "#e08080");
    ss += ocpnios_DarkSwitchStyle();
  }
  ss.replace("FIELDFILL", dark ? "rgba(118,118,128,0.24)" : "rgba(118,118,128,0.12)");
  ss.replace("BTNFILL", ocpnios_ButtonFill());
  ss.replace("BTNPRESSED", ocpnios_ButtonPressed());
  ss.replace("BTNTEXT", ocpnios_ButtonText());
  ss += ocpnios_ButtonStyle(dark);
  return ss;
}

// iOS-stijl voor elk blad (dialogen van OpenCPN en plugins), zoals Instellingen:
// groepsvakken als witte kaarten met grijze kop, rasters "kop | onderdelen" als secties,
// schakelaars als regels (Xander, 10 nov 2026: "Ja, zo uitrollen"). Instellingen doet
// dit zelf per pagina (options.cpp, IosApplyLook/IosFitPage).
// A window inside a group box card (Autopilot Route's settings: a panel with its own grey
// background within the "Mode" card): it takes the card colour, not the sheet colour.
static bool InBoxSizer(wxSizer* s, wxWindow* w, bool box) {
  for (wxSizerItem* it : s->GetChildren()) {
    if (it->GetWindow() == w) return box;
    if (wxSizer* sub = it->GetSizer())
      if (InBoxSizer(sub, w, box || dynamic_cast<wxStaticBoxSizer*>(sub))) return true;
  }
  return false;
}
static bool InCard(wxWindow* w) {
  // Also a page of a book inside the card (the mode pages of Autopilot Route).
  for (wxWindow* x = w; x && !x->IsTopLevel(); x = x->GetParent()) {
    wxWindow* p = x->GetParent();
    // Made with the group box as its parent (wxFormBuilder: sbSizer->GetStaticBox()).
    if (dynamic_cast<wxStaticBox*>(p)) return true;
    if (p && p->GetSizer() && InBoxSizer(p->GetSizer(), x, false)) return true;
  }
  return false;
}

void ocpnios_VdrLook(wxWindow* root);    // vdr_ios.cpp
void ocpnios_PolarLook(wxWindow* root);  // polar_ios.cpp
void ocpnios_WeatherRoutingLook(wxWindow* root);  // wr_ios.cpp
// How often the look changed (ocpnios_RefreshSheetLooks). A window remembers the count of
// the look it was last styled in; one shown again in an older look is styled again.
static int g_lookGen = 0;

void ocpnios_SheetLook(wxWindow* root) {
  QWidget* q = root ? root->GetHandle() : nullptr;
  if (!q) return;
  if (QWidget* top = q->window()) top->setProperty("ocpnios_look_gen", g_lookGen);
  ocpnios_VdrLook(root);    // the VDR playback window (a wxWindow in the dialog colour)
  ocpnios_PolarLook(root);  // Polar: the diagram over the window, settings in a "..." menu
  ocpnios_WeatherRoutingLook(root);  // Weather Routing: its actions in the "..." menu
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  // An HTML text in a card (Weather Routing's report): the card colour, not the grey
  // sheet colour inside the white card. Every time: the text is often set later.
  for (QWidget* c : q->findChildren<QWidget*>()) {
    wxWindow* hw = wxWindow::QtRetrieveWindowPointer(c);
    if (!hw || hw->IsTopLevel() || !hw->GetClassInfo() ||
        wxString(hw->GetClassInfo()->GetClassName()) != "wxHtmlWindow")
      continue;
    const wxColour card = dark ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE;
    if (hw->GetBackgroundColour() != card) hw->SetBackgroundColour(card);
    // The text colour is taken from the system colours when the page is set: after a
    // switch of light, dark, dusk or night the page is laid out again (wxWidgets patch
    // 0006), or the text stayed black on dark or white on white.
    const int look = ocpnios_UiLook();
    const QVariant was = c->property("ocpnios_htmllook");
    c->setProperty("ocpnios_htmllook", look);
    if (was.isValid() && was.toInt() != look) {
      wxSysColourChangedEvent ev;
      ev.SetEventObject(hw);
      hw->GetEventHandler()->ProcessEvent(ev);
    }
    // wxHtmlWindow::SetPage sets the system colour again with every new text: check
    // just before each paint.
    if (!c->property("ocpnios_htmlbg").toBool()) {
      c->setProperty("ocpnios_htmlbg", true);
      struct HtmlBg : QObject {
        wxWindow* w;
        HtmlBg(QObject* p, wxWindow* ww) : QObject(p), w(ww) {}
        bool eventFilter(QObject*, QEvent* e) override {
          if (e->type() == QEvent::Paint) {
            const bool dk = ocpnios_UiLook() != kUiLight;
            const wxColour want = dk ? wxColour(0x1c, 0x1c, 0x1e) : *wxWHITE;
            if (w->GetBackgroundColour() != want) w->SetBackgroundColour(want);
          }
          return false;
        }
      };
      auto* f = new HtmlBg(c, hw);
      c->installEventFilter(f);
      if (auto* sa = qobject_cast<QAbstractScrollArea*>(c)) sa->viewport()->installEventFilter(f);
    }
    if (auto* sa = qobject_cast<QAbstractScrollArea*>(c)) {
      QPalette vp = sa->viewport()->palette();
      const QColor qc(card.Red(), card.Green(), card.Blue());
      if (vp.color(QPalette::Window) != qc || vp.color(QPalette::Base) != qc) {
        vp.setColor(QPalette::Window, qc);
        vp.setColor(QPalette::Base, qc);
        sa->viewport()->setPalette(vp);
        sa->viewport()->setAutoFillBackground(true);
      }
    }
    hw->Refresh();
  }
  // Links (About: Authors, Donate, Send, the bottom row) are cleared in their wx
  // background colour before the text is drawn (wxQt, wxBG_STYLE_ERASE). That colour
  // was the look's when the window was made: after a switch between light and dark
  // the links stood in boxes of the old colour. The present colour on each change.
  {
    const QColor sheet = dark ? QColor(0, 0, 0) : QColor(0xf2, 0xf2, 0xf7);
    // The iOS link colour of the look (systemBlue): dark blue on black was unreadable.
    // Dusk and night: a light grey, which the red filter over the sheet (night_filter.cpp)
    // turns into a red a step below the text; the blue came out a dim 1.5:1.
    const wxColour blue = ocpnios_UiNight() ? wxColour(220, 220, 220)
                          : dark            ? wxColour(10, 132, 255)
                                            : wxColour(0, 122, 255);
    std::set<wxWindow*> parents;
    std::function<void(wxWindow*)> links = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        if (auto* hl = dynamic_cast<wxHyperlinkCtrl*>(c)) {
          // The colour of what it stands on (review 13.1, B4): the nearest parent with a
          // colour of its own. A grey or white one is the sheet's or a card's, which the
          // look sets (below): the present one. A coloured panel keeps its colour.
          QColor t = InCard(c) ? (dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white)) : sheet;
          for (wxWindow* p = c->GetParent(); p && !p->IsTopLevel(); p = p->GetParent()) {
            if (!p->UseBgCol()) continue;
            const wxColour pb = p->GetBackgroundColour();
            const QColor qp(pb.Red(), pb.Green(), pb.Blue());
            if (qp.saturation() >= 20 || !(qp.lightness() > 200 || qp.lightness() < 8)) t = qp;
            break;
          }
          const wxColour want(t.red(), t.green(), t.blue());
          if (c->GetBackgroundColour() != want || hl->GetNormalColour() != blue ||
              hl->GetVisitedColour() != blue) {
            c->SetBackgroundColour(want);
            hl->SetNormalColour(blue);
            hl->SetVisitedColour(blue);
            // Its size again from its label.
            c->InvalidateBestSize();
            if (c->GetParent()) parents.insert(c->GetParent());
            c->Refresh();
          }
        } else if ((dynamic_cast<wxButton*>(c) && c->UseBgCol()) ||
                   dynamic_cast<wxPickerBase*>(c)) {
          // A button or picker with a background from the look it was made in (Watchdog's
          // sound picker in "Edit alarm": the white card behind the button's glass stayed
          // after a switch to dark, a light grey block with white text). A grey or white
          // one: the present card or sheet colour.
          const wxColour cb = c->GetBackgroundColour();
          const QColor qc(cb.Red(), cb.Green(), cb.Blue());
          if (qc.saturation() < 20 && (qc.lightness() > 200 || qc.lightness() < 40)) {
            const QColor t =
                InCard(c) ? (dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white)) : sheet;
            if (qc != t) {
              c->SetBackgroundColour(wxColour(t.red(), t.green(), t.blue()));
              c->Refresh();
            }
          }
        }
        links(c);
      }
    };
    links(root);
    for (wxWindow* p : parents) p->Layout();
  }
  // Small grey lines styled once in the look of the moment (About: the port and OpenCPN
  // version, options_ios.cpp): the grey of the present look. The light grey stayed on
  // the black sheet after a switch to dark.
  for (QWidget* c : q->findChildren<QWidget*>()) {
    const int px = c->property("ocpnios_secondary_px").toInt();
    if (px <= 0) continue;
    const QString style =
        QString("color: %1; font-size: %2px;").arg(ocpnios_SecondaryText()).arg(px);
    if (c->styleSheet() != style) c->setStyleSheet(style);
  }
  // The folders of Chart Groups: wx clears the corners outside the round card in the colour
  // of the look the tree was made in (white corners at night after a switch, OCI-162).
  {
    const wxColour sheet = dark ? *wxBLACK : wxColour(0xf2, 0xf2, 0xf7);
    for (QWidget* c : q->findChildren<QWidget*>())
      if (auto* dc = dynamic_cast<wxGenericDirCtrl*>(wxWindow::QtRetrieveWindowPointer(c)))
        for (wxWindow* w : {static_cast<wxWindow*>(dc), static_cast<wxWindow*>(dc->GetTreeCtrl())})
          if (w && w->GetBackgroundColour() != sheet) {
            w->SetBackgroundColour(sheet);
            w->Refresh();
          }
  }
  // A panel the window adds later (Watchdog's alarm panel in "Edit alarm") with a white
  // or light grey background of its own: the sheet colour, as the panels below get it.
  if (q->property("ocpnios_look_dark").toInt() == (dark ? 2 : 1)) {
    const QColor sheet = dark ? QColor(0, 0, 0) : QColor(0xf2, 0xf2, 0xf7);
    for (QWidget* c : q->findChildren<QWidget*>()) {
      // Panels, and books (Autopilot Route: a wxChoicebook in a card painted the sheet grey).
      wxWindow* wp = wxWindow::QtRetrieveWindowPointer(c);
      if (!dynamic_cast<wxPanel*>(wp) && !dynamic_cast<wxBookCtrlBase*>(wp)) continue;
      if (!wp || wp->IsTopLevel() || !wp->UseBgCol()) continue;
      const wxColour wb = wp->GetBackgroundColour();
      const QColor qb(wb.Red(), wb.Green(), wb.Blue());
      const QColor target = InCard(wp) ? (dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white)) : sheet;
      if (qb == target || qb.saturation() >= 20 || !(qb.lightness() > 200 || qb.lightness() < 8))
        continue;
      wp->SetBackgroundColour(wxColour(target.red(), target.green(), target.blue()));
      wp->Refresh();
    }
  }
  if (q->property("ocpnios_look_dark").toInt() != (dark ? 2 : 1)) {
    q->setProperty("ocpnios_look_dark", dark ? 2 : 1);
    // Eén achtergrondkleur voor het hele blad (iOS "grouped background"); de strook
    // onderin Routebeheer en de kopbalk waren lichtgrijs (#ececec) naast #f2f2f7.
    {
      QPalette pal = q->palette();
      pal.setColor(QPalette::Window, dark ? QColor(0, 0, 0) : QColor(0xf2, 0xf2, 0xf7));
      q->setPalette(pal);
      for (QWidget* c : q->findChildren<QWidget*>()) {
        // Een wx-paneel tekent zijn achtergrond zelf in zijn wx-kleur, ook zonder
        // autoFill (GRIB-cursorgegevens bleven in de schemerstand lichtgrijs, iPhone
        // 13 nov 2026). Grijs licht of zwart: naar de bladkleur.
        wxWindow* wpw = wxWindow::QtRetrieveWindowPointer(c);
        if (auto* wp = (dynamic_cast<wxPanel*>(wpw) || dynamic_cast<wxBookCtrlBase*>(wpw)) ? wpw : nullptr) {
          if (!wp->IsTopLevel() && wp->UseBgCol()) {
            const wxColour wb = wp->GetBackgroundColour();
            const QColor qb(wb.Red(), wb.Green(), wb.Blue());
            if (qb.saturation() < 20 && (qb.lightness() > 200 || qb.lightness() < 8)) {
              const QColor t = InCard(wp) ? (dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white))
                                          : pal.color(QPalette::Window);
              wp->SetBackgroundColour(wxColour(t.red(), t.green(), t.blue()));
              // Teksten met een vaste donkere kleur (DimeWindow) werden zwart op zwart.
              // In de nacht licht (herkenbaar aan 254,254,254), overdag weer zwart.
              const wxColour mark(254, 254, 254);
              auto fix = [&](wxWindow* k) {
                const wxColour f = k->GetForegroundColour();
                const QColor qf(f.Red(), f.Green(), f.Blue());
                if (dark && qf.lightness() < 60)
                  k->SetForegroundColour(mark);
                else if (!dark && f == mark)
                  k->SetForegroundColour(*wxBLACK);
              };
              std::function<void(wxWindow*)> fg = [&](wxWindow* w) {
                if (w->UseForegroundColour()) fix(w);
                for (wxWindow* k : w->GetChildren())
                  if (!k->IsTopLevel()) fg(k);
              };
              fg(wp);
              wp->Refresh();
            }
          }
        }
        if (!c->autoFillBackground() || qobject_cast<QAbstractScrollArea*>(c)) continue;
        const QColor bg = c->palette().color(QPalette::Window);
        // Alleen grijze vlakken (systeemkleur); gekleurde panelen houden hun kleur.
        if (bg.saturation() < 20 && (bg.lightness() > 200 || bg.lightness() < 8)) {
          QPalette p2 = c->palette();
          wxWindow* cw = wxWindow::QtRetrieveWindowPointer(c);
          p2.setColor(QPalette::Window,
                      cw && InCard(cw) ? (dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white))
                                       : pal.color(QPalette::Window));
          c->setPalette(p2);
        }
      }
    }
    QString ss = q->styleSheet();
    const int cut = ss.indexOf("/*ocpnios-sheetlook*/");
    if (cut >= 0) ss.truncate(cut);
    ss += ocpnios_SheetStyle(dark);
    const bool restyled = q->styleSheet() != ss;
    q->setStyleSheet(ss);
    // Switches back from dark to light kept the dark "off" picture (a black track on the
    // white card, Watchdog's "Edit alarm"): Qt did not take the rule that went away off
    // them. Polished again with the sheet's new rules.
    if (restyled)
      for (QCheckBox* cb : q->findChildren<QCheckBox*>()) {
        cb->style()->unpolish(cb);
        cb->style()->polish(cb);
        cb->update();
      }
    FitBoxRadii(q);
    // Kopbalk van het blad (window_fit.cpp) in dezelfde kleur; die nam bij het maken de
    // vensterkleur over (#ececec).
    if (QWidget* h = q->findChild<QWidget*>("ocpnios_sheet_header")) {
      // Titel in de nachtstand licht (bleef zwart op zwart); knoppen in de kleur die
      // window_fit.cpp voor dag of nacht gebruikt.
      h->setStyleSheet(QString("QWidget#ocpnios_sheet_header { border-bottom: 1px solid %1;"
                               " background-color: %2; }"
                               "QWidget#ocpnios_sheet_header QLabel { color: %3; }")
                           .arg(dark ? "#38383a" : "#c8c8cc", dark ? "#000000" : "#f2f2f7",
                                dark ? "#c7c7cc" : "#000000"));
      for (QPushButton* hb : h->findChildren<QPushButton*>()) {
        QString bs = hb->styleSheet();
        // The text colour of a header button follows the look (label colour; dimmed red
        // at dusk and night).
        for (const char* a : {"#007aff", "#0a84ff", "#d06060", "#000000", "#ffffff"})
          if (QString(a) != ocpnios_ButtonText()) bs.replace(a, ocpnios_ButtonText());
        if (bs != hb->styleSheet()) hb->setStyleSheet(bs);
      }
    }
  }
  // Settings, once its pages are there: they set their own sizes (options_ios.cpp, IosFitPage).
  // A change of day and night laid them out here as well, and rows moved 5 to 16 pt (OCI-165).
  const bool sizes = !q->property("ocpnios_ownsizes").toBool();
  if (sizes) ocpnios_FitColumns(q);
  // Keuzelijst met een vaste kleine breedte (Raymarine: 40 pt voor "1".."10"): met de
  // iOS-chevron rechts paste de waarde niet meer ("‘"). Minstens langste keuze + chevron.
  if (sizes) {
    std::set<wxWindow*> grown;
    std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        if (auto* ch = dynamic_cast<wxChoice*>(c)) {
          int need = 0;
          for (unsigned int k = 0; k < ch->GetCount(); k++)
            need = std::max(need, TextWidth(c, ch->GetString(k)));
          need += 28 + 16;  // uitklapvak met chevron (touch_ui: 28) en opvulling
          // Vaste lage hoogte (Raymarine: 20 pt): met de iOS-opvulling bleef alleen de
          // bovenkant van de waarde zichtbaar ("1" als "‘").
          if (c->GetSize().y > 0 && c->GetSize().y < 32) {
            c->SetMinSize(wxSize(c->GetMinSize().x, 34));
            if (c->GetMaxSize().y > 0 && c->GetMaxSize().y < 34)
              c->SetMaxSize(wxSize(c->GetMaxSize().x, -1));
            if (QWidget* cq = c->GetHandle()) {
              cq->setMaximumHeight(QWIDGETSIZE_MAX);
              cq->setMinimumHeight(34);
            }
            c->SetSize(wxSize(-1, 34));
            if (c->GetParent()) grown.insert(c->GetParent());
          }
          // Alleen kleine lijsten; brede zijn al op schermbreedte gebracht (FitToWidth).
          if (c->GetSize().x < need && c->GetSize().x < 100) {
            c->SetMinSize(wxSize(need, c->GetMinSize().y));
            if (c->GetMaxSize().x > 0 && c->GetMaxSize().x < need)
              c->SetMaxSize(wxSize(-1, c->GetMaxSize().y));
            if (QWidget* cq = c->GetHandle()) {
              cq->setMaximumWidth(QWIDGETSIZE_MAX);
              cq->setMinimumWidth(need);
            }
            c->SetSize(wxSize(need, -1));
            if (c->GetParent()) grown.insert(c->GetParent());
          }
        }
        visit(c);
      }
    };
    visit(root);
    for (wxWindow* p : grown) p->Layout();
    if (!grown.empty()) root->Layout();
  }
  // Rasterregel die rechts buiten beeld valt (Raymarine-voorkeuren: "Reset" half weg,
  // iPad 10 nov 2026): de breedste tekst in die regel smaller afbreken.
  for (int pass = 0; sizes && pass < 3; pass++) {
    bool fitted = false;
    const int limit = q->width() - 8;
    ForEachSizer(root, [&](wxSizer* sz) {
      auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
      if (!fg) return;
      const int cols = std::max(1, fg->GetEffectiveColsCount());
      std::vector<wxSizerItem*> v(fg->GetChildren().begin(), fg->GetChildren().end());
      for (size_t row = 0; row < v.size(); row += cols) {
        int right = 0;
        wxWindow* widest = nullptr;
        size_t widestCol = 0;
        for (size_t i = row; i < std::min(v.size(), row + cols); i++) {
          if (!v[i]->IsWindow() || !v[i]->IsShown()) continue;
          wxWindow* w = v[i]->GetWindow();
          QWidget* wq = w->GetHandle();
          if (!wq || !wq->isVisible()) continue;
          right = std::max(right, wq->mapTo(q, QPoint(wq->width(), 0)).x());
          if (dynamic_cast<wxStaticText*>(w) &&
              (!widest || w->GetSize().x > widest->GetSize().x)) {
            widest = w;
            widestCol = i - row;
          }
        }
        if (right > limit && widest) {
          // De hele kolom smaller: een tekst in dezelfde kolom van een andere regel hield
          // de kolom anders even breed ("Reset" bleef half weg).
          const int avail = widest->GetSize().x - (right - limit) - 4;
          for (size_t r2 = widestCol; r2 < v.size(); r2 += cols) {
            if (!v[r2]->IsWindow()) continue;
            wxWindow* t = v[r2]->GetWindow();
            if (!dynamic_cast<wxStaticText*>(t) || t->GetSize().x <= avail) continue;
            if (FitText(t, avail)) {
              fitted = true;
              if (t->GetParent()) t->GetParent()->Layout();
            }
          }
        }
      }
    });
    if (!fitted) break;
    root->Layout();
  }
  // Knoppen op een wit vlak (een plugin die zijn paneel zelf wit maakt, Navico-
  // stuurautomaat): wit op wit was geen knop meer te zien. Dan iOS-grijs als achtergrond.
  for (QPushButton* pb : q->findChildren<QPushButton*>()) {
    QWidget* par = pb->parentWidget();
    // De kleur die de plugin met wx zette (SetBackgroundColour); het Qt-palet is hier
    // al overschreven door de bladkleur. Wit of bijna wit telt; #f2f2f7 niet.
    wxWindow* wpar = par ? wxWindow::QtRetrieveWindowPointer(par) : nullptr;
    const wxColour wc = wpar && wpar->UseBgCol() ? wpar->GetBackgroundColour() : wxColour();
    const bool onWhite =
        wc.IsOk() && wc.Red() > 250 && wc.Green() > 250 && wc.Blue() > 250;
    if (onWhite != pb->property("ocpnios_onwhite").toBool()) {
      pb->setProperty("ocpnios_onwhite", onWhite);
      pb->style()->unpolish(pb);
      pb->style()->polish(pb);
    }
  }
  // A button for an action that cannot be undone ("Delete", "Remove", "Delete All"):
  // its text in red, as iOS does (Xander, 28 Nov 2026); no red fill.
  for (QPushButton* pb : q->findChildren<QPushButton*>()) {
    if (pb->property("ocpnios_destructive").toBool()) continue;
    QString t = pb->text().trimmed();
    t.remove('&');
    while (t.endsWith('.') || t.endsWith(QChar(0x2026))) t.chop(1);
    bool red = false;
    for (const char* d : {"Delete", "Remove", "Delete All", "Remove All", "Delete all"}) {
      QString tr = QString::fromUtf8(wxGetTranslation(d).utf8_str().data());
      tr.remove('&');
      if (t.compare(tr, Qt::CaseInsensitive) == 0 || t.compare(d, Qt::CaseInsensitive) == 0)
        red = true;
    }
    if (red) {
      pb->setProperty("ocpnios_destructive", true);
      pb->style()->unpolish(pb);
      pb->style()->polish(pb);
    }
  }
  // Knoppen met een eigen achtergrondkleur (wxQt-patch zet die als eigen stylesheet).
  for (QPushButton* pb : q->findChildren<QPushButton*>()) {
    const bool colored = pb->styleSheet().startsWith("QPushButton { background-color:");
    if (colored && !pb->property("ocpnios_colored").toBool()) {
      pb->setProperty("ocpnios_colored", true);
      pb->style()->unpolish(pb);
      pb->style()->polish(pb);
    }
  }
  if (!sizes) return;
  // Knoppen onder elkaar (radar: "Selecteer radartypes", "Verberg Radar"): als iOS-
  // actieregels zo breed als de kaarten erboven, met ruimte ertussen; ze plakten tegen
  // elkaar en tegen de kaart erboven (iPad, 10 nov 2026).
  bool moved = false;
  std::set<wxWindow*> touched;  // vensters waarin iets verschoof: zelf opnieuw indelen
  auto relayout = [&]() {
    for (wxWindow* t : touched) t->Layout();
    root->Layout();
  };
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (!bs || bs->GetOrientation() != wxVERTICAL || dynamic_cast<wxStaticBoxSizer*>(sz))
      return;
    for (wxSizerItem* it : sz->GetChildren()) {
      auto* b = it->IsWindow() ? dynamic_cast<wxButton*>(it->GetWindow()) : nullptr;
      if (!b || b->GetLabel().empty()) continue;
      // The rows of a card (connections_ios.cpp, RowButton): the same edges, but no
      // 10 pt above each (a gap between "Find sources" and "Data Monitor", build 13).
      if (b->GetHandle() && b->GetHandle()->property("ocpnios_rowbutton").toBool()) {
        const int flat = (it->GetFlag() | wxEXPAND) &
                         ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT | wxLEFT | wxRIGHT |
                           wxTOP | wxBOTTOM);
        if (it->GetFlag() != flat) {
          it->SetFlag(flat);
          moved = true;
          touched.insert(b->GetParent());
        }
        continue;
      }
      // Alleen ruimte erboven: links en rechts gelijk met de kaarten.
      const int want = (it->GetFlag() | wxEXPAND | wxTOP) &
                       ~(wxALIGN_CENTER_HORIZONTAL | wxALIGN_RIGHT | wxLEFT | wxRIGHT |
                         wxBOTTOM);
      if (it->GetFlag() == want && it->GetBorder() >= 10) continue;
      it->SetFlag(want);
      it->SetBorder(std::max(it->GetBorder(), 10));
      moved = true;
      touched.insert(b->GetParent());
    }
  });
  if (moved) relayout();
  // Knop die zo tegen de schermrand komt (Routebeheer op de iPhone: "Importeer GPX-
  // bestand" van rand tot rand): toch ruimte links en rechts.
  if (moved) {
    bool again = false;
    ForEachSizer(root, [&](wxSizer* sz) {
      auto* bs = dynamic_cast<wxBoxSizer*>(sz);
      if (!bs || bs->GetOrientation() != wxVERTICAL) return;
      for (wxSizerItem* it : sz->GetChildren()) {
        auto* b = it->IsWindow() ? dynamic_cast<wxButton*>(it->GetWindow()) : nullptr;
        if (!b || !b->GetHandle() || (it->GetFlag() & wxLEFT)) continue;
        const QPoint p = b->GetHandle()->mapTo(b->GetHandle()->window(), QPoint(0, 0));
        if (p.x() >= 8) continue;
        it->SetBorder(SideBorder(it) > 0 ? SideBorder(it) : kCardSide);
        it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT);
        again = true;
        touched.insert(b->GetParent());
      }
    });
    if (again) relayout();
  }
  ocpnios_WatchdogAlarmForm(root);  // watchdog_ios.cpp: the alarm's panel as a card
  ocpnios_DashboardPrefsForm(root);  // dashboard_prefs_ios.cpp: lists and navigation
  ocpnios_SectionGrids(root);  // loopt zelf alle onderliggende vensters af
  // Overige schakelaars ("Toon alle routes" in Routebeheer): ook als regel, schakelaar
  // rechts. Ná de kaarten, die de regels in hun groep zelf verzamelen (lijntjes).
  std::vector<wxWindow*> loose;
  ForEachSizer(root, [&](wxSizer* sz) {
    if (!dynamic_cast<wxStaticBoxSizer*>(sz)) MakeSwitchRows(sz, loose);
  });
  // Losse regels niet tegen de schermrand: de schakelaar raakte rechts de rand.
  for (wxWindow* w : loose) {
    wxSizer* cs = w->GetContainingSizer();
    wxSizerItem* it = cs ? cs->GetItem(w) : nullptr;
    if (!it) continue;
    it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT);
    it->SetBorder(std::max(it->GetBorder(), 10));
  }
  // Opnieuw indelen in het eigen venster van elke regel: root->Layout() deelt een
  // tabbladpagina niet opnieuw in (Routebeheer: rand bleef 0, gemeten 10 nov 2026).
  std::set<wxWindow*> parents;
  for (wxWindow* w : loose)
    if (w->GetParent()) parents.insert(w->GetParent());
  for (wxWindow* p : parents) p->Layout();
  if (!loose.empty()) root->Layout();
  ocpnios_FitRowHeights(root);
}

// Schakelaarregel met lange tekst: zo hoog als de tekst naast de schakelaar nodig heeft
// (Raymarine-voorkeuren: drie regels in de hoogte van twee, afgekapt; iPad 10 nov 2026).
void ocpnios_FitRowHeights(wxWindow* root) {
  std::set<wxWindow*> parents;
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (ocpnios_IsChartList(c)) continue;  // sizes its own rows; per row it laid out the list again
      QWidget* q = c->GetHandle();
      if (q && q->property("ocpnios_row").toBool() && q->width() > 80) {
        QString text = static_cast<QCheckBox*>(q)->text();
        text.replace('\n', ' ');
        // The same text width as RowSwitch paints with: beside the switch as the style
        // sizes it (wider with large text, where a fixed 46 pt measured one line for
        // text that was painted on two and cut).
        QStyleOptionButton opt;
        opt.initFrom(q);
        const QRect ind = q->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &opt, q);
        const int tw = q->width() - (ind.width() > 0 ? ind.width() : 46) - 18;
        const QRect br = QFontMetrics(q->font())
                             .boundingRect(QRect(0, 0, tw, 10000),
                                           Qt::TextWordWrap | Qt::TextHideMnemonic |
                                               Qt::AlignLeft,
                                           text);
        const int need = std::max(34, br.height() + 18);
        if (std::abs(c->GetMinSize().y - need) > 2 && (c->GetSize().y < need ||
                                                        c->GetMinSize().y > need)) {
          c->SetMinSize(wxSize(c->GetMinSize().x, need));
          if (c->GetParent()) parents.insert(c->GetParent());
        }
      }
      // A row label ("Cruising speed (kn)" beside its field) got a 44 pt row while it
      // was one line; wrapped to two with large text its second line was cut off.
      if (q && q->property("ocpnios_rowlabel").toBool() && dynamic_cast<wxStaticText*>(c)) {
        // Centred beside its field (wx put the text at the top again after a relabel:
        // "Default Boat Speed (kts)" stood above the middle of its row).
        if (auto* ql = qobject_cast<QLabel*>(q))
          if (!(ql->alignment() & Qt::AlignVCenter)) ql->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        // No empty line at the end: a wrap left "Default Boat Speed (kts)\n", two lines
        // high with the text in the upper one, above the middle of its field.
        {
          wxString t = c->GetLabel();
          bool cut = false;
          while (t.EndsWith("\n")) {
            t.RemoveLast();
            cut = true;
          }
          if (cut) {
            c->SetLabel(t);
            c->InvalidateBestSize();
            c->SetMinSize(wxSize(c->GetMinSize().x, -1));
            if (c->GetParent()) parents.insert(c->GetParent());
          }
        }
        const int lines = static_cast<int>(c->GetLabel().Freq('\n')) + 1;
        const int need = std::max(44, lines * QFontMetrics(q->font()).lineSpacing() + 12);
        if (c->GetMinSize().y < need) {
          c->SetMinSize(wxSize(c->GetMinSize().x, need));
          if (c->GetParent()) parents.insert(c->GetParent());
        }
      }
      visit(c);
    }
  };
  visit(root);
  for (wxWindow* p : parents) p->Layout();
  // The panels around a row that got taller grow with it, also when an earlier pass
  // fixed their height (Connections: the talker ID row under a two-line switch row
  // was cut off at the bottom of its card).
  for (wxWindow* p : parents)
    for (wxWindow* w = p; w && w != root; w = w->GetParent()) {
      w->InvalidateBestSize();
      if (wxSizer* sz = w->GetSizer()) {
        const int need = sz->CalcMin().y;
        if (w->GetMinSize().y > 0 && w->GetMinSize().y < need)
          w->SetMinSize(wxSize(w->GetMinSize().x, need));
        w->Layout();
      }
    }
  if (!parents.empty()) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
}

// Melding met eigen knoppen (veilige modus, vragen; window_fit.cpp, bladsoort 0): alleen
// de iOS-opmaak, zonder de indeling te veranderen (de melding houdt haar maat).
void ocpnios_RoundWindow(QWidget* w, double radius);  // action_sheet.mm

// Een melding opmaken als een iOS-melding (UIAlertController): afgerond, licht grijs
// (donker in schemer en nacht), tekst in het midden, knoppen als volle-breedte
// tekstknoppen met een dunne lijn erboven. Het kader en de brede grijze knop oogden als
// een desktopmelding (Xander, 26 nov 2026, getijmelding op de Mac). Ook voor
// OCPNMessageDialog (window_fit.cpp, ocpnios_alert).
void ocpnios_HideBusyHud();  // startup_busy.mm
void ocpnios_AlertStyle(QWidget* dialog) {
  ocpnios_HideBusyHud();  // a message waits for the user, not for work
  if (!dialog) return;
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  dialog->setObjectName("ocpnios_alert_dialog");
  dialog->setStyleSheet(
      QString("QDialog#ocpnios_alert_dialog { background-color: %1; border: none; }"
              " QDialog#ocpnios_alert_dialog QLabel { color: %2; background: transparent; }"
              " QDialog#ocpnios_alert_dialog QPushButton { background: transparent; color: %3;"
              "   border: none; border-top: 1px solid %4; border-radius: 0px;"
              "   font-size: 17px; padding: 11px 8px; min-height: 22px; }"
              " QDialog#ocpnios_alert_dialog QPushButton:default { font-weight: 600; }"
              " QDialog#ocpnios_alert_dialog QPushButton:pressed { background: %4; }")
          .arg(dark ? "#2c2c2e" : "#f2f2f2", dark ? "#d0d0d4" : "#000000",
               ocpnios_ButtonText(), dark ? "#48484a" : "#c6c6c8"));
  // Afgeronde hoeken op de laag van het venster; pas als het venster bestaat.
  QPointer<QWidget> g(dialog);
  QTimer::singleShot(0, dialog, [g]() { if (g) ocpnios_RoundWindow(g, 14); });
}

// A table of values straight on a window, not in a group box (Weather Routing's cursor
// and route position: "Time | ...", "Position | ..."): on a card of its own with lines
// between the rows, as the statistics, over the width of the window. Only a table in
// the window's own sizer (or one level below it, under the sheet's header room).
void ocpnios_ValueTableCards(wxWindow* ww) {
  if (!ww || !ww->IsTopLevel() || !ww->GetSizer()) return;
  wxSizer* top = ww->GetSizer();
  std::vector<wxSizer*> levels{top};
  for (wxSizerItem* it : top->GetChildren())
    if (it->IsSizer() && !dynamic_cast<wxStaticBoxSizer*>(it->GetSizer()))
      levels.push_back(it->GetSizer());
  for (wxSizer* outer : levels) {
    for (wxSizerItem* it : outer->GetChildren()) {
      auto* fg = it->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(it->GetSizer()) : nullptr;
      if (!fg || fg->GetEffectiveColsCount() != 2 || fg->GetItemCount() < 4) continue;
      bool texts = true;
      for (wxSizerItem* c : fg->GetChildren())
        if (!c->IsWindow() || !dynamic_cast<wxStaticText*>(c->GetWindow())) texts = false;
      wxWindow* any = FirstWindowIn(fg);
      if (!texts || !any || !any->GetHandle() || any->GetParent() != ww) continue;
      if (any->GetHandle()->property("ocpnios_loosecard").toBool()) continue;
      it->SetFlag(wxEXPAND | wxALL);
      it->SetBorder(kCardSide + kCardInner);
      // Over the width of the card: the column it is in grows with the window.
      if (auto* og = dynamic_cast<wxFlexGridSizer*>(outer))
        if (og->GetEffectiveColsCount() == 1 && !og->IsColGrowable(0)) og->AddGrowableCol(0);
      if (!fg->IsColGrowable(1)) fg->AddGrowableCol(1);
      ocpnios_LooseSwitchCard(it, any);
    }
  }
}

void ocpnios_AlertLook(QWidget* dialog) {
  if (!dialog || dialog->property("ocpnios_alertlook").toBool()) return;
  dialog->setProperty("ocpnios_alertlook", true);
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  dialog->setStyleSheet(dialog->styleSheet() + ocpnios_SheetStyle(dark));
  ocpnios_AlertStyle(dialog);
  FitBoxRadii(dialog);
  // A small window with a table of values (Weather Routing's statistics): one pair
  // per row. The screen width decides, the window is still at its desktop size here.
  if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(dialog)) {
    const QRect avail = dialog->screen() ? dialog->screen()->availableGeometry() : QRect();
    const QSize before = dialog->size();
    ValuePairsFor(ww, avail.width());
    ocpnios_ValueTableCards(ww);
    if (avail.isValid() && ww->GetMinSize().x > avail.width() - 32)
      ww->SetMinSize(wxSize(avail.width() - 32, ww->GetMinSize().y));
    ww->Layout();
    ww->Fit();
    // Narrower now: in the middle again.
    if (avail.isValid() && dialog->size() != before)
      dialog->move(avail.left() + (avail.width() - dialog->width()) / 2,
                   avail.top() + (avail.height() - dialog->height()) / 2);
  }
  // A message while the "Working..." indicator is up (chart downloader: wrong catalogue
  // URL): the indicator (a window above the app, startup_busy.mm) covered the message.
  // The app now waits for the user, not for work: away with it.
  ocpnios_HideBusyHud();
  // De knoppen krijgen meer opvulling dan bij het indelen van de melding; zonder nieuwe
  // indeling bleven ze te smal ("gre", "nnulee" bij Akkoord/Annuleren, 5.14.2,
  // 10 nov 2026). Knoppen minstens zo breed als hun tekst, dan opnieuw indelen.
  wxWindow* ww = wxWindow::QtRetrieveWindowPointer(dialog);
  if (!ww) return;
  bool grew = false;
  std::function<void(wxWindow*)> visit = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* b = dynamic_cast<wxButton*>(c)) {
        if (QWidget* bq = b->GetHandle()) {
          bq->ensurePolished();
          const QSize sh = bq->sizeHint();
          if (b->GetSize().x < sh.width() || b->GetSize().y < sh.height()) {
            b->SetMinSize(wxSize(std::max(b->GetMinSize().x, sh.width()),
                                 std::max(b->GetMinSize().y, sh.height())));
            grew = true;
          }
        }
      }
      visit(c);
    }
  };
  visit(ww);
  if (!grew) return;
  ww->Layout();
  // Past de melding niet meer, dan breder; window_fit zet haar weer in het midden.
  if (ww->GetSizer()) {
    const wxSize need = ww->GetSizer()->GetMinSize();
    const wxSize cur = ww->GetClientSize();
    if (need.x > cur.x || need.y > cur.y)
      ww->SetClientSize(wxSize(std::max(need.x, cur.x), std::max(need.y, cur.y)));
  }
}

void ocpnios_RetintIconButtons();  // hieronder

// Na het wisselen van kleurenschema (color_scheme.mm): open bladen opnieuw opmaken.
void ocpnios_RefreshOptionsLook();  // options_ios.cpp

void ocpnios_NightFilterAll();  // night_filter.cpp
void ocpnios_RefitSheet(QWidget* w);  // window_fit.cpp
void ocpnios_RestyleRows();     // connections_ios.cpp
void ocpnios_RetintTabPickers(QWidget* top);  // window_fit.cpp
namespace {
// A tab bar in a page as an iOS segmented control, in the colours of the look now. Again
// after each switch: the bar kept the light grey it was opened in (GRIB's "World / Local
// models" in dark mode, review 13.1, B2).
void SegmentBarLook(QTabBar* bar) {
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  bar->setStyleSheet(
      QString("QTabBar::tab { background: %1; color: %2; border: 2px solid %1;"
              " padding: 6px 12px; margin: 0px; }"
              "QTabBar::tab:first { border-top-left-radius: 9px;"
              " border-bottom-left-radius: 9px; }"
              "QTabBar::tab:last { border-top-right-radius: 9px;"
              " border-bottom-right-radius: 9px; }"
              "QTabBar::tab:selected { background: %3; border-radius: 8px;"
              " font-weight: 600; }")
          .arg(dark ? "#2c2c2e" : "#e3e3e8", dark ? "#ffffff" : "#000000",
               dark ? "#636366" : "#ffffff"));
}

// Text that kept the colour of the look it was drawn in: after a switch to dark while a
// sheet was open, "Ondiep" and "CM93 detailniveau" stayed black on the dark cards
// (build 13). The sheet's style sheet fixes the palette of each part at its last
// polish, so the parts no longer follow the sheet or the new iOS theme, which Qt applies
// only after this. Plain black or white text is turned round; grey notes, coloured text
// and text with a colour in its own style sheet keep theirs.
void FlipSheetText() {
  const bool dark = qApp->property("ocpnios_dark").toBool();
  const QColor want = dark ? QColor(Qt::white) : QColor(Qt::black);
  const QColor other = dark ? QColor(Qt::black) : QColor(Qt::white);
  for (QWidget* top : QApplication::topLevelWidgets()) {
    // Sheets only: the boxes on the chart (status, compass) keep their own colours.
    if (!top->isVisible() || !top->property("ocpnios_look_dark").isValid()) continue;
    for (QWidget* w : top->findChildren<QWidget*>()) {
      if (!qobject_cast<QLabel*>(w) && !qobject_cast<QAbstractButton*>(w)) continue;
      if (qobject_cast<QPushButton*>(w) || w->property("ocpnios_keepcolour").isValid() ||
          w->styleSheet().contains("color"))
        continue;
      QPalette p = w->palette();
      if (p.color(QPalette::WindowText) != other) continue;
      p.setColor(QPalette::WindowText, want);
      w->setPalette(p);
    }
  }
}
}  // namespace

void ocpnios_RefreshSheetLooks();

namespace {
// A sheet hidden during a change of look and shown again (Weather Routing closed at
// night and opened by day): the refresh below passes only open windows, and it came back
// half in the old look, dark header and frame round light lists (layout session, 5 Dec
// 2026). Once shown: the whole refresh again, as for a switch with it open.
class StaleLookFilter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Show || !obj->isWidgetType()) return false;
    auto* w = static_cast<QWidget*>(obj);
    if (!w->isWindow() || !w->property("ocpnios_look_dark").isValid() ||
        w->property("ocpnios_look_gen").toInt() == g_lookGen)
      return false;
    w->setProperty("ocpnios_look_gen", g_lookGen);
    QTimer::singleShot(0, qApp, [] { ocpnios_RefreshSheetLooks(); });
    return false;
  }
};
}  // namespace

void ocpnios_RefreshSheetLooks() {
  static StaleLookFilter* stale = nullptr;
  if (!stale && qApp) qApp->installEventFilter(stale = new StaleLookFilter(qApp));
  ++g_lookGen;
  ocpnios_RefreshOptionsLook();
  ocpnios_NightFilterAll();  // dusk and night: every window above the chart in red
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->property("ocpnios_look_dark").isValid() || !top->isVisible()) continue;
    if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(top)) ocpnios_SheetLook(ww);
    // A form in the sheet that was laid out by itself has a style of its own (the connection
    // editor in Settings: light cards with the white text of the sheet at night, OCI-162).
    for (QWidget* c : top->findChildren<QWidget*>())
      if (!c->isWindow() && c->property("ocpnios_look_dark").isValid())
        if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(c)) ocpnios_SheetLook(ww);
    for (QTabBar* bar : top->findChildren<QTabBar*>())
      if (bar->property("ocpnios_segment").toBool()) SegmentBarLook(bar);
    ocpnios_RetintTabPickers(top);
    for (QPushButton* b : top->findChildren<QPushButton*>()) {
      if (b->property("ocpnios_inlinebtn").toBool()) b->setStyleSheet(InlineButtonStyle());
      else if (b->property("ocpnios_filebtn").toBool()) b->setStyleSheet(FileButtonStyle());
      else if (b->property("ocpnios_checkvaluebtn").toBool())
        b->setStyleSheet(CheckValueButtonStyle());
    }
    // Round radio buttons keep the palette they were drawn with: after a switch between
    // light and dark they stayed black on white or white on black (Tactics' Performance
    // Parameters, OCI-218). The ground and the dot of the new look.
    {
      const bool dk = top->property("ocpnios_look_dark").toInt() == 2;
      for (QRadioButton* r : top->findChildren<QRadioButton*>()) {
        QPalette p = r->palette();
        for (const auto g : {QPalette::Active, QPalette::Inactive}) {
          p.setColor(g, QPalette::Base, QColor(dk ? "#2c2c2e" : "#ffffff"));
          p.setColor(g, QPalette::Text, QColor(dk ? "#ffffff" : "#000000"));
          p.setColor(g, QPalette::WindowText, QColor(dk ? "#ffffff" : "#000000"));
          p.setColor(g, QPalette::Window, QColor(dk ? "#1c1c1e" : "#ffffff"));
        }
        r->setPalette(p);
      }
    }
    for (QWidget* c : top->findChildren<QWidget*>()) c->update();
    // The strip under a panel's content (window_fit.cpp, FitToScreen) in the new ground
    // colour: it stayed light at night, a bright red band under Weather Routing (#8).
    if (QWidget* fill = top->findChild<QWidget*>("ocpnios_homefill", Qt::FindDirectChildrenOnly))
      fill->setStyleSheet(QString("background-color: %1;")
                              .arg(ocpnios_UiLook() == kUiLight ? "#f2f2f7" : "#000000"));
    // A popover's arrow in the new sheet colour (window_fit.cpp).
    if (top->property("ocpnios_sheet").toInt() == 5) ocpnios_RefitSheet(top);
  }
  ocpnios_RetintIconButtons();
  ocpnios_RestyleRows();  // list rows: colours are in their style sheets
  FlipSheetText();
  QTimer::singleShot(500, [] { FlipSheetText(); });  // after Qt's own theme change
  // The open sheets painted in their new look now. Queued, their paint came after the
  // chart had been drawn again in the new scheme: for about a second a white sheet over
  // the dark chart at dusk, with its header buttons already red (review 13.1).
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible() && top->property("ocpnios_look_dark").isValid())
      QCoreApplication::sendPostedEvents(top, QEvent::UpdateRequest);
}

// Na de iOS-opmaak (grotere opvulling van knoppen, vaste breedtes uit de desktopversie):
//  - knoppen minstens zo groot als hun tekst in de iOS-stijl ("ies lettertype",
//    "Selecteer … geluid" boven en onder afgekapt; iPhone 10 nov 2026);
//  - schuifregelaars en velden die rechts buiten de pagina vallen smaller
//    (Schaalfactor-regelaars in Gebruikersinterface).
namespace {
bool OnlyButtons(wxSizer* sz) {
  int n = 0;
  for (wxSizerItem* it : sz->GetChildren()) {
    if (it->IsSpacer()) continue;
    if (it->IsSizer()) {
      if (!OnlyButtons(it->GetSizer())) return false;
      n++;
      continue;
    }
    if (!it->IsWindow() || !dynamic_cast<wxButton*>(it->GetWindow())) return false;
    n++;
  }
  return n > 0;
}
bool HasShown(wxSizer* sz) {
  for (wxSizerItem* it : sz->GetChildren()) {
    if (it->IsWindow() && it->GetWindow()->IsShown()) return true;
    if (it->IsSizer() && HasShown(it->GetSizer())) return true;
  }
  return false;
}
}  // namespace

// Desktopindeling "lijst | kolom knoppen" (Templates, Kaartgroepen): op iOS de lijst over
// de volle breedte en de knoppen eronder (Xander, 10 nov 2026: "ziet er nog niet iOS
// uit"). En een groepsvak zonder zichtbare inhoud (Template Status) niet tonen.
bool ocpnios_StackListButtons(wxWindow* root) {
  bool changed = false;
  ForEachSizer(root, [&](wxSizer* sz) {
    if (auto* sb = dynamic_cast<wxStaticBoxSizer*>(sz)) {
      wxStaticBox* box = sb->GetStaticBox();
      const bool empty = !HasShown(sb);
      if (box && empty == box->IsShown()) {
        box->Show(!empty);
        changed = true;
      }
    }
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    if (!bs || bs->GetOrientation() != wxHORIZONTAL) return;
    // Rij knoppen breder dan de pagina (Kaart-downloader: "Bewerken…" half weg; MMSI:
    // "Nieuw…"): onder elkaar, elk over de volle breedte.
    if (OnlyButtons(sz) && sz->GetItemCount() > 1 && root->GetHandle() &&
        sz->GetMinSize().x > root->GetHandle()->width() - 24) {
      bs->SetOrientation(wxVERTICAL);
      for (wxSizerItem* it : sz->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
      changed = true;
      return;
    }
    wxSizerItem* list = nullptr;
    wxSizerItem* buttons = nullptr;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (it->IsSpacer()) continue;
      std::function<bool(wxSizerItem*)> hasDir = [&](wxSizerItem* x) {
        if (x->IsWindow()) return dynamic_cast<wxGenericDirCtrl*>(x->GetWindow()) != nullptr;
        if (x->IsSizer())
          for (wxSizerItem* y : x->GetSizer()->GetChildren())
            if (hasDir(y)) return true;
        return false;
      };
      const bool dirCtrl = hasDir(it);
      if (!list && (dirCtrl || ItemWantsSpace(it))) list = it;
      else if (!buttons && it->IsSizer() && OnlyButtons(it->GetSizer())) buttons = it;
    }
    if (!list || !buttons) return;
    bs->SetOrientation(wxVERTICAL);
    list->SetFlag(list->GetFlag() | wxEXPAND);
    list->SetProportion(0);
    // Zonder uitrekfactor kromp de lijst tot een streep (Kaartbestanden › Mappen).
    if (list->GetMinSize().y < 160) list->SetMinSize(wxSize(list->GetMinSize().x, 200));
    buttons->SetFlag(buttons->GetFlag() | wxEXPAND);
    buttons->SetProportion(0);
    changed = true;
  });
  if (changed) root->Layout();
  return changed;
}

QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm

// Iconen van pluginknoppen (GRIB-balk) als iOS-symbool in de accentkleur: blauw bij dag,
// rood in schemer en nacht, net als de knoppen in de kopbalk. De desktopplaatjes (rode
// pijlen, "123", @) oogden niet als iOS (Xander, 13 nov 2026: "de grib plugin ziet er
// nog totaal niet ios uit").
namespace {
// The accent of the current look: blue in light and dark mode, dimmed red at dusk and
// night. (Red for every dark look was from before dark mode and night were separate.)
QColor IconAccent() { return QColor(QString(ocpnios_Accent())); }
QImage TintImage(const QImage& src, const QColor& c) {
  QImage img = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  QPainter p(&img);
  p.setCompositionMode(QPainter::CompositionMode_SourceIn);
  p.fillRect(QRect(0, 0, img.width(), img.height()), c);
  p.end();
  img.setDevicePixelRatio(src.devicePixelRatio());
  return img;
}
const char* const kTintIconProp = "ocpnios_tinticon";
}  // namespace

wxBitmap ocpnios_PluginSymbol(const char* symbol, int pointSize) {
  QImage f = ocpnios_SymbolImage(symbol, pointSize);
  if (f.isNull()) return wxNullBitmap;
  return wxBitmap(QPixmap::fromImage(TintImage(f, IconAccent())));
}

// Plaatjesknoppen in `root` als iOS-werkbalkknop: geen kader, een vlak van minstens
// 40 pt om op te tikken, bij indrukken een lichte achtergrond. Het icoon krijgt na een
// wissel van kleurenschema de nieuwe accentkleur (ocpnios_RefreshSheetLooks).
void ocpnios_FlatIconButtons(wxWindow* root) {
  if (!root) return;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      // Ook de aan/uit-plaatjesknop (GRIB "gebied kiezen"): als blauwe knop met een
      // blauw icoon was hij een leeg blauw vlak (iPhone, 13 nov 2026). Aan = grijs vlak.
      wxControl* bb = dynamic_cast<wxBitmapButton*>(c);
      if (!bb) bb = dynamic_cast<wxBitmapToggleButton*>(c);
      if (bb) {
        if (QWidget* q = bb->GetHandle()) {
          q->setProperty(kTintIconProp, true);
          q->setStyleSheet(
              "QPushButton { border: none; background: transparent; padding: 4px;"
              " min-width: 36px; min-height: 36px; }"
              "QPushButton:pressed, QPushButton:checked {"
              " background: rgba(120,120,128,0.24); border-radius: 8px; }");
        }
        bb->SetMinSize(wxSize(40, 40));
        continue;
      }
      walk(c);
    }
  };
  walk(root);
}

void ocpnios_RetintIconButtons() {
  const QColor accent = IconAccent();
  for (QWidget* top : QApplication::topLevelWidgets()) {
    for (QAbstractButton* b : top->findChildren<QAbstractButton*>()) {
      if (!b->property(kTintIconProp).toBool() || b->icon().isNull()) continue;
      const QSize sz = b->iconSize();
      const qreal dpr = top->devicePixelRatioF();
      QPixmap pm = b->icon().pixmap(sz, dpr);
      if (pm.isNull()) continue;
      b->setIcon(QIcon(QPixmap::fromImage(TintImage(pm.toImage(), accent))));
    }
  }
}

namespace {

// Mapboom (wxGenericDirCtrl: Kaartgroepen) als iOS-lijst zoals de Bestanden-app:
// regels van 44 pt, blauw mapsymbool, pijltje om open te klappen, de bovenste mappen met
// hun pad vanaf Documenten in plaats van het hele pad van de app-container, geen
// horizontale schuifbalk. Alleen de weergave: de tekst in het model blijft het volle pad
// (options.cpp zoekt groepen op die tekst). Xander (11 nov 2026): "het bladeren door
// bestanden ziet er nog erg desktop uit".
constexpr int kDirRow = 44;
constexpr int kDirIndent = 20;

bool DarkMode() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}

int DirDepth(const QTreeView* tv, QModelIndex ix) {
  int d = 0;
  while (ix.parent().isValid() && ix.parent() != tv->rootIndex()) {
    d++;
    ix = ix.parent();
  }
  return d;
}

int DirChevronX(const QTreeView* tv, const QModelIndex& ix) {
  return 14 + DirDepth(tv, ix) * kDirIndent;
}

class DirTreeDelegate : public QStyledItemDelegate {
 public:
  DirTreeDelegate(QTreeView* tv, bool dirs) : QStyledItemDelegate(tv), m_tv(tv), m_dirs(dirs) {
    Load("folder.fill", m_folder);
    Load("map", m_leaf);
  }

  QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& ix) const override {
    // Bron in Prioriteiten op twee regels (zie SourceLines): wat hoger.
    const bool two = IsSource(ix);
    // Taller with large text (the row and its text follow the system's text size).
    const int row = std::max(kDirRow, ocpnios_TextPx(17) + 24);
    return QSize(QStyledItemDelegate::sizeHint(o, ix).width(), two ? row + 14 : row);
  }

  void paint(QPainter* p, const QStyleOptionViewItem& opt,
             const QModelIndex& ix) const override {
    if (ix.column() > 0) return;  // alleen de eerste kolom (MakeDirTree verbergt de rest)
    const bool dark = DarkMode();
    const QRect r = opt.rect;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    if (opt.state & QStyle::State_Selected)
      p->fillRect(r, dark ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea));
    const int cx = r.left() + DirChevronX(m_tv, ix);
    const int cy = r.center().y();
    if (m_tv->model() && m_tv->model()->hasChildren(ix)) {
      QPen pen(dark ? QColor(0x8d, 0x8d, 0x93) : QColor(0xb0, 0xb0, 0xb5), 2);
      pen.setCapStyle(Qt::RoundCap);
      pen.setJoinStyle(Qt::RoundJoin);
      p->setPen(pen);
      QPainterPath path;
      if (m_tv->isExpanded(ix)) {
        path.moveTo(cx - 5, cy - 2.5);
        path.lineTo(cx, cy + 2.5);
        path.lineTo(cx + 5, cy - 2.5);
      } else {
        path.moveTo(cx - 2.5, cy - 5);
        path.lineTo(cx + 2.5, cy);
        path.lineTo(cx - 2.5, cy + 5);
      }
      p->drawPath(path);
    }
    int x = cx + 14;
    const bool node = m_dirs || (m_tv->model() && m_tv->model()->hasChildren(ix));
    // Tinted at drawing time with the accent of the current look (blue, also in dark
    // mode; dimmed red at dusk and night). A fixed red for dark mode was from before
    // dark mode and night were separate looks.
    QImage folder = (node ? m_folder : m_leaf)[0];
    if (!folder.isNull()) {
      QPainter tp(&folder);
      tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
      tp.fillRect(QRect(0, 0, folder.width(), folder.height()), QColor(QString(ocpnios_Accent())));
      tp.end();
    }
    if (!folder.isNull()) {
      const QSizeF s = folder.deviceIndependentSize();
      p->drawImage(QPointF(x, cy - s.height() / 2), folder);
      x += int(s.width()) + 10;
    }
    QFont font = opt.font;
    const QVariant fv = ix.data(Qt::FontRole);
    if (fv.isValid()) font = fv.value<QFont>();
    font.setPixelSize(ocpnios_TextPx(17));  // the system's text size (wx set a fixed one)
    p->setFont(font);
    // The view's palette is not renewed when the look changes: text was dark grey on the
    // dark card.
    p->setPen(dark ? QColor(0xf2, 0xf2, 0xf7) : QColor(0x1c, 0x1c, 0x1e));
    const QRect tr(x, r.top(), r.right() - 12 - x, r.height());
    QString line1, line2;
    if (IsSource(ix) && SourceLines(Label(ix), line1, line2)) {
      // Prioriteiten (connections_ios.cpp): de verbinding zoals in de lijst met
      // verbindingen ("TCP:localhost:10111"), eronder grijs de zin en het protocol. Op
      // één regel viel de poort weg ("nmea0183…:0;GNRMC").
      const QFontMetrics fm(font);
      const int h1 = fm.height();
      QFont small = opt.font;
      small.setBold(false);
      small.setPointSizeF(small.pointSizeF() * 0.85);
      const QFontMetrics sm(small);
      const int top = r.top() + (r.height() - h1 - sm.height() - 2) / 2;
      // Vet (actieve bron) tekende iets breder dan gemeten: wat marge.
      p->drawText(QRect(x, top, tr.width(), h1), Qt::AlignLeft | Qt::AlignVCenter,
                  fm.elidedText(line1, Qt::ElideMiddle, tr.width() - 10));
      p->setFont(small);
      p->setPen(dark ? QColor(0x8d, 0x8d, 0x93) : QColor(0x8e, 0x8e, 0x93));
      p->drawText(QRect(x, top + h1 + 2, tr.width(), sm.height()),
                  Qt::AlignLeft | Qt::AlignVCenter,
                  sm.elidedText(line2, Qt::ElideRight, tr.width()));
    } else {
      const QString text = QFontMetrics(font).elidedText(Label(ix), Qt::ElideMiddle, tr.width());
      p->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, text);
    }
    // A line between rows, not under the last one (iOS 26: it ran into the round
    // corner of the card).
    if (m_tv && m_tv->indexBelow(ix).isValid()) {
      p->setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.6));
      p->drawLine(QPointF(x, r.bottom() + 0.5), QPointF(r.right(), r.bottom() + 0.5));
    }
    p->restore();
  }

 private:
  // Een bron onder een categorie in Prioriteiten (eigenschap gezet in connections_ios.cpp).
  bool IsSource(const QModelIndex& ix) const {
    return m_tv && m_tv->property("ocpnios_prio_sources").toBool() && DirDepth(m_tv, ix) >= 2 &&
           ix.data(Qt::DisplayRole).toString().contains(';');
  }
  // "nmea0183 TCP:localhost:10111:0;GNRMC" -> "TCP:localhost:10111" en
  // "GNRMC · nmea0183". Het laatste ":0" (volgnummer binnen de verbinding) valt weg.
  static bool SourceLines(const QString& label, QString& line1, QString& line2) {
    const int sp = label.indexOf(' ');
    const int sc = label.lastIndexOf(';');
    if (sp <= 0 || sc <= sp) return false;
    const QString proto = label.left(sp);
    QString iface = label.mid(sp + 1, sc - sp - 1);
    const QString what = label.mid(sc + 1);
    const int lc = iface.lastIndexOf(':');
    if (lc > 0 && iface.count(':') >= 3) {
      bool num = false;
      iface.mid(lc + 1).toInt(&num);
      if (num) iface = iface.left(lc);
    }
    line1 = iface;
    line2 = what.isEmpty() ? proto : what + QString::fromUtf8(" \u00b7 ") + proto;
    return true;
  }
  QString Label(const QModelIndex& ix) const {
    QString t = ix.data(Qt::DisplayRole).toString();
    if (DirDepth(m_tv, ix) > 0 || !t.startsWith('/')) return t;
    // Bovenste map: het pad vanaf Documenten (de map van de app in de Bestanden-app).
    const int d = t.lastIndexOf("/Documents");
    if (d >= 0) {
      const QString rest = t.mid(d + 10);
      return rest.isEmpty() || rest == "/" ? QStringLiteral("Documenten") : rest.mid(1);
    }
    return t.section('/', -1, -1, QString::SectionSkipEmpty);
  }
  static void Load(const char* name, QImage out[2]) {
    QImage f = ocpnios_SymbolImage(name, 17);
    if (f.isNull()) return;
    for (int dark = 0; dark < 2; dark++) {
      QImage img = f.convertToFormat(QImage::Format_ARGB32_Premultiplied);
      QPainter p(&img);
      p.setCompositionMode(QPainter::CompositionMode_SourceIn);
      p.fillRect(QRect(0, 0, img.width(), img.height()),
                 dark ? QColor(0xd0, 0x60, 0x60) : QColor(0x00, 0x7a, 0xff));
      p.end();
      img.setDevicePixelRatio(f.devicePixelRatio());
      out[dark] = img;
    }
  }
  QTreeView* m_tv;
  bool m_dirs;
  QImage m_folder[2];
  QImage m_leaf[2];
};

// Tik op het pijltje: map open- of dichtklappen (de inspringruimte met Qt's eigen
// driehoekjes is weg).
class DirTreeTap : public QObject {
 public:
  // anywhere: a tap anywhere on a row with children opens or closes it (a list of
  // groups, such as the catalogues of Chart Downloader > New chart source: "Europe" did
  // not open on a tap, only on its chevron; 29 Nov 2026). In a folder tree a tap
  // on the row chooses the folder, so there only the chevron opens it.
  DirTreeTap(QTreeView* tv, bool anywhere) : QObject(tv), m_tv(tv), m_anywhere(anywhere) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::MouseButtonPress)
      m_down = static_cast<QMouseEvent*>(ev)->position().toPoint();
    if (ev->type() != QEvent::MouseButtonRelease) return false;
    const QPoint pos = static_cast<QMouseEvent*>(ev)->position().toPoint();
    if ((pos - m_down).manhattanLength() >= 12) return false;  // a scroll, not a tap
    const QModelIndex ix = m_tv->indexAt(pos);
    if (!ix.isValid() || !m_tv->model()->hasChildren(ix)) return false;
    if (!m_anywhere) {
      const int cx = m_tv->visualRect(ix).left() + DirChevronX(m_tv, ix);
      if (pos.x() < cx - 16 || pos.x() > cx + 16) return false;
    }
    m_tv->setExpanded(ix, !m_tv->isExpanded(ix));
    return false;
  }

 private:
  QTreeView* m_tv;
  bool m_anywhere;
  QPoint m_down;
};

void MakeDirTree(wxTreeCtrl* tc, QTreeView* tv, bool dirs) {
  if (tv->property("ocpnios_dirtree").toBool()) return;
  tv->setProperty("ocpnios_dirtree", true);
  // wxQt tekent de afbeelding van een regel zelf, na de weergave (wxQTreeWidget::drawRow),
  // linksboven in de regel: het oude gele mapje lag over het pijltje. Een lijst met even
  // veel doorzichtige afbeeldingen: wx tekent dan niets zichtbaars. Niet leeg laten: wx
  // vraagt de afbeelding op volgnummer op zonder te controleren.
  if (wxImageList* old = tc->GetImageList()) {
    const int n = old->GetImageCount();
    auto* clear = new wxImageList(1, 1, true, std::max(1, n));
    wxImage img(1, 1);
    img.InitAlpha();
    img.SetAlpha(0, 0, 0);
    for (int i = 0; i < std::max(1, n); i++) clear->Add(wxBitmap(img));
    tc->AssignImageList(clear);  // de boom ruimt hem op
  }
  // Geen naam bewerken bij een tik op een gekozen regel: dat opende het toetsenbord
  // (wxQt zet SelectedClicked aan); in deze lijsten heeft hernoemen geen betekenis.
  tv->setEditTriggers(QAbstractItemView::NoEditTriggers);
  tv->setIndentation(0);
  tv->setRootIsDecorated(false);
  tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  tv->setUniformRowHeights(true);
  // Eén kolom over de volle breedte. Overige kolommen (de boom van Nieuwe kaartbron
  // meldt er meer) verbergen: de weergave stond anders in elke kolom herhaald.
  if (QHeaderView* h = tv->header()) {
    for (int c = 1; tv->model() && c < tv->model()->columnCount(); c++)
      tv->setColumnHidden(c, true);
    h->setStretchLastSection(true);
    h->setSectionResizeMode(QHeaderView::Stretch);
  }
  tv->setItemDelegate(new DirTreeDelegate(tv, dirs));
  // A tap on a row opens it only in the catalogue tree of Chart Downloader > New chart
  // source; in other trees (chart groups, priorities) a tap selects, as before.
  bool anywhere = false;
  if (!dirs)
    if (wxWindow* top = wxGetTopLevelParent(tc))
      anywhere = top->GetLabel() == wxGetTranslation("New chart source", "opencpn-chartdldr_pi") ||
                 top->GetLabel() == "New chart source";
  tv->viewport()->installEventFilter(new DirTreeTap(tv, anywhere));
  tv->setStyleSheet(tv->styleSheet() +
                    "QTreeView::branch { image: none; border-image: none; }");
  tv->viewport()->update();
}

}  // namespace

// A grid whose fields keep their desktop width ran off the right of a narrow phone
// (Mark properties > Extended on a 375 or 402 pt iPhone: range rings with the colour
// button, tide station with its button; Route and Track properties alike). Only when a
// row really runs off: its text fields and choices are then made as much narrower as
// needed, shared out by their width. The margin on the right taken as the one on the
// left. Also after the sheet has its final width (window_fit.cpp, FitSheetContent).
// Every change keeps the value it replaced and is undone first on each call, so a sheet
// that became wider (turned to landscape, a wider iPad window) gets its own sizes back.
namespace {
const char* const kWgMinW = "ocpnios_wg_minw";  // the minimum width before, on the handle
const char* const kWgMinH = "ocpnios_wg_minh";
const char* const kWgSet = "ocpnios_wg_set";    // the minimum width set here
const char* const kWgWrap = "ocpnios_wg_wrap";      // a label's word wrap before
const char* const kWgPolicy = "ocpnios_wg_policy";  // a choice's size policy before
const char* const kWgLength = "ocpnios_wg_length";
const char* const kWgQMinW = "ocpnios_wg_qminw";
std::map<wxSizer*, int> g_wgGap;        // a grid's column gap before (now 8)
std::set<wxSizerItem*> g_wgBorder;      // items given a left border of 5

void WgRememberMin(wxWindow* w) {
  QWidget* h = w->GetHandle();
  if (!h || h->property(kWgMinW).isValid()) return;
  h->setProperty(kWgMinW, w->GetMinSize().x);
  h->setProperty(kWgMinH, w->GetMinSize().y);
}

void WgSetMinWidth(wxWindow* w, int x) {
  WgRememberMin(w);
  w->SetMinSize(wxSize(x, w->GetMinSize().y));
  w->InvalidateBestSize();
  if (w->GetHandle()) w->GetHandle()->setProperty(kWgSet, w->GetMinSize().x);
}

void WgNarrowChoice(QComboBox* qc) {
  if (!qc->property(kWgPolicy).isValid()) {
    qc->setProperty(kWgPolicy, (int)qc->sizeAdjustPolicy());
    qc->setProperty(kWgLength, qc->minimumContentsLength());
    qc->setProperty(kWgQMinW, qc->minimumWidth());
  }
  qc->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  qc->setMinimumContentsLength(std::max(4, (int)qc->currentText().size()));
  qc->setMinimumWidth(0);
}

}  // namespace

// Undo every change of an earlier call under root; true if there was one. Also at the
// start of FitSheetContent (window_fit.cpp), so that FitToWidth starts from the sheet's
// own sizes.
bool ocpnios_WgRestore(wxWindow* root) {
  bool any = false;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    if (QWidget* h = w->GetHandle()) {
      if (h->property(kWgMinW).isValid()) {
        // Only when the minimum is still the one set here: FitToWidth may have set one
        // for the new width since (turned to landscape and back), and the older value
        // would undo that.
        if (w->GetMinSize().x == h->property(kWgSet).toInt()) {
          w->SetMinSize(wxSize(h->property(kWgMinW).toInt(), h->property(kWgMinH).toInt()));
          w->InvalidateBestSize();
          any = true;
        }
        h->setProperty(kWgMinW, QVariant());
        h->setProperty(kWgMinH, QVariant());
        h->setProperty(kWgSet, QVariant());
      }
      if (h->property(kWgWrap).isValid()) {
        if (auto* ql = qobject_cast<QLabel*>(h)) ql->setWordWrap(h->property(kWgWrap).toBool());
        h->setProperty(kWgWrap, QVariant());
        any = true;
      }
      if (auto* qc = qobject_cast<QComboBox*>(h); qc && qc->property(kWgPolicy).isValid()) {
        qc->setSizeAdjustPolicy((QComboBox::SizeAdjustPolicy)qc->property(kWgPolicy).toInt());
        qc->setMinimumContentsLength(qc->property(kWgLength).toInt());
        qc->setMinimumWidth(qc->property(kWgQMinW).toInt());
        qc->setProperty(kWgPolicy, QVariant());
        any = true;
      }
    }
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel()) walk(c);
  };
  walk(root);
  // Sizers and items only when found in this window's tree now (so still alive), and only
  // with the value set here (a new one at a freed address keeps its own).
  ForEachSizer(root, [&](wxSizer* sz) {
    if (auto it = g_wgGap.find(sz); it != g_wgGap.end()) {
      if (auto* fg = dynamic_cast<wxFlexGridSizer*>(sz); fg && fg->GetHGap() == 8)
        fg->SetHGap(it->second);
      g_wgGap.erase(it);
      any = true;
    }
    for (wxSizerItem* item : sz->GetChildren())
      if (g_wgBorder.erase(item) && item->GetBorder() == 5) {
        item->SetFlag(item->GetFlag() & ~wxLEFT);
        item->SetBorder(0);
        any = true;
      }
  });
  return any;
}

namespace {

// Fields that may be narrower than their desktop width: text fields (also the panel of a
// TextField with one in it), choices, combo boxes, spin fields and colour pickers. Not
// switches, buttons or lists: they keep their best size.
bool WgNarrowable(wxWindow* w) {
  if (dynamic_cast<wxListBox*>(w)) return false;
  if (dynamic_cast<wxTextCtrl*>(w) || dynamic_cast<wxChoice*>(w) ||
      dynamic_cast<wxComboBox*>(w) || dynamic_cast<wxItemContainer*>(w) ||
      dynamic_cast<wxSpinCtrl*>(w) || dynamic_cast<wxSpinCtrlDouble*>(w) ||
      dynamic_cast<wxColourPickerCtrl*>(w))
    return true;
  if (dynamic_cast<wxPanel*>(w) && !dynamic_cast<wxControl*>(w))
    for (wxWindow* c : w->GetChildren())
      if (dynamic_cast<wxTextCtrl*>(c)) return true;
  return false;
}

// Each scrolling page down to the rows: its content width from the present sizes.
void WgRelayout(wxWindow* root) {
  std::function<void(wxWindow*)> inval = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel()) inval(c);
    w->InvalidateBestSize();
  };
  inval(root);
  root->Layout();
  std::function<void(wxWindow*)> fit = [&](wxWindow* w) {
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(w)) {
      sw->Layout();
      sw->FitInside();
    }
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel()) fit(c);
  };
  fit(root);
}
}  // namespace

void ocpnios_FitWideGrids(wxWindow* root) {
  QWidget* rq = root ? root->GetHandle() : nullptr;
  if (!rq) return;
  // Not Settings: it fits its own pages (IosFitPage), and is built hidden at the start,
  // when its rows do not have their places yet. Its flag is set before its pages are made
  // (options_ios.cpp, IosCreateHeader).
  if (rq->window()->property("ocpnios_noclose").toBool()) return;
  if (wxWindow* top = wxGetTopLevelParent(root))
    if (top->GetHandle() && top->GetHandle()->property("ocpnios_noclose").toBool()) return;
  // From the sheet's own sizes each time: what fitted a narrower width is undone first.
  const bool undone = ocpnios_WgRestore(root);
  if (undone) WgRelayout(root);
  // Measured again after each new layout: the first widths were not yet the final ones.
  for (int round = 0; round < 6; round++) {
    // Not wider than the screen: a sheet may not have its final width yet.
    int W = rq->width();
    if (QScreen* scr = rq->screen()) W = std::min(W, scr->availableGeometry().width());
    if (rq->window() != rq) W = std::min(W, rq->window()->width() > 0 ? rq->window()->width() : W);
    bool any = false;
    ForEachSizer(root, [&](wxSizer* sz) {
      auto* fg = dynamic_cast<wxFlexGridSizer*>(sz);
      if (!fg || fg->GetCols() < 2) return;
      int left = INT_MAX, right = 0;
      std::vector<wxWindow*> grow;
      const auto& items = fg->GetChildren();
      int i = 0;
      for (wxSizerItem* it : items) {
        const int col = i++ % fg->GetCols();
        if (!it->IsWindow() || !it->IsShown()) continue;
        wxWindow* w = it->GetWindow();
        QWidget* q = w->GetHandle();
        if (!q || q->isHidden()) continue;  // also on a tab not shown yet
        const int x = q->mapTo(rq, QPoint(0, 0)).x();
        left = std::min(left, x);
        right = std::max(right, x + q->width());
        if (fg->IsColGrowable(col) && WgNarrowable(w)) grow.push_back(w);
      }
      if (left == INT_MAX) return;
      // Too wide by what the row shows or by what its grid asks (a bitmap button asked 89
      // and showed 57), whichever is more. The fields end as far from the right as the row
      // starts from the left: then the card around them keeps its margin too.
      const int edge = W - left;
      const int excess = std::max(right, left + fg->CalcMin().x - 10) - edge;
      if (excess <= 0) return;
      // The other choices of the row too: Qt drew one wider than its cell, over the field
      // beside it (range rings: the unit choice).
      for (wxSizerItem* it : items)
        if (it->IsWindow() && it->GetWindow()->GetHandle())
          if (auto* qc = qobject_cast<QComboBox*>(it->GetWindow()->GetHandle())) {
            WgNarrowChoice(qc);
            // Room beside it as the other cells have (OpenCPN added the unit choice
            // without a border; with narrower fields it touched the distance field).
            if (it->GetBorder() == 0) {
              it->SetFlag(it->GetFlag() | wxLEFT);
              it->SetBorder(5);
              g_wgBorder.insert(it);
            }
          }
      // Only as much narrower as the row is too wide, shared out by width: a choice kept
      // room for its arrow, and a grid that does not stretch (tide station) its field.
      int sum = 0;
      for (wxWindow* w : grow) sum += w->GetEffectiveMinSize().x;
      int gained = 0;
      for (wxWindow* w : grow) {
        if (sum <= 0) break;
        const int cur = w->GetEffectiveMinSize().x;
        // A choice no narrower than its text and arrow (Qt keeps it as wide as its
        // longest item otherwise, drawn over the field beside it), nor narrower than Qt
        // lets it be drawn.
        int floor = std::max(44, w->GetHandle()->minimumWidth());
        if (auto* qc = qobject_cast<QComboBox*>(w->GetHandle())) {
          WgNarrowChoice(qc);
          floor = std::max(floor, qc->minimumSizeHint().width());
        }
        const int to = std::max(floor, cur - (excess * cur + sum - 1) / sum);
        if (to >= cur) continue;
        gained += cur - to;
        WgSetMinWidth(w, to);
        // A composite (colour picker): its own button as much narrower.
        for (wxWindow* c : w->GetChildren())
          if (!c->IsTopLevel() && c->GetHandle())
            WgSetMinWidth(c, std::max(30, c->GetHandle()->width() - (cur - to)));
        any = true;
        // A window above it that kept the width of the first layout as its minimum (a
        // notebook page fitted to its content) would hold the row as wide as before.
        for (wxWindow* p = w->GetParent(); p && p != root && !p->IsTopLevel(); p = p->GetParent())
          if (p->GetMinSize().x > W - 2 * std::min(left, 16)) WgSetMinWidth(p, -1);
      }
      // Still too wide (a choice that cannot be narrower, the icon choice of a mark): the
      // longest labels of the other columns over more lines, as in iOS Settings ("Show
      // waypoint name" beside its switch).
      const int rest = excess - gained;
      if (rest <= 0) return;
      std::vector<wxStaticText*> labels;
      i = 0;
      for (wxSizerItem* it : items) {
        const int col = i++ % fg->GetCols();
        if (fg->IsColGrowable(col) || !it->IsWindow() || !it->IsShown()) continue;
        if (auto* st = dynamic_cast<wxStaticText*>(it->GetWindow()))
          if (st->GetHandle()) labels.push_back(st);
      }
      // The width a label takes now: its own minimum once it was wrapped here.
      const auto width = [](wxStaticText* st) {
        return st->GetHandle()->property(kWgWrap).isValid() ? st->GetMinSize().x
                                                            : st->GetBestSize().x;
      };
      int widest = 0;
      for (wxStaticText* st : labels) widest = std::max(widest, width(st));
      const int to = std::max(80, widest - rest);
      for (wxStaticText* st : labels) {
        if (width(st) <= to) continue;
        if (auto* ql = qobject_cast<QLabel*>(st->GetHandle())) {
          if (!ql->property(kWgWrap).isValid()) ql->setProperty(kWgWrap, ql->wordWrap());
          ql->setWordWrap(true);
          const int h = ql->heightForWidth(to);
          WgRememberMin(st);
          st->SetMinSize(wxSize(to, h > 0 ? h : -1));
          st->InvalidateBestSize();
          ql->setProperty(kWgSet, st->GetMinSize().x);
          any = true;
        }
      }
      // A label breaks at most at a word: less room between the columns as well.
      if (fg->GetHGap() > 8) {
        g_wgGap.emplace(fg, fg->GetHGap());
        fg->SetHGap(8);
        any = true;
      }
    });
    if (!any) break;
    // A static box in wxQt also asks the width its children had (QGroupBox measures
    // them), so a box around such a row (range rings inside Extended) kept it wide: a
    // small minimum of its own, the rows inside it set its width.
    std::function<void(wxWindow*)> boxes = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) boxes(c);
      if (dynamic_cast<wxStaticBox*>(w)) WgSetMinWidth(w, 44);
    };
    boxes(root);
    WgRelayout(root);
  }
}

void ocpnios_FixControls(wxWindow* root) {
  QWidget* rq = root ? root->GetHandle() : nullptr;
  if (!rq) return;
  // Losse tekstregels die in de Qt-letter breder zijn dan de rest van hun ouder: op
  // woordgrenzen afbreken. wx meet ~15% te smal, en de tekstregels van CreateTextSizer
  // (meldingen, keuzevragen) zijn elk een eigen label; de WeatherRouting-importvraag liep
  // rechts weg (iPhone, 11 nov 2026).
  {
    bool any = false;
    // Eerst de regels van één alinea samenvoegen tot één label: CreateTextSizer zet elke
    // regel van de desktopafbreking in een eigen label; per regel afbreken gaf rafelige
    // regels ("the / standard / boats"). Een witregel (spacer) blijft een alinea-grens.
    ForEachSizer(root, [&](wxSizer* sz) {
      auto* bs = dynamic_cast<wxBoxSizer*>(sz);
      if (!bs || bs->GetOrientation() != wxVERTICAL) return;
      // Alleen een tekstblok zoals wxDialog::CreateTextSizer het maakt: niets dan
      // tekstregels (en witregels), minstens drie. Losse labels elders blijven apart.
      int texts = 0;
      for (wxSizerItem* it : sz->GetChildren()) {
        if (it->IsSpacer()) continue;
        if (!it->IsWindow() || !dynamic_cast<wxStaticText*>(it->GetWindow())) return;
        texts++;
      }
      if (texts < 3) return;
      wxStaticText* head = nullptr;
      int run = 0;
      for (wxSizerItem* it : sz->GetChildren()) {
        auto* st = it->IsWindow() ? dynamic_cast<wxStaticText*>(it->GetWindow()) : nullptr;
        if (!st || !it->IsShown() || st->GetLabel().empty()) {
          head = nullptr;
          run = 0;
          continue;
        }
        if (!head) {
          head = st;
          run = 1;
          continue;
        }
        // From the texts before any wrapping, kept as the text of the joined line: joined
        // as shown, a word broken on an earlier pass stayed broken (review 2, B3).
        const wxString joined = ocpnios_OrigLabel(head) + " " + ocpnios_OrigLabel(st);
        head->SetName("ocpnios:" + joined);
        head->SetLabel(joined);
        head->InvalidateBestSize();
        st->Hide();
        run++;
        any = true;
      }
    });
    std::function<void(wxWindow*)> wrap = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
        auto* st = dynamic_cast<wxStaticText*>(c);
        QWidget* q = c->GetHandle();
        QWidget* par = q ? q->parentWidget() : nullptr;
        if (st && par && c->IsShown() && !st->GetLabel().empty() &&
            !q->property("ocpnios_nowrap").toBool()) {
          // Ruimte: tot de rechterrand van de ouder, en binnen het venster met dezelfde
          // marge rechts als links (de ouder kan breder zijn dan wat zichtbaar is).
          const int xr = q->mapTo(rq, QPoint(0, 0)).x();
          // A parent as wide as its content (GRIB's cursor data) narrows with a label
          // wrapped here; measured again after a change of look it gave less room each
          // time ("cursorpositi / e" on an iPhone, 9 Dec 2026). While the label is still a
          // wrapping of its text, the parent's room is at least what it was then.
          int parRoom = par->width() - q->x() - 12;
          const QVariant kept = q->property("ocpnios_fixroom");
          if (kept.isValid() && st->GetLabel() != ocpnios_OrigLabel(c))
            parRoom = std::max(parRoom, kept.toInt());
          const int room = std::min(parRoom, rq->width() - xr - std::max(16, xr));
          int longest = 0;
          for (const wxString& line : wxSplit(st->GetLabel(), '\n', '\0'))
            longest = std::max(longest, TextWidth(c, line));
          if (room > 80 && longest > room) {
            q->setProperty("ocpnios_fixroom", parRoom);
            st->SetLabel(WrapWords(c, ocpnios_OrigLabel(c), room));
            c->InvalidateBestSize();
            any = true;
          }
        }
        wrap(c);
      }
    };
    wrap(root);
    if (any) {
      root->Layout();
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
    }
  }
  // Lijsten met kolommen (wxListCtrl) vragen als beste breedte de som van alle kolommen
  // (Kaart-downloader: 582 pt op een pagina van 432); daardoor werd het tabblad breder
  // dan het scherm. De lijst mag smal; de kolommen schuiven binnen de lijst.
  {
    bool any = false;
    std::function<void(wxWindow*)> narrow = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
        if (auto* lc = dynamic_cast<wxListCtrl*>(c)) {
          if (lc->GetBestSize().x > rq->width() - 40 && lc->GetMinSize().x != 100) {
            lc->SetMinSize(wxSize(100, lc->GetMinSize().y));
            lc->SetInitialSize(wxSize(100, lc->GetSize().y));
            lc->InvalidateBestSize();
            any = true;
          }
        }
        narrow(c);
      }
    };
    narrow(root);
    if (any) {
      std::function<void(wxWindow*)> inval = [&](wxWindow* w) {
        for (wxWindow* c : w->GetChildren())
          if (!c->IsTopLevel() && !ocpnios_IsChartList(c)) inval(c);
        w->InvalidateBestSize();
        if (w->GetSizer()) w->Layout();
      };
      inval(root);
    }
    // Tabbladvensters en hun pagina's niet breder dan de pagina: een notebook houdt de
    // breedte van de breedste pagina vast.
    std::function<void(wxWindow*)> clampBook = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
        if (auto* nb = dynamic_cast<wxBookCtrlBase*>(c)) {
          QWidget* nq = nb->GetHandle();
          const int x = nq ? nq->mapTo(rq, QPoint(0, 0)).x() : 0;
          // The same margin on the right as on the left (Settings: 4 and 4, not 4 and 12;
          // visual review build 13, B1), but no more than 8 on the right for a book that
          // stands further in (review of block 3, point 2).
          const int avail = rq->width() - x - std::min(x, 8);
          if (nq && nq->width() > avail && avail > 150) {
            nb->SetMinSize(wxSize(avail, nb->GetMinSize().y));
            nb->SetMaxSize(wxSize(avail, -1));
            for (size_t i = 0; i < nb->GetPageCount(); i++) {
              wxWindow* pg = nb->GetPage(i);
              pg->SetMaxSize(wxSize(avail, -1));
              pg->SetMinSize(wxSize(std::min(pg->GetMinSize().x, avail), pg->GetMinSize().y));
              if (pg->GetSizer()) pg->Layout();
            }
            any = true;
          }
        }
        clampBook(c);
      }
    };
    clampBook(root);
    if (any) {
      root->Layout();
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
    }
  }
  ocpnios_FitWideGrids(root);
  // Nooit horizontaal schuiven op een pagina (op een telefoon onverwacht).
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) {
    int rx = 0, ry = 0;
    sw->GetScrollPixelsPerUnit(&rx, &ry);
    if (rx != 0) sw->SetScrollRate(0, ry > 0 ? ry : 5);
  }
  ocpnios_StackListButtons(root);
  ocpnios_FitColumns(rq);
  // Zichtbare tabbalken binnen een pagina (Kaart-downloader: "Selecteer catalogus…" /
  // "Download kaarten…") als iOS-segmentknop. Alleen op de balk zelf: een stijl voor
  // alle tabbalken maakte de pagina's van Instellingen breder (verborgen balken tellen
  // mee in de breedte).
  // Ook een balk met één tab (Kaartgroepen: alleen "Alle kaarten" zolang er geen groep
  // is): anders bleef dat een los desktoptabblad (Xander, 11 nov 2026).
  for (QTabWidget* tw : rq->findChildren<QTabWidget*>()) {
    QTabBar* bar = tw->tabBar();
    if (!bar || !bar->isVisibleTo(tw) || bar->count() < 1 ||
        bar->property("ocpnios_segment").toBool())
      continue;
    bar->setProperty("ocpnios_segment", true);
    SegmentBarLook(bar);
    tw->setStyleSheet(tw->styleSheet() +
                      "QTabWidget::pane { border: none; } QTabWidget::tab-bar { alignment: center; }");
    // Segments share the width as on iOS; with large text a name is shortened instead of
    // the bar getting scroll arrows ("Downlo" with arrows, Chart Downloader).
    bar->setUsesScrollButtons(false);
    bar->setElideMode(Qt::ElideRight);
    bar->setExpanding(true);
  }
  // Boom zonder zichtbare kop (Nieuwe kaartbron: "GS…", "OS…"): de kolom groeit mee
  // met de inhoud (ook als er later rijen bijkomen of een tak opengaat), en vult
  // minstens de lijst. Wordt hij breder, dan schuift de lijst horizontaal.
  // Mapbomen (Kaartgroepen) als iOS-lijst, zie DirTreeDelegate.
  {
    std::function<void(wxWindow*)> dirs = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
        if (auto* dc = dynamic_cast<wxGenericDirCtrl*>(c))
          if (dc->GetTreeCtrl())
            if (auto* tv = qobject_cast<QTreeView*>(dc->GetTreeCtrl()->GetHandle()))
              MakeDirTree(dc->GetTreeCtrl(), tv, true);
        // Andere boomlijsten zonder kopregel (Nieuwe kaartbron van de Kaart-downloader:
        // catalogi per bron) in dezelfde stijl.
        if (auto* tc = dynamic_cast<wxTreeCtrl*>(c))
          if (auto* tv = qobject_cast<QTreeView*>(tc->GetHandle()))
            if (tv->header() && tv->header()->isHidden()) MakeDirTree(tc, tv, false);
        dirs(c);
      }
    };
    dirs(root);
  }
  for (QTreeView* tv : rq->findChildren<QTreeView*>()) {
    QHeaderView* h = tv->header();
    if (!h || !h->isHidden() || tv->property("ocpnios_treecol").toBool() ||
        tv->property("ocpnios_dirtree").toBool())
      continue;
    tv->setProperty("ocpnios_treecol", true);
    h->setStretchLastSection(false);
    h->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    h->setMinimumSectionSize(std::max(60, tv->viewport()->width()));
  }
  // Keuzelijst als waarde in een formulierregel niet breder dan de ruimte naast het
  // label ("graden, decimale minuten" liep over "Geogr. Breedte/Lengte").
  {
    bool any = false;
    std::function<void(wxWindow*)> fit = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
        QWidget* q = c->GetHandle();
        if (q && q->property("ocpnios_formvalue").toBool() && dynamic_cast<wxChoice*>(c) &&
            !q->property("ocpnios_formtext").toBool()) {
          const int avail = rq->width() - q->property("ocpnios_formlabel").toInt() - 2 * 30 - 24;
          if (avail > 80 && c->GetMinSize().x > avail) {
            c->SetMinSize(wxSize(avail, c->GetMinSize().y));
            c->SetMaxSize(wxSize(avail, -1));
            q->setMinimumWidth(0);
            q->setMaximumWidth(avail);
            any = true;
          }
        }
        fit(c);
      }
    };
    fit(root);
    if (any) root->Layout();
  }
  // Rasterregels "[schakelaar] tekst | veld" (AIS objecten) blijven zoals OpenCPN ze
  // zet: schakelaar links, veld rechts. Een poging de schakelaar rechts te zetten maakte
  // de tekstkolom breed en duwde de velden van het scherm (11 nov 2026).
  // Schakelaar direct in een groepsvak met wxEXPAND (Verbindingen › Uitgebreid:
  // "Magnetische peiling…"): ook als regel.
  ForEachSizer(root, [&](wxSizer* sz) {
    if (!dynamic_cast<wxStaticBoxSizer*>(sz)) return;
    for (wxSizerItem* it : sz->GetChildren()) {
      auto* cb = it->IsWindow() ? dynamic_cast<wxCheckBox*>(it->GetWindow()) : nullptr;
      QWidget* q = cb ? cb->GetHandle() : nullptr;
      if (!q || !(it->GetFlag() & wxEXPAND) || q->property("ocpnios_row").toBool()) continue;
      q->setProperty("ocpnios_row", true);
      q->installEventFilter(new RowSwitch(q));
      q->style()->unpolish(q);
      q->style()->polish(q);
    }
  });
  // Schakelaar met uitrekfactor in een horizontale rij (Verbindingen › Uitgebreid: info-
  // knop + "Always send RMB…"), of gevolgd door een lege/uitrekkende ruimte (Eigen Schip:
  // "Toon richting actief waypoint", "Automatische dagelijkse tracks", "Markeer tracks"):
  // ook als regel. In een raster met meer kolommen: alleen als de schakelaar de hele
  // regel krijgt (kolom groeit).
  ForEachSizer(root, [&](wxSizer* sz) {
    auto* bs = dynamic_cast<wxBoxSizer*>(sz);
    auto* fgs = dynamic_cast<wxFlexGridSizer*>(sz);
    const bool hrow = bs && bs->GetOrientation() == wxHORIZONTAL;
    if (!hrow && !fgs) return;
    std::vector<wxSizerItem*> v(sz->GetChildren().begin(), sz->GetChildren().end());
    for (size_t i = 0; i < v.size(); i++) {
      wxSizerItem* it = v[i];
      auto* cb = it->IsWindow() ? dynamic_cast<wxCheckBox*>(it->GetWindow()) : nullptr;
      QWidget* q = cb ? cb->GetHandle() : nullptr;
      if (!q || q->property("ocpnios_row").toBool()) continue;
      if (!hrow || it->GetProportion() <= 0) continue;
      q->setProperty("ocpnios_row", true);
      q->installEventFilter(new RowSwitch(q));
      q->style()->unpolish(q);
      q->style()->polish(q);
    }
  });
  // Losse schakelaars (Uitgebreid: "Rechttrekken scheve rasterkaarten") ook als regel.
  {
    std::vector<wxWindow*> loose;
    ForEachSizer(root, [&](wxSizer* sz) {
      if (!dynamic_cast<wxStaticBoxSizer*>(sz)) MakeSwitchRows(sz, loose);
    });
    // Niet tegen de schermrand, en gelijk met de knoppen en kaarten erboven (o-charts
    // Voorkeuren: "Schakel volledige kaartdatabase..." stond op x=0, 11 nov 2026).
    for (wxWindow* w : loose) {
      wxSizer* cs = w->GetContainingSizer();
      wxSizerItem* it = cs ? cs->GetItem(w) : nullptr;
      if (!it || (it->GetFlag() & wxLEFT)) continue;
      it->SetBorder(SideBorder(it) > 0 ? SideBorder(it) : kCardSide);
      it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT);
    }
    std::set<wxWindow*> ps;
    for (wxWindow* w : loose)
      if (w->GetParent()) ps.insert(w->GetParent());
    for (wxWindow* p : ps) p->Layout();
    if (!loose.empty()) root->Layout();
  }
  std::set<wxWindow*> parents;
  std::function<void(wxWindow*)> grow = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
      // Invulveld te smal voor zijn inhoud (2147483646 in Routes/markeringspunten).
      if (auto* t = dynamic_cast<wxTextCtrl*>(c)) {
        QWidget* tq = t->GetHandle();
        if (tq && t->IsShown() && !t->IsMultiLine()) {
          const int need = TextWidth(t, t->GetValue()) + 28;
          if (t->GetSize().x < need && need < 220) {
            // Een eerder gezette maximale breedte (options.cpp, IosFitPage: ~28%) gaat
            // voor; die loslaten, het veld blijft binnen de kaart (clamp hieronder).
            t->SetMaxSize(wxSize(-1, t->GetMaxSize().y));
            tq->setMaximumWidth(QWIDGETSIZE_MAX);
            t->SetMinSize(wxSize(need, t->GetMinSize().y));
            tq->setMinimumWidth(need);
            if (t->GetParent()) parents.insert(t->GetParent());
          }
        }
      }
      if (auto* b = dynamic_cast<wxButton*>(c)) {
        if (QWidget* pq = b->GetHandle())
          if (b->GetLabel().empty() && !pq->property("ocpnios_plainbtn").toBool()) {
            pq->setProperty("ocpnios_plainbtn", true);
            pq->style()->unpolish(pq);
            pq->style()->polish(pq);
          }
        QWidget* bq = b->GetHandle();
        if (bq && b->IsShown() && !b->GetLabel().empty() &&
            !bq->property("ocpnios_nav").toBool()) {
          bq->ensurePolished();
          const QSize sh = bq->sizeHint();
          const wxSize cur = b->GetSize();
          const int maxW = std::max(120, rq->width() - 40);
          if (cur.x < std::min(sh.width(), maxW) || cur.y < sh.height()) {
            b->SetMinSize(wxSize(std::min(std::max(b->GetMinSize().x, sh.width()), maxW),
                                 std::max(b->GetMinSize().y, sh.height())));
            if (b->GetParent()) parents.insert(b->GetParent());
          }
        }
      }
      grow(c);
    }
  };
  grow(root);
  for (wxWindow* p : parents) p->Layout();
  if (!parents.empty()) root->Layout();
  // Na het vergroten van knoppen kan een rij knoppen te breed zijn geworden.
  ocpnios_StackListButtons(root);

  parents.clear();
  const int limit = rq->width() - 16;
  std::function<void(wxWindow*)> clamp = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel() || ocpnios_IsChartList(c)) continue;
      QWidget* q = c->GetHandle();
      // Formulierwaarde (FormValueText) niet vastzetten: die vult haar kolom en krimpt
      // mee. Vastgezet op de breedte van een nog te brede indeling bleef Routes breder
      // dan het scherm (pictogramkeuze 416 pt, 11 nov 2026).
      const bool formText = q && (q->property("ocpnios_formtext").toBool() ||
                                  q->property("ocpnios_noclamp").toBool());
      const bool narrowable = !formText &&
                              (dynamic_cast<wxSlider*>(c) || dynamic_cast<wxTextCtrl*>(c) ||
                               dynamic_cast<wxChoice*>(c) || dynamic_cast<wxComboBox*>(c));
      if (narrowable && q && q->isVisible()) {
        const int right = q->mapTo(rq, QPoint(q->width(), 0)).x();
        if (right > limit && limit > 100) {
          const int w2 = std::max(80, q->width() - (right - limit));
          c->SetMinSize(wxSize(w2, c->GetMinSize().y));
          c->SetMaxSize(wxSize(w2, -1));
          q->setMinimumWidth(0);
          q->setMaximumWidth(w2);
          if (c->GetParent()) parents.insert(c->GetParent());
        }
      }
      clamp(c);
    }
  };
  clamp(root);
  for (wxWindow* p : parents) p->Layout();
  if (!parents.empty()) {
    root->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(root)) sw->FitInside();
  }
  // Schakelaarregels met lange tekst ook hier op hoogte (Instellingen gebruikt
  // ocpnios_SheetLook niet; "Vergrendel markeringspunten…" was afgekapt).
  ocpnios_FitRowHeights(root);
}

// Text size changed in iOS Settings while the app runs (ios_look.mm): the app font to the
// new body size, then every window laid out again so rows grow or shrink with the text.
// Text that OpenCPN set with its own dialog font keeps that size until the next start.
double ocpnios_StartBodySize();  // ios_look.mm
void ocpnios_SettingsSheetRefit();  // options_ios.cpp
void ocpnios_TextSizeRelayout();
void ocpnios_TextSizeChanged(double bodyPt) {
  if (bodyPt <= 0) return;
  // Qt follows the same notification and may already have set the app font to the new
  // size; the size wx's fonts were made for is the one before (kept here).
  static double s_last = 0;
  if (s_last <= 0) s_last = ocpnios_StartBodySize();
  const double old = s_last;
  if (old <= 0 || std::abs(old - bodyPt) < 0.1) return;
  s_last = bodyPt;
  const double ratio = bodyPt / old;
  QFont f = QApplication::font();
  f.setPointSizeF(f.pointSizeF() > 0 && std::abs(f.pointSizeF() - bodyPt) < 0.1
                      ? bodyPt : f.pointSizeF() * ratio);
  QApplication::setFont(f);
  // wx keeps a font per window (OpenCPN sets its dialog font on many of them): scale
  // every one by the same factor, then lay out again.
  std::function<void(wxWindow*)> scale = [&](wxWindow* w) {
    wxFont wf = w->GetFont();
    if (wf.IsOk()) {
      wf.SetFractionalPointSize(wf.GetFractionalPointSize() * ratio);
      w->SetFont(wf);
    }
    w->InvalidateBestSize();
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel()) scale(c);
  };
  for (wxWindow* top : wxTopLevelWindows) scale(top);
  ocpnios_TextSizeRelayout();
}

// Every window laid out again at the present fonts. Also after the fonts were capped
// once more (ios_look.mm: Qt may set its own fonts after the first layout).
void ocpnios_TextSizeRelayout() {
  // Best sizes again: after the fonts were capped once more the cached ones are those of
  // Qt's uncapped fonts.
  std::function<void(wxWindow*)> invalidate = [&](wxWindow* w) {
    w->InvalidateBestSize();
    for (wxWindow* c : w->GetChildren())
      if (!c->IsTopLevel()) invalidate(c);
  };
  for (wxWindow* top : wxTopLevelWindows) {
    invalidate(top);
    top->Layout();
    std::function<void(wxWindow*)> fit = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(c)) {
          sw->Layout();
          sw->FitInside();
        }
        fit(c);
      }
    };
    fit(top);
    top->Refresh();
  }
  // Lists recompute their row heights (the iOS layer's rows follow the text size).
  for (QWidget* w : QApplication::allWidgets()) {
    if (auto* v = qobject_cast<QAbstractItemView*>(w)) v->doItemsLayout();
    // Tabs that no longer fit: shortened names, no desktop scroll arrows.
    if (auto* tb = qobject_cast<QTabBar*>(w)) {
      tb->setUsesScrollButtons(false);
      tb->setElideMode(Qt::ElideRight);
    }
  }
  // An open Settings sheet as high as its page at the new size (on an iPad it kept the
  // old height and the last row fell off at a larger size).
  ocpnios_SettingsSheetRefit();
}

static void ForgetSizerEverywhere(wxSizer* sz) {
  g_origLayout.erase(sz);
  g_choiceValueGrids.erase(sz);
  g_sectionGrids.erase(sz);
  g_checkValueGrids.erase(sz);
  g_formRows.erase(sz);
  g_pairRows.erase(sz);
  g_labelBlocks.erase(sz);
  g_mixedGrids.erase(sz);
  g_sliderCols.erase(sz);
  g_unitGrids.erase(sz);
  g_buttonBelowGrids.erase(sz);
}
