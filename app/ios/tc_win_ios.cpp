// The tide and current window (TCWin, gui/src/tc_win.cpp) in iOS form, the same in the
// release and the master series. The window itself is not changed; this works on its
// widgets once the sheet lays it out (ocpnios_FitToWidth).
//
// - The station text wraps (the data source is a long path; it scrolled sideways).
// - The HW/LW list is as high as its rows: a fixed four text lines showed two and a half
//   rows of the larger touch rows.
// (Cells filling their row and the graph recomputed on a new panel size are fixed in
// the core: tc_win.cpp.)
// - Text and list one below the other (a narrow sheet): each as high as its content.
//   Their 60/40 share is meant for the width; in a column wx sizes the panel so the
//   list gets 40 %, and a day with six rows made the text twice as high and left the
//   graph a strip.
// - The yellow "spot" follows the mouse on the desktop and starts at the corner of the
//   graph; without a mouse it stayed there as half a circle. When the window opens it is
//   put on the red line of the current time, with the height at that time beside it, as
//   a touch on the graph does.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QAbstractItemModel>
#include <QByteArray>
#include <QComboBox>
#include <QImage>
#include <QPointer>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QTreeView>
#include <QVariant>
#include <QWidget>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>
#include <wx/weakref.h>

#include "model/config_vars.h"  // TideCurrentDataSet

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace {

bool IsTideWindow(wxWindow* top) {
  auto* f = dynamic_cast<wxFrame*>(top);
  if (!f) return false;
  const wxString t = f->GetTitle();
  return t == _("Tide") || t == _("Current") || t == "Tide" || t == "Current";
}

template <class T>
T* QtPart(wxWindow* w) {
  QWidget* q = w ? w->GetHandle() : nullptr;
  if (!q) return nullptr;
  if (auto* t = qobject_cast<T*>(q)) return t;
  return q->findChild<T*>();
}

// The list as high as its rows (at least four, the usual number of a day: the graph
// does not jump from day to day).
void FitListHeight(wxListCtrl* list) {
  auto* view = QtPart<QTreeView>(list);
  if (!view) return;
  const int rows = std::max(4, list->GetItemCount());
  int rowH = list->GetItemCount() > 0 ? view->sizeHintForRow(0) : -1;
  if (rowH <= 0) rowH = view->fontMetrics().height() + 16;
  const int frame = 2 * view->frameWidth() + 4;
  const int h = rows * rowH + frame;
  auto apply = [list](int height) {
    list->SetMinSize(wxSize(list->GetMinSize().x, height));
    list->InvalidateBestSize();
    if (list->GetParent()) list->GetParent()->InvalidateBestSize();
  };
  apply(h);
  // Taller than the sheet: the list gives way (it scrolls), not the graph.
  wxWindow* top = wxGetTopLevelParent(list);
  if (top && top->GetSizer()) {
    const int over = top->GetSizer()->GetMinSize().y - top->GetClientSize().y;
    if (over > 0) apply(std::max(2 * rowH + frame, h - over));
  }
  if (top) top->Layout();
}

// The chart panel: the direct child of the window that has no children (TideChartPanel).
wxPanel* ChartPanel(wxWindow* top) {
  for (wxWindow* c : top->GetChildren())
    if (auto* p = dynamic_cast<wxPanel*>(c); p && p->GetChildren().empty()) return p;
  return nullptr;
}

// The column of the red current-time line in the painted graph, or -1.
int RedLineX(QWidget* panel) {
  const QImage img = panel->grab().toImage();
  if (img.isNull()) return -1;
  const qreal dpr = img.devicePixelRatio() > 0 ? img.devicePixelRatio() : 1.0;
  int best = -1, bestScore = 0;
  for (int i = 0; i < 2; i++) {
    const int y = (int)(img.height() * (i == 0 ? 0.35 : 0.6));
    for (int x = 0; x < img.width(); x++) {
      const QColor c = img.pixelColor(x, y);
      const int score = c.red() - std::max(c.green(), c.blue());
      if (score > 60 && score > bestScore) {
        bestScore = score;
        best = x;
      }
    }
    if (best >= 0) break;
  }
  return best < 0 ? -1 : (int)(best / dpr);
}

void SpotOnNow(wxWindow* top) {
  wxPanel* panel = ChartPanel(top);
  QWidget* q = panel ? panel->GetHandle() : nullptr;
  if (!q || !q->isVisible()) return;
  const int x = RedLineX(q);
  if (x < 0) return;
  wxMouseEvent ev(wxEVT_MOTION);
  ev.SetEventObject(panel);
  ev.m_x = x;
  ev.m_y = panel->GetClientSize().y / 2;
  panel->GetEventHandler()->ProcessEvent(ev);
}

}  // namespace

