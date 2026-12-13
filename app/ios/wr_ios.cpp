// Weather Routing's main window (weather_routing_pi) in iOS 26 form: its actions Compute,
// Save as track, Save as route and Export as GPX are the first lines of the "..." menu in
// the title bar, instead of a grid of buttons under the list of routings (design review
// 28 Nov 2026, HIG Toolbars and Menus: actions in a toolbar or a "..." menu, not as a grid
// of buttons in the content). The progress bar stays. Each menu line presses the plugin's
// own button, enabled as that button; the plugin itself is not changed.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QAction>
#include <QTabBar>
#include <QTabWidget>
#include <QEvent>
#include <QPalette>
#include <QCoreApplication>
#include <QBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <wx/button.h>
#include <wx/frame.h>
#include <wx/log.h>
#include <wx/toplevel.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statline.h>
#include <wx/splitter.h>
#include <wx/textctrl.h>
#include <wx/checkbox.h>
#include <wx/bmpbuttn.h>
#include <wx/choice.h>
#include <wx/spinctrl.h>
#include <wx/radiobut.h>
#include <wx/slider.h>
#include <wx/notebook.h>
#include <wx/statbox.h>
#include <wx/filename.h>
#include <wx/weakref.h>

#include <algorithm>
#include <functional>
#include <set>
#include <vector>

double ocpnios_TextScale();  // ios_look.mm
int ocpnios_TextPx(int px);  // ios_look.mm
QPushButton* ocpnios_MakeHeaderButton(QWidget* parent, const QString& text, bool bold);  // window_fit.cpp
QImage ocpnios_SymbolImage(const char* name, int pointSize);                       // ios_look.mm
void ocpnios_ShowMenuSheet(const QList<QAction*>& menus, QWidget* anchor, const QString& cancel);  // action_sheet.mm
#include "color_scheme.h"  // ocpnios_ButtonText

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
void ocpnios_WeatherRoutingProgress();                 // wr_progress_ios.cpp

namespace {

const char* kDomain = "opencpn-weather_routing_pi";

wxString Plain(wxString s) {
  s.Replace("&", "");
  return s.Strip(wxString::both);
}

bool IsWeatherRouting(wxWindow* top) {
  auto* f = dynamic_cast<wxFrame*>(top);
  if (!f) return false;
  const wxString t = f->GetTitle();
  // "Weather Routing - <configuration file>"
  return t.StartsWith(wxGetTranslation("Weather Routing", kDomain)) || t.StartsWith("Weather Routing");
}

void Press(wxButton* b) {
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
}

void AddActions(wxWindow* top, const std::vector<wxButton*>& buttons) {
  QWidget* tq = top->GetHandle();
  auto* more = tq ? tq->findChild<QPushButton*>("ocpnios_menu_button") : nullptr;
  if (!more || more->property("ocpnios_wractions").toBool()) return;
  more->setProperty("ocpnios_wractions", true);
  for (wxButton* b : buttons) {
    auto* a = new QAction(QString::fromUtf8(Plain(b->GetLabel()).utf8_str().data()), more);
    a->setProperty("ocpnios_forbutton", QVariant::fromValue<QObject*>(b->GetHandle()));
    wxWeakRef<wxButton> wb(b);
    QObject::connect(a, &QAction::triggered, more, [wb]() {
      if (wb && wb->IsEnabled()) Press(wb.get());
    });
    more->addAction(a);
  }
}

// A label made here, in the text colour of the app's look: the plugin's group box sets a
// fixed black that Qt passes to everything in it (black on the black sheet in dark and
// night mode). Chosen when it paints, so it follows every change of look (set at the
// change itself, it came too early and stayed white on the white day sheet).
class OwnLabelColour : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Paint) return false;
    auto* l = static_cast<QWidget*>(obj);
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    const QColor c = dark ? QColor(Qt::white) : QColor(Qt::black);
    if (l->palette().color(QPalette::WindowText) != c) {
      QPalette p = l->palette();
      p.setColor(QPalette::WindowText, c);
      l->setPalette(p);  // paints again, with this colour
    }
    return false;
  }
};

wxStaticText* OwnLabel(wxWindow* parent, const wxString& text) {
  auto* l = new wxStaticText(parent, wxID_ANY, text);
  if (QWidget* q = l->GetHandle()) q->installEventFilter(new OwnLabelColour(q));
  return l;
}

