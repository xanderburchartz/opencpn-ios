// The AIS target list without targets showed an empty list under its header, with no
// word (review point 10). As an empty iOS list: a short grey text in the middle while
// there are no rows.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/intl.h>
#include <wx/weakref.h>

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QLabel>
#include <QPointer>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include "ais_target_list_dlg.h"
#include "chcanv.h"
#include "ocpn_aui_manager.h"
#include <wx/aui/aui.h>
#include "ocpn_frame.h"

#include <cstdlib>
#include <functional>
#include <algorithm>

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)
void ocpnios_WatchTextSize();  // ios_look.mm

namespace {

QString EmptyText() {
  // Not in OpenCPN's catalogue; Dutch as the app's own text.
  return QString::fromUtf8(ocpnios_Tr("No AIS targets", "Geen AIS-doelen").utf8_str().data());
}

void Attach(QAbstractItemView* view) {
  if (!view || view->property("ocpnios_emptyhint").toBool()) return;
  view->setProperty("ocpnios_emptyhint", true);
  // The list stays where the user swipes it: OpenCPN sets the selected target as the
  // focused row again with every update (UpdateAISTargetList), wxQt makes that the current
  // index, and Qt scrolled to it whenever a re-sort had moved it. Finding a target by name
  // still scrolls to it (EnsureVisible scrolls by itself).
  view->setAutoScroll(false);
  auto* label = new QLabel(EmptyText(), view->viewport());
  label->setAlignment(Qt::AlignCenter);
  label->setAttribute(Qt::WA_TransparentForMouseEvents);
  label->setStyleSheet(QString("QLabel { color: #8e8e93; background: transparent; font-size: %1px; }").arg(ocpnios_TextPx(17)));
  QPointer<QAbstractItemView> v(view);
  QPointer<QLabel> lb(label);
  auto update = [v, lb]() {
    if (!v || !lb) return;
    const bool empty = !v->model() || v->model()->rowCount() == 0;
    lb->setGeometry(v->viewport()->rect());
    lb->setVisible(empty);
  };
  // A virtual list: its rows change without a model signal we can rely on.
  auto* t = new QTimer(label);
  QObject::connect(t, &QTimer::timeout, label, update);
  t->start(1000);
  update();
}

// The list is an AUI pane. A position saved by an earlier version (or the desktop) can
// dock it to the edge of the chart, where it got almost no height: a header without
// rows. On iOS it floats, so it becomes a panel at the bottom (window_fit.cpp), and the
// list keeps room for a few rows.
void FloatPane() {
  if (!g_pAISTargetList || !g_pauimgr) return;
  wxAuiPaneInfo& pane = g_pauimgr->GetPane(g_pAISTargetList);
  if (!pane.IsOk()) return;
  if (g_pAISTargetList->m_pListCtrlAISTargets)
    g_pAISTargetList->m_pListCtrlAISTargets->SetMinSize(wxSize(-1, 180));
  // Without targets the panel asks only for its buttons' height.
  g_pAISTargetList->SetMinSize(wxSize(-1, 300));
  g_pAISTargetList->InvalidateBestSize();
  const wxSize screen = wxGetDisplaySize();
  const wxSize want(screen.x, std::max(260, g_pAISTargetList->GetBestSize().y + 70));
  pane.Dockable(false).Float().FloatingPosition(0, screen.y - want.y).FloatingSize(want);
  g_pauimgr->Update();
  // The floating window keeps the height it had (5 pt): give it the new one; the panel
  // code (window_fit.cpp) then places it at the bottom.
  if (pane.frame) {
    pane.frame->SetSize(want);
    pane.frame->Layout();
    // Shown at 5 pt it was passed over as a tiny window (no header, Done or grabber):
    // show it again at its real size.
    pane.frame->Hide();
    pane.frame->Show();
  }
}

class Watch : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    // The list shows itself inside its constructor, before g_pAISTargetList is set:
    // look a moment later.
    if (ev->type() == QEvent::Show && obj->isWidgetType() && !m_pending) {
      m_pending = true;
      QTimer::singleShot(0, this, [this]() {
        m_pending = false;
        if (!g_pAISTargetList || g_pAISTargetList == m_done.get()) return;
        m_done = g_pAISTargetList;
        FloatPane();
        // The buttons' scroll area without its own scroll bar: the bar took 6 pt off
        // the width the buttons were laid out for, and they ran past the right edge of
        // the sheet (visual review build 13, I6). Swiping scrolls as before.
        for (wxWindow* c : g_pAISTargetList->GetChildren())
          if (auto* sw = dynamic_cast<wxScrolledWindow*>(c))
            if (auto* sa = qobject_cast<QAbstractScrollArea*>(sw->GetHandle()))
              sa->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // Its buttons and the range field kept a minimum width from an earlier, wider
        // layout (413 and 415 pt in 430): the area was wider than the sheet and the buttons
        // stood 16 pt from the left edge and 4 from the right. Not wider than the area,
        // after the form code is done with it.
        for (wxWindow* c : g_pAISTargetList->GetChildren())
          if (auto* sw = dynamic_cast<wxScrolledWindow*>(c)) {
            wxWeakRef<wxScrolledWindow> ws(sw);
            for (int ms : {300, 1000})
              QTimer::singleShot(ms, qApp, [ws]() {
                if (!ws) return;
                const int cw = ws->GetClientSize().x;
                if (cw < 100 || ws->GetVirtualSize().x <= cw) return;
                for (wxWindow* k : ws->GetChildren()) {
                  wxSizerItem* it = ws->GetSizer() ? ws->GetSizer()->GetItem(k) : nullptr;
                  const int room = cw - (it ? 2 * it->GetBorder() : 0);
                  if (k->GetMinSize().x > room) k->SetMinSize(wxSize(room, k->GetMinSize().y));
                }
                ws->Layout();
                ws->FitInside();
              });
          }
        // "Center-Info-Close" has no translation in most languages and showed as a raw
        // key ("Centreer-Info_Sluiten"; visual review build 13, I6). What it does:
        // centre the chart on the target, open its info and close the list.
        // (The button is private in the core: found by its label.)
        {
          const wxString key = _("Center-Info-Close");
          std::function<void(wxWindow*)> find = [&](wxWindow* w) {
            for (wxWindow* c : w->GetChildren()) {
              if (auto* b = dynamic_cast<wxButton*>(c); b && b->GetLabel() == key)
                b->SetLabel(ocpnios_Tr("Centre and close", "Centreer en sluit"));
              find(c);
            }
          };
          find(g_pAISTargetList);
        }
        if (g_pAISTargetList->m_pListCtrlAISTargets)
          if (auto* view = qobject_cast<QAbstractItemView*>(
                  g_pAISTargetList->m_pListCtrlAISTargets->GetHandle()))
            Attach(view);
      });
    }
    return false;
  }

private:
  bool m_pending = false;
  // Weak: a new list at the address of a closed one is a new list (gets the empty text,
  // the floating pane and autoScroll off again; review 13.1, 8).
  wxWeakRef<AISTargetListDialog> m_done;
};

void Install() {
  QMetaObject::invokeMethod(
      qApp,
      []() {
        qApp->installEventFilter(new Watch(qApp));
        ocpnios_WatchTextSize();  // Dynamic Type while the app runs
        // Own tests only: env OCPNIOS_TEST_AISLIST opens the target list after start
        // (without targets the list can only be reached from a target's menu).
        if (std::getenv("OCPNIOS_TEST_AISLIST"))
          QTimer::singleShot(12000, qApp, []() {
            if (gFrame && gFrame->GetPrimaryCanvas()) gFrame->GetPrimaryCanvas()->ShowAISTargetList();
          });
      },
      Qt::QueuedConnection);
}

}  // namespace

Q_COREAPP_STARTUP_FUNCTION(Install)
