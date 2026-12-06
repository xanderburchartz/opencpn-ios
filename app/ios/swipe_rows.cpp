// Lists as in iOS: swipe a row to the left for a red Delete (and Edit where a list has
// one), instead of selecting a row and pressing a separate button below the list
// (Xander, ronde 8, point 7). In Settings a delete waits until Done: the row stays,
// struck through and grey, with "Undo" at its end, and "Revert changes" at the top of
// Settings brings back every row that waits (point 6). Done carries them out, just before
// OpenCPN applies the settings, through the list's own delete button, so OpenCPN removes
// the entry as it always does.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

#include <QAbstractItemView>
#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QWidget>

#include <wx/wx.h>

#include "color_scheme.h"  // ocpnios_ButtonText

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

namespace {

QString Tr(const char* en, const char* nl) {
  return QString::fromUtf8(ocpnios_Tr(en, nl).utf8_str().data());
}

bool Dark() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}

// ---- Deletes that wait for Done ------------------------------------------------------

struct Pending {
  QPointer<QObject> owner;  // the list
  int key;                  // its row
  std::function<void()> commit;
  std::function<void(bool)> mark;
};

std::vector<Pending>& Waiting() {
  static std::vector<Pending> v;
  return v;
}
std::vector<std::function<void()>>& Watchers() {
  static std::vector<std::function<void()>> v;
  return v;
}
void Changed() {
  for (auto& f : Watchers()) f();
}

}  // namespace

// A delete of row `key` of `owner` that waits for Done. `mark(true)` shows it as waiting,
// `mark(false)` as before; `commit` deletes for real.
void ocpnios_AddPending(QObject* owner, int key, std::function<void()> commit,
                        std::function<void(bool)> mark) {
  for (Pending& p : Waiting())
    if (p.owner == owner && p.key == key) {
      // Already waiting, but the row is new (the list was built again): mark that one.
      if (mark) {
        p.mark = mark;
        mark(true);
      }
      return;
    }
  Waiting().push_back({owner, key, std::move(commit), mark});
  if (mark) mark(true);
  Changed();
}

bool ocpnios_IsPending(QObject* owner, int key) {
  for (const Pending& p : Waiting())
    if (p.owner == owner && p.key == key) return true;
  return false;
}

void ocpnios_UndoPending(QObject* owner, int key) {
  auto& v = Waiting();
  for (auto it = v.begin(); it != v.end(); ++it)
    if (it->owner == owner && it->key == key) {
      auto mark = it->mark;
      v.erase(it);
      if (mark) mark(false);
      Changed();
      return;
    }
}

int ocpnios_PendingCount() {
  int n = 0;
  for (const Pending& p : Waiting())
    if (p.owner) n++;
  return n;
}

// Done: carry them out, per list from the last row up so the other rows keep their place.
void ocpnios_CommitPending() {
  std::vector<Pending> v;
  v.swap(Waiting());
  std::stable_sort(v.begin(), v.end(), [](const Pending& a, const Pending& b) {
    if (a.owner != b.owner) return a.owner.data() < b.owner.data();
    return a.key > b.key;
  });
  for (Pending& p : v) {
    if (p.owner && p.commit) p.commit();
    if (p.owner && p.mark) p.mark(false);  // the row is gone: no mark, no Undo
  }
  Changed();
}

// "Revert changes": every row back.
void ocpnios_RevertPending() {
  std::vector<Pending> v;
  v.swap(Waiting());
  for (Pending& p : v)
    if (p.owner && p.mark) p.mark(false);
  Changed();
}

void ocpnios_WatchPending(std::function<void()> f) { Watchers().push_back(std::move(f)); }

// ---- Swipe rows of an item view ------------------------------------------------------

void ocpnios_SwipeActionLook(QPushButton* b, const char* symbol, const char* colour);  // glass_nav.cpp

