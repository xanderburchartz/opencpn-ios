// The Polar plugin's window (polar_pi, "Polar Diagram") on iOS: the diagram fills the
// window, its settings (mode, speed circles, wind degrees, wind speed, speed source) and
// Save/Load are in a "..." menu in the title bar, as in Watchdog (Xander, 28 Nov 2026:
// "Polar/vdr ja"). On a phone the six rows of settings left the diagram a strip. Each
// choice is a submenu with a check mark at its current value; picking one selects it in
// the plugin's own choice and sends the plugin its choice event, so the plugin does what
// it always does. The plugin itself is not changed.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/statline.h>
#include <wx/tglbtn.h>
#include <wx/stattext.h>
#include <wx/toplevel.h>
#include <wx/weakref.h>

#include <functional>
#include <set>
#include <vector>

QPushButton* ocpnios_MakeHeaderButton(QWidget* parent, const QString& text, bool bold);  // window_fit.cpp
QImage ocpnios_SymbolImage(const char* name, int pointSize);                       // ios_look.mm
#include "color_scheme.h"  // ocpnios_ButtonText

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

namespace {

bool IsPolar(wxWindow* top) {
  auto* tl = dynamic_cast<wxTopLevelWindow*>(top);
  if (!tl) return false;
  const wxString t = tl->GetTitle();
  return t == wxGetTranslation("Polar Diagram", "opencpn-polar_pi") || t == "Polar Diagram";
}

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

void ForEachWindow(wxWindow* w, const std::function<void(wxWindow*)>& f) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    f(c);
    ForEachWindow(c, f);
  }
}

// The label in front of a choice: the static text just before it in its sizer.
wxStaticText* LabelOf(wxChoice* ch) {
  wxSizer* s = ch->GetContainingSizer();
  if (!s) return nullptr;
  wxStaticText* prev = nullptr;
  for (wxSizerItem* it : s->GetChildren()) {
    if (it->GetWindow() == ch) return prev;
    prev = it->IsWindow() ? dynamic_cast<wxStaticText*>(it->GetWindow()) : nullptr;
  }
  return nullptr;
}

// As a tap in the plugin's own list: through the Qt combo box, so wxQt sends the choice
// event as it always does (an event made here left the diagram empty).
void Send(wxChoice* ch, int i) {
  if (auto* cb = qobject_cast<QComboBox*>(ch->GetHandle())) {
    cb->setCurrentIndex(i);
    emit cb->activated(i);
  }
}

// The data table (the splitter's second pane, with "Clear Data" and "Record Start"): out
// of the way, the diagram gets the window; "Table" in the menu brings it back.
struct TableState {
  wxWeakRef<wxSplitterWindow> sp;
  wxWeakRef<wxWindow> pane;
  wxSplitMode mode = wxSPLIT_HORIZONTAL;
};
TableState s_table;

bool Dutch() {
  const wxLocale* l = wxGetLocale();
  return l && l->GetCanonicalName().StartsWith("nl");
}

void Press(wxButton* b) {
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
}

void ShowMenu(const wxWeakRef<wxWindow>& wtop, QPushButton* mb);

void AddMenuButton(wxWindow* top) {
  QWidget* tq = top->GetHandle();
  QWidget* header = tq ? tq->findChild<QWidget*>("ocpnios_sheet_header") : nullptr;
  auto* row = header ? qobject_cast<QBoxLayout*>(header->layout()) : nullptr;
  if (!row || header->property("ocpnios_polarmenu").toBool()) return;
  header->setProperty("ocpnios_polarmenu", true);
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
  // On the left, in the room kept to centre the title (window_fit.cpp), which gets
  // smaller by the button.
  row->insertWidget(0, mb, 0);
  if (QWidget* balance = header->findChild<QWidget*>("ocpnios_title_balance"))
    balance->setFixedWidth(std::max(0, balance->width() - mb->sizeHint().width() - row->spacing()));
  wxWeakRef<wxWindow> wtop(top);
  // The menu waits in exec(), and Load waits for the document picker. Not inside the tap
  // that UIKit is still delivering (Qt hands it over synchronously): there UIKit's count of
  // nested events ended one too low after the picker, and a later tap stopped the app
  // (SIGTRAP in -[UIApplication sendEvent:], "nesting level exceeded", build 13.2.1).
  // After the tap, from Qt's event loop.
  QObject::connect(mb, &QPushButton::clicked, mb, [wtop, mb]() {
    QTimer::singleShot(0, mb, [wtop, mb]() { ShowMenu(wtop, mb); });
  });
}

