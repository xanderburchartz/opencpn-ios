// Watchdog's "Edit alarm" (watchdog_pi) in iOS form: the alarm's own panel (Anchor,
// Course, Depth, ...) is a desktop grid of "label | field | unit or button" without a
// card; on an iPhone the "Sync to Boat" button lay over the Longitude field and the
// fields stood against the screen edge. Here each grid becomes a card of rows, label on
// the left, field and unit on the right; a button in the grid becomes a row of its own
// below them (ocpnios_ActionRows styles it), and the switches after the grid join the
// card. Only in this dialog; the plugin itself is not changed.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QCoreApplication>
#include <QEvent>
#include <QGroupBox>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QWidget>
#include <QVariant>
#include <QApplication>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QPixmap>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeView>
#include <QScrollBar>
#include <QAbstractItemModel>
#include <wx/imaglist.h>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/log.h>

#include "color_scheme.h"  // ocpnios_UiLook

#include <algorithm>
#include <functional>
#include <vector>

int ocpnios_TextPx(int px);  // ios_look.mm

// The columns the plugin gave a grid (fit_width.cpp). The general fitting makes them fewer on a
// narrow screen: "meters" then stood alone under "Radius", and with large text the form below was
// not made at all (OCI-191).
int ocpnios_OwnCols(wxFlexGridSizer* g);