// The configuration's "Boat" card: the boat file's full path in a text field, a "..."
// button and Edit, each on a line of its own on a phone. Now the boat's name as a line,
// and choose and Edit side by side under it. The path field stays (hidden): the plugin
// reads and writes it; the name follows it.
void BoatCard(wxWindow* top) {
  wxTextCtrl* path = nullptr;
  std::function<void(wxWindow*)> find = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (path || c->IsTopLevel()) continue;
      if (auto* t = dynamic_cast<wxTextCtrl*>(c))
        if (t->GetValue().Contains("/boats/") && t->GetValue().EndsWith(".xml")) path = t;
      if (!path) find(c);
    }
  };
  find(top);
  if (!path || path->GetName() == "ocpnios_boatpath") return;
  auto* fg = dynamic_cast<wxFlexGridSizer*>(path->GetContainingSizer());
  if (!fg) return;
  std::vector<wxButton*> buttons;
  for (wxSizerItem* it : fg->GetChildren())
    if (auto* b = it->IsWindow() ? dynamic_cast<wxButton*>(it->GetWindow()) : nullptr)
      buttons.push_back(b);
  if (buttons.size() != 2) return;
  path->SetName("ocpnios_boatpath");
  wxWindow* parent = path->GetParent();
  auto* name = OwnLabel(parent, wxEmptyString);
  auto update = [name, path]() {
    name->SetLabel(wxFileName(path->GetValue()).GetName());
  };
  update();
  wxWeakRef<wxStaticText> wn(name);
  path->Bind(wxEVT_TEXT, [wn, path](wxCommandEvent& e) {
    if (wn) wn->SetLabel(wxFileName(path->GetValue()).GetName());
    e.Skip();
  });
  path->Hide();
  for (wxButton* b : buttons) fg->Detach(b);
  fg->Detach(path);
  for (int i = 15; i >= 0; i--)
    if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
  fg->SetRows(0);
  fg->SetCols(1);
  fg->AddGrowableCol(0, 1);
  fg->Add(name, 0, wxALL | wxEXPAND, 8);
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->AddStretchSpacer(1);
  for (wxButton* b : buttons) row->Add(b, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, 8);
  fg->Add(row, 0, wxALL | wxEXPAND, 4);
  top->Layout();
}

// A "..." in the title bar with the given buttons of the window as its lines (as in
// Polar). Each line presses the plugin's own button, enabled as that button. names: the
// line's text where the button has none (a symbol button), else its label.
void HeaderMenu(wxWindow* top, const std::vector<wxButton*>& buttons,
                const std::vector<QString>& names) {
  std::vector<wxWeakRef<wxButton>> keep(buttons.begin(), buttons.end());
  wxWeakRef<wxWindow> wtop(top);
  auto attach = [wtop, keep, names]() -> bool {
    if (!wtop) return true;
    QWidget* tq = wtop->GetHandle();
    QWidget* header = tq ? tq->findChild<QWidget*>("ocpnios_sheet_header") : nullptr;
    auto* row = header ? qobject_cast<QBoxLayout*>(header->layout()) : nullptr;
    if (!row) return false;
    if (header->property("ocpnios_wrmenu").toBool()) return true;
    header->setProperty("ocpnios_wrmenu", true);
    QImage img = ocpnios_SymbolImage("ellipsis", 22).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
      QPainter p(&img);
      p.setCompositionMode(QPainter::CompositionMode_SourceIn);
      p.fillRect(img.rect(), QColor(QString(ocpnios_ButtonText())));
    }
    QPushButton* mb = ocpnios_MakeHeaderButton(header, QString(), false);
    mb->setIcon(QIcon(QPixmap::fromImage(img)));
    mb->setIconSize(QSize(24, 24));
    mb->setMinimumWidth(44);
    mb->setAccessibleName(QString::fromUtf8(wxGetTranslation("More").utf8_str().data()));
    // On the left, in the room kept to centre the title (window_fit.cpp): that room
    // gets smaller by the button, so the title stays in the middle.
    row->insertWidget(0, mb, 0);
    if (QWidget* balance = header->findChild<QWidget*>("ocpnios_title_balance"))
      balance->setFixedWidth(
          std::max(0, balance->width() - mb->sizeHint().width() - row->spacing()));
    QList<QAction*> actions;
    for (size_t i = 0; i < keep.size(); i++) {
      const auto& k = keep[i];
      if (!k) continue;
      const QString text = i < names.size() && !names[i].isEmpty()
                               ? names[i]
                               : QString::fromUtf8(Plain(k->GetLabel()).utf8_str().data());
      auto* a = new QAction(text, mb);
      wxWeakRef<wxButton> wb(k.get());
      a->setProperty("ocpnios_forbutton", QVariant::fromValue<QObject*>(k->GetHandle()));
      QObject::connect(a, &QAction::triggered, mb, [wb]() {
        if (wb && wb->IsEnabled()) Press(wb.get());
      });
      actions << a;
    }
    QObject::connect(mb, &QPushButton::clicked, mb, [mb, actions]() {
      for (QAction* a : actions)
        if (auto* src = qobject_cast<QWidget*>(a->property("ocpnios_forbutton").value<QObject*>()))
          a->setEnabled(src->isEnabled());
      ocpnios_ShowMenuSheet(actions, mb,
                            QString::fromUtf8(wxGetTranslation("Cancel", "opencpn").utf8_str().data()));
    });
    return true;
  };
  // The header is built when the window shows.
  QTimer::singleShot(0, top->GetHandle(), [attach]() {
    if (!attach()) QTimer::singleShot(300, [attach]() { attach(); });
  });
}

