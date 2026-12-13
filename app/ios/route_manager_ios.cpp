// Route & Mark Manager as an iOS screen (review point 5). OpenCPN builds it as a desktop
// window: a list one row high on a phone, a grid of nine grey buttons under it and
// "Delete All" as the most visible button. Here, in the iOS layer, per tab:
//   - the list over the full height, without column headers: the name and under it in
//     grey the other columns (From <-> To, date, length, distance); the eye stays;
//   - a search field (the filter) with a "..." button next to it that opens the tab's
//     actions as an iOS menu (context_menu_ios.mm): what needs a selected row works on
//     the selected row, deleting is red and at the bottom;
//   - swipe a row to the left for Properties and Delete.
// Every action is OpenCPN's own button (hidden), pressed after selecting the row, so
// what happens and what OpenCPN asks stays the same.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <initializer_list>
#include <functional>
#include <map>
#include <vector>

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/scrolwin.h>
#include <wx/weakref.h>
#include <wx/bmpbuttn.h>
#include <wx/notebook.h>

#include <QApplication>
#include <QCoreApplication>
#include <QAbstractItemModel>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QLineEdit>
#include <QScrollBar>
#include <QScroller>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeView>
#include <QVariant>

#include "color_scheme.h"  // ocpnios_UiNight
#include "model/nav_object_database.h"
#include "model/route.h"
#include "model/route_point.h"
#include "model/track.h"

#include <wx/filename.h>

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

void ocpnios_ShareFile(const char* path);  // share_sheet.mm

wxBitmap ocpnios_PluginSymbol(const char* symbol, int pointSize);  // fit_width.cpp
int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)

void ocpnios_SwipeActionLook(QPushButton* b, const char* symbol, const char* colour);  // glass_nav.cpp
void ocpnios_RoundCorners(QWidget* w, int radius);  // glass_nav.cpp
void ocpnios_KeepColour(QWidget* w, const QColor& c);  // glass_nav.cpp

namespace {

bool Dark() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

// Text as the user sees it on a button: no accelerator, no trailing "...".
QString Bare(QString t) {
  t.remove('&');
  t = t.trimmed();
  while (t.endsWith('.') || t.endsWith(QChar(0x2026))) t.chop(1);
  return t.trimmed();
}

// Name and, in grey under it, the other visible columns of the row.
class RowDelegate : public QStyledItemDelegate {
public:
  RowDelegate(QObject* parent, int nameCol, std::vector<int> detail)
      : QStyledItemDelegate(parent), m_name(nameCol), m_detail(std::move(detail)) {}
  QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const override {
    return QSize(QStyledItemDelegate::sizeHint(o, i).width(), ocpnios_TextPx(56));
  }
  void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override {
    if (i.column() != m_name) {  // the eye (or icon): as Qt draws it, centred
      QStyleOptionViewItem c(o);
      c.state &= ~QStyle::State_Selected;  // no blue square behind the eye
      c.decorationAlignment = Qt::AlignCenter;
      c.displayAlignment = Qt::AlignCenter;
      // OpenCPN's eye is black: on a dark list it was all but invisible. A black
      // symbol is drawn in the text colour; a mark's coloured icon stays as it is.
      if (Dark()) {
        const QVariant v = i.data(Qt::DecorationRole);
        QImage img = v.typeId() == QMetaType::QIcon
                         ? qvariant_cast<QIcon>(v).pixmap(o.decorationSize).toImage()
                     : v.typeId() == QMetaType::QImage ? qvariant_cast<QImage>(v)
                                                       : qvariant_cast<QPixmap>(v).toImage();
        if (!img.isNull()) {
          img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
          bool black = true;
          for (int y = 0; y < img.height() && black; y++)
            for (int x = 0; x < img.width(); x++) {
              const QRgb px = img.pixel(x, y);
              if (qAlpha(px) > 40 && (qRed(px) > 90 || qGreen(px) > 90 || qBlue(px) > 90)) {
                black = false;
                break;
              }
            }
          if (black) {
            QPainter ip(&img);
            ip.setCompositionMode(QPainter::CompositionMode_SourceIn);
            ip.fillRect(img.rect(), ocpnios_UiNight() ? QColor(150, 60, 60) : QColor(0xc7, 0xc7, 0xcc));
            ip.end();
            p->fillRect(o.rect, QColor(0x1c, 0x1c, 0x1e));
            const QPixmap pm = QPixmap::fromImage(img);
            const QSize sz = pm.size() / pm.devicePixelRatio();
            p->drawPixmap(QRect(o.rect.center() - QPoint(sz.width() / 2, sz.height() / 2), sz), pm);
            return;
          }
        }
      }
      QStyledItemDelegate::paint(p, c, i);
      return;
    }
    p->save();
    const bool sel = o.state & QStyle::State_Selected;
    p->fillRect(o.rect, sel ? (Dark() ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea))
                            : (Dark() ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white)));
    const QRect r = o.rect.adjusted(8, 7, -10, -7);
    QFont f = o.font;
    f.setPixelSize(ocpnios_TextPx(17));
    p->setFont(f);
    p->setPen(Dark() ? QColor(Qt::white) : QColor(Qt::black));
    p->drawText(r, Qt::AlignLeft | Qt::AlignTop,
                QFontMetrics(f).elidedText(i.data().toString(), Qt::ElideRight, r.width()));
    QStringList parts;
    for (int c : m_detail) {
      const QString t = i.sibling(i.row(), c).data().toString().trimmed();
      if (!t.isEmpty()) parts << t;
    }
    f.setPixelSize(ocpnios_TextPx(13));
    p->setFont(f);
    p->setPen(QColor(0x8e, 0x8e, 0x93));
    p->drawText(r, Qt::AlignLeft | Qt::AlignBottom,
                QFontMetrics(f).elidedText(parts.join(QString::fromUtf8("  ·  ")),
                                           Qt::ElideRight, r.width()));
    p->restore();
  }