namespace {

bool IsEditAlarm(wxWindow* root) {
  wxWindow* top = wxGetTopLevelParent(root);
  auto* dlg = dynamic_cast<wxDialog*>(top);
  if (!dlg) return false;
  const wxString t = dlg->GetTitle();
  return t == wxGetTranslation("Edit Alarm", "opencpn-watchdog_pi") || t == "Edit Alarm";
}

// The items of a grid row by row: a window or a sizer (spacers left out).
struct Cell {
  wxWindow* w = nullptr;
  wxSizer* s = nullptr;
};
std::vector<std::vector<Cell>> Rows(wxFlexGridSizer* g) {
  std::vector<std::vector<Cell>> rows;
  const int cols = std::max(1, ocpnios_OwnCols(g));
  int col = 0;
  for (wxSizerItem* it : g->GetChildren()) {
    if (col == 0) rows.emplace_back();
    if (it->IsWindow()) rows.back().push_back({it->GetWindow(), nullptr});
    else if (it->IsSizer()) rows.back().push_back({nullptr, it->GetSizer()});
    col = (col + 1) % cols;
  }
  // A unit that stands alone in the next row all the same goes back to its field.
  auto text = [](const Cell& c) { return dynamic_cast<wxStaticText*>(c.w) != nullptr; };
  for (size_t i = 1; i < rows.size(); i++)
    if (rows[i].size() == 1 && text(rows[i][0]) && rows[i - 1].size() == 2 && text(rows[i - 1][0]) &&
        rows[i - 1][1].w && !text(rows[i - 1][1])) {
      rows[i - 1].push_back(rows[i][0]);
      rows[i].clear();
    }
  return rows;
}

void FormPanel(wxPanel* p) {
  QWidget* q = p->GetHandle();
  wxSizer* top = p->GetSizer();
  if (!q || !top || q->property("ocpnios_alarmform").toBool()) return;
  q->setProperty("ocpnios_alarmform", true);
  wxStaticBoxSizer* card = nullptr;
  // Items of the panel's sizer, and of a one-column grid in it (the usual wxFormBuilder
  // wrapper).
  std::vector<std::pair<wxSizer*, wxSizerItem*>> items;
  for (wxSizerItem* it : top->GetChildren()) {
    auto* g = it->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(it->GetSizer()) : nullptr;
    if (g && ocpnios_OwnCols(g) == 1)
      for (wxSizerItem* c : g->GetChildren()) items.push_back({g, c});
    else
      items.push_back({top, it});
  }
  std::vector<wxSizer*> gone;
  for (auto& [owner, it] : items) {
    auto* g = it->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(it->GetSizer()) : nullptr;
    if (g && ocpnios_OwnCols(g) >= 2 && !dynamic_cast<wxStaticBoxSizer*>(g)) {
      if (!card) {
        card = new wxStaticBoxSizer(wxVERTICAL, p, wxEmptyString);
        card->GetStaticBox()->Lower();
        // No heading: wxQt keeps a line free for it at the top of the box (as
        // IosForm::PlainCard in options_ios.cpp).
        wxFont tiny = card->GetStaticBox()->GetFont();
        tiny.SetPointSize(1);
        card->GetStaticBox()->SetFont(tiny);
        if (QWidget* bq = card->GetStaticBox()->GetHandle())
          bq->setStyleSheet(bq->styleSheet() +
                            "QGroupBox { margin-top: 0px; padding-top: 0px; }");
        // In the grid's place. Not Replace(): that deletes the grid, which is read below.
        size_t at = 0;
        for (wxSizerItem* x : owner->GetChildren()) {
          if (x->GetSizer() == g) break;
          at++;
        }
        owner->Insert(at, card, 0, wxEXPAND);
        // A one-column grid around it (wxFormBuilder) gives its column only the
        // narrowest width: the card was narrower than the "Alarm Action" card.
        if (auto* og = dynamic_cast<wxFlexGridSizer*>(owner); og && og->GetCols() == 1 &&
                                                              !og->IsColGrowable(0))
          og->AddGrowableCol(0);
        if (owner != top)
          if (wxSizerItem* oi = top->GetItem(owner)) oi->SetFlag(oi->GetFlag() | wxEXPAND);
      }
      owner->Detach(g);
      gone.push_back(g);
      std::vector<wxButton*> buttons;
      for (const auto& row : Rows(g)) {
        auto* line = new wxBoxSizer(wxHORIZONTAL);
        bool label = false;
        for (const Cell& c : row) {
          if (c.s) {
            g->Detach(c.s);
            line->Add(c.s, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, label ? 8 : 0);
            continue;
          }
          wxWindow* w = c.w;
          g->Detach(w);
          if (auto* b = dynamic_cast<wxButton*>(w)) {
            buttons.push_back(b);
            continue;
          }
          if (!label && dynamic_cast<wxStaticText*>(w)) {
            line->Add(w, 1, wxALIGN_CENTER_VERTICAL);
            label = true;
            continue;
          }
          line->Add(w, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, label ? 8 : 0);
        }
        // "Radius [50] meters" stays one row while it fits.
        if (row.size() == 3 && label && row[1].w && row[2].w && dynamic_cast<wxStaticText*>(row[2].w)) {
          int need = 2 * 8;
          for (const Cell& c : row) need += c.w ? c.w->GetBestSize().x : 0;
          const QScreen* sc = QGuiApplication::primaryScreen();
          if (sc && need <= sc->availableGeometry().width() - 64)
            row[2].w->GetHandle()->setProperty("ocpnios_onerow", true);
        }
        if (line->IsEmpty())
          delete line;
        else
          card->Add(line, 0, wxEXPAND | wxALL, 4);
      }
      for (wxButton* b : buttons) card->Add(b, 0, wxEXPAND | wxALL, 4);
      continue;
    }
    // A switch after the grid: a row of the card.
    if (card && it->IsWindow() && dynamic_cast<wxCheckBox*>(it->GetWindow())) {
      wxWindow* w = it->GetWindow();
      owner->Detach(w);
      card->Add(w, 0, wxEXPAND | wxALL, 4);
      continue;
    }
    // A text below it (an explanation): in line with the card's text.
    if (card && it->IsWindow() && dynamic_cast<wxStaticText*>(it->GetWindow())) {
      it->SetFlag((it->GetFlag() & ~wxALL) | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM);
      it->SetBorder(16);
    }
  }
  for (wxSizer* g : gone) delete g;  // emptied and detached
  if (card) {
    // The card itself over the width with the margins of the other cards.
    if (wxSizerItem* ci = top->GetItem(card, true)) {
      ci->SetFlag(ci->GetFlag() | wxEXPAND | wxLEFT | wxRIGHT | wxTOP);
      ci->SetBorder(16);
    }
    p->Layout();
  }
  // The panel as wide as the dialog (it kept its desktop width, narrower than the
  // "Alarm Action" card below it).
  if (wxSizer* cs = p->GetContainingSizer()) {
    if (wxSizerItem* pi = cs->GetItem(p)) pi->SetFlag(pi->GetFlag() | wxEXPAND);
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(cs); fg && fg->GetCols() == 1 && !fg->IsColGrowable(0))
      fg->AddGrowableCol(0);
  }
}