// Climatology's main window ("Climatology Display Control") on a phone: the month line
// had the month, the day, an "All" switch and a symbol button side by side, and every
// data line a switch left of its name with two empty input boxes. Now as the iOS Settings
// app: month and day on one line, "All" as a switch line, each data line its name on the
// left, the values at the cursor as grey text and the switch on the right. "Now" and
// "Config" go into a "..." in the title bar. The plugin is not changed.
const char* kClim = "opencpn-climatology_pi";

// The plugin translates with _(), the first catalogue that has the text: not always its
// own ("All" became "alles" from OpenCPN's catalogue). Either matches.
bool IsClim(const wxString& label, const char* s) {
  const wxString l = Plain(label);
  return l == Plain(wxGetTranslation(s)) || l == Plain(wxGetTranslation(s, kClim)) ||
         l == wxString(s);
}

// A label as iOS writes it: with a capital ("alles" came from OpenCPN's catalogue).
wxString Capital(wxString s) {
  if (!s.empty()) s[0] = wxToupper(s[0]);
  return s;
}

// A row laid out here to fit the screen: fit_width.cpp leaves it as it is (it measures a
// text field at its desktop width and broke the row up).
void OneRow(wxWindow* w) {
  if (QWidget* q = w ? w->GetHandle() : nullptr) q->setProperty("ocpnios_onerow", true);
}

void ValueText(wxTextCtrl* t, int width) {
  OneRow(t);
  t->SetEditable(false);
  t->SetMinSize(wxSize(width, -1));
  t->SetMaxSize(wxSize(width, -1));
  t->SetInitialSize(wxSize(width, -1));
  if (QWidget* q = t->GetHandle()) {
    q->setStyleSheet("border: none; background: transparent; color: #8e8e93;");
    if (auto* le = qobject_cast<QLineEdit*>(q)) le->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    q->setFocusPolicy(Qt::NoFocus);
    q->setAttribute(Qt::WA_TransparentForMouseEvents);
  }
}