private:
  int m_name;
  std::vector<int> m_detail;
};

// Select only this row of the list, then press an OpenCPN button.
void PressFor(wxListCtrl* lc, int row, wxButton* b) {
  wxWeakRef<wxListCtrl> wl(lc);
  wxWeakRef<wxButton> wb(b);
  QTimer::singleShot(0, qApp, [wl, wb, row] {
    if (!wl || !wb) return;
    if (row >= 0)
      for (long k = 0; k < wl->GetItemCount(); k++)
        wl->SetItemState(k, k == row ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
    if (!wb->IsEnabled()) return;
    wxCommandEvent click(wxEVT_BUTTON, wb->GetId());
    click.SetEventObject(wb.get());
    wb->GetEventHandler()->ProcessEvent(click);
  });
}

class RowSwipe : public QObject {
public:
  RowSwipe(wxListCtrl* lc, QTreeView* tv, wxButton* props, wxButton* del)
      : QObject(tv->viewport()), m_lc(lc), m_tv(tv), m_props(props), m_del(del) {
    QWidget* vp = tv->viewport();
    vp->setProperty("ocpnios_hswipe", true);
    vp->installEventFilter(this);
    auto make = [vp](wxButton* b, const char* colour) {
      auto* q = new QPushButton(b ? Bare(Q(b->GetLabel())) : QString(), vp);
      q->setStyleSheet(QString("QPushButton { background: %1; color: white; border: none;"
                               " border-radius: 0px; font-weight: 600; padding: 0px 12px;"
                               " min-width: 0px; min-height: 0px; }").arg(colour));
      ocpnios_SwipeActionLook(q, QString(colour) == "#ff3b30" ? "trash" : "info", colour);
      q->hide();
      return q;
    };
    m_bProps = make(m_props, "#8e8e93");
    m_bDel = make(m_del, "#ff3b30");
    QObject::connect(m_bProps, &QPushButton::clicked, [this] { Press(m_props); });
    QObject::connect(m_bDel, &QPushButton::clicked, [this] { Press(m_del); });
  }

protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    const bool onList = obj == m_tv->viewport();
    QPointF global;
    bool down = false, move = false, up = false;
    switch (ev->type()) {
      case QEvent::MouseButtonPress:
        down = true;
        global = static_cast<QMouseEvent*>(ev)->globalPosition();
        break;
      case QEvent::MouseMove:
        move = true;
        global = static_cast<QMouseEvent*>(ev)->globalPosition();
        break;
      case QEvent::MouseButtonRelease:
        up = true;
        break;
      case QEvent::TouchBegin:
      case QEvent::TouchUpdate:
      case QEvent::TouchEnd: {
        const auto& pts = static_cast<QTouchEvent*>(ev)->points();
        if (pts.isEmpty()) return false;
        global = pts.first().globalPosition();
        down = ev->type() == QEvent::TouchBegin;
        move = ev->type() == QEvent::TouchUpdate;
        up = ev->type() == QEvent::TouchEnd;
        break;
      }
      default:
        return false;
    }
    if (down && onList && !m_tracking) {
      const QPoint local = m_tv->viewport()->mapFromGlobal(global.toPoint());
      if (m_row >= 0 && !m_bDel->geometry().contains(local) &&
          !m_bProps->geometry().contains(local)) {
        Close();
        return true;
      }
      m_press = global;
      m_tracking = true;
      // The sheet's kinetic scroller (window_fit.cpp) takes the moves of the finger:
      // follow them for the whole app until it is lifted.
      QCoreApplication::instance()->installEventFilter(this);
      return false;
    }
    if (move && m_tracking) {
      const QPointF d = global - m_press;
      if (d.x() < -30 && std::abs(d.x()) > 2 * std::abs(d.y())) {
        Stop();
        for (QWidget* p = m_tv->parentWidget(); p; p = p->parentWidget())
          if (QScroller::hasScroller(p)) QScroller::scroller(p)->stop();
        Open(m_tv->indexAt(m_tv->viewport()->mapFromGlobal(m_press.toPoint())).row());
        return true;
      }
      if (std::abs(d.y()) > 15) Stop();  // scrolling the list: not a swipe
      return false;
    }
    if (up && m_tracking) Stop();
    return false;
  }

private:
  void Stop() {
    m_tracking = false;
    QCoreApplication::instance()->removeEventFilter(this);
  }
  void Open(int row) {
    if (row < 0) return;
    m_row = row;
    const QRect r = m_tv->visualRect(m_tv->model()->index(row, 0));
    const int vw = m_tv->viewport()->width();
    const int wd = m_bDel->sizeHint().width() + 8, wp = m_bProps->sizeHint().width() + 8;
    m_bDel->setGeometry(vw - wd, r.top(), wd, r.height());
    m_bProps->setGeometry(vw - wd - wp, r.top(), wp, r.height());
    if (m_del) {
      m_bDel->show();
      m_bDel->raise();
    }
    if (m_props) {
      m_bProps->show();
      m_bProps->raise();
    }
  }
  void Close() {
    m_row = -1;
    m_bDel->hide();
    m_bProps->hide();
  }
  void Press(wxButton* b) {
    const int row = m_row;
    Close();
    if (b && row >= 0) PressFor(m_lc, row, b);
  }
  wxListCtrl* m_lc;
  QTreeView* m_tv;
  wxButton *m_props, *m_del;
  QPushButton *m_bProps, *m_bDel;
  QPointF m_press;
  bool m_tracking = false;
  int m_row = -1;
};