// The "Alarm Action" group box straight on the dialog stood on iPad as a white rectangle
// without its heading and corners, although it had the sheet's group box style (logged:
// QStyleSheetStyle with the usual rules; the same rules set on the box itself changed
// nothing; with a transparent background the white went, so the box paints its
// background over its whole rectangle, margin included). Measured, not explained: see
// lessen.md. Here the box is transparent without a heading, and a layer behind it on the
// dialog paints the card and the heading, following the box.
class CardBackdrop : public QWidget {
 public:
  CardBackdrop(QWidget* parent, QGroupBox* box, const QString& title)
      : QWidget(parent), m_box(box), m_title(title) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    const bool dark = QCoreApplication::instance() &&
                      QCoreApplication::instance()->property("ocpnios_dark").toBool();
    const int top = std::max(30, ocpnios_TextPx(17) + 13);  // margin-top of the sheet style
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath card;
    card.addRoundedRect(QRectF(0, top, width(), height() - top), 24, 24);
    p.fillPath(card, dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white));
    p.setPen(dark ? QColor(0x8d, 0x8d, 0x93) : QColor(0x6d, 0x6d, 0x72));
    if (m_box) p.setFont(m_box->font());
    p.drawText(QRect(6, 4, width() - 12, top - 4), Qt::AlignLeft | Qt::AlignTop, m_title);
  }

 private:
  QPointer<QGroupBox> m_box;
  QString m_title;
};

class FollowBox : public QObject {
 public:
  FollowBox(QGroupBox* box, CardBackdrop* back) : QObject(box), m_box(box), m_back(back) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (!m_back) return false;
    switch (ev->type()) {
      case QEvent::Move:
      case QEvent::Resize:
      case QEvent::Show:
      case QEvent::Hide:
        m_back->setGeometry(m_box->geometry());
        m_back->setVisible(m_box->isVisible());
        m_back->stackUnder(m_box);
        m_back->update();
        break;
      default:
        break;
    }
    return false;
  }

 private:
  QGroupBox* m_box;
  QPointer<CardBackdrop> m_back;
};

void PaintActionCard(wxWindow* root) {
  QWidget* q = root->GetHandle();
  if (!q) return;
  for (QGroupBox* gb : q->findChildren<QGroupBox*>()) {
    if (gb->property("ocpnios_cardbackdrop").toBool() || gb->title().isEmpty()) continue;
    if (gb->parentWidget() != q) continue;  // straight on the dialog (Alarm Action)
    gb->setProperty("ocpnios_cardbackdrop", true);
    auto* back = new CardBackdrop(q, gb, gb->title());
    back->setGeometry(gb->geometry());
    back->stackUnder(gb);
    back->setVisible(gb->isVisible());
    gb->installEventFilter(new FollowBox(gb, back));
    gb->setStyleSheet(gb->styleSheet() +
                      "QGroupBox { background: transparent; }"
                      "QGroupBox::title { color: transparent; }");
    gb->update();
  }
}

}  // namespace

void ocpnios_PositionAnchorAlarm(wxWindow* root);  // position_field_ios.cpp

void ocpnios_WatchdogAlarmForm(wxWindow* root) {
  if (!root || !IsEditAlarm(root)) return;
  std::vector<wxPanel*> panels;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (auto* p = dynamic_cast<wxPanel*>(c); p && p->GetSizer() &&
                                               !dynamic_cast<wxStaticBoxSizer*>(p->GetSizer()))
        panels.push_back(p);
      walk(c);
    }
  };
  walk(root);
  for (wxPanel* p : panels) FormPanel(p);
  ocpnios_PositionAnchorAlarm(root);
  if (wxWindow* top = wxGetTopLevelParent(root)) PaintActionCard(top);
}

// Watchdog's alarm list: the on/off of each alarm as the app's switch on the right of
// the row, at day, dark, dusk and night as the other switches (connections_ios.cpp),
// instead of the desktop check box image in the first column. The plugin keeps the
// state (the row's image 0 or 1) and switches it itself: a tap on the switch reaches its
// handler as a click in the first column (now 1 pt wide); a tap elsewhere in the row no
// longer switches.
namespace {

constexpr int kSwitchW = 51, kSwitchH = 31, kSwitchMargin = 12;

QPixmap SwitchImage(bool on) {
  const int look = ocpnios_UiLook();
  const char* kind = look >= kUiDusk ? "_dark" : look == kUiDark ? "_darkmode" : "";
  const QString path = QCoreApplication::applicationDirPath() +
                       "/SharedSupport/uidata/ios/switch_" + (on ? "on" : "off") + kind + ".svg";
  static QHash<QString, QPixmap> cache;
  auto it = cache.find(path);
  if (it == cache.end())
    it = cache.insert(path, QIcon(path).pixmap(QSize(kSwitchW, kSwitchH), qApp->devicePixelRatio()));
  return *it;
}

// The first column: 1 pt wide, its image not drawn, the row as high as a switch needs.
class FirstColumn : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  void paint(QPainter*, const QStyleOptionViewItem&, const QModelIndex&) const override {}
  QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override {
    return QSize(1, kSwitchH + 13);
  }
};