// One grid of the data card ("name switch | value | value" per line) as iOS lines.
void ClimRows(wxFlexGridSizer* g) {
  const int cols = g->GetEffectiveColsCount();
  if (cols < 2) return;
  std::vector<std::vector<wxSizerItem*>> rows;
  int col = 0;
  for (wxSizerItem* it : g->GetChildren()) {
    if (col == 0) rows.emplace_back();
    rows.back().push_back(it);
    col = (col + 1) % cols;
  }
  wxWindow* parent = nullptr;
  for (auto& r : rows)
    for (wxSizerItem* it : r)
      if (it->IsWindow() && !parent) parent = it->GetWindow()->GetParent();
  if (!parent) return;
  std::vector<wxSizer*> lines;
  wxSizer* heading = nullptr;
  std::set<wxSizer*> twoLine;
  const bool large = ocpnios_TextScale() > 1.25;
  const int valueW = ocpnios_TextPx(cols >= 3 ? 64 : 90);  // two values or one
  for (auto& r : rows) {
    wxCheckBox* cb = nullptr;
    std::vector<wxWindow*> rest;
    bool shown = false;
    for (wxSizerItem* it : r) {
      if (!it->IsWindow()) continue;
      wxWindow* w = it->GetWindow();
      if (w->IsShown()) shown = true;
      if (auto* c = dynamic_cast<wxCheckBox*>(w)) cb = c;
      else rest.push_back(w);
    }
    auto* line = new wxBoxSizer(wxHORIZONTAL);
    for (wxSizerItem* it : r)
      if (it->IsWindow()) g->Detach(it->GetWindow());
    if (cb) {
      auto* name = OwnLabel(parent, Capital(cb->GetLabel()));
      name->Show(cb->IsShown());
      // The plugin shows and hides a line's switch and values by which data are on
      // (ClimatologyDialog::UpdateDataSet...): the name follows the switch.
      wxWeakRef<wxStaticText> wn(name);
      cb->Bind(wxEVT_SHOW, [wn, cb](wxShowEvent& e) {
        if (wn && wn->IsShown() != e.IsShown()) {
          wn->Show(e.IsShown());
          if (wxWindow* t = wxGetTopLevelParent(cb)) t->Layout();
        }
        e.Skip();
      });
      cb->SetLabel(wxEmptyString);
      OneRow(name);
      if (large) {
        // Large text: the name and its switch, the values on a line under them in the
        // columns of the heading (as iOS puts a value under its label at the larger
        // text sizes). On one line they did not fit a phone, and the row fell apart.
        line->SetOrientation(wxVERTICAL);
        auto* top = new wxBoxSizer(wxHORIZONTAL);
        top->Add(name, 1, wxALIGN_CENTER_VERTICAL);
        top->Add(cb, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
        line->Add(top, 0, wxEXPAND);
        auto* values = new wxBoxSizer(wxHORIZONTAL);
        values->AddStretchSpacer(1);
        for (size_t i = 0; i < rest.size(); i++) {
          if (auto* t = dynamic_cast<wxTextCtrl*>(rest[i])) ValueText(t, valueW);
          values->Add(rest[i], 0, wxALIGN_CENTER_VERTICAL | wxLEFT | (i + 1 == rest.size() ? wxRIGHT : 0),
                      i + 1 == rest.size() ? 61 + 6 : 6);
        }
        line->Add(values, 0, wxEXPAND);
        twoLine.insert(line);
        // The value line only with a value in it: they stay empty until the cursor is on
        // the chart, and the empty line left a gap under each name.
        std::vector<wxTextCtrl*> texts;
        for (wxWindow* w : rest)
          if (auto* t = dynamic_cast<wxTextCtrl*>(w)) texts.push_back(t);
        auto sync = [line, values, texts]() {
          bool any = false;
          for (wxTextCtrl* t : texts)
            if (!t->GetValue().empty()) any = true;
          if (line->IsShown(values) != any) {
            line->Show(values, any, true);
            if (!texts.empty())
              if (wxWindow* top = wxGetTopLevelParent(texts.front())) top->Layout();
          }
        };
        sync();
        for (wxTextCtrl* t : texts)
          t->Bind(wxEVT_TEXT, [sync, t](wxCommandEvent& e) {
            e.Skip();
            t->CallAfter(sync);
          });
      } else {
        line->Add(name, 1, wxALIGN_CENTER_VERTICAL);
        for (wxWindow* w : rest) {
          if (auto* t = dynamic_cast<wxTextCtrl*>(w)) ValueText(t, valueW);
          line->Add(w, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
        }
        line->Add(cb, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 10);
      }
    } else {
      // The heading line ("Speed  Direction") over the values.
      line->AddStretchSpacer(1);
      for (wxWindow* w : rest) {
        if (auto* l = dynamic_cast<wxStaticText*>(w)) {
          const int wd = valueW;
          l->SetMinSize(wxSize(wd, -1));
          l->SetMaxSize(wxSize(wd, -1));
          OneRow(l);
          if (auto* ql = qobject_cast<QLabel*>(l->GetHandle())) {
            ql->setStyleSheet("color: #8e8e93;");
            ql->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
          }
        }
        line->Add(w, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
      }
      line->AddSpacer(61 + 6);  // under the switches and their right edge
      heading = line;
    }
    if (!shown) line->ShowItems(false);
    lines.push_back(line);
  }
  for (int i = 15; i >= 0; i--)
    if (g->IsColGrowable(i)) g->RemoveGrowableCol(i);
  g->SetRows(0);
  g->SetCols(1);
  g->AddGrowableCol(0, 1);
  // Right edge as the other switch lines of the card (Cyclones, fit_width.cpp). No spacer
  // at the end: a line whose windows the plugin hides must count as hidden (a spacer is
  // always shown, and the hidden lines left a gap).
  for (wxSizer* l : lines) {
    g->Add(l, 0, wxEXPAND | wxLEFT | wxTOP | wxBOTTOM, 6);
    if (l != heading && !twoLine.count(l) && !l->GetChildren().empty()) {
      wxSizerItem* last = l->GetChildren().back();
      last->SetFlag(last->GetFlag() | wxRIGHT);
      last->SetBorder(6);
    }
  }
  // The heading line has spacers (always shown): it is shown while one of the grid's
  // switches is on, as the plugin shows its headings (wind or current on,
  // ClimatologyDialog.cpp). wxQt sends no show event to follow the plugin itself.
  if (heading) {
    std::vector<wxWeakRef<wxCheckBox>> boxes;
    for (wxSizer* l : lines)
      for (wxSizerItem* it : l->GetChildren())
        if (auto* cb = it->IsWindow() ? dynamic_cast<wxCheckBox*>(it->GetWindow()) : nullptr)
          boxes.emplace_back(cb);
    auto sync = [g, heading, boxes]() {
      bool on = false;
      for (const auto& b : boxes)
        if (b && b->IsShown() && b->GetValue()) on = true;
      g->Show(heading, on, true);
      for (wxSizerItem* it : heading->GetChildren()) it->Show(on);
      if (!boxes.empty() && boxes.front())
        if (wxWindow* t = wxGetTopLevelParent(boxes.front().get())) t->Layout();
    };
    sync();
    for (const auto& b : boxes)
      if (b)
        b->Bind(wxEVT_CHECKBOX, [sync, b](wxCommandEvent& e) {
          e.Skip();
          if (b) b->CallAfter(sync);
        });
  }
}

void ClimatologyMain(wxWindow* top) {
  wxButton* config = nullptr;
  wxCheckBox* all = nullptr;
  wxCheckBox* cyclones = nullptr;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* b = dynamic_cast<wxButton*>(c); b && IsClim(b->GetLabel(), "Config")) config = b;
      if (auto* cb = dynamic_cast<wxCheckBox*>(c)) {
        if (IsClim(cb->GetLabel(), "All")) all = cb;
        if (IsClim(cb->GetLabel(), "Cyclones")) cyclones = cb;
      }
      walk(c);
    }
  };
  walk(top);
  if (!config || !all || !cyclones || config->GetName() == "ocpnios_climform") return;
  config->SetName("ocpnios_climform");
  // Month card.
  wxButton* now = nullptr;
  if (auto* mg = dynamic_cast<wxFlexGridSizer*>(all->GetContainingSizer())) {
    std::vector<wxWindow*> ws;
    for (wxSizerItem* it : mg->GetChildren())
      if (it->IsWindow()) ws.push_back(it->GetWindow());
    wxChoice* month = nullptr;
    wxWindow* day = nullptr;
    for (wxWindow* w : ws) {
      if (auto* c = dynamic_cast<wxChoice*>(w)) month = c;
      else if (dynamic_cast<wxSpinCtrl*>(w)) day = w;
      else if (auto* b = dynamic_cast<wxBitmapButton*>(w)) now = b;
    }
    if (month && day) {
      for (wxWindow* w : ws) mg->Detach(w);
      for (int i = 15; i >= 0; i--)
        if (mg->IsColGrowable(i)) mg->RemoveGrowableCol(i);
      mg->SetRows(0);
      mg->SetCols(1);
      mg->AddGrowableCol(0, 1);
      auto* r1 = new wxBoxSizer(wxHORIZONTAL);
      // The month takes what the day leaves; with large text its desktop minimum ran
      // under the day field.
      month->SetMinSize(wxSize(ocpnios_TextPx(80), -1));
      OneRow(month);
      if (QWidget* q = month->GetHandle()) {
        q->setProperty("ocpnios_fixedw", true);  // fit_width.cpp: no width of its longest choice
        q->setMinimumWidth(0);
      }
      r1->Add(month, 1, wxALIGN_CENTER_VERTICAL);
      r1->Add(day, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
      mg->Add(r1, 0, wxEXPAND | wxALL, 6);
      auto* r2 = new wxBoxSizer(wxHORIZONTAL);
      auto* name = OwnLabel(all->GetParent(), Capital(all->GetLabel()));
      all->SetLabel(wxEmptyString);
      r2->Add(name, 1, wxALIGN_CENTER_VERTICAL);
      r2->Add(all, 0, wxALIGN_CENTER_VERTICAL);
      mg->Add(r2, 0, wxEXPAND | wxALL, 6);
      if (now) now->Hide();
    }
  }
  // Data card: the grids with a switch per line.
  std::function<void(wxSizer*)> grids = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
      bool hasCb = false;
      if (g && g->GetEffectiveColsCount() >= 2)
        for (wxSizerItem* c : g->GetChildren())
          if (c->IsWindow() && dynamic_cast<wxCheckBox*>(c->GetWindow()) &&
              c->GetWindow() != cyclones)
            hasCb = true;
      // Over the card's full width: the switches against its right edge, as in the
      // other cards (a one-column grid of wxFormBuilder has no growing column).
      it->SetFlag(it->GetFlag() | wxEXPAND);
      if (g && g->GetEffectiveColsCount() == 1 && !g->IsColGrowable(0)) g->AddGrowableCol(0, 1);
      if (hasCb) ClimRows(g);
      else grids(it->GetSizer());
    }
  };
  if (top->GetSizer()) grids(top->GetSizer());
  config->Hide();
  top->Layout();
  std::vector<wxButton*> menu;
  std::vector<QString> names;
  if (now) {
    menu.push_back(now);
    names.push_back(QString::fromUtf8(ocpnios_Tr("Now", "Nu").utf8_str().data()));
  }
  menu.push_back(config);
  names.push_back(QString());
  HeaderMenu(top, menu, names);
}