// Per notebook page: its list and the actions for the header's "..." menu.
struct TabInfo {
  wxWeakRef<wxListCtrl> lc;
  std::vector<wxWeakRef<wxButton>> actions;
};
std::map<wxWindow*, TabInfo>& Tabs() {
  static std::map<wxWindow*, TabInfo> tabs;
  return tabs;
}

// wx sets the column widths again on every resize (three columns side by side): keep
// the eye at 44 pt and give the name the rest.
class ColumnKeeper : public QObject {
public:
  ColumnKeeper(QTreeView* tv, int nameCol) : QObject(tv), m_tv(tv), m_name(nameCol) {
    tv->installEventFilter(this);
    tv->viewport()->installEventFilter(this);
    QObject::connect(tv->header(), &QHeaderView::sectionResized, this,
                     [this] { QTimer::singleShot(0, this, [this] { Apply(); }); });
    // Opened a second time, OpenCPN fills the list anew (columns and rows): the name
    // column then stood at the right edge, half out of view. Keep the columns after
    // every change of the model too.
    if (QAbstractItemModel* m = tv->model()) {
      auto later = [this] { QTimer::singleShot(0, this, [this] { Apply(); }); };
      QObject::connect(m, &QAbstractItemModel::modelReset, this, later);
      QObject::connect(m, &QAbstractItemModel::columnsInserted, this, later);
      QObject::connect(m, &QAbstractItemModel::rowsInserted, this, later);
      QObject::connect(m, &QAbstractItemModel::layoutChanged, this, later);
      QObject::connect(m, &QAbstractItemModel::headerDataChanged, this, later);
    }
    Apply();
  }

protected:
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize || ev->type() == QEvent::Show ||
        ev->type() == QEvent::LayoutRequest)
      Apply();
    if (ev->type() == QEvent::Show)
      QTimer::singleShot(300, this, [this] { Apply(); });
    return false;
  }