void ShowMenu(const wxWeakRef<wxWindow>& wtop, QPushButton* mb) {
  {
    if (!wtop) return;
    QMenu menu;
    std::vector<wxButton*> buttons;
    std::vector<wxToggleButton*> toggles;
    ForEachWindow(wtop.get(), [&](wxWindow* w) {
      QWidget* q = w->GetHandle();
      if (!q || !q->property("ocpnios_polarsetting").toBool()) return;
      if (auto* ch = dynamic_cast<wxChoice*>(w)) {
        wxStaticText* lab = LabelOf(ch);
        QString title = lab ? Q(lab->GetLabel()).trimmed() : QString();
        while (title.endsWith(':')) title.chop(1);
        QMenu* sub = menu.addMenu(title.isEmpty() ? Q(ch->GetStringSelection()) : title);
        wxWeakRef<wxChoice> wch(ch);
        for (unsigned i = 0; i < ch->GetCount(); i++) {
          QAction* a = sub->addAction(Q(ch->GetString(i)));
          a->setCheckable(true);
          a->setChecked((int)i == ch->GetSelection());
          QObject::connect(a, &QAction::triggered, [wch, i]() {
            if (wch) Send(wch.get(), (int)i);
          });
        }
      } else if (auto* b = dynamic_cast<wxButton*>(w)) {
        buttons.push_back(b);
      } else if (auto* t = dynamic_cast<wxToggleButton*>(w)) {
        toggles.push_back(t);
      }
    });
    if (!buttons.empty() || !toggles.empty()) menu.addSeparator();
    for (wxButton* b : buttons) {
      wxWeakRef<wxButton> wb(b);
      QString label = Q(b->GetLabel()).remove('&');
      QAction* a = menu.addAction(label);
      a->setEnabled(b->IsEnabled());
      QObject::connect(a, &QAction::triggered, [wb]() {
        if (wb) Press(wb.get());
      });
    }
    for (wxToggleButton* t : toggles) {
      // Its label says what a tap does ("Record Start" / "Record Stop").
      wxWeakRef<wxToggleButton> wt(t);
      QAction* a = menu.addAction(Q(t->GetLabel()).remove('&'));
      a->setEnabled(t->IsEnabled());
      QObject::connect(a, &QAction::triggered, [wt]() {
        if (!wt) return;
        wt->SetValue(!wt->GetValue());
        wxCommandEvent ev(wxEVT_TOGGLEBUTTON, wt->GetId());
        ev.SetEventObject(wt.get());
        ev.SetInt(wt->GetValue() ? 1 : 0);
        wt->GetEventHandler()->ProcessEvent(ev);
      });
    }
    if (s_table.sp && s_table.pane) {
      menu.addSeparator();
      QAction* a = menu.addAction(QString::fromUtf8(ocpnios_Tr("Table", "Tabel").utf8_str().data()));
      a->setCheckable(true);
      a->setChecked(s_table.sp->IsSplit());
      QObject::connect(a, &QAction::triggered, []() {
        wxSplitterWindow* sp = s_table.sp.get();
        if (!sp || !s_table.pane) return;
        if (sp->IsSplit()) {
          sp->Unsplit(s_table.pane.get());
        } else {
          const int third = (s_table.mode == wxSPLIT_HORIZONTAL ? sp->GetClientSize().y
                                                                : sp->GetClientSize().x) / 3;
          s_table.pane->Show();
          if (s_table.mode == wxSPLIT_HORIZONTAL)
            sp->SplitHorizontally(sp->GetWindow1(), s_table.pane.get(), -third);
          else
            sp->SplitVertically(sp->GetWindow1(), s_table.pane.get(), -third);
        }
      });
    }
    menu.exec(mb->mapToGlobal(QPoint(0, mb->height())));
  }
}

}  // namespace

void ocpnios_PolarLook(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (!top || !IsPolar(top)) return;
  QWidget* tq = top->GetHandle();
  if (!tq) return;
  if (!tq->property("ocpnios_polarform").toBool()) {
    tq->setProperty("ocpnios_polarform", true);
    // The sizers that hold a choice with its label: every window in them goes into the
    // menu (choices, buttons) or away (labels, separator lines).
    std::set<wxSizer*> rows;
    ForEachWindow(top, [&](wxWindow* w) {
      if (auto* ch = dynamic_cast<wxChoice*>(w); ch && LabelOf(ch) && ch->GetContainingSizer())
        rows.insert(ch->GetContainingSizer());
    });
    for (wxSizer* s : rows)
      for (wxSizerItem* it : s->GetChildren()) {
        wxWindow* w = it->GetWindow();
        if (!w) continue;
        // Only what the plugin shows now (a hidden "Current" choice stays out of the menu).
        if ((dynamic_cast<wxChoice*>(w) || dynamic_cast<wxButton*>(w)) && w->IsShown())
          if (QWidget* q = w->GetHandle()) q->setProperty("ocpnios_polarsetting", true);
        s->Show(w, false);
      }
    // Every other button of the window (Save and Load, which the layout moved out of
    // their row; Clear Data, Record Start under the table): into the menu as well.
    ForEachWindow(top, [&](wxWindow* w) {
      if ((dynamic_cast<wxButton*>(w) || dynamic_cast<wxToggleButton*>(w)) && w->IsShown()) {
        if (QWidget* q = w->GetHandle()) q->setProperty("ocpnios_polarsetting", true);
        w->Hide();
      }
    });
    ForEachWindow(top, [&](wxWindow* w) {
      auto* sp = dynamic_cast<wxSplitterWindow*>(w);
      if (!sp || !sp->IsSplit() || s_table.sp) return;
      s_table.sp = sp;
      s_table.pane = sp->GetWindow2();
      s_table.mode = sp->GetSplitMode();
      sp->Unsplit(sp->GetWindow2());
    });
    top->Layout();
  }
  // The header is built when the window shows: the button once it is there.
  wxWeakRef<wxWindow> wtop(top);
  QTimer::singleShot(0, tq, [wtop]() {
    if (wtop) AddMenuButton(wtop.get());
  });
}

#endif  // __OCPN__IOS__