// Climatology's Config window: each tab a row of a data kind's settings side by side
// ("switch Overlay map | Transparency | slider | switch Interpolation", "Iso Bars |
// Spacing | [5] | Step | choice"), on a phone wrapped over several lines that no longer
// read as rows. Now one setting per line, before the window is fitted (window_fit.cpp),
// so that fit_width.cpp gives them the iOS form: a switch as a switch line, a label with
// its control as "name ... value", a choice alone over the full width.
void ConfigGridLines(wxFlexGridSizer* g) {
  std::vector<wxSizerItem*> items(g->GetChildren().begin(), g->GetChildren().end());
  std::vector<wxWindow*> ws;
  for (wxSizerItem* it : items)
    if (it->IsWindow()) ws.push_back(it->GetWindow());
  // Spacers go too.
  while (!g->GetChildren().empty()) g->Remove(0);
  for (int i = 15; i >= 0; i--)
    if (g->IsColGrowable(i)) g->RemoveGrowableCol(i);
  for (int i = 15; i >= 0; i--)
    if (g->IsRowGrowable(i)) g->RemoveGrowableRow(i);
  g->SetRows(0);
  g->SetCols(1);
  g->AddGrowableCol(0, 1);
  for (size_t i = 0; i < ws.size(); i++) {
    wxWindow* w = ws[i];
    if (dynamic_cast<wxStaticText*>(w) && i + 1 < ws.size() &&
        !dynamic_cast<wxStaticText*>(ws[i + 1]) && !dynamic_cast<wxCheckBox*>(ws[i + 1]) &&
        !dynamic_cast<wxRadioButton*>(ws[i + 1])) {
      wxWindow* c = ws[++i];
      auto* line = new wxBoxSizer(wxHORIZONTAL);
      line->Add(w, 0, wxALIGN_CENTER_VERTICAL);
      const bool wide = dynamic_cast<wxSlider*>(c) != nullptr;
      line->Add(c, wide ? 1 : 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 12);
      g->Add(line, 0, wxEXPAND | wxALL, 4);
    } else if (!dynamic_cast<wxStaticText*>(w) && !dynamic_cast<wxCheckBox*>(w) &&
               !dynamic_cast<wxRadioButton*>(w) && i + 1 < ws.size() &&
               dynamic_cast<wxStaticText*>(ws[i + 1]) && ws[i + 1]->GetLabel().length() <= 12) {
      // A value with its unit ("[30] days"): one line, both on the right.
      wxWindow* unit = ws[++i];
      auto* line = new wxBoxSizer(wxHORIZONTAL);
      line->AddStretchSpacer(1);
      line->Add(w, 0, wxALIGN_CENTER_VERTICAL);
      line->Add(unit, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
      g->Add(line, 0, wxEXPAND | wxALL, 4);
    } else {
      g->Add(w, 0, wxEXPAND | wxALL, 4);
    }
  }
}

bool RowGrid(wxFlexGridSizer* g) {
  if (g->GetEffectiveColsCount() < 2) return false;
  bool label = false;
  for (wxSizerItem* it : g->GetChildren()) {
    if (it->IsSizer()) return false;
    if (it->IsWindow() && (dynamic_cast<wxStaticText*>(it->GetWindow()) ||
                           dynamic_cast<wxCheckBox*>(it->GetWindow())))
      label = true;
  }
  return label;
}

void ClimatologyConfig(wxWindow* top) {
  wxNotebook* nb = nullptr;
  wxCheckBox* overlay = nullptr;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* n = dynamic_cast<wxNotebook*>(c)) nb = n;
      if (auto* cb = dynamic_cast<wxCheckBox*>(c); cb && IsClim(cb->GetLabel(), "OverlayMap"))
        overlay = cb;
      walk(c);
    }
  };
  walk(top);
  if (!nb || !overlay || nb->GetName() == "ocpnios_climcfg") return;
  nb->SetName("ocpnios_climcfg");
  // Three equal views of the settings (standard displays, wind, cyclones): a segmented
  // control at the top instead of desktop tabs (design review, 29 Nov 2026). Radio
  // buttons side by side are drawn as one (fit_width.cpp); the tab bar goes.
  if (wxSizer* holder = nb->GetContainingSizer()) {
    size_t at = 0;
    for (wxSizerItem* x : holder->GetChildren()) {
      if (x->GetWindow() == nb) break;
      at++;
    }
    auto* seg = new wxBoxSizer(wxHORIZONTAL);
    wxWeakRef<wxNotebook> wnb(nb);
    for (size_t i = 0; i < nb->GetPageCount(); i++) {
      wxString text = nb->GetPageText(i);
      text.Replace("&&", "&");
      auto* rb = new wxRadioButton(nb->GetParent(), wxID_ANY, text, wxDefaultPosition,
                                   wxDefaultSize, i == 0 ? wxRB_GROUP : 0);
      rb->SetValue((int)i == nb->GetSelection());
      rb->Bind(wxEVT_RADIOBUTTON, [wnb, i](wxCommandEvent& e) {
        e.Skip();
        if (wnb) wnb->SetSelection(i);
      });
      seg->Add(rb, 1, wxALIGN_CENTER_VERTICAL);
    }
    holder->Insert(at, seg, 0, wxEXPAND | wxALL, 8);
    if (auto* tw = qobject_cast<QTabWidget*>(nb->GetHandle())) {
      tw->setProperty("ocpnios_segmented", true);
      QTabBar* tb = tw->tabBar();
      tb->hide();
      // wxQt adds the tab bar's height to the notebook even when it is hidden
      // (chartdldr_ios.cpp does the same).
      tb->setMaximumHeight(0);
      tb->resize(tb->width(), 0);
      nb->InvalidateBestSize();
    }
  }
  for (size_t p = 0; p < nb->GetPageCount(); p++) {
    wxWindow* page = nb->GetPage(p);
    wxSizer* root = page ? page->GetSizer() : nullptr;
    if (!root) continue;
    std::set<wxSizer*> rowsDone;
    std::function<void(wxSizer*)> each = [&](wxSizer* sz) {
      for (wxSizerItem* it : sz->GetChildren()) {
        if (!it->IsSizer()) continue;
        it->SetFlag(it->GetFlag() | wxEXPAND);
        auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
        if (g && RowGrid(g)) {
          ConfigGridLines(g);
          rowsDone.insert(g);
          continue;
        }
        // Blocks side by side (Wind: the settings beside a long explanation; Cyclones:
        // start date beside end date): one under the other, as an iOS form.
        if (g && g->GetEffectiveColsCount() >= 2) {
          bool block = false;
          for (wxSizerItem* c : g->GetChildren())
            if (c->IsSizer()) block = true;
          if (block) {
            for (int i = 15; i >= 0; i--)
              if (g->IsColGrowable(i)) g->RemoveGrowableCol(i);
            for (int i = 15; i >= 0; i--)
              if (g->IsRowGrowable(i)) g->RemoveGrowableRow(i);
            g->SetRows(0);
            g->SetCols(1);
            for (wxSizerItem* c : g->GetChildren()) c->SetFlag(c->GetFlag() | wxEXPAND);
          }
        }
        if (g && g->GetEffectiveColsCount() == 1 && !g->IsColGrowable(0)) g->AddGrowableCol(0, 1);
        each(it->GetSizer());
      }
    };
    if (auto* rg = dynamic_cast<wxFlexGridSizer*>(root);
        rg && rg->GetEffectiveColsCount() == 1 && !rg->IsColGrowable(0))
      rg->AddGrowableCol(0, 1);
    each(root);
    // The lines in a card, as the Direction Arrows box under them (fit_width.cpp makes a
    // box a card): the sizer that holds the converted grids goes into a box without a
    // heading.
    std::function<bool(wxSizer*)> wrap = [&](wxSizer* sz) -> bool {
      std::vector<wxSizerItem*> items(sz->GetChildren().begin(), sz->GetChildren().end());
      for (size_t i = 0; i < items.size(); i++) {
        wxSizerItem* it = items[i];
        wxSizer* x = it->IsSizer() ? it->GetSizer() : nullptr;
        if (!x || dynamic_cast<wxStaticBoxSizer*>(x)) continue;
        bool holds = false;
        for (wxSizerItem* c : x->GetChildren())
          if (c->IsSizer() && rowsDone.count(c->GetSizer())) holds = true;
        if (!holds) {
          if (wrap(x)) return true;
          continue;
        }
        auto* card = new wxStaticBoxSizer(wxVERTICAL, page, wxEmptyString);
        card->GetStaticBox()->Lower();
        wxFont tiny = card->GetStaticBox()->GetFont();
        tiny.SetPointSize(1);
        card->GetStaticBox()->SetFont(tiny);
        if (QWidget* bq = card->GetStaticBox()->GetHandle())
          bq->setStyleSheet(bq->styleSheet() + "QGroupBox { margin-top: 0px; padding-top: 0px; }");
        const int flag = it->GetFlag(), border = it->GetBorder();
        sz->Detach(x);
        card->Add(x, 1, wxEXPAND | wxALL, 4);
        sz->Insert(i, card, 0, flag | wxEXPAND, border);
        return true;
      }
      return false;
    };
    wrap(root);
    page->Layout();
  }
  top->Layout();
}