private:
  void Apply() {
    if (m_busy || !m_tv) return;
    m_busy = true;
    QHeaderView* h = m_tv->header();
    for (int c = 0; c < h->count(); c++)
      if (c != 0 && c != m_name && !m_tv->isColumnHidden(c)) m_tv->setColumnHidden(c, true);
    const int w = m_tv->viewport()->width();
    // A section in Stretch or ResizeToContents mode ignores resizeSection.
    h->setStretchLastSection(false);
    for (int c : {0, m_name})
      if (h->sectionResizeMode(c) != QHeaderView::Interactive)
        h->setSectionResizeMode(c, QHeaderView::Interactive);
    // Opened a second time the header had a minimum section size of the whole width
    // (385 pt): the eye column could not be 44 pt and the name stood at the right edge.
    if (h->minimumSectionSize() > 20) h->setMinimumSectionSize(20);
    if (h->sectionSize(0) != 44) h->resizeSection(0, 44);
    if (m_name != 0 && w > 60 && h->sectionSize(m_name) != w - 44) h->resizeSection(m_name, w - 44);
    // The eye first and the name next to it, also if the header moved a section.
    if (h->visualIndex(0) != 0) h->moveSection(h->visualIndex(0), 0);
    if (m_name != 0 && h->visualIndex(m_name) != 1) h->moveSection(h->visualIndex(m_name), 1);
    if (m_tv->horizontalScrollBar()->value()) m_tv->horizontalScrollBar()->setValue(0);
    m_busy = false;
  }
  QPointer<QTreeView> m_tv;
  int m_name;
  bool m_busy = false;
};

void Collect(wxWindow* w, std::vector<wxButton*>& buttons) {
  for (wxWindow* c : w->GetChildren()) {
    if (auto* b = dynamic_cast<wxButton*>(c)) buttons.push_back(b);
    Collect(c, buttons);
  }
}

wxListCtrl* FindList(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    if (auto* lc = dynamic_cast<wxListCtrl*>(c)) return lc;
    if (wxListCtrl* lc = FindList(c)) return lc;
  }
  return nullptr;
}