// Text and list of the tide window: in a column their own height, side by side the share
// the window gave them. Runs once the sheet has stacked the rows (end of
// ocpnios_FitToWidth).
void ocpnios_TideWindowColumn(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (!top || !IsTideWindow(top)) return;
  QWidget* tq = top->GetHandle();
  if (!tq) return;
  std::function<wxBoxSizer*(wxWindow*)> find = [&](wxWindow* w) -> wxBoxSizer* {
    for (wxWindow* c : w->GetChildren()) {
      if (auto* t = dynamic_cast<wxTextCtrl*>(c); t && t->IsMultiLine())
        if (auto* bs = dynamic_cast<wxBoxSizer*>(t->GetContainingSizer())) return bs;
      if (wxBoxSizer* bs = find(c)) return bs;
    }
    return nullptr;
  };
  // The graph as high as its painting needs: 150 for the plot, six text lines for the
  // hours and the date below it and 2 x 5 margin (TideChartPanel::OnPaint). Its fixed
  // minimum of 200 cut the date off when the list took the rest of the sheet.
  if (wxPanel* chart = ChartPanel(top)) {
    int th = 0;
    chart->GetTextExtent("W", nullptr, &th);
    const int need = 150 + 6 * th + 10;
    if (chart->GetMinSize().y < need) chart->SetMinSize(wxSize(chart->GetMinSize().x, need));
  }
  wxBoxSizer* bs = find(top);
  if (!bs) return;
  const bool column = bs->GetOrientation() == wxVERTICAL;
  int i = 0;
  for (wxSizerItem* it : bs->GetChildren()) {
    if (!it->IsWindow()) continue;
    const QByteArray key = "ocpnios_tideprop" + QByteArray::number(i++);
    if (!tq->property(key.constData()).isValid())
      tq->setProperty(key.constData(), it->GetProportion());
    it->SetProportion(column ? 0 : tq->property(key.constData()).toInt());
    // The station text in a column as high as its lines, at most the window's own
    // minimum (eight lines); side by side that minimum again.
    auto* t = dynamic_cast<wxTextCtrl*>(it->GetWindow());
    if (!t) continue;
    if (!tq->property("ocpnios_tidetextmin").isValid())
      tq->setProperty("ocpnios_tidetextmin", t->GetMinSize().y);
    int h = tq->property("ocpnios_tidetextmin").toInt();
    if (auto* edit = QtPart<QTextEdit>(t); edit && column) {
      edit->document()->setTextWidth(edit->viewport()->width());
      const int need = (int)std::ceil(edit->document()->size().height()) +
                       2 * edit->frameWidth() + 4;
      h = std::min(h, need);
    }
    t->SetMinSize(wxSize(t->GetMinSize().x, h));
  }
  // The list height depends on what is left of the sheet.
  std::function<wxListCtrl*(wxWindow*)> findList = [&](wxWindow* w) -> wxListCtrl* {
    for (wxWindow* c : w->GetChildren()) {
      if (auto* l = dynamic_cast<wxListCtrl*>(c)) return l;
      if (wxListCtrl* l = findList(c)) return l;
    }
    return nullptr;
  };
  if (wxListCtrl* list = findList(top)) FitListHeight(list);
}