// The boat editor: eight buttons beside the list of polars (Up, Down, Edit, Add, Remove,
// Open Boat, Save Boat, Save As Boat) fell over the cursor data on a phone. They go into a
// "..." in the title bar, as in Polar; each line presses the plugin's own button.
void BoatEditor(wxWindow* top) {
  const char* ids[] = {"Up", "Down", "&Edit", "Add", "Remove", "Open Boat", "Save Boat",
                       "Save As Boat"};
  std::vector<wxString> labels;
  for (const char* id : ids) labels.push_back(Plain(wxGetTranslation(id, kDomain)));
  std::vector<wxButton*> found(labels.size(), nullptr);
  wxSizer* box = nullptr;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* b = dynamic_cast<wxButton*>(c))
        for (size_t i = 0; i < labels.size(); i++)
          if (!found[i] && Plain(b->GetLabel()) == labels[i]) found[i] = b;
      walk(c);
    }
  };
  walk(top);
  for (wxButton* b : found)
    if (!b) return;  // not the boat editor
  box = found.back()->GetContainingSizer();
  if (!box || found.back()->GetName() == "ocpnios_boatmenu") return;
  found.back()->SetName("ocpnios_boatmenu");
  for (wxSizerItem* it : box->GetChildren())
    if (it->IsWindow()) it->GetWindow()->Hide();
  top->Layout();
  // On a phone the plot and the polars are one above the other (fit_width.cpp,
  // FitSplitters), each half of the splitter: the polars and the cursor data got less
  // than they need and fell over each other. The splitter as high as both; the sheet
  // scrolls.
  wxSplitterWindow* sp = nullptr;
  for (wxWindow* w = found.back()->GetParent(); w && w != top && !sp; w = w->GetParent())
    sp = dynamic_cast<wxSplitterWindow*>(w);
  if (sp) {
    wxWeakRef<wxSplitterWindow> wsp(sp);
    wxWeakRef<wxWindow> wt(top);
    QTimer::singleShot(0, top->GetHandle(), [wsp, wt]() {
      wxSplitterWindow* s = wsp.get();
      if (!s || !wt || !s->IsSplit() || s->GetSplitMode() != wxSPLIT_HORIZONTAL) return;
      wxWindow* a = s->GetWindow1();
      wxWindow* b = s->GetWindow2();
      // The plot square, plus its choices under it.
      const int ha = std::max(a->GetBestSize().y, s->GetClientSize().x + 160);
      const int hb = b->GetBestSize().y;
      s->SetMinSize(wxSize(-1, ha + hb + s->GetSashSize()));
      s->SetSashPosition(ha);
      wt->Layout();
      wt->SendSizeEvent();
    });
  }
  HeaderMenu(top, found, {});
}

}  // namespace