// One tab: its list, its buttons (in `panel`, OpenCPN's button column) and the dialog's
// own buttons under the notebook (Import, Export, Backup) for the menu.
void Tab(wxWindow* dlg, wxScrolledWindow* panel, const std::vector<wxButton*>& common) {
  if (!panel) return;
  wxWindow* page = panel->GetParent();
  wxListCtrl* lc = page ? FindList(page) : nullptr;
  auto* tv = lc ? qobject_cast<QTreeView*>(lc->GetHandle()) : nullptr;
  if (!tv || tv->property("ocpnios_rmlist").toBool()) return;
  tv->setProperty("ocpnios_rmlist", true);

  std::vector<wxButton*> buttons;
  Collect(panel, buttons);
  const QString del = Bare(Q(_("&Delete"))), props = Bare(Q(_("&Properties")));
  wxButton *bDel = nullptr, *bProps = nullptr;
  for (wxButton* b : buttons) {
    const QString l = Bare(Q(b->GetLabel()));
    if (l == del) bDel = b;
    if (l == props) bProps = b;
  }

  // The list: no headers, name column wide with the details under the name.
  int nameCol = 1;
  for (int c = 0; c < lc->GetColumnCount(); c++) {
    wxListItem col;
    col.SetMask(wxLIST_MASK_TEXT);
    if (!lc->GetColumn(c, col)) continue;
    const QString h = Q(col.GetText()).toLower();
    if (h.contains("naam") || h.contains("name") || h.contains(Q(_("Name")).toLower())) {
      nameCol = c;
      break;
    }
  }
  std::vector<int> detail;
  for (int c = 1; c < lc->GetColumnCount(); c++)
    if (c != nameCol) detail.push_back(c);
  tv->header()->hide();
  for (int c = 0; c < lc->GetColumnCount(); c++)
    if (c != 0 && c != nameCol) tv->setColumnHidden(c, true);
  tv->header()->setStretchLastSection(false);
  tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  // Rows are swiped sideways: the list itself never scrolls sideways.
  tv->setAutoScroll(false);
  QObject::connect(tv->horizontalScrollBar(), &QScrollBar::valueChanged, tv,
                   [tv](int v) { if (v) tv->horizontalScrollBar()->setValue(0); });
  tv->setItemDelegate(new RowDelegate(tv, nameCol, detail));
  tv->setRootIsDecorated(false);
  tv->setStyleSheet("QTreeView { border: none; }");
  ocpnios_RoundCorners(tv, 24);  // iOS 26 card corners (glass_nav.cpp)
  lc->SetMinSize(wxSize(-1, 120));
  if (wxSizer* cs = lc->GetContainingSizer())
    if (wxSizerItem* si = cs->GetItem(lc)) si->SetProportion(1);
  new RowSwipe(lc, tv, bProps, bDel);

  // The button column goes; the switches of the layer tab stay, one per row.
  for (wxButton* b : buttons) b->Hide();
  if (auto* fg = dynamic_cast<wxFlexGridSizer*>(panel->GetSizer())) {
    for (int i = fg->GetCols() - 1; i >= 0; i--)
      if (fg->IsColGrowable(i)) fg->RemoveGrowableCol(i);
    fg->SetCols(1);
    fg->AddGrowableCol(0);
  }
  bool switches = false;
  for (wxWindow* c : panel->GetChildren())
    if (dynamic_cast<wxCheckBox*>(c) && c->IsShown()) switches = true;
  if (!switches) panel->Hide();
  if (wxSizer* cs = panel->GetContainingSizer())
    if (wxSizerItem* si = cs->GetItem(panel)) si->SetProportion(0);

  // Filter: a search field over the width of the page.
  wxStaticText* filterLabel = nullptr;
  wxTextCtrl* filter = nullptr;
  for (wxWindow* c : page->GetChildren()) {
    if (auto* st = dynamic_cast<wxStaticText*>(c))
      if (Bare(Q(st->GetLabel())) == Bare(Q(_("Filter")))) filterLabel = st;
    if (auto* t = dynamic_cast<wxTextCtrl*>(c))
      if (!t->IsMultiLine() && !filter) filter = t;
  }
  if (filter) {
    if (filterLabel) {
      filterLabel->Hide();
      if (wxSizer* row = filterLabel->GetContainingSizer())
        if (wxSizerItem* si = row->GetItem(filterLabel)) si->SetBorder(0);
    }
    filter->SetMinSize(wxSize(100, -1));
    filter->SetMaxSize(wxSize(-1, -1));
    if (QWidget* q = filter->GetHandle()) {
      q->setMaximumWidth(QWIDGETSIZE_MAX);
      // As the search field in Settings (options_ios.cpp): a grey capsule (iOS 26).
      q->setStyleSheet("QLineEdit { border: none; border-radius: 18px; padding: 7px 10px;"
                       " background: rgba(118,118,128,0.12); }");
      // Qt's placeholder instead of wx' hint (that is text in the field, see options_ios.cpp).
      if (auto* le = qobject_cast<QLineEdit*>(q))
        le->setPlaceholderText(QString::fromUtf8(_("Search").utf8_str().data()));
      ocpnios_KeepColour(q, QColor(142, 142, 147));
    }
    if (wxSizer* row = filter->GetContainingSizer()) {
      if (wxSizerItem* si = row->GetItem(filter)) {
        si->SetProportion(1);
        si->SetFlag(si->GetFlag() | wxEXPAND);
      }
      // The row itself over the width of the page.
      for (wxSizerItem* it : page->GetSizer() ? page->GetSizer()->GetChildren() : wxSizerItemList())
        if (it->IsSizer() && it->GetSizer() == row) it->SetFlag(it->GetFlag() | wxEXPAND);
    }
  }
  TabInfo& info = Tabs()[page];
  info.lc = lc;
  info.actions.clear();
  for (wxButton* b : buttons) info.actions.emplace_back(b);
  for (wxButton* b : common) info.actions.emplace_back(b);
  new ColumnKeeper(tv, nameCol);
  // An empty list says so ("No tracks"), with the name of its tab.
  wxString tabName;
  for (wxWindow* w = page; w && !tabName; w = w->GetParent())
    if (auto* nb = dynamic_cast<wxNotebook*>(w->GetParent())) {
      const int i = nb->FindPage(w);
      if (i != wxNOT_FOUND) tabName = nb->GetPageText(i);
    }
  if (!tabName.empty()) {
    // "No routes": the empty list's own tab name in the sentence of the language.
    auto* hint = new QLabel(
        Q(wxString::Format(ocpnios_Tr("No %s", "Geen %s"), tabName.Lower())), tv->viewport());
    hint->setAlignment(Qt::AlignCenter);
    hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    hint->setStyleSheet(QString("QLabel { color: #8e8e93; background: transparent; font-size: %1px; }").arg(ocpnios_TextPx(17)));
    QPointer<QTreeView> v(tv);
    QPointer<QLabel> h(hint);
    // Hidden until the list is known to be empty: shown first and hidden by the timer,
    // it stood over an existing route for up to a second (B-08).
    hint->hide();
    auto update = [v, h] {
      if (!v || !h) return;
      h->setGeometry(v->viewport()->rect());
      h->setVisible(!v->model() || v->model()->rowCount() == 0);
    };
    if (QAbstractItemModel* m = tv->model()) {
      QObject::connect(m, &QAbstractItemModel::rowsInserted, hint, update);
      QObject::connect(m, &QAbstractItemModel::rowsRemoved, hint, update);
      QObject::connect(m, &QAbstractItemModel::modelReset, hint, update);
      QObject::connect(m, &QAbstractItemModel::layoutChanged, hint, update);
    }
    // At once when the list is shown or resized (a tab opened), not at the next tick.
    struct Follow : QObject {
      std::function<void()> f;
      bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::Resize || e->type() == QEvent::Show) f();
        return false;
      }
    };
    auto* follow = new Follow;
    follow->setParent(hint);
    follow->f = update;
    tv->installEventFilter(follow);
    tv->viewport()->installEventFilter(follow);
    // A model set later.
    auto* t = new QTimer(hint);
    QObject::connect(t, &QTimer::timeout, hint, update);
    t->start(1000);
    QTimer::singleShot(0, hint, update);
  }
  page->Layout();
}