// Over the list's viewport: a switch at the right of each row that has an alarm.
class Switches : public QWidget {
 public:
  Switches(QTreeView* tv, wxListCtrl* lc) : QWidget(tv->viewport()), m_tv(tv) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    // The plugin's "on" image (index 1 of its image list), to tell the rows apart.
    if (wxImageList* il = lc->GetImageList(wxIMAGE_LIST_SMALL); il && il->GetImageCount() > 1) {
      wxBitmap b = il->GetBitmap(1);
      if (b.IsOk() && b.GetHandle()) m_on = b.GetHandle()->toImage();
    }
    tv->viewport()->installEventFilter(this);
    setGeometry(tv->viewport()->rect());
    // Again with every change of the rows (the plugin updates them each second) and scroll.
    auto again = [this]() { update(); };
    if (QAbstractItemModel* m = tv->model()) {
      connect(m, &QAbstractItemModel::dataChanged, this, again);
      connect(m, &QAbstractItemModel::rowsInserted, this, again);
      connect(m, &QAbstractItemModel::rowsRemoved, this, again);
      connect(m, &QAbstractItemModel::modelReset, this, again);
      connect(m, &QAbstractItemModel::layoutChanged, this, again);
    }
    connect(tv->verticalScrollBar(), &QScrollBar::valueChanged, this, again);
    show();
  }
  QRect SwitchRect(const QRect& row) const {
    return QRect(width() - kSwitchMargin - kSwitchW, row.top() + (row.height() - kSwitchH) / 2,
                 kSwitchW, kSwitchH);
  }
  int RowAt(int y) const {
    const QModelIndex i = m_tv->indexAt(QPoint(1, y));
    return i.isValid() ? i.row() : -1;
  }

 protected:
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize) setGeometry(m_tv->viewport()->rect());
    return false;
  }
  void paintEvent(QPaintEvent*) override {
    QAbstractItemModel* m = m_tv->model();
    if (!m) return;
    QPainter p(this);
    for (int r = 0; r < m->rowCount(); r++) {
      if (m_tv->isRowHidden(r, QModelIndex())) continue;
      const QVariant d = m->index(r, 0).data(Qt::DecorationRole);
      if (!d.canConvert<QPixmap>()) continue;  // the hint row of an empty list
      const QPixmap pm = d.value<QPixmap>();
      if (pm.isNull()) continue;
      const QRect row = m_tv->visualRect(m->index(r, 0));
      if (!row.isValid() || row.bottom() < 0 || row.top() > height()) continue;
      p.drawPixmap(SwitchRect(row), SwitchImage(!m_on.isNull() && pm.toImage() == m_on));
    }
  }

 private:
  QTreeView* m_tv;
  QImage m_on;
};

}  // namespace

void ocpnios_WatchdogSwitches(wxListCtrl* lc) {
  auto* tv = lc ? qobject_cast<QTreeView*>(lc->GetHandle()) : nullptr;
  if (!tv || tv->property("ocpnios_wdswitch").toBool()) return;
  tv->setProperty("ocpnios_wdswitch", true);
  tv->setItemDelegateForColumn(0, new FirstColumn(tv));
  // The state column 1 pt wide and room for the switch at the right (list_rows_ios.cpp).
  tv->setProperty("ocpnios_iconw", 1);
  tv->setProperty("ocpnios_rightroom", kSwitchW + 2 * kSwitchMargin);
  tv->header()->resizeSection(0, 1);
  auto* sw = new Switches(tv, lc);
  // Bound after the plugin's handler, so called before it: a tap on a switch reaches the
  // plugin as a click at x 0 (in its first column); other taps keep their place, right of
  // that column, where the plugin does not switch.
  QPointer<Switches> guard(sw);
  lc->Bind(wxEVT_LEFT_DOWN, [guard](wxMouseEvent& ev) {
    ev.Skip();
    if (!guard) return;
    const int row = guard->RowAt(ev.GetY());
    if (row < 0) {
      ev.SetX(100000);
      return;
    }
    const QRect r = guard->SwitchRect(QRect(0, ev.GetY() - 1, 1, 2));
    ev.SetX(ev.GetX() >= r.left() - 8 ? 0 : 100000);
    guard->update();
    QTimer::singleShot(0, guard, [guard]() { if (guard) guard->update(); });
  });
}

#endif  // __OCPN__IOS__