void ocpnios_WeatherRoutingLook(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (top) BoatCard(top);
  if (top) BoatEditor(top);
  if (top) ClimatologyMain(top);
  if (!top || !IsWeatherRouting(top)) return;
  ocpnios_WeatherRoutingProgress();  // progress block and half panel while computing (#8)
  // The window as an iOS sheet has its own buttons (wr_sheet_ios.cpp, OCI-91).
  if (top->GetHandle() && top->GetHandle()->property("ocpnios_wrsheet").toBool()) return;
  const std::vector<wxString> labels = {
      Plain(wxGetTranslation("&Compute", kDomain)), Plain(wxGetTranslation("&Save as track", kDomain)),
      Plain(wxGetTranslation("Save as &route", kDomain)),
      Plain(wxGetTranslation("Export as GPX route file", kDomain))};
  std::vector<wxButton*> found;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* b = dynamic_cast<wxButton*>(c)) {
        const wxString l = Plain(b->GetLabel());
        for (const wxString& want : labels)
          if (l == want || (b->GetName().StartsWith("ocpnios:") && Plain(b->GetName().Mid(8)) == want))
            found.push_back(b);
      }
      walk(c);
    }
  };
  walk(top);
  if (found.empty()) return;
  bool hid = false;
  for (wxButton* b : found)
    if (b->IsShown()) {
      b->Hide();
      hid = true;
    }
  if (hid) {
    // The progress bar, now alone in the button grid, over the full width.
    // The hidden buttons leave the grid (a hidden item still takes a cell); they keep
    // existing for the menu lines.
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(found.front()->GetContainingSizer())) {
      for (wxButton* b : found)
        if (b->GetContainingSizer() == fg) fg->Detach(b);
      for (int i = 15; i >= 0; i--)
        if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
      fg->SetRows(0);
      fg->SetCols(1);
      fg->AddGrowableCol(0, 1);
      for (wxSizerItem* it : fg->GetChildren()) it->SetFlag(it->GetFlag() | wxEXPAND);
    }
    top->Layout();
  }
  // The header with its "..." button is built when the window shows.
  wxWeakRef<wxWindow> wtop(top);
  std::vector<wxWeakRef<wxButton>> keep(found.begin(), found.end());
  QTimer::singleShot(0, top->GetHandle(), [wtop, keep]() {
    if (!wtop) return;
    std::vector<wxButton*> bs;
    for (const auto& k : keep)
      if (k) bs.push_back(k.get());
    AddActions(wtop.get(), bs);
  });
}

// Before the window is fitted (window_fit.cpp, FitSheetContent): fitting first put the
// plugin's grids in one column with large text, and the rows were no longer found.
void ocpnios_ClimatologyConfigLook(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (!top) return;
  ClimatologyMain(top);
  ClimatologyConfig(top);
}

#endif  // __OCPN__IOS__