// "Share": the selected row of the open tab, or every row it lists (the search field
// filters them), as a GPX file in the iOS share sheet (AirDrop, Mail, Save to Files).
// Tabs in the order of RouteManagerDialog: routes, tracks, marks; layers are not shared.
bool ShareGpx(wxListCtrl* lc, int tab) {
  if (!lc || tab < 0 || tab > 2) return false;
  std::vector<long> rows;
  const long sel = lc->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  if (sel >= 0) rows.push_back(sel);
  else
    for (long i = 0; i < lc->GetItemCount(); i++) rows.push_back(i);
  if (rows.empty()) return false;
  NavObjectCollection1 gpx;
  wxString name;
  for (long r : rows) {
    void* d = reinterpret_cast<void*>(lc->GetItemData(r));
    if (!d) continue;
    if (tab == 0) {
      auto* rt = static_cast<Route*>(d);
      gpx.AddGPXRoute(rt);
      if (rows.size() == 1) name = rt->GetName();
    } else if (tab == 1) {
      auto* tr = static_cast<Track*>(d);
      gpx.AddGPXTrack(tr);
      if (rows.size() == 1) name = tr->GetName(true);
    } else {
      auto* wp = static_cast<RoutePoint*>(d);
      gpx.AddGPXWaypoint(wp);
      if (rows.size() == 1) name = wp->GetName();
    }
  }
  if (name.IsEmpty()) name = tab == 0 ? "routes" : tab == 1 ? "tracks" : "marks";
  wxString safe;
  for (wxUniChar c : name) safe += (wxIsalnum(c) || c == '-' || c == '_' || c == ' ') ? c : wxUniChar('_');
  safe.Trim().Trim(false);
  if (safe.IsEmpty()) safe = "opencpn";
  const wxString dir = wxFileName::GetTempDir() + "/opencpn-share";
  if (!wxFileName::DirExists(dir)) wxFileName::Mkdir(dir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  const wxString path = dir + "/" + safe + ".gpx";
  if (!gpx.SaveFile(path)) return false;
  ocpnios_ShareFile(path.utf8_str());
  return true;
}

}  // namespace