namespace {

QPushButton* RowButton(QWidget* parent, const QString& text, const char* bg, const char* fg) {
  auto* b = new QPushButton(text, parent);
  b->setStyleSheet(QString("QPushButton { background: %1; color: %2; border: none;"
                           " border-radius: 0px; font-weight: 600; padding: 0px 12px;"
                           " margin: 0px; min-width: 0px; min-height: 0px; }")
                       .arg(bg, fg));
  // iOS 26: a round button with a symbol (glass_nav.cpp).
  ocpnios_SwipeActionLook(b, QString(bg) == "#ff3b30" ? "trash" : "pencil", bg);
  b->hide();
  return b;
}

class SwipeRows : public QObject {
 public:
  SwipeRows(QAbstractItemView* view, std::function<void(int)> del,
            std::function<void(int)> edit, bool deferred)
      : QObject(view), m_view(view), m_del(std::move(del)), m_edit(std::move(edit)),
        m_deferred(deferred) {
    QWidget* vp = view->viewport();
    vp->setProperty("ocpnios_hswipe", true);  // sideways is for the rows (touch_ui.cpp)
    // No blue selection bar under the finger: a row is acted on by its buttons. (The
    // delete selects its row from code, which a selection mode does not stop.)
    view->setSelectionMode(QAbstractItemView::NoSelection);
    // Nor a blue frame when wx selects the row under a swipe (iOS 26: the row stays
    // as it is, the round buttons appear beside it).
    view->setStyleSheet(view->styleSheet() +
                        "QAbstractItemView::item:selected, QAbstractItemView::item:focus,"
                        " QAbstractItemView::item:hover"
                        " { background: transparent; border: none; outline: none; }"
                        "QAbstractItemView { outline: none; }");
    view->setFocusPolicy(Qt::NoFocus);  // no focus frame around the current row
    view->clearSelection();
    if (view->selectionModel()) view->selectionModel()->clearCurrentIndex();
    vp->installEventFilter(this);
    m_delete = RowButton(vp, Tr("Delete", "Verwijderen"), "#ff3b30", "white");
    QObject::connect(m_delete, &QPushButton::clicked, this, [this] {
      const int row = m_open;
      Close();
      if (row < 0) return;
      if (m_deferred) {
        QPointer<SwipeRows> self(this);
        auto del = m_del;
        ocpnios_AddPending(
            m_view, row, [del, row] { del(row); },
            [self, row](bool on) {
              if (self) self->MarkRow(row, on);
            });
      } else {
        // The delete may rebuild the list (and this filter): from the app, after this.
        // The buttons are hidden first and painted away before the plugin's own question.
        auto del = m_del;
        m_view->viewport()->repaint();
        QPointer<SwipeRows> self(this);
        QTimer::singleShot(0, qApp, [del, row, self] {
          del(row);
          if (self) self->Close();
        });
      }
    });
    if (m_edit) {
      m_editBtn = RowButton(vp, Tr("Edit", "Wijzig"), "#8e8e93", "white");
      QObject::connect(m_editBtn, &QPushButton::clicked, this, [this] {
        const int row = m_open;
        Close();
        auto edit = m_edit;
        if (row >= 0) QTimer::singleShot(0, qApp, [edit, row] { edit(row); });
      });
    }
  }

  void MarkRow(int row, bool on) {
    if (on) {
      m_marked[row] = true;
      QPushButton* undo = m_undo[row];
      if (!undo) {
        undo = new QPushButton(Tr("Undo", "Ongedaan maken"), m_view->viewport());
        undo->setProperty("ocpnios_nav", true);  // text in the label colour, no frame
        undo->setStyleSheet(QString("QPushButton { border: none; background: transparent;"
                                    " color: %1; padding: 0px 12px; }")
                                .arg(ocpnios_ButtonText()));
        QObject::connect(undo, &QPushButton::clicked, this,
                         [this, row] { ocpnios_UndoPending(m_view, row); });
        m_undo[row] = undo;
      }
      Place();
      undo->show();
      undo->raise();
    } else {
      m_marked.erase(row);
      if (QPushButton* undo = m_undo[row]) undo->hide();
    }
    // Waiting rows grey and struck through: a transparent layer over the list that
    // repaints with it.
    PaintMarks();
  }

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::Resize:
      case QEvent::LayoutRequest:
        Place();
        if (m_overlay) m_overlay->setGeometry(m_view->viewport()->rect());
        return false;
      case QEvent::MouseButtonPress: {
        auto* me = static_cast<QMouseEvent*>(ev);
        m_press = me->position();
        m_swiped = false;
        m_tracking = true;
        if (m_open >= 0 && !OnButton(m_press.toPoint())) {
          Close();
          m_tracking = false;
          return true;  // this tap only closes the buttons
        }
        return false;
      }
      case QEvent::MouseMove: {
        if (!m_tracking || m_swiped) return false;
        const QPointF d = static_cast<QMouseEvent*>(ev)->position() - m_press;
        if (std::abs(d.x()) > 30 && std::abs(d.x()) > 2 * std::abs(d.y())) {
          m_swiped = true;
          const int row = RowAt(m_press);
          if (d.x() < 0 && row >= 0 && !ocpnios_IsPending(m_view, row)) Open(row);
          return true;
        }
        return false;
      }
      case QEvent::MouseButtonRelease:
        m_tracking = false;
        return m_swiped;
      default:
        return false;
    }
  }

 private:
  QAbstractItemView* m_view;
  std::function<void(int)> m_del, m_edit;
  bool m_deferred;
  QPushButton* m_delete = nullptr;
  QPushButton* m_editBtn = nullptr;
  std::map<int, bool> m_marked;
  std::map<int, QPointer<QPushButton>> m_undo;
  QPointer<QWidget> m_overlay;
  QPointF m_press;
  bool m_tracking = false, m_swiped = false;
  int m_open = -1;

  QRect RowRect(int row) const {
    QAbstractItemModel* m = m_view->model();
    if (!m || row < 0 || row >= m->rowCount()) return QRect();
    QRect r = m_view->visualRect(m->index(row, 0));
    r.setLeft(0);
    r.setRight(m_view->viewport()->width() - 1);
    return r;
  }
  int RowAt(const QPointF& p) const {
    const QModelIndex i = m_view->indexAt(p.toPoint());
    return i.isValid() ? i.row() : -1;
  }
  bool OnButton(const QPoint& p) const {
    return (m_delete->isVisible() && m_delete->geometry().contains(p)) ||
           (m_editBtn && m_editBtn->isVisible() && m_editBtn->geometry().contains(p));
  }
  void Open(int row) {
    m_open = row;
    const QRect r = RowRect(row);
    if (!r.isValid()) return;
    int right = r.right() + 1;
    const int dw = m_delete->sizeHint().width();
    m_delete->setGeometry(right - dw, r.top(), dw, r.height());
    m_delete->show();
    m_delete->raise();
    right -= dw;
    if (m_editBtn) {
      const int ew = m_editBtn->sizeHint().width();
      m_editBtn->setGeometry(right - ew, r.top(), ew, r.height());
      m_editBtn->show();
      m_editBtn->raise();
    }
  }