void ocpnios_TideWindowForm(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (!top || !IsTideWindow(top)) return;
  wxTextCtrl* text = nullptr;
  wxListCtrl* list = nullptr;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (auto* t = dynamic_cast<wxTextCtrl*>(c); t && t->IsMultiLine() && !text) text = t;
      if (auto* l = dynamic_cast<wxListCtrl*>(c); l && !list) list = l;
      walk(c);
    }
  };
  walk(top);
  if (!text || !list) return;

  QWidget* tq = top->GetHandle();
  if (!tq || tq->property("ocpnios_tideform").toBool()) return;
  tq->setProperty("ocpnios_tideform", true);

  if (auto* edit = QtPart<QTextEdit>(text)) {
    edit->setLineWrapMode(QTextEdit::WidgetWidth);
    edit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The data source by its name, not its path: on a device the source is a long
    // container path (build 13 screen set). The line after "Data Source :" becomes
    // the file name, cut in the middle when long; again each time the core writes the text
    // (another station with Previous/Next).
    auto shorten = [edit]() {
      static bool busy = false;
      if (busy) return;
      const QString label =
          QString::fromUtf8(wxGetTranslation("Data Source :").utf8_str().data()).trimmed();
      QTextDocument* doc = edit->document();
      for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.text().trimmed() != label) continue;
        QTextBlock src = b.next();
        if (!src.isValid()) return;
        QString name = src.text().trimmed();
        // The core keeps the source as a path cut at 90 characters (IDX_entry
        // source_ident): the data set it is the start of gives the file name.
        if (name.contains('/'))
          for (const std::string& set : TideCurrentDataSet) {
            const QString full = QString::fromStdString(set);
            if (full.startsWith(name) || name.startsWith(full)) {
              name = full;
              break;
            }
          }
        if (name.contains('/')) name = name.section('/', -1);
        if (name.size() > 32) name = name.left(14) + QString::fromUtf8("\u2026") + name.right(14);
        name.prepend(' ');
        if (name == src.text()) return;
        busy = true;
        QTextCursor c(src);
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        c.insertText(name);
        busy = false;
        return;
      }
    };
    shorten();
    QObject::connect(edit, &QTextEdit::textChanged, edit, shorten);
  }

  wxWeakRef<wxListCtrl> wl(list);
  if (auto* view = QtPart<QTreeView>(list); view && view->model()) {
    auto refit = [wl, view]() {
      QTimer::singleShot(0, view, [wl]() {
        if (wl) FitListHeight(wl.get());
      });
    };
    QObject::connect(view->model(), &QAbstractItemModel::rowsInserted, view, refit);
    QObject::connect(view->model(), &QAbstractItemModel::rowsRemoved, view, refit);
    QObject::connect(view->model(), &QAbstractItemModel::modelReset, view, refit);
  }
  FitListHeight(list);

  // The button row (Previous, Next, time zone): wider than the sheet with large text, the
  // form code stacks it, but the row kept the height of one button and Next and the time
  // zone choice were 0 pt high under Previous (largest text size, visual review build 13,
  // B4). Then two rows: Previous and Next side by side, the time zone under them.
  {
    wxWindow* row = nullptr;
    std::function<void(wxWindow*)> findRow = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        // (Its id is private to the core: by its label.)
        if (auto* b = dynamic_cast<wxButton*>(c); b && b->GetLabel() == _("Next"))
          row = b->GetParent();
        if (!row) findRow(c);
      }
    };
    findRow(top);
    wxWeakRef<wxWindow> wrow(row), wt(top);
    for (int ms : {0, 300})
      QTimer::singleShot(ms, tq, [wrow, wt]() {
        if (!wrow || !wt) return;
        auto* old = dynamic_cast<wxBoxSizer*>(wrow->GetSizer());
        if (!old || wrow->GetHandle()->property("ocpnios_tiderows").toBool()) return;
        // (The form code made the row a wrap sizer, or a column.) Only when one row does
        // not fit: with normal text it stays as it is.
        int need = 0;
        for (wxSizerItem* it : old->GetChildren())
          if (it->IsShown() && it->GetWindow())
            need += it->GetWindow()->GetBestSize().x + 2 * it->GetBorder();
        if (old->GetOrientation() == wxHORIZONTAL && need <= wrow->GetClientSize().x) {
          // One row: the time zone choice as wide as its text ("LMT@Lokat" was cut).
          for (wxSizerItem* it : old->GetChildren())
            if (auto* ch = dynamic_cast<wxChoice*>(it->GetWindow()))
              if (auto* q = qobject_cast<QComboBox*>(ch->GetHandle())) {
                const int w = q->sizeHint().width();
                if (ch->GetSize().x < w) {
                  ch->SetMinSize(wxSize(w, ch->GetMinSize().y));
                  ch->SetMaxSize(wxSize(-1, ch->GetMaxSize().y));
                  wrow->Layout();
                }
              }
          return;
        }
        wxButton *prev = nullptr, *next = nullptr;
        wxChoice* zone = nullptr;
        std::vector<wxWindow*> rest;
        for (wxSizerItem* it : old->GetChildren()) {
          wxWindow* w = it->GetWindow();
          if (!w) continue;
          if (auto* b = dynamic_cast<wxButton*>(w); b && b->GetLabel() == _("Prev")) prev = b;
          else if (auto* b2 = dynamic_cast<wxButton*>(w); b2 && b2->GetLabel() == _("Next")) next = b2;
          else if (auto* ch = dynamic_cast<wxChoice*>(w)) zone = ch;
          else rest.push_back(w);
        }
        if (!prev || !next || !zone) return;
        wrow->GetHandle()->setProperty("ocpnios_tiderows", true);
        for (wxWindow* w : {static_cast<wxWindow*>(prev), static_cast<wxWindow*>(next),
                            static_cast<wxWindow*>(zone)})
          old->Detach(w);
        for (wxWindow* w : rest) old->Detach(w);
        auto* col = new wxBoxSizer(wxVERTICAL);
        // Two equal halves: no minimum width of their own.
        for (wxButton* b : {prev, next}) {
          b->SetMinSize(wxSize(0, b->GetMinSize().y));
          b->SetMaxSize(wxSize(-1, b->GetMaxSize().y));
        }
        auto* pair = new wxBoxSizer(wxHORIZONTAL);
        pair->Add(prev, 1, wxEXPAND | wxALL, 5);
        pair->Add(next, 1, wxEXPAND | wxALL, 5);
        col->Add(pair, 0, wxEXPAND);
        col->Add(zone, 0, wxEXPAND | wxALL, 5);
        for (wxWindow* w : rest) col->Add(w, 0, wxALL, 5);  // OK (hidden: Done does it)
        wrow->SetSizer(col, true);
        wrow->SetMinSize(wxSize(-1, col->GetMinSize().y));
        wt->Layout();
      });
  }

  // The spot on the current time once the graph has been painted.
  wxWeakRef<wxWindow> wtop(top);
  QTimer::singleShot(600, tq, [wtop]() {
    if (wtop) SpotOnNow(wtop.get());
  });
}

#endif  // __OCPN__IOS__