// Called at the end of ocpnios_RmdFitButtons (plugins_ios.cpp).
void ocpnios_RmdIosLook(wxWindow* dlg, std::initializer_list<wxScrolledWindow*> panels) {
  // The dialog's own buttons under the notebook (Import GPX, Export visible, Backup):
  // into every tab's menu, the row itself goes.
  std::vector<wxButton*> common;
  for (wxWindow* c : dlg->GetChildren())
    if (auto* b = dynamic_cast<wxButton*>(c)) {
      const QString l = Bare(Q(b->GetLabel()));
      if (l.isEmpty() || b->GetId() == wxID_OK || b->GetId() == wxID_CANCEL) continue;
      if (b->IsShown()) common.push_back(b);
      b->Hide();
    }
  for (wxScrolledWindow* p : panels) Tab(dlg, p, common);
  // One "..." in the header, next to Done (window_fit.cpp moves a lone symbol button of
  // the window there): the actions of the tab that is open.
  // iOS 26: the symbol alone, in a glass circle (glass_nav.cpp).
  auto* more = new wxBitmapButton(dlg, wxID_ANY, ocpnios_PluginSymbol("ellipsis", 22));
  more->SetToolTip(_("More"));
  more->SetName("ocpnios_rm_more");  // own tests (test_screen_ios.cpp: routebeheer/menu)
  wxWeakRef<wxWindow> wd(dlg);
  more->Bind(wxEVT_BUTTON, [wd](wxCommandEvent&) {
    // Not inside the tap that UIKit is still delivering: the menu waits in exec(), and
    // Import waits for the document picker. There UIKit's count of nested events ended
    // too low and a later tap could stop the app (see polar_ios.cpp).
    QTimer::singleShot(0, qApp, [wd] {
      if (!wd) return;
      wxNotebook* nb = nullptr;
      for (wxWindow* c : wd->GetChildren())
        if ((nb = dynamic_cast<wxNotebook*>(c))) break;
      if (!nb) {
        std::function<wxNotebook*(wxWindow*)> find = [&](wxWindow* w) -> wxNotebook* {
          for (wxWindow* c : w->GetChildren()) {
            if (auto* n = dynamic_cast<wxNotebook*>(c)) return n;
            if (wxNotebook* n = find(c)) return n;
          }
          return nullptr;
        };
        nb = find(wd.get());
      }
      wxWindow* page = nb ? nb->GetCurrentPage() : nullptr;
      auto it = Tabs().find(page);
      if (it == Tabs().end()) return;
      TabInfo info = it->second;
      QMenu menu;
      for (const wxWeakRef<wxButton>& r : info.actions) {
        if (!r) continue;
        QAction* a = menu.addAction(Bare(Q(r->GetLabel())));
        a->setEnabled(r->IsEnabled());
        wxWeakRef<wxButton> rr = r;
        wxWeakRef<wxListCtrl> wl = info.lc;
        QObject::connect(a, &QAction::triggered, [rr, wl] {
          if (!rr || !wl) return;
          long sel = wl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
          PressFor(wl.get(), static_cast<int>(sel), rr.get());
        });
      }
      const int tab = nb ? nb->GetSelection() : -1;
      if (tab >= 0 && tab <= 2 && info.lc && info.lc->GetItemCount() > 0) {
        // "Delen" in Dutch through the menu table (context_menu_items.cpp).
        QAction* share = menu.addAction(QString::fromUtf8(ocpnios_Tr("Share", "Delen").utf8_str().data()));
        wxWeakRef<wxListCtrl> wl = info.lc;
        QObject::connect(share, &QAction::triggered, [wl, tab] {
          if (wl) ShareGpx(wl.get(), tab);
        });
      }
      QWidget* q = wd->GetHandle();
      menu.exec(q ? q->mapToGlobal(QPoint(q->width() - 120, 64)) : QPoint(0, 0));
    });
  });
  dlg->Layout();
}