public:
  void Close() {
    m_open = -1;
    m_delete->hide();
    if (m_editBtn) m_editBtn->hide();
    m_view->viewport()->update();
  }
 private:
  void Place() {
    for (auto& [row, b] : m_undo) {
      if (!b) continue;
      const QRect r = RowRect(row);
      if (!r.isValid()) continue;
      const int w = b->sizeHint().width();
      b->setGeometry(r.right() + 1 - w, r.top(), w, r.height());
    }
  }
  void PaintMarks() {
    QWidget* vp = m_view->viewport();
    if (!m_overlay) {
      struct Layer : QWidget {
        SwipeRows* owner;
        Layer(QWidget* p, SwipeRows* o) : QWidget(p), owner(o) {
          setAttribute(Qt::WA_TransparentForMouseEvents);
          setAttribute(Qt::WA_NoSystemBackground);
        }
        void paintEvent(QPaintEvent*) override { owner->PaintOn(this); }
      };
      m_overlay = new Layer(vp, this);
    }
    m_overlay->setGeometry(vp->rect());
    m_overlay->show();
    m_overlay->raise();
    for (auto& [row, b] : m_undo)
      if (b && m_marked.count(row)) b->raise();
    m_overlay->update();
  }

 public:
  void PaintOn(QWidget* w) {
    QPainter p(w);
    const QColor wash = Dark() ? QColor(0x1c, 0x1c, 0x1e, 150) : QColor(255, 255, 255, 150);
    const QColor line = Dark() ? QColor(0xeb, 0xeb, 0xf5, 150) : QColor(60, 60, 67, 150);
    for (const auto& [row, on] : m_marked) {
      const QRect r = RowRect(row);
      if (!r.isValid()) continue;
      const int undoW = m_undo.count(row) && m_undo.at(row) ? m_undo.at(row)->width() : 0;
      const QRect text(r.left(), r.top(), r.width() - undoW, r.height());
      p.fillRect(text, wash);
      QPen pen(line);
      pen.setWidthF(1.2);
      p.setPen(pen);
      const int y = text.center().y();
      p.drawLine(QPoint(text.left() + 12, y), QPoint(text.right() - 8, y));
    }
  }
};

}  // namespace

// Swipe to delete on an item view (a wxListCtrl or wxListBox handle). `del(row)` deletes
// row `row`; `edit` (optional) gives an Edit button beside it. `deferred`: Settings, the
// delete waits for Done and can be undone.
void ocpnios_SwipeRows(QAbstractItemView* view, std::function<void(int)> del,
                       std::function<void(int)> edit, bool deferred) {
  if (!view || view->property("ocpnios_swiperows").toBool()) return;
  view->setProperty("ocpnios_swiperows", true);
  new SwipeRows(view, std::move(del), std::move(edit), deferred);
}
