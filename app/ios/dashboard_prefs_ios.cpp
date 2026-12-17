// Dashboard and Tactics preferences in iOS form (Xander, 28 Nov 2026). The plugins'
// dialog is a desktop window: tabs ("Dashboard | Appearance"), a list of dashboards
// with only an icon and + / - buttons below it, the chosen dashboard's fields beside
// it, its instruments with Add, Edit, Delete, Up and Down buttons, and Help. Here it is
// a navigation in the sheet, as in iOS Settings:
// - first screen: the dashboards as list rows with their names and a chevron, swipe
//   to delete, "+ Add" below them, and a row per other tab ("Appearance >");
// - a dashboard: its card (shown, name, orientation) and its instruments: tap one to
//   edit it, swipe to delete, "+ Add" below; "Edit" in the header shows red minus
//   circles on the left and grips on the right to drag an instrument to its place,
//   "Done" ends that;
// - a back button in the header returns to the first screen.
// Every action is the dialog's own button (Add, Edit, Delete, Up, Down, + and -), so
// the plugin keeps and saves its settings as on the desktop. Only in this dialog; the
// plugins themselves are not changed.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <map>

#include <QAbstractItemModel>
#include <QIcon>
#include <QPixmap>
#include <QImage>
#include <QScreen>
#include <QStyle>
#include <QApplication>
#include <QBoxLayout>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScroller>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QElapsedTimer>
#include <QItemSelectionModel>
#include <QTreeView>

#include <wx/aui/floatpane.h>
#include <wx/aui/framemanager.h>
#include <wx/bmpbuttn.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/radiobut.h>
#include <wx/tokenzr.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/intl.h>
#include <wx/clrpicker.h>
#include <wx/fontpicker.h>
#include <wx/pickerbase.h>
#include <wx/imaglist.h>
#include <wx/listctrl.h>
#include <wx/log.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/statline.h>
#include <wx/stattext.h>
#include <wx/scrolwin.h>
#include <wx/textctrl.h>
#include <wx/weakref.h>

#include <algorithm>
#include <functional>
#include <string>
#include <typeinfo>
#include <vector>

#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_ButtonText, ocpnios_Destructive
#include "field_sheet_ios.h"

int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)
QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm
QPushButton* ocpnios_MakeHeaderButton(QWidget* parent, const QString& text, bool bold);  // window_fit.cpp
void ocpnios_SwipeRows(QAbstractItemView* view, std::function<void(int)> del,
                       std::function<void(int)> edit, bool deferred);  // swipe_rows.cpp
void ocpnios_ActionRows(wxWindow* root, const std::function<int(wxButton*)>& kind);  // fit_width.cpp
void ocpnios_FitToWidth(wxWindow* root);  // fit_width.cpp
void ocpnios_UpdateSheetScroll(QWidget* w);  // window_fit.cpp
void ocpnios_MarkFormValueQt(QWidget* q);    // fit_width.cpp

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_DoneText();  // ios_tr.cpp
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp
void ocpnios_SheetToHalfPanel(QWidget* w);  // window_fit.cpp
void ocpnios_RoundWindow(QWidget* w, double radius);  // action_sheet.mm
void ocpnios_SnapScreen(QWidget* except);    // action_sheet.mm
void ocpnios_CoverScreen();                  // action_sheet.mm
void ocpnios_UncoverScreen();                // action_sheet.mm
void ocpnios_ManageWindow(QWidget* w);       // window_fit.cpp
bool ocpnios_HoldsInstruments(wxWindow* w);  // window_fit.cpp
void ocpnios_RelayoutOverlays();             // frame_ios.cpp
void ocpnios_CancelPanelDrag();              // window_fit.cpp
QPoint ocpnios_TacticsPressAt();             // pinch_zoom.cpp
void ocpnios_FlushConfig();                  // frame_ios.cpp

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

// iOS terms the OpenCPN catalogues do not have, or only in their desktop form:
// through the app's own catalogue (ios_tr.cpp).
std::string IosTerm(const char* en, const char* nl) {
  return std::string(ocpnios_Tr(en, nl).utf8_str().data());
}

bool Dark() { return ocpnios_UiLook() != kUiLight; }

// The dialog's own button, also when it is disabled or hidden.
void Send(wxButton* b) {
  if (!b) return;
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
}

// Select one row, as a tap on the desktop does: the plugin acts on the selected row.
void Select(wxListCtrl* l, int row) {
  if (!l || row < 0 || row >= l->GetItemCount()) return;
  // wxQt's SetItemState selects only in a list that is shown; behind the quick
  // screen the plugin's list is hidden, its Up and Down found no selected row.
  auto* v = qobject_cast<QTreeView*>(l->GetHandle());
  if (v && v->model() && v->selectionModel() && !v->isVisible()) {
    v->selectionModel()->select(v->model()->index(row, 0),
                                QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    return;
  }
  for (int i = 0; i < l->GetItemCount(); i++)
    if (i != row && (l->GetItemState(i, wxLIST_STATE_SELECTED) & wxLIST_STATE_SELECTED))
      l->SetItemState(i, 0, wxLIST_STATE_SELECTED);
  l->SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
}

int Selected(wxListCtrl* l) {
  return l ? (int)l->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) : -1;
}

// "Edit" as iOS says it ("Wijzig" in Dutch; the catalogue's "Bewerken" is the desktop's).
QString EditText() {
  const wxString t = _("Edit");
  return QString::fromUtf8(IosTerm(t.utf8_str().data(), "Wijzig").c_str());
}

// The image list index of a row's picture. wxQt's wxListCtrl::GetItem does not return
// the image, so the plugin's Up and Down (GetItem, DeleteItem, InsertItem) left the
// moved instrument without its picture; found again here by comparing pictures.
int ImageIndexOf(wxListCtrl* l, int row) {
  QTreeView* v = l ? qobject_cast<QTreeView*>(l->GetHandle()) : nullptr;
  wxImageList* il = l ? l->GetImageList(wxIMAGE_LIST_SMALL) : nullptr;
  if (!v || !v->model() || !il) return -1;
  const QVariant d = v->model()->index(row, 0).data(Qt::DecorationRole);
  if (!d.canConvert<QPixmap>()) return -1;
  const QImage want = qvariant_cast<QPixmap>(d).toImage();
  for (int k = 0; k < il->GetImageCount(); k++) {
    const wxBitmap b = il->GetBitmap(k);
    if (b.IsOk() && b.GetHandle() && b.GetHandle()->toImage() == want) return k;
  }
  return -1;
}

int RowHeight() { return std::max(44, ocpnios_TextPx(17) + 27); }

QTreeView* ViewOf(wxListCtrl* l) {
  return l ? qobject_cast<QTreeView*>(l->GetHandle()) : nullptr;
}

// ---- List rows ------------------------------------------------------------------------

constexpr int kGripW = 56;   // tap area of the grip on the right
constexpr int kMinusW = 48;  // tap area of the red minus circle on the left

class Rows;

class RowDelegate : public QStyledItemDelegate {
 public:
  RowDelegate(QObject* parent, Rows* rows) : QStyledItemDelegate(parent), m_rows(rows) {}
  QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const override;
  void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override;

 private:
  Rows* m_rows;
};

// A wxListCtrl (one column) as iOS list rows. Taps, the red minus circle and the grip
// are handled here; swipe to delete by ocpnios_SwipeRows.
class Rows : public QObject {
 public:
  struct Actions {
    std::function<void(int)> tap;
    std::function<void(int)> del;
    std::function<void(int, int)> move;  // from, to
  };
  // ownScroll: a long list that scrolls itself (the instruments to add); otherwise
  // the list is as high as its rows.
  Rows(QTreeView* view, bool chevron, bool icons, Actions a, bool ownScroll = false)
      : QObject(view), m_view(view), m_chevron(chevron), m_icons(icons), m_a(std::move(a)) {
    view->setItemDelegate(new RowDelegate(view, this));
    view->setProperty("ocpnios_rmlist", true);  // list_rows_ios.cpp leaves it alone
    view->header()->hide();
    view->setRootIsDecorated(false);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setFocusPolicy(Qt::NoFocus);
    view->setSelectionMode(QAbstractItemView::NoSelection);
    view->setFrameShape(QFrame::NoFrame);
    // A list in a card of ours is transparent on it; a list that is its own card (the
    // instruments to add) keeps its rounded card and the rows leave it unpainted.
    m_fill = !ownScroll;
    if (m_fill) view->setStyleSheet("QTreeView { background: transparent; border: none; }");
    view->setAttribute(Qt::WA_InputMethodEnabled, false);
    // The list is as high as its rows; the sheet scrolls. Its own kinetic scrolling
    // held back the press on the grip ("ocpnios_kinetic": touch_ui.cpp leaves it).
    if (!ownScroll) {
      QScroller::ungrabGesture(view->viewport());
      view->viewport()->setProperty("ocpnios_kinetic", true);
    }
    if (m_a.del) ocpnios_SwipeRows(view, m_a.del, nullptr, false);
    // After the swipe filter: this one sees the events first, and takes them all in
    // edit mode (no swipe there).
    view->viewport()->installEventFilter(this);
    FitColumn();
  }

  void SetEdit(bool on) {
    m_edit = on;
    m_confirm = -1;
    m_dragging = false;
    m_view->viewport()->update();
  }
  bool Edit() const { return m_edit; }
  QTreeView* View() const { return m_view; }
  bool Chevron() const { return m_chevron && !m_edit; }
  bool Icons() const { return m_icons; }
  bool SeparatorLast() const { return m_sepLast; }
  bool Fill() const { return m_fill; }
  void SetSeparatorLast(bool on) { m_sepLast = on; }
  int Confirm() const { return m_confirm; }
  bool Dragging() const { return m_dragging; }
  int DragSource() const { return m_src; }
  int DropLineY() const {
    const int n = m_view->model() ? m_view->model()->rowCount() : 0;
    const int t = TargetRow();
    int below = -1, k = 0;
    for (int r = 0; r < n; r++) {
      if (r == m_src) continue;
      if (k == t) {
        below = r;
        break;
      }
      k++;
    }
    if (below >= 0) return RowRect(below).top();
    for (int r = n - 1; r >= 0; r--)
      if (r != m_src) return RowRect(r).bottom() + 1;
    return 0;
  }
  QRect DeleteButtonRect(const QRect& row) const {
    const int w = 60;
    return QRect(row.right() + 1 - w, row.top(), w, row.height());
  }

  void FitColumn() {
    if (QHeaderView* h = m_view->header()) {
      h->setStretchLastSection(false);
      if (h->minimumSectionSize() > 20) h->setMinimumSectionSize(20);
      h->setSectionResizeMode(0, QHeaderView::Fixed);
      h->resizeSection(0, std::max(60, m_view->viewport()->width()));
    }
  }

 protected:
  bool eventFilter(QObject*, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::Resize:
        FitColumn();
        return false;
      case QEvent::MouseButtonDblClick:
        return true;  // the plugin's own double click (edit) is the tap here
      case QEvent::MouseButtonPress: {
        const QPointF pos = static_cast<QMouseEvent*>(ev)->position();
        m_press = pos;
        m_pressed = true;
        m_moved = false;
        // A swipe's Delete button is open: this press closes it (swipe_rows.cpp).
        m_swipeOpen = false;
        for (QPushButton* b : m_view->viewport()->findChildren<QPushButton*>())
          if (b->isVisible()) m_swipeOpen = true;
        if (!m_edit) return false;
        const int row = RowAt(pos);
        if (m_confirm >= 0) {
          const QRect del = DeleteButtonRect(RowRect(m_confirm));
          const int r = m_confirm;
          m_confirm = -1;
          m_view->viewport()->update();
          if (del.contains(pos.toPoint()) && m_a.del) {
            auto f = m_a.del;
            QTimer::singleShot(0, this, [f, r] { f(r); });
          }
          m_pressed = false;
          return true;
        }
        if (row < 0) return true;
        if (pos.x() < kMinusW && m_a.del) {
          m_confirm = row;
          m_view->viewport()->update();
          m_pressed = false;
          return true;
        }
        if (pos.x() > m_view->viewport()->width() - kGripW && m_a.move &&
            m_view->model()->rowCount() > 1) {
          m_dragging = true;
          m_src = row;
          m_y = (int)pos.y();
          m_view->viewport()->update();
        }
        return true;
      }
      case QEvent::MouseMove: {
        const QPointF pos = static_cast<QMouseEvent*>(ev)->position();
        if (m_dragging) {
          m_y = (int)pos.y();
          m_view->viewport()->update();
          return true;
        }
        if (m_pressed && (pos - m_press).manhattanLength() > 12) m_moved = true;
        return m_edit;
      }
      case QEvent::MouseButtonRelease: {
        const QPointF pos = static_cast<QMouseEvent*>(ev)->position();
        if (m_dragging) {
          m_dragging = false;
          m_y = (int)pos.y();
          const int from = m_src, to = TargetRow();
          m_view->viewport()->update();
          if (to != from && m_a.move) {
            auto f = m_a.move;
            QTimer::singleShot(0, this, [f, from, to] { f(from, to); });
          }
          m_pressed = false;
          return true;
        }
        const bool tap = m_pressed && !m_moved && !m_swipeOpen && !m_edit;
        m_pressed = false;
        if (m_edit) return true;
        if (tap) {
          const int row = RowAt(pos);
          if (row >= 0 && m_a.tap) {
            auto f = m_a.tap;
            QTimer::singleShot(0, this, [f, row] { f(row); });
            return true;
          }
        }
        return false;
      }
      default:
        return false;
    }
  }

 public:
  QRect RowRect(int row) const {
    QAbstractItemModel* m = m_view->model();
    if (!m || row < 0 || row >= m->rowCount()) return QRect();
    QRect r = m_view->visualRect(m->index(row, 0));
    r.setLeft(0);
    r.setRight(m_view->viewport()->width() - 1);
    return r;
  }

 private:
  int RowAt(const QPointF& p) const {
    const QModelIndex i = m_view->indexAt(QPoint(10, (int)p.y()));
    return i.isValid() ? i.row() : -1;
  }
  int TargetRow() const {
    const int n = m_view->model() ? m_view->model()->rowCount() : 0;
    int t = 0;
    for (int r = 0; r < n; r++) {
      if (r == m_src) continue;
      if (RowRect(r).center().y() < m_y) t++;
    }
    return t;
  }

  QTreeView* m_view;
  bool m_chevron, m_icons;
  bool m_sepLast = false;
  bool m_fill = true;
  Actions m_a;
  bool m_edit = false;
  int m_confirm = -1;
  bool m_dragging = false;
  int m_src = -1, m_y = 0;
  QPointF m_press;
  bool m_pressed = false, m_moved = false, m_swipeOpen = false;
};

// The row text, 17 pt as an iOS list row.
QFont RowFont(const QFont& base) {
  QFont f = base;
  f.setPixelSize(ocpnios_TextPx(17));
  f.setWeight(QFont::Normal);
  return f;
}

// Room for the text in a row of the given width: what the minus circle, the icon and
// the grip or chevron leave (as paint below).
int RowTextRoom(const Rows* rows, int width) {
  int left = 16;
  if (rows->Edit()) left += 22 + 12;
  if (rows->Icons()) left += 28 + 12;
  int right = width - 1 - 16;
  if (rows->Edit())
    right = width - 1 - 16 - 18 - 12;
  else if (rows->Chevron())
    right = width - 1 - 16 - 12 - 8;
  return std::max(10, right - left);
}

// A name too long for one line on more lines, as iOS does in a list (Xander 8 Dec 2026:
// a long dashboard name readable in full). Broken at a space where possible; only what
// does not fit on four lines (very large text) ends in "...".
QStringList RowLines(const QString& text, const QFontMetrics& fm, int room) {
  QStringList lines;
  QString rest = text.trimmed();
  while (fm.horizontalAdvance(rest) > room && lines.size() < 3) {
    int cut = -1;
    for (int k = rest.size(); k > 0; k--) {
      if (rest[k - 1] != ' ' && k < rest.size() && rest[k] != ' ') continue;
      if (fm.horizontalAdvance(rest.left(k).trimmed()) <= room) {
        cut = k;
        break;
      }
    }
    if (cut <= 0) {  // one long word: break where it fills the line
      cut = 1;
      while (cut < rest.size() && fm.horizontalAdvance(rest.left(cut + 1)) <= room) cut++;
    }
    lines << rest.left(cut).trimmed();
    rest = rest.mid(cut).trimmed();
  }
  lines << fm.elidedText(rest, Qt::ElideRight, room);
  return lines;
}

QSize RowDelegate::sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const {
  const int w = m_rows->View()->viewport()->width();
  const QFontMetrics fm(RowFont(o.font));
  const int n = w > 0 ? RowLines(i.data().toString(), fm, RowTextRoom(m_rows, w)).size() : 1;
  return QSize(100, RowHeight() + (n - 1) * fm.lineSpacing());
}

void RowDelegate::paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const {
  p->save();
  p->setRenderHint(QPainter::Antialiasing, true);
  const bool dark = Dark();
  const QColor card = dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white);
  QRect r = o.rect;
  r.setLeft(0);
  if (o.widget) r.setRight(o.widget->width() - 1);  // the viewport, not the column
  if (m_rows->Fill()) p->fillRect(r, card);
  if (m_rows->Dragging() && i.row() == m_rows->DragSource())
    p->fillRect(r, dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 20));
  int x = 16;
  const int cy = r.center().y();
  if (m_rows->Edit()) {
    // The red minus circle (iOS edit mode).
    QColor red = QColor(QString(ocpnios_Destructive()));
    if (ocpnios_UiNight()) red = red.darker(160);  // as the trash circle
    p->setPen(Qt::NoPen);
    p->setBrush(red);
    p->drawEllipse(QPointF(x + 11, cy), 11, 11);
    p->setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(QPointF(x + 6, cy), QPointF(x + 16, cy));
    x += 22 + 12;
  }
  if (m_rows->Icons()) {
    const QVariant v = i.data(Qt::DecorationRole);
    QIcon icon = v.typeId() == QMetaType::QIcon     ? qvariant_cast<QIcon>(v)
                 : v.typeId() == QMetaType::QPixmap ? QIcon(qvariant_cast<QPixmap>(v))
                 : v.typeId() == QMetaType::QImage
                     ? QIcon(QPixmap::fromImage(qvariant_cast<QImage>(v)))
                     : QIcon();
    const int is = std::min(28, r.height() - 12);
    if (!icon.isNull()) icon.paint(p, QRect(x, cy - is / 2, is, is));
    x += is + 12;
  }
  int right = r.right() - 16;
  const QColor grey = dark ? QColor(0x63, 0x63, 0x66) : QColor(0xc7, 0xc7, 0xcc);
  if (m_rows->Edit()) {
    // The grip: three lines.
    const int gx = r.right() - 16 - 18;
    p->setPen(QPen(grey, 2, Qt::SolidLine, Qt::RoundCap));
    for (int k = -1; k <= 1; k++) p->drawLine(gx, cy + 6 * k, gx + 18, cy + 6 * k);
    right = gx - 12;
  } else if (m_rows->Chevron()) {
    QFont cf = o.font;
    cf.setPixelSize(ocpnios_TextPx(22));
    p->setFont(cf);
    p->setPen(grey);
    const QRect cr(r.right() - 16 - 12, r.top(), 12, r.height());
    p->drawText(cr, Qt::AlignCenter, QString::fromUtf8("›"));
    right = cr.left() - 8;
  }
  const QFont f = RowFont(o.font);
  p->setFont(f);
  const QColor fg = ocpnios_UiNight() ? QColor(200, 200, 204)
                    : dark            ? QColor(Qt::white)
                                      : QColor(Qt::black);
  p->setPen(fg);
  const QRect tr(x, r.top(), std::max(10, right - x), r.height());
  p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
              RowLines(i.data().toString(), QFontMetrics(f), tr.width()).join('\n'));
  // Separator under the row, from the text to the edge (not under the last row).
  if (i.model() && (i.row() < i.model()->rowCount() - 1 || m_rows->SeparatorLast())) {
    p->setPen(QPen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8), 0.5));
    p->drawLine(QPointF(x, r.bottom() + 0.5), QPointF(r.right(), r.bottom() + 0.5));
  }
  if (m_rows->Confirm() == i.row()) {
    // As the swipe action (glass_nav.cpp): a red circle with a trash can.
    const QRect del = m_rows->DeleteButtonRect(r);
    p->fillRect(del, card);
    const int d = std::min(ocpnios_TextPx(38), r.height() - 8);
    const QRectF c(del.center().x() - d / 2.0, del.center().y() - d / 2.0, d, d);
    QColor fill = QColor(QString(ocpnios_Destructive()));
    if (ocpnios_UiNight()) fill = fill.darker(160);
    p->setPen(Qt::NoPen);
    p->setBrush(fill);
    p->drawEllipse(c);
    QImage img = ocpnios_SymbolImage("trash", ocpnios_TextPx(17));
    if (!img.isNull()) {
      QImage tinted(img.size(), QImage::Format_ARGB32_Premultiplied);
      tinted.setDevicePixelRatio(img.devicePixelRatio());
      tinted.fill(Qt::transparent);
      QPainter tp(&tinted);
      tp.drawImage(0, 0, img);
      tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
      tp.fillRect(tinted.rect(), QColor(ocpnios_UiNight() ? "#f0d0d0" : "#ffffff"));
      tp.end();
      const QSizeF sz = QSizeF(tinted.size()) / tinted.devicePixelRatio();
      p->drawImage(QRectF(c.center().x() - sz.width() / 2, c.center().y() - sz.height() / 2,
                          sz.width(), sz.height()),
                   tinted);
    }
  }
  p->restore();
  // The blue drop line while dragging, over the rows.
  if (m_rows->Dragging() && i.model() && i.row() == i.model()->rowCount() - 1) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setPen(QPen(QColor(QString(ocpnios_Accent())), 3, Qt::SolidLine, Qt::RoundCap));
    const int y = m_rows->DropLineY();
    p->drawLine(16, y, r.right() - 16, y);
    p->restore();
  }
}

// A card without heading for rows (as in watchdog_ios.cpp): the sheet's group box style
// makes it white with rounded corners.
wxStaticBoxSizer* PlainCard(wxWindow* parent) {
  auto* card = new wxStaticBoxSizer(wxVERTICAL, parent, wxEmptyString);
  card->GetStaticBox()->Lower();
  wxFont tiny = card->GetStaticBox()->GetFont();
  tiny.SetPointSize(1);
  card->GetStaticBox()->SetFont(tiny);
  if (QWidget* bq = card->GetStaticBox()->GetHandle())
    bq->setStyleSheet(bq->styleSheet() + "QGroupBox { margin-top: 0px; padding-top: 0px; }");
  return card;
}

// One button as an iOS action row (as ocpnios_ActionRows in fit_width.cpp, which styles
// every button of a window; here the font pickers' buttons must stay as they are).
void ActionRow(wxButton* b) {
  QWidget* q = b ? b->GetHandle() : nullptr;
  if (!q) return;
  const bool dark = Dark();
  q->setProperty("ocpnios_actionrow", true);
  q->setProperty("ocpnios_actionkind", 0);
  q->setStyleSheet(QString("QPushButton { background: transparent; color: %1; border: none;"
                           " text-align: left; padding: 10px 0px; font-weight: normal; }"
                           "QPushButton:pressed { color: %2; }")
                       .arg(ocpnios_ButtonText(), dark ? "#8d8d93" : "#6d6d72"));
  b->SetMinSize(wxSize(-1, 44));
  b->InvalidateBestSize();
}

// The "label | choice" rows made here. FitToWidth widens a choice to its longest option
// ("Honor OpenCPN settings" in Tactics) and then stacks a row that no longer fits; after
// each of its passes the rows are put back: label left, the choice as wide as needed.
// The row of a label, found from the label each time (a stored sizer pointer would
// dangle if a later fitting pass replaced the row): only while it holds the value too.
wxBoxSizer* RowOf(wxWindow* label, wxWindow* value) {
  auto* row = dynamic_cast<wxBoxSizer*>(label->GetContainingSizer());
  return row && row->GetItem(value) ? row : nullptr;
}

struct ChoiceRow {
  wxWeakRef<wxWindow> label;
  wxWeakRef<wxChoice> choice;
};
std::vector<ChoiceRow>& ChoiceRows() {
  static std::vector<ChoiceRow> v;
  return v;
}
// Every "label | value" row made here: a long label ("Layline damping factor
// [0.025-0.99]") wraps to the room left of its value, as in iOS forms; on one line it
// pushed the value out of the card.
// `text` with line breaks between words so that no line is wider than `room`.
wxString WrapText(wxWindow* w, const wxString& text, int room) {
  wxString out, line;
  wxStringTokenizer tk(text, " ");
  while (tk.HasMoreTokens()) {
    const wxString word = tk.GetNextToken();
    const wxString next = line.empty() ? word : line + " " + word;
    if (!line.empty() && w->GetTextExtent(next).x > room) {
      out << line << "\n";
      line = word;
    } else {
      line = next;
    }
  }
  out << line;
  return out;
}

struct FormRow {
  wxWeakRef<wxStaticText> label;
  wxWeakRef<wxWindow> value;
  wxString text;  // the label unwrapped
};
std::vector<FormRow>& FormRows() {
  static std::vector<FormRow> v;
  return v;
}
void WrapFormRows(int width) {
  auto& v = FormRows();
  v.erase(std::remove_if(v.begin(), v.end(),
                         [](const FormRow& r) { return !r.label || !r.value; }),
          v.end());
  for (FormRow& r : v) {
    // The card's margins (16 + 16 on each side) and the gap before the value.
    // FitToWidth narrowed a field while the page was still too wide (Dutch, largest text:
    // "10,0" in 41 pt showed "10,"): its own width back, the label makes room for it.
    if (r.value->GetMinSize().x > 0 && r.value->GetMinSize().x < r.value->GetBestSize().x)
      r.value->SetMinSize(wxSize(-1, r.value->GetMinSize().y));
    const int valueW = std::max(r.value->GetMinSize().x, r.value->GetBestSize().x);
    // The page in the book is narrower than the scroll area (Tactics' Performance
    // Parameters: 376 against 398 pt): measured from the page, large text no longer
    // pushed the fields past the card's edge (OCI-218).
    // The page may already have grown to the scroll area's width when a label did not fit
    // (Dutch, largest text: "Min. layline-sectorhoek [°]"); the page's own margins (22, as
    // in FitNarrowPage) cap it, so the label wraps and the page narrows again.
    int w = width;
    for (wxWindow* p = r.label->GetParent(); p; p = p->GetParent())
      if (p->GetParent() && dynamic_cast<wxBookCtrlBase*>(p->GetParent())) {
        if (p->GetSize().x > 100) w = std::min(w, p->GetSize().x - 4);
        w = std::min(w, width - 22);
        break;
      }
    const int room = w - 64 - valueW - 8;
    if (r.label->GetLabel() != r.text) r.label->SetLabel(r.text);
    // wxStaticText::Wrap left the text on one line here (wxQt): the line breaks by hand.
    if (room >= 60) {
      const wxString wrapped = WrapText(r.label.get(), r.text, room);
      if (wrapped != r.label->GetLabel()) r.label->SetLabel(wrapped);
    }
    r.label->SetMinSize(wxDefaultSize);
    r.label->InvalidateBestSize();
    // FitToWidth puts a row that did not fit one below the other (label above value):
    // with the label wrapped it fits, side by side again.
    wxBoxSizer* row = RowOf(r.label.get(), r.value.get());
    if (!row) continue;
    row->SetOrientation(wxHORIZONTAL);
    if (wxSizerItem* li = row->GetItem(r.label.get())) {
      li->SetProportion(1);
      li->SetFlag(wxALIGN_CENTER_VERTICAL);
      li->SetBorder(0);
    }
    if (wxSizerItem* vi = row->GetItem(r.value.get())) {
      vi->SetProportion(0);
      vi->SetFlag(wxALIGN_CENTER_VERTICAL | wxLEFT);
      vi->SetBorder(8);
    }
    r.value->Show();
  }
}

std::vector<wxWeakRef<wxWindow>>& Pickers() {
  static std::vector<wxWeakRef<wxWindow>> v;
  return v;
}
void PickerLook(wxWindow* w);
void FixPickers() {
  auto& v = Pickers();
  v.erase(std::remove_if(v.begin(), v.end(), [](const wxWeakRef<wxWindow>& w) { return !w; }), v.end());
  for (auto& w : v) PickerLook(w.get());
}

int ChoiceWidth(wxChoice* ch) {
  const int sel = ch->GetSelection() >= 0 ? ch->GetTextExtent(ch->GetStringSelection()).x : 0;
  return std::max(120, sel + 60);
}
void FixChoiceRows() {
  auto& v = ChoiceRows();
  v.erase(std::remove_if(v.begin(), v.end(),
                         [](const ChoiceRow& r) { return !r.label || !r.choice; }),
          v.end());
  for (ChoiceRow& r : v) {
    wxBoxSizer* row = RowOf(r.label.get(), r.choice.get());
    if (!row) continue;
    row->SetOrientation(wxHORIZONTAL);
    if (wxSizerItem* li = row->GetItem(r.label.get())) {
      li->SetProportion(1);
      li->SetFlag(wxALIGN_CENTER_VERTICAL);
      li->SetBorder(0);
    }
    if (wxSizerItem* ci = row->GetItem(r.choice.get())) {
      ci->SetProportion(0);
      ci->SetFlag(wxALIGN_CENTER_VERTICAL | wxLEFT);
      ci->SetBorder(8);
    }
    if (QWidget* cq = r.choice->GetHandle(); cq && !cq->property("ocpnios_formvalue").toBool()) {
      ocpnios_MarkFormValueQt(cq);
      cq->style()->unpolish(cq);
      cq->style()->polish(cq);
    }
    r.choice->SetMinSize(wxSize(ChoiceWidth(r.choice.get()), -1));
    r.label->SetMinSize(wxDefaultSize);
    r.label->InvalidateBestSize();
  }
}

// A "Reset: [Set default dashboard fonts]" row in a grid of "label | value": its long
// button made the value column wider than the screen, and the whole grid was stacked
// (each label above its value). The button goes below the grid as an action row (its
// own label says what it does), so the other rows stay "label | value".
void ButtonsOutOfGrids(wxWindow* page) {
  if (!page->GetSizer()) return;
  std::vector<std::pair<wxSizer*, wxFlexGridSizer*>> grids;  // owner, grid
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      // Two columns, or one when FitToWidth had already stacked it (it restores the
      // columns itself on its next pass).
      if (auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
          g && (g->GetCols() == 2 || g->GetCols() == 1) && g->GetItemCount() % 2 == 0)
        grids.push_back({sz, g});
      walk(it->GetSizer());
    }
  };
  walk(page->GetSizer());
  std::vector<wxButton*> movedAll;
  for (auto& [owner, g] : grids) {
    std::vector<wxSizerItem*> items(g->GetChildren().begin(), g->GetChildren().end());
    std::vector<std::pair<wxStaticText*, wxButton*>> pairs;
    for (size_t i = 0; i + 1 < items.size(); i += 2) {
      auto* lab = items[i]->IsWindow() ? dynamic_cast<wxStaticText*>(items[i]->GetWindow()) : nullptr;
      auto* b = items[i + 1]->IsWindow() ? dynamic_cast<wxButton*>(items[i + 1]->GetWindow()) : nullptr;
      // Not a font or colour picker: on wxQt those are buttons too (wxGenericFontButton).
      if (dynamic_cast<wxFontPickerWidgetBase*>(b) || dynamic_cast<wxColourPickerWidgetBase*>(b))
        continue;
      if (lab && b && !dynamic_cast<wxBitmapButton*>(b) && !b->GetLabel().empty()) pairs.push_back({lab, b});
    }
    if (!pairs.empty())
      if (auto* bs = dynamic_cast<wxBoxSizer*>(owner); bs && bs->GetOrientation() == wxHORIZONTAL) {
        bs->SetOrientation(wxVERTICAL);
        if (wxSizerItem* gi = bs->GetItem(g)) gi->SetProportion(0);
      }
    for (auto& [lab, b] : pairs) {
      g->Detach(lab);
      lab->Hide();
      g->Detach(b);
      owner->Add(b, 0, wxEXPAND | wxALL, 4);
      movedAll.push_back(b);
    }
  }
  for (wxButton* b : movedAll) ActionRow(b);
}

// A font or colour picker. Dashboard and Tactics use their own OCPNFontButton (a
// wxButton without wx class info: "#define wxFontPickerCtrl OCPNFontButton"), found by
// its C++ type name.
// The plugins' dialogs by their C++ class (the titles are translated, and in some
// languages do not contain "Dashboard"): DashboardPreferencesDialog,
// TacticsPreferencesDialog, and the Dashboard's EditDialog.
bool ClassIs(wxWindow* w, const char* name) {
  return w && std::string(typeid(*w).name()).find(name) != std::string::npos;
}
bool PrefsDialog(wxWindow* w) {
  return ClassIs(w, "DashboardPreferencesDialog") || ClassIs(w, "TacticsPreferencesDialog");
}

bool IsPicker(wxWindow* w) {
  if (!w) return false;
  if (dynamic_cast<wxFontPickerWidgetBase*>(w) || dynamic_cast<wxColourPickerWidgetBase*>(w) ||
      dynamic_cast<wxPickerBase*>(w))
    return true;
  return std::string(typeid(*w).name()).find("FontButton") != std::string::npos;
}

// A font or colour picker as the value of a form row: no grey desktop button, the
// value on the right (the font picker keeps showing its font).
void PickerLook(wxWindow* w) {
  // A colour picker is a control around its button: the button has the grey face.
  if (auto* pb = dynamic_cast<wxPickerBase*>(w); pb && pb->GetPickerCtrl()) {
    if (QWidget* bq = pb->GetHandle()) {
      bq->setAutoFillBackground(false);
      bq->setStyleSheet("background: transparent;");
    }
    w = pb->GetPickerCtrl();
  }
  QWidget* q = w->GetHandle();
  if (!q) return;
  q->setProperty("ocpnios_plainbtn", true);  // ocpnios_ActionRows leaves it alone
  q->setAutoFillBackground(false);  // wx filled the generic font button's background
  if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(q)) ww->SetBackgroundColour(wxNullColour);
  q->setStyleSheet(QString("QPushButton { background: transparent; border: none; color: %1;"
                           " text-align: right; padding: 4px 0px; }")
                       .arg(Dark() ? "#8d8d93" : "#6d6d72"));
}

// A grid of "label | font or colour picker" (Appearance > Fonts, an instrument's Edit)
// as form rows: label on the left, the picker on the right; a button with its own text
// ("Set default") as an action row below. FitToWidth made such a grid into list rows
// with the labels hidden (its handling of "label | button" grids), or stacked each
// label above its picker.
// allGrids: every grid of "label | value" pairs (a preferences page), not only grids
// with pickers. FitToWidth stacked such grids on Tactics' pages (label above value).
bool PairGrid(wxFlexGridSizer* g) {
  if (!g || g->GetCols() != 2 || g->GetItemCount() < 2) return false;
  std::vector<wxSizerItem*> items(g->GetChildren().begin(), g->GetChildren().end());
  int pairs = 0;
  for (size_t i = 0; i + 1 < items.size(); i += 2) {
    if (items[i]->IsSpacer() && items[i + 1]->IsSpacer()) continue;
    wxWindow* a = items[i]->IsWindow() ? items[i]->GetWindow() : nullptr;
    wxWindow* v = items[i + 1]->IsWindow() ? items[i + 1]->GetWindow() : nullptr;
    // A pair of switches or buttons (Tactics: "Prepend Clockticks | Prepend UTC
    // Timestamp", "Load | Show Polar on Chart"): each becomes a row of its own.
    auto single = [](wxWindow* w) {
      return !w || dynamic_cast<wxCheckBox*>(w) || dynamic_cast<wxRadioButton*>(w) ||
             (dynamic_cast<wxButton*>(w) && !IsPicker(w));
    };
    if (single(a) && single(v)) {
      if (a || v) pairs++;
      continue;
    }
    auto* l = dynamic_cast<wxStaticText*>(a);
    if (!l || !v || dynamic_cast<wxStaticText*>(v)) return false;
    pairs++;
  }
  return pairs > 0;
}

void PickerRows(wxWindow* root, bool allGrids = false) {
  if (!root->GetSizer()) return;
  std::vector<std::pair<wxSizer*, wxFlexGridSizer*>> grids;
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
      bool pickers = false;
      if (g && (g->GetCols() == 2 || g->GetCols() == 1))
        for (wxSizerItem* c : g->GetChildren())
          if (c->IsWindow() && IsPicker(c->GetWindow())) pickers = true;
      if (pickers || (allGrids && PairGrid(g))) grids.push_back({sz, g});
      else walk(it->GetSizer());
    }
  };
  walk(root->GetSizer());
  for (auto& [owner, g] : grids) {
    std::vector<wxSizerItem*> items(g->GetChildren().begin(), g->GetChildren().end());
    std::vector<wxWindow*> gone;
    // Windows only: the grid's spacers and lines are padding.
    std::vector<wxWindow*> wins;
    for (wxSizerItem* it : items) {
      if (!it->IsWindow()) continue;
      wxWindow* w = it->GetWindow();
      if (dynamic_cast<wxStaticLine*>(w)) gone.push_back(w);
      else if (auto* t = dynamic_cast<wxStaticText*>(w); t && t->GetLabel().empty()) gone.push_back(w);
      else wins.push_back(w);
    }
    // In order: a form row "label | value", a switch row, or an action row.
    struct Entry {
      wxWindow* label = nullptr;
      wxWindow* value = nullptr;
      wxButton* action = nullptr;
    };
    std::vector<Entry> entries;
    for (size_t i = 0; i < wins.size(); i++) {
      wxWindow* w = wins[i];
      auto* lab = dynamic_cast<wxStaticText*>(w);
      wxWindow* next = i + 1 < wins.size() ? wins[i + 1] : nullptr;
      auto* b = next ? dynamic_cast<wxButton*>(next) : nullptr;
      // "label | picker" or "label | field/choice/spin".
      if (lab && next && !dynamic_cast<wxStaticText*>(next) &&
          (IsPicker(next) || !dynamic_cast<wxButton*>(next))) {
        entries.push_back({lab, next, nullptr});
        i++;
      } else if (lab && b && !IsPicker(b)) {  // "Reset: [Set default fonts]"
        gone.push_back(lab);
        entries.push_back({nullptr, nullptr, b});
        i++;
      } else if (auto* lone = dynamic_cast<wxButton*>(w); lone && !IsPicker(lone)) {
        entries.push_back({nullptr, nullptr, lone});
      } else if (dynamic_cast<wxCheckBox*>(w) || dynamic_cast<wxRadioButton*>(w)) {
        entries.push_back({nullptr, w, nullptr});  // a row of its own (switch row)
      } else {
        entries.push_back({nullptr, w, nullptr});
      }
    }
    while (g->GetItemCount() > 0) g->Detach(0);
    for (wxWindow* w : gone) w->Hide();
    auto* rows = new wxBoxSizer(wxVERTICAL);
    for (const Entry& e : entries) {
      if (e.action) {
        ActionRow(e.action);
        rows->Add(e.action, 0, wxEXPAND);
        continue;
      }
      wxWindow* l = e.label;
      wxWindow* v = e.value;
      if (!l && (dynamic_cast<wxCheckBox*>(v) || dynamic_cast<wxRadioButton*>(v))) {
        rows->Add(v, 0, wxEXPAND | wxTOP | wxBOTTOM, 6);
        continue;
      }
      auto* row = new wxBoxSizer(wxHORIZONTAL);
      if (l) {
        wxString t = l->GetLabel();
        t.Trim();
        while (t.EndsWith(":")) t.RemoveLast();
        t.Trim();
        if (t != l->GetLabel()) l->SetLabel(t);
        // Its desktop width (or one FitToWidth gave it) cut the text off in the row.
        l->SetMinSize(wxDefaultSize);
        l->InvalidateBestSize();
        if (auto* st = dynamic_cast<wxStaticText*>(l)) FormRows().push_back({st, v, st->GetLabel()});
        row->Add(l, 1, wxALIGN_CENTER_VERTICAL);
      } else {
        row->AddStretchSpacer(1);
      }
      if (IsPicker(v)) {
        PickerLook(v);
        Pickers().push_back(v);
      }
      // A choice is as wide as its longest option ("Honor OpenCPN settings"), and the
      // row did not fit: the value shows the chosen option, the menu shows them all.
      if (auto* ch = dynamic_cast<wxChoice*>(v); ch && l) {
        ch->SetMinSize(wxSize(ChoiceWidth(ch), -1));
        ChoiceRows().push_back({l, ch});
      }
      row->Add(v, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
      rows->Add(row, 0, wxEXPAND | wxTOP | wxBOTTOM, 6);
    }
    owner->Replace(g, rows);  // deletes the emptied grid
    if (wxSizerItem* ri = owner->GetItem(rows)) {
      ri->SetFlag(ri->GetFlag() | wxEXPAND);
      ri->SetProportion(0);
    }
    if (auto* bs = dynamic_cast<wxBoxSizer*>(owner); bs && bs->GetOrientation() == wxHORIZONTAL)
      bs->SetOrientation(wxVERTICAL);
  }
}

// A grid of three columns "switch | unit | field" (Appearance > Other selections: the
// sum log): each switch a row of its own (FitToWidth makes it an iOS switch row, text
// left, switch right), the rest of its grid row a "unit | field" row below it.
void ThreeColumnRows(wxWindow* page) {
  if (!page->GetSizer()) return;
  std::vector<std::pair<wxSizer*, wxFlexGridSizer*>> grids;
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
      bool box = false;
      if (g && g->GetCols() == 3)
        for (wxSizerItem* c : g->GetChildren())
          if (c->IsWindow() && dynamic_cast<wxCheckBox*>(c->GetWindow())) box = true;
      if (box) grids.push_back({sz, g});
      else walk(it->GetSizer());
    }
  };
  walk(page->GetSizer());
  for (auto& [owner, g] : grids) {
    std::vector<wxSizerItem*> items(g->GetChildren().begin(), g->GetChildren().end());
    std::vector<std::vector<wxWindow*>> rowsOf;
    for (size_t i = 0; i < items.size(); i++) {
      if (i % 3 == 0) rowsOf.emplace_back();
      if (items[i]->IsWindow()) rowsOf.back().push_back(items[i]->GetWindow());
    }
    while (g->GetItemCount() > 0) g->Detach(0);
    auto* rows = new wxBoxSizer(wxVERTICAL);
    for (auto& r : rowsOf) {
      wxBoxSizer* line = nullptr;
      for (wxWindow* w : r) {
        if (dynamic_cast<wxCheckBox*>(w)) {
          rows->Add(w, 0, wxEXPAND | wxALL, 4);
          continue;
        }
        if (!line) line = new wxBoxSizer(wxHORIZONTAL);
        line->Add(w, line->IsEmpty() && dynamic_cast<wxStaticText*>(w) ? 1 : 0,
                  wxALIGN_CENTER_VERTICAL | wxLEFT, line->IsEmpty() ? 0 : 8);
      }
      if (line) rows->Add(line, 0, wxEXPAND | wxALL, 4);
    }
    owner->Replace(g, rows);  // deletes the emptied grid
    if (wxSizerItem* ri = owner->GetItem(rows)) {
      ri->SetFlag(ri->GetFlag() | wxEXPAND);
      ri->SetProportion(1);
    }
  }
}

// A grid of switches in two columns (Tactics' "Export NMEA Performance Data": "CoG on
// other Tack | Diff. angle to Target-VMG/-CMG + corresp.gain") made its page as wide as
// both together, 894 pt on an iPhone: one switch per row, as iOS switch rows.
void SwitchGridsOneColumn(wxWindow* page) {
  if (!page->GetSizer()) return;
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren())
      if (it->IsSizer()) walk(it->GetSizer());
    auto* g = dynamic_cast<wxFlexGridSizer*>(sz);
    if (!g || g->GetCols() < 2) return;
    bool switches = false;
    for (wxSizerItem* it : g->GetChildren()) {
      if (it->IsSpacer()) continue;
      wxWindow* w = it->IsWindow() ? it->GetWindow() : nullptr;
      if (auto* t = dynamic_cast<wxStaticText*>(w); t && t->GetLabel().Strip(wxString::both).empty()) continue;
      if (!dynamic_cast<wxCheckBox*>(w) && !dynamic_cast<wxRadioButton*>(w)) return;
      if (dynamic_cast<wxCheckBox*>(w)) switches = true;
    }
    if (!switches) return;
    // The empty text that filled a cell beside a single switch: no empty row.
    for (wxSizerItem* it : g->GetChildren())
      if (auto* t = it->IsWindow() ? dynamic_cast<wxStaticText*>(it->GetWindow()) : nullptr;
          t && t->GetLabel().Strip(wxString::both).empty()) {
        t->Hide();
        it->Show(false);
      }
    for (int c = g->GetCols() - 1; c >= 0; c--)
      if (g->IsColGrowable(c)) g->RemoveGrowableCol(c);
    g->SetCols(1);
    g->AddGrowableCol(0);
  };
  walk(page->GetSizer());
  // A switch's text on more lines when it is longer than the row ("Diff. angle to
  // Target-VMG/-CMG + corresp.gain"): it made the card wider than the screen.
  // Radio buttons too, also inside a box ("Fixed (checkbox on) or Max. value of leeway
  // angle", Tactics' Performance Parameters, OCI-218: the fields went off the sheet).
  // Measured from the page itself when it has its width; inside a card (a static box)
  // its frame and margins come off as well.
  const int pageW = page->GetSize().x > 100 ? page->GetSize().x + 22
                                            : page->GetParent()->GetClientSize().x;
  const int room = std::max(160, pageW - 64 - 70);
  auto inBox = [page](wxWindow* c) {
    for (wxSizer* z = c->GetContainingSizer(); z;) {
      if (dynamic_cast<wxStaticBoxSizer*>(z)) return true;
      // up one sizer: find the sizer that holds z
      wxSizer* up = nullptr;
      std::function<bool(wxSizer*)> find = [&](wxSizer* s) {
        for (wxSizerItem* it : s->GetChildren())
          if (it->IsSizer()) {
            if (it->GetSizer() == z) { up = s; return true; }
            if (find(it->GetSizer())) return true;
          }
        return false;
      };
      if (!page->GetSizer() || !find(page->GetSizer())) return false;
      z = up;
    }
    return false;
  };
  std::function<void(wxWindow*)> wrap = [&](wxWindow* parent) {
    for (wxWindow* c : parent->GetChildren()) {
      if (c->IsTopLevel()) continue;
      if (dynamic_cast<wxCheckBox*>(c) || dynamic_cast<wxRadioButton*>(c)) {
        if (c->GetLabel().Contains("\n")) continue;
        const wxString text = c->GetLabel();
        // The original text, for FitNarrowPage when the row turns out wider.
        if (QWidget* q = c->GetHandle(); q && !q->property("ocpnios_wrap_text").isValid())
          q->setProperty("ocpnios_wrap_text", QString::fromUtf8(text.utf8_str().data()));
        const wxString out = WrapText(c, text, inBox(c) ? std::max(140, room - 54) : room);
        if (out != text) {
          c->SetLabel(out);
          c->InvalidateBestSize();
        }
        continue;
      }
      wrap(c);
    }
  };
  wrap(page);
}

// A page with the largest text sizes on a phone (Tactics' Performance Parameters, OCI-218:
// 414 pt wide against 376): every card is as wide as the widest. `pageW` is the page's width.
// - An action button ("Load") had a minimum as wide as the sheet once was: as wide as its card.
// - A table with a header row and a label column (Heel: "TWS/TWA | 45° | 90° | 135°", a row
//   per wind speed) that does not fit: the header above, each row's label above its fields.
void FitNarrowPage(wxWindow* page, int pageW) {
  if (!page || !page->GetSizer() || pageW < 200) return;
  const int room = pageW - 32 - 14;  // the card's margins on the page, the items' in the card
  std::function<void(wxWindow*)> buttons = [&](wxWindow* parent) {
    for (wxWindow* c : parent->GetChildren()) {
      if (c->IsTopLevel()) continue;
      QWidget* q = c->GetHandle();
      if (dynamic_cast<wxButton*>(c) && q && q->property("ocpnios_actionrow").toBool() &&
          c->GetMinSize().x > room) {
        c->SetMinSize(wxSize(room, c->GetMinSize().y));
        q->setMinimumWidth(0);
      }
      buttons(c);
    }
  };
  buttons(page);
  std::vector<std::pair<wxSizer*, wxFlexGridSizer*>> tables;
  std::function<void(wxSizer*)> walk = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
      const int n = g ? g->GetCols() : 0;
      const int count = g ? (int)g->GetItemCount() : 0;
      bool table = n >= 3 && count >= 3 * n && count % n == 0;
      for (int k = 0; table && k < count; k++) {
        wxSizerItem* c = g->GetItem(k);
        const bool head = k < n || k % n == 0;
        table = c->IsWindow() && (dynamic_cast<wxStaticText*>(c->GetWindow()) != nullptr) == head;
      }
      if (table && g->CalcMin().x > room) tables.push_back({sz, g});
      else walk(it->GetSizer());
    }
  };
  walk(page->GetSizer());
  for (auto& [owner, g] : tables) {
    const int n = g->GetCols(), count = g->GetItemCount();
    std::vector<wxWindow*> w;
    for (int k = 0; k < count; k++) w.push_back(g->GetItem(k)->GetWindow());
    int field = 0;
    for (int k = n; k < count; k++)
      if (k % n) field = std::max(field, w[k]->GetBestSize().x);
    const int gap = 8, cw = std::min(field, (room - (n - 2) * gap) / (n - 1));
    while (g->GetItemCount() > 0) g->Detach(0);
    // A group per row of the table, with no line inside it (fit_width.cpp, BoxLines).
    for (int r = 0; r < count / n; r++)
      if (QWidget* q = w[r * n]->GetHandle()) q->setProperty("ocpnios_onerow", true);
    auto* rows = new wxBoxSizer(wxVERTICAL);
    auto* first = new wxBoxSizer(wxVERTICAL);
    if (auto* t = dynamic_cast<wxStaticText*>(w[0])) {
      wxString text = t->GetLabel();
      text.Trim();
      t->SetLabel(text);  // "TWS/TWA ": the space took a second line
      if (auto* q = qobject_cast<QLabel*>(t->GetHandle())) {
        q->setWordWrap(false);
        q->setMinimumHeight(0);
      }
      t->SetMinSize(wxDefaultSize);
      t->InvalidateBestSize();
    }
    first->Add(w[0], 0, wxALL, 4);
    auto* head = new wxBoxSizer(wxHORIZONTAL);
    for (int c = 1; c < n; c++) {
      w[c]->SetMinSize(wxSize(cw, -1));
      if (auto* t = dynamic_cast<wxStaticText*>(w[c])) {
        wxString text = t->GetLabel();
        text.Trim(false);
        t->SetLabel(text);
        if (auto* q = qobject_cast<QLabel*>(t->GetHandle())) q->setAlignment(Qt::AlignCenter);
      }
      head->Add(w[c], 0, c + 1 < n ? wxRIGHT : 0, gap);
    }
    first->Add(head, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
    rows->Add(first, 0, wxEXPAND | wxTOP | wxBOTTOM, 6);
    for (int r = 1; r < count / n; r++) {
      auto* group = new wxBoxSizer(wxVERTICAL);
      group->Add(w[r * n], 0, wxLEFT | wxRIGHT | wxTOP, 4);
      auto* line = new wxBoxSizer(wxHORIZONTAL);
      for (int c = 1; c < n; c++) {
        w[r * n + c]->SetMinSize(wxSize(cw, -1));
        line->Add(w[r * n + c], 0, c + 1 < n ? wxRIGHT : 0, gap);
      }
      group->Add(line, 0, wxALL, 4);
      rows->Add(group, 0, wxEXPAND | wxTOP | wxBOTTOM, 6);
    }
    owner->Replace(g, rows);  // deletes the emptied table
  }
  // - A grid in a card that is still too wide (Leeway: "Boat's Leeway factor [0-20]" beside
  //   its field; Export NMEA Performance Data: switches wrapped when the page had no width
  //   yet): the texts of its widest column on more lines, measured again from the text they
  //   had before any wrapping.
  const int gridRoom = pageW - 42;  // the card's margins and its frame
  std::function<void(wxSizer*)> grids = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      auto* g = dynamic_cast<wxFlexGridSizer*>(it->GetSizer());
      const int excess = g ? g->CalcMin().x - gridRoom : 0;
      if (!g || excess <= 0) {
        grids(it->GetSizer());
        continue;
      }
      const wxArrayInt widths = g->GetColWidths();
      const int n = std::max(1, g->GetCols());
      auto wraps = [](wxWindow* w) {
        return dynamic_cast<wxStaticText*>(w) || dynamic_cast<wxCheckBox*>(w) ||
               dynamic_cast<wxRadioButton*>(w);
      };
      int col = -1;
      for (int k = 0; k < (int)g->GetItemCount(); k++) {
        wxSizerItem* c = g->GetItem(k);
        if (c->IsWindow() && wraps(c->GetWindow()) && k % n < (int)widths.size() &&
            (col < 0 || widths[k % n] > widths[col]))
          col = k % n;
      }
      if (col < 0) continue;
      const int target = widths[col] - excess;
      for (int k = col; k < (int)g->GetItemCount(); k += n) {
        wxSizerItem* c = g->GetItem(k);
        if (!c->IsWindow() || !wraps(c->GetWindow())) continue;
        wxWindow* w = c->GetWindow();
        QWidget* q = w->GetHandle();
        if (!q) continue;
        if (!q->property("ocpnios_wrap_text").isValid())
          q->setProperty("ocpnios_wrap_text", QString::fromUtf8(w->GetLabel().utf8_str().data()));
        const wxString text = wxString::FromUTF8(q->property("ocpnios_wrap_text").toString().toUtf8().constData());
        int longest = 0;
        for (const wxString& line : wxSplit(w->GetLabel(), '\n')) longest = std::max(longest, w->GetTextExtent(line).x);
        const int extra = std::max(0, w->GetBestSize().x - longest);  // a switch's box, a radio's dot
        int borders = 0;
        if (c->GetFlag() & wxLEFT) borders += c->GetBorder();
        if (c->GetFlag() & wxRIGHT) borders += c->GetBorder();
        const wxString out = WrapText(w, text, std::max(80, target - borders - extra));
        if (out != w->GetLabel()) {
          w->SetLabel(out);
          w->InvalidateBestSize();
        }
      }
    }
  };
  grids(page->GetSizer());
  // - A card's title wider than the card (Dutch, largest text: "NMEA-prestatiegegevens
  //   exporteren", 382 pt on a 370 pt page): a static box is never narrower than its
  //   label, so it held the page and every card that wide and the Laylines fields went
  //   off the screen.
  const int cardW = pageW - 6;  // FitToWidth's width for the cards (370 on an iPhone)
  std::function<void(wxSizer*)> cards = [&](wxSizer* sz) {
    for (wxSizerItem* it : sz->GetChildren()) {
      if (!it->IsSizer()) continue;
      auto* box = dynamic_cast<wxStaticBoxSizer*>(it->GetSizer());
      if (!box) {
        cards(it->GetSizer());
        continue;
      }
      wxStaticBox* sb = box->GetStaticBox();
      QWidget* q = sb->GetHandle();
      if (!q || sb->GetLabel().empty()) continue;
      const int room = cardW - 24;  // the title's inset in the card
      if (sb->GetTextExtent(sb->GetLabel()).x <= room) continue;
      // Smaller, as iOS fits a long title to its width (down to three quarters); a title
      // on two lines Qt draws centred and cut off.
      wxFont f = sb->GetFont();
      const double size = f.GetFractionalPointSize();
      for (double k = 0.95; k >= 0.75; k -= 0.05) {
        f.SetFractionalPointSize(size * k);
        sb->SetFont(f);
        if (sb->GetTextExtent(sb->GetLabel()).x <= room) break;
      }
      // Qt measures the title for the card's width: the card no wider than the page.
      sb->SetMaxSize(wxSize(cardW, -1));
      sb->InvalidateBestSize();
    }
  };
  cards(page->GetSizer());
  // - A switch row (RowSwitch in fit_width.cpp: text left, switch right) whose line breaks
  //   did not match its width (Dutch, largest text: "Altijd berekenen van ware wind" on
  //   one line in the label, drawn on two in a row one line high, over the next row).
  //   RowSwitch draws the text in the row less the switch and 18 pt and breaks it there;
  //   the row is as high as the label's lines, but no lower than its fixed 44 pt. The label broken at that width, from its
  //   original text, measured from the card's width: its present size may still be that
  //   of a page too wide.
  std::function<void(wxWindow*)> rewrap = [&](wxWindow* parent) {
    for (wxWindow* w : parent->GetChildren()) {
      if (w->IsTopLevel()) continue;
      if (!dynamic_cast<wxCheckBox*>(w)) {
        rewrap(w);
        continue;
      }
      QWidget* q = w->GetHandle();
      if (!q || !w->IsShown() || !q->property("ocpnios_row").toBool()) continue;
      // Only a switch alone on its row: a grid of one column, or a column of rows.
      wxSizer* own = w->GetContainingSizer();
      auto* grid = dynamic_cast<wxFlexGridSizer*>(own);
      auto* boxs = dynamic_cast<wxBoxSizer*>(own);
      if (!(grid && grid->GetCols() == 1) && !(boxs && !grid && boxs->GetOrientation() == wxVERTICAL)) continue;
      int rowW = cardW - 10;  // the row in the card, less its indent
      if (wxSizerItem* si = own->GetItem(w)) {
        if (si->GetFlag() & wxLEFT) rowW -= si->GetBorder();
        if (si->GetFlag() & wxRIGHT) rowW -= si->GetBorder();
      }
      if (!q->property("ocpnios_wrap_text").isValid())
        q->setProperty("ocpnios_wrap_text", QString::fromUtf8(w->GetLabel().utf8_str().data()));
      const wxString text = wxString::FromUTF8(q->property("ocpnios_wrap_text").toString().toUtf8().constData());
      const wxString out = WrapText(w, text, rowW - 46 - 18);
      if (out != w->GetLabel()) {
        w->SetLabel(out);
        w->InvalidateBestSize();
      }
      // RowSwitch fixed the row's height at 44 pt as its minimum, which goes before the
      // height of a label on more lines: the row as high as its text.
      const int bh = w->GetBestSize().y;
      if (w->GetMinSize().y > 0 && w->GetMinSize().y != std::max(44, bh))
        w->SetMinSize(wxSize(w->GetMinSize().x, std::max(44, bh)));
    }
  };
  rewrap(page);
}

void PressOk(wxDialog* d) {
  if (auto* ok = dynamic_cast<wxButton*>(d->FindWindow(wxID_OK))) Send(ok);
}

// The quick screen (B-20) adds an instrument through the plugin's own "Add instrument"
// dialog, and reads the list of all instruments from it: that dialog then never shows.
// g_autoAdd: the instrument to choose; g_probe: only read the list, then Cancel.
int g_autoAdd = -1;
std::vector<ocpnios_FieldItem>* g_probe = nullptr;
bool AutoSub() { return g_autoAdd >= 0 || g_probe; }

// Handles the "Add instrument" dialog without showing it. True when it did.
bool AutoAdd(wxDialog* d) {
  if (!AutoSub()) return false;
  wxListCtrl* list = nullptr;
  for (wxWindow* c : d->GetChildren())
    if (auto* l = dynamic_cast<wxListCtrl*>(c); l && !list) list = l;
  if (g_probe) {
    if (list) {
      // With each name its picture: a dial and a text instrument can share a name.
      QTreeView* v = ViewOf(list);
      for (int i = 0; i < list->GetItemCount(); i++) {
        ocpnios_FieldItem f{(int)list->GetItemData(i), list->GetItemText(i)};
        const QVariant pic =
            v && v->model() ? v->model()->index(i, 0).data(Qt::DecorationRole) : QVariant();
        if (pic.canConvert<QPixmap>()) f.icon = wxBitmap(qvariant_cast<QPixmap>(pic));
        g_probe->push_back(f);
      }
    }
    d->EndModal(wxID_CANCEL);
    return true;
  }
  int row = -1;
  if (list)
    for (int i = 0; i < list->GetItemCount() && row < 0; i++)
      if ((int)list->GetItemData(i) == g_autoAdd) row = i;
  if (row < 0) {
    d->EndModal(wxID_CANCEL);
    return true;
  }
  Select(list, row);
  PressOk(d);
  return true;
}

// The dialogs opened from the preferences: "Add instrument" (a list; a tap adds the
// instrument, as an iOS picker, instead of a blue selection bar and Done) and an
// instrument's "Edit" (fonts and colours: one card of rows instead of a bare grid).
void SubDialog(wxDialog* d) {
  QWidget* top = d->GetHandle();
  if (!top || top->property("ocpnios_dashsub").toBool()) return;
  top->setProperty("ocpnios_dashsub", true);
  if (AutoAdd(d)) return;
  std::vector<wxListCtrl*> lists;
  for (wxWindow* c : d->GetChildren())
    if (auto* l = dynamic_cast<wxListCtrl*>(c)) lists.push_back(l);
  if (lists.size() == 1) {
    wxWeakRef<wxListCtrl> list(lists[0]);
    wxWeakRef<wxDialog> dlg(d);
    if (QTreeView* v = ViewOf(list)) {
      Rows::Actions a;
      a.tap = [list, dlg](int r) {
        if (!list || !dlg) return;
        Select(list.get(), r);
        PressOk(dlg.get());
      };
      new Rows(v, false, true, a, true);
    }
    return;
  }
}

// ---- The dialog -------------------------------------------------------------------------

// From tactics_pi (ios-plugins.cmake): overlay 0-3 on or off, or -1 to read it.
int (*g_tacticsOverlay)(int which, int on) = nullptr;

// How many times the preferences of a panel were opened: a request older than the last
// opening is dropped (OpenInstrumentPrefs).
int g_prefsOpened = 0;

class Prefs : public QObject {
 public:
  enum Screen { kRoot, kDetail, kPage, kQuick };

  Prefs(QWidget* top) : QObject(top), m_top(top) {
    setObjectName("ocpnios_dashprefs");
    g_prefsOpened++;
  }
  // Own tests only: in the quick screen, Layout to `style` (0 Column, 1 Row) and Done, as
  // the taps do (OCI-117). False when the quick screen is not open.
  bool TestLayout(int style) {
    if (!Alive() || m_quickRow < 0 || screen != kQuick) return false;
    std::vector<int> shown = CurrentInstruments();
    // OCPNIOS_TEST_ADD=<id>: that instrument added as well, as with its green + (OCI-176:
    // the panel's height after the rebuild).
    if (const char* add = std::getenv("OCPNIOS_TEST_ADD")) shown.push_back(std::atoi(add));
    ApplyQuick(shown, style);
    PressOk(dlg.get());
    return true;
  }
  // The plugin rebuilds the instrument panes when the dialog closes; a new instrument
  // stayed black until its next data (Position without a fix: until a restart). Every
  // visible window is painted once more after that.
  ~Prefs() override {
    if (!m_top) return;  // the probe in ocpnios_DashboardPrefsEarly
    // Tactics saves its settings with OK but does not write them (Dashboard does).
    ocpnios_FlushConfig();
    QTimer::singleShot(300, qApp, [] {
      for (QWidget* t : QApplication::topLevelWidgets()) {
        if (!t->isVisible()) continue;
        t->update();
        for (QWidget* c : t->findChildren<QWidget*>())
          if (c->isVisible()) c->update();
      }
    });
  }

  // The quick screen is a half panel over the chart. When it closes, the plugin rebuilds
  // the instrument panels, and the chart showed half black for over a second (B-20; the
  // full-screen settings hide that work). The screen as it is, without the panel, covers it
  // until the work is done. Then the rebuilt panels are sorted, placed and rounded as
  // when they are shown (they had no new show: square corners, over the toolbar), every
  // window drawn, and the picture fades out.
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (obj == m_top && ev->type() == QEvent::Hide && m_quickOpen) {
      m_quickOpen = false;
      // Where each floating instrument panel stands now, by the pane it holds. The
      // rebuilt panel was first taller than the screen allowed below that place and was
      // moved up to the top; the pane kept that place, and the panel opened there, over
      // the status chips, from then on (iPhone mini, 9 Dec 2026). By the instrument window:
      // the plugin keeps it and gives it a new floating frame. The keys are only compared.
      std::map<wxWindow*, QPoint> places;
      for (QWidget* t : QApplication::topLevelWidgets())
        if (t->isVisible())
          if (auto* ff = dynamic_cast<wxAuiFloatingFrame*>(wxWindow::QtRetrieveWindowPointer(t)))
            for (wxWindow* c : ff->GetChildren())
              if (!c->IsTopLevel()) places[c] = t->pos();
      ocpnios_SnapScreen(m_top);
      ocpnios_CoverScreen();
      // Back to that place, also when the panel was closed in the meantime, and in the
      // pane too: AUI puts a floating frame back at the pane's place when it shows it.
      // Again after the panels are fitted and before the picture fades: the rebuilt panel
      // was sometimes not yet at its full height at the first time, and fitting moved it
      // up to the top again.
      auto restore = [places] {
        for (QWidget* t : QApplication::topLevelWidgets())
          if (auto* ff = dynamic_cast<wxAuiFloatingFrame*>(wxWindow::QtRetrieveWindowPointer(t)))
            for (wxWindow* c : ff->GetChildren()) {
              const auto it = places.find(c);
              if (it == places.end() || c->IsTopLevel()) continue;
              // Not where the panel no longer fits: a row is wider than the column was
              // and stood half off the screen there (OCI-76); it keeps the place fitting
              // gave it.
              QPoint at = it->second;
              if (t->screen() && !t->screen()->geometry().contains(QRect(at, t->size())))
                at = t->pos();
              if (t->pos() != at) t->move(at);
              if (wxAuiManager* mgr = ff->GetOwnerManager()) {
                wxAuiPaneInfo& pane = mgr->GetPane(c);
                if (pane.IsOk()) pane.FloatingPosition(at.x(), at.y());
              }
            }
      };
      // When the plugin is done: it builds the panels again before it destroys its dialog
      // (ShowModal, ApplyConfig, Destroy), so the dialog gone plus one round for the chart
      // to draw. Waiting a fixed 1.8 s showed the old screen for over 2 s, as if the
      // switch between row and column did nothing (OCI-176). At most the old 1.8 s.
      wxWeakRef<wxDialog> dialog = dlg;
      auto fitted = [restore] {
        restore();
        for (QWidget* t : QApplication::topLevelWidgets()) {
          if (!t->isVisible()) continue;
          // An instrument added: Tactics sizes its instruments only in its size handler,
          // and the panel kept its size, so the instruments shared the old height (60 pt
          // for three, OCI-75). A size event for the width it has, then the panel's
          // height for what they need now.
          auto* ff = dynamic_cast<wxAuiFloatingFrame*>(wxWindow::QtRetrieveWindowPointer(t));
          if (ff && ocpnios_HoldsInstruments(ff))
            for (wxWindow* c : ff->GetChildren()) {
              if (c->IsTopLevel() || !c->GetSizer()) continue;
              c->SendSizeEvent();
              const wxSize need = c->GetSizer()->GetMinSize();
              if (need.y <= 0 || need.y == c->GetSize().y) continue;
              c->SetMinSize(wxSize(c->GetSize().x, need.y));
              if (wxAuiManager* mgr = ff->GetOwnerManager()) {
                wxAuiPaneInfo& pane = mgr->GetPane(c);
                const wxSize sz = c->GetMinSize();
                if (pane.IsOk()) pane.MinSize(sz).BestSize(sz).FloatingSize(sz);
              }
              t->resize(t->width(), t->height() - c->GetSize().y + need.y);
            }
          ocpnios_ManageWindow(t);  // the plugin built it again without a new show
          t->repaint();
        }
        ocpnios_RelayoutOverlays();
        restore();
        QTimer::singleShot(100, qApp, [restore] {
          restore();
          ocpnios_UncoverScreen();
        });
      };
      auto* poll = new QTimer(qApp);
      poll->setInterval(50);
      QElapsedTimer* since = new QElapsedTimer;
      since->start();
      QObject::connect(poll, &QTimer::timeout, qApp, [poll, since, dialog, fitted] {
        const bool gone = !dialog || dialog->IsBeingDeleted();
        if (!gone && since->elapsed() < 1800) return;
        poll->stop();
        poll->deleteLater();
        wxLogMessage("opencpn-ios: panels rebuilt after %lld ms", (long long)since->elapsed());
        delete since;
        // Under the picture until the repaint 300 ms after the dialog is gone (~Prefs):
        // the Dashboard row showed one frame in a far too large font when the picture
        // faded before it (iPad).
        QTimer::singleShot(gone ? 350 : 0, qApp, fitted);
      });
      poll->start();
    }
    return false;
  }
  bool m_quickOpen = false;

  wxWeakRef<wxDialog> dlg;
  wxWeakRef<wxNotebook> nb;
  wxWeakRef<wxListCtrl> panels, inst, nav;
  wxWeakRef<wxBitmapButton> addPanel, delPanel;
  wxWeakRef<wxPanel> detail;
  wxWeakRef<wxTextCtrl> caption;
  wxWeakRef<wxButton> bAdd, bEdit, bDel, bUp, bDown, help, myAddPanel;
  QString rootTitle;
  Rows* panelRows = nullptr;
  Rows* instRows = nullptr;
  Screen screen = kRoot;
  int page = 0;

  bool Alive() const { return dlg && !dlg->IsBeingDeleted(); }

  // ---- Setup -----------------------------------------------------------------------
  void Build() {
    if (!Alive()) return;
    wxWindow* page0 = nb->GetPage(0);
    // The window once more with the book at the sheet's width: the first pass saw the
    // pages as wide as the widest one and stacked the Units rows (label above value).
    // Before the first screen's cards exist: a pass after them registered the hidden
    // first screen's card with the card painter, which drew its line over a
    // dashboard's screen.
    if (wxWindow* scroll = nb->GetParent()) {
      const int w = scroll->GetClientSize().x - 4;
      if (w > 100) {
        nb->SetMinSize(wxSize(w, -1));
        nb->SetMaxSize(wxSize(w, -1));
        nb->SetSize(wxSize(w, nb->GetSize().y));
        for (size_t p = 0; p < nb->GetPageCount(); p++) nb->GetPage(p)->SetSize(wxSize(w, nb->GetPage(p)->GetSize().y));
        dlg->Layout();
        ocpnios_FitToWidth(dlg.get());
      }
    }
    // The tabs go: the other pages are rows on the first screen.
    if (auto* tw = qobject_cast<QTabWidget*>(nb->GetHandle())) tw->tabBar()->hide();
    if (help) help->Hide();
    if (addPanel) addPanel->Hide();
    if (delPanel) delPanel->Hide();
    for (wxButton* b : {bEdit.get(), bDel.get(), bUp.get(), bDown.get()})
      if (b) b->Hide();
    // "+ Add" under the dashboards.
    wxSizer* col = panels->GetContainingSizer();
    if (col && addPanel) {
      // The dashboards and "+ Add" in one card.
      size_t at = 0;
      for (wxSizerItem* it : col->GetChildren()) {
        if (it->GetWindow() == panels.get()) break;
        at++;
      }
      col->Detach(panels.get());
      wxStaticBoxSizer* card = PlainCard(page0);
      col->Insert(at, card, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);
      m_col = col;
      m_panelCard = card;
      card->Add(panels.get(), 0, wxEXPAND);
      myAddPanel = new wxButton(page0, wxID_ANY, bAdd ? bAdd->GetLabel() : wxString(_("Add")));
      card->Add(myAddPanel.get(), 0, wxEXPAND | wxLEFT, 16);
      myAddPanel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { AddPanel(); });
      // A row per other tab ("Appearance >"), in a card of its own.
      if (nb->GetPageCount() > 1) {
        nav = new wxListCtrl(page0, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                             wxLC_REPORT | wxLC_NO_HEADER | wxLC_SINGLE_SEL);
        nav->InsertColumn(0, wxEmptyString);
        for (size_t p = 1; p < nb->GetPageCount(); p++)
          nav->InsertItem(p - 1, nb->GetPageText(p));
        wxStaticBoxSizer* card2 = PlainCard(page0);
        col->Insert(at + 1, card2, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);
        m_navCard = card2;
        card2->Add(nav.get(), 0, wxEXPAND);
      }
    }
    // The first page's grid as one column over the width: with the dashboard's panel
    // hidden the column of the list was only as wide as the list.
    if (auto* fg = dynamic_cast<wxFlexGridSizer*>(page0->GetSizer())) {
      if (fg->GetCols() == 1 && !fg->IsColGrowable(0)) fg->AddGrowableCol(0);
      if (wxSizerItem* it = fg->GetItem(col)) it->SetFlag(it->GetFlag() | wxEXPAND);
    }
    // The dashboard's panel had a sunken desktop frame around both cards.
    detail->SetWindowStyleFlag((detail->GetWindowStyleFlag() & ~wxBORDER_MASK) | wxBORDER_NONE);
    if (auto* fr = qobject_cast<QFrame*>(detail->GetHandle())) fr->setFrameShape(QFrame::NoFrame);
    if (bAdd) ocpnios_ActionRows(detail.get(), [this](wxButton* b) { return b == bAdd.get() ? 1 : 0; });
    if (myAddPanel) ocpnios_ActionRows(page0, [this](wxButton* b) { return b == myAddPanel.get() ? 1 : 0; });
    // The lists.
    if (QTreeView* v = ViewOf(panels)) {
      Rows::Actions a;
      a.tap = [this](int r) { OpenPanel(r); };
      a.del = [this](int r) { DeletePanel(r); };
      panelRows = new Rows(v, true, true, a);
      panelRows->SetSeparatorLast(true);  // "+ Add" follows in the card
      Watch(v);
    }
    if (QTreeView* v = ViewOf(inst)) {
      Rows::Actions a;
      if (bEdit) a.tap = [this](int r) { EditInstrument(r); };
      a.del = [this](int r) { DeleteInstrument(r); };
      a.move = [this](int from, int to) { MoveInstrument(from, to); };
      instRows = new Rows(v, false, true, a);
      instRows->SetSeparatorLast(true);
      Watch(v);
    }
    if (QTreeView* v = ViewOf(nav)) {
      Rows::Actions a;
      a.tap = [this](int r) { Go(kPage, r + 1); };
      new Rows(v, true, false, a);
    }
    NamePanels();
    BuildHeader();
    // B-20: the quick screen of the dashboard this dialog was opened from (a long press
    // on its panel: the plugin disables "-" for that one), or of the only dashboard
    // (Settings > Plugins > Preferences). With more than one from there, the list of
    // dashboards to choose from, as before. A panel with a grabber, as the other plugin
    // windows: higher and lower with its grabber (Xander 8 Dec 2026).
    m_quickRow = panels->GetItemCount() == 1 ? 0 : -1;
    for (int i = 0; i < panels->GetItemCount(); i++) {
      Select(panels, i);
      if (delPanel && !delPanel->IsEnabled()) {
        m_quickRow = i;
        break;
      }
    }
    if (m_top) m_top->setProperty("ocpnios_title_wrap", true);
    if (m_quickRow >= 0) {
      Go(kQuick, 0);
      ocpnios_SheetToHalfPanel(m_top);
      if (m_top && !m_quickOpen) {
        m_quickOpen = true;
        ocpnios_CancelPanelDrag();  // the long press that opened it is no drag
        m_top->installEventFilter(this);
      }
    } else {
      Go(kRoot, 0);
    }
    // Own tests only: OCPNIOS_TEST_PAGE=<n> opens page n of the book at once (OCI-218).
    if (const char* page = std::getenv("OCPNIOS_TEST_PAGE")) Go(kPage, std::atoi(page));
    // Hidden since ocpnios_DashboardPrefsEarly; after this round's layout.
    QPointer<QWidget> top(m_top);
    QTimer::singleShot(0, qApp, [top] {
      if (top) top->setWindowOpacity(1.0);
    });
  }

  // ---- The quick screen (B-20) -------------------------------------------------------
  // Layout (Column | Row), the instruments shown and not shown, "All Settings…" (the
  // dialog's own screens) and "Hide Panel". Every change goes through the dialog's own
  // controls and buttons; the plugin applies them with Done, as its other settings.
  wxChoice* Orientation() const {
    if (!detail) return nullptr;
    for (wxWindow* c : detail->GetChildren())
      if (auto* ch = dynamic_cast<wxChoice*>(c)) return ch;
    return nullptr;
  }
  wxCheckBox* Visible() const {
    if (!detail) return nullptr;
    for (wxWindow* c : detail->GetChildren())
      if (auto* cb = dynamic_cast<wxCheckBox*>(c)) return cb;
    return nullptr;
  }
  std::vector<int> CurrentInstruments() const {
    std::vector<int> v;
    if (inst)
      for (int i = 0; i < inst->GetItemCount(); i++) v.push_back((int)inst->GetItemData(i));
    return v;
  }
  int InstrumentRow(int id) const {
    if (inst)
      for (int i = 0; i < inst->GetItemCount(); i++)
        if ((int)inst->GetItemData(i) == id) return i;
    return -1;
  }
  // Every instrument the plugin offers, read once from its "Add instrument" dialog.
  void ReadAllInstruments() {
    if (!m_all.empty() || !bAdd || !Alive()) return;
    std::vector<ocpnios_FieldItem> all;
    g_probe = &all;
    Send(bAdd.get());
    g_probe = nullptr;
    // "Not shown" in alphabetical order, as the list in "Add instrument".
    std::stable_sort(all.begin(), all.end(), [](const ocpnios_FieldItem& a, const ocpnios_FieldItem& b) {
      return QString::localeAwareCompare(Q(a.label), Q(b.label)) < 0;
    });
    m_all = all;
  }

  // What a switch that is on waits for before Tactics can draw it (OCI-153): nothing showed, and
  // nothing said why. The bits are those of OcpniosTacticsMissing (ios-plugins.cmake).
  static wxString WaitsFor(int which) {
    if (!g_tacticsOverlay || !g_tacticsOverlay(which, -1)) return wxString();
    const int missing = g_tacticsOverlay(which, -2);
    const wxString names[] = {ocpnios_TrC("waits for", "position", "positie"), ocpnios_TrC("waits for", "COG", "COG"),
                              ocpnios_TrC("waits for", "heading", "kompas"), ocpnios_TrC("waits for", "STW", "STW"),
                              ocpnios_TrC("waits for", "wind", "wind"), ocpnios_TrC("waits for", "heel", "helling"),
                              ocpnios_TrC("waits for", "active route or RMB", "actieve route of RMB"), ocpnios_TrC("waits for", "polar", "polair")};
    wxString all;
    for (int b = 0; b < 8; b++)
      if (missing & (1 << b)) all += (all.empty() ? wxString() : wxString(", ")) + names[b];
    return all.empty() ? all : ocpnios_Tr("Waiting for", "Wacht op") + " " + all;
  }

  void BuildQuick() {
    if (!Alive() || m_quickRow < 0) return;
    if (Selected(panels) != m_quickRow) Select(panels, m_quickRow);
    // The list of all instruments comes from a modal dialog. Opened while Qt delivers
    // posted events (Build runs from one) a nested modal loop asserts in Qt's iOS event
    // dispatcher, so it is read from a timer and the screen is built again.
    if (m_all.empty() && !m_probeQueued) {
      m_probeQueued = true;
      QPointer<Prefs> self(this);
      QTimer::singleShot(20, this, [self] {
        if (!self || !self->Alive()) return;
        self->ReadAllInstruments();
        if (self->screen == kQuick) self->Go(kQuick, 0);
      });
    }
    ocpnios_FieldSheet spec;
    spec.title = caption ? caption->GetValue() : wxString();
    std::vector<int> cur = CurrentInstruments();
    for (int id : cur)
      if (std::find(spec.shown.begin(), spec.shown.end(), id) == spec.shown.end())
        spec.shown.push_back(id);
    spec.all = m_all;
    // An instrument on the panel the list does not offer (any more): with its own name.
    for (int id : spec.shown)
      if (std::none_of(spec.all.begin(), spec.all.end(), [id](const ocpnios_FieldItem& f) { return f.id == id; }))
        spec.all.push_back({id, inst->GetItemText(InstrumentRow(id))});
    if (wxChoice* ch = Orientation(); ch && ch->GetCount() == 2) {
      spec.styleHeader = ocpnios_TrC("dashquick", "Layout", "Indeling");
      spec.styles = {ocpnios_TrC("dashquick", "Column", "Kolom"),
                     ocpnios_TrC("dashquick", "Row", "Rij")};
      spec.style = std::max(0, ch->GetSelection());
    }
    if (g_tacticsOverlay && ClassIs(dlg.get(), "TacticsPreferencesDialog")) {
      // What Tactics draws on the chart (OCI-80): the switches of the plugin's own panel
      // menu, which the quick screen replaced. They act at once, above the half sheet.
      spec.switchHeader = ocpnios_TrC("dashquick", "On Chart", "Op de kaart");
      const wxString names[] = {ocpnios_TrC("dashquick", "Laylines", "Laylines"),
                                ocpnios_TrC("dashquick", "Current", "Stroming"),
                                ocpnios_TrC("dashquick", "Wind Barb", "Windvaan"),
                                ocpnios_TrC("dashquick", "Polar", "Polar")};
      // Cancel puts them back as they were.
      if (m_overlaysBefore.empty()) {
        for (int i = 0; i < 4; i++) m_overlaysBefore.push_back(g_tacticsOverlay(i, -1));
        dlg->Bind(wxEVT_BUTTON,
                  [before = m_overlaysBefore](wxCommandEvent& e) {
                    e.Skip();
                    if (e.GetId() != wxID_CANCEL || !g_tacticsOverlay) return;
                    for (int i = 0; i < 4; i++)
                      if (g_tacticsOverlay(i, -1) != before[i]) g_tacticsOverlay(i, before[i]);
                  });
      }
      for (int i = 0; i < 4; i++)
        spec.switches.push_back({names[i], g_tacticsOverlay(i, -1) != 0, [i](bool on) {
                                   if (g_tacticsOverlay) g_tacticsOverlay(i, on ? 1 : 0);
                                 },
                                 [i] { return WaitsFor(i); }});
    }
    QPointer<Prefs> self(this);
    spec.actions.push_back({ocpnios_TrC("dashquick", "All Settings…", "Alle instellingen…"),
                            false, true, [self] {
                              if (self) self->Go(kRoot, 0);
                            }});
    spec.actions.push_back({ocpnios_TrC("dashquick", "Hide Panel", "Verberg paneel"), true, false,
                            [self] {
                              if (self) self->HidePanel();
                            }});
    spec.changed = [self](const std::vector<int>& shown, int style) {
      if (self) self->ApplyQuick(shown, style);
    };
    spec.resized = [self](int) {
      if (self) self->Relayout();
    };
    if (m_quick) m_quick->Destroy();
    wxSizer* sz = nb->GetContainingSizer();
    if (!sz) return;
    m_quick = ocpnios_MakeFieldPanel(nb->GetParent(), spec);
    size_t at = 0;
    for (wxSizerItem* it : sz->GetChildren()) {
      if (it->GetWindow() == nb.get()) break;
      at++;
    }
    sz->Insert(at, m_quick.get(), 0, wxEXPAND);
  }

  void ApplyQuick(const std::vector<int>& shown, int style) {
    if (!Alive()) return;
    if (Selected(panels) != m_quickRow) Select(panels, m_quickRow);
    if (wxChoice* ch = Orientation(); ch && ch->GetSelection() != style) {
      ch->SetSelection(style);
      wxCommandEvent ev(wxEVT_CHOICE, ch->GetId());
      ev.SetEventObject(ch);
      ev.SetInt(style);
      ch->GetEventHandler()->ProcessEvent(ev);
    }
    // Removed, added at the end, then the order: the dialog's Delete, Add, Up and Down.
    for (int id : CurrentInstruments())
      if (std::find(shown.begin(), shown.end(), id) == shown.end() && bDel) {
        const int row = InstrumentRow(id);
        if (row < 0) continue;
        Select(inst, row);
        Send(bDel.get());
      }
    const std::vector<int> cur = CurrentInstruments();
    for (int id : shown)
      if (std::find(cur.begin(), cur.end(), id) == cur.end() && bAdd) {
        g_autoAdd = id;
        Send(bAdd.get());
        g_autoAdd = -1;
      }
    for (int i = 0; i < (int)shown.size(); i++) {
      const int from = InstrumentRow(shown[i]);
      if (from >= 0 && from != i) MoveInstrument(from, i);
    }
  }

  // "Hide Panel": its "Show" off, and the dialog closes with Done, as the plugin saves.
  void HidePanel() {
    if (!Alive()) return;
    if (Selected(panels) != m_quickRow) Select(panels, m_quickRow);
    if (wxCheckBox* cb = Visible()) {
      cb->SetValue(false);
      wxCommandEvent ev(wxEVT_CHECKBOX, cb->GetId());
      ev.SetEventObject(cb);
      ev.SetInt(0);
      cb->GetEventHandler()->ProcessEvent(ev);
    }
    PressOk(dlg.get());
  }

  // The dashboards' list has only an icon: each row gets its name, read from the
  // name field as the plugin fills it for the selected dashboard.
  void NamePanels() {
    if (!Alive() || !panels || !caption) return;
    const int keep = std::max(0, Selected(panels));
    for (int i = 0; i < panels->GetItemCount(); i++) {
      Select(panels, i);
      panels->SetItemText(i, caption->GetValue());
    }
    Select(panels, keep);
  }

  void Watch(QTreeView* v) {
    QAbstractItemModel* m = v->model();
    if (!m) return;
    auto again = [this] { Relayout(); };
    QObject::connect(m, &QAbstractItemModel::rowsInserted, this, again, Qt::QueuedConnection);
    QObject::connect(m, &QAbstractItemModel::rowsRemoved, this, again, Qt::QueuedConnection);
    QObject::connect(m, &QAbstractItemModel::modelReset, this, again, Qt::QueuedConnection);
  }

  QWidget* Header() const { return m_top ? m_top->findChild<QWidget*>("ocpnios_sheet_header") : nullptr; }

  void BuildHeader() {
    QWidget* header = Header();
    auto* row = header ? qobject_cast<QBoxLayout*>(header->layout()) : nullptr;
    if (!row || m_back) return;
    for (QPushButton* b : header->findChildren<QPushButton*>(Qt::FindDirectChildrenOnly))
      m_rootButtons.push_back(b);
    m_back = ocpnios_MakeHeaderButton(header, QString::fromUtf8("‹ ") + Q(_("Back")), false);
    row->insertWidget(0, m_back, 0);
    QObject::connect(m_back, &QPushButton::clicked, this, [this] {
      Go(screen == kRoot && m_quickRow >= 0 ? kQuick : kRoot, 0);
    });
    m_edit = ocpnios_MakeHeaderButton(header, EditText(), false);
    row->addWidget(m_edit, 0);
    QObject::connect(m_edit, &QPushButton::clicked, this, [this] { ToggleEdit(); });
    m_back->hide();
    m_edit->hide();
  }

  // ---- Screens -----------------------------------------------------------------------
  void Go(Screen s, int p) {
    if (!Alive()) return;
    if (screen == kDetail && s != kDetail) {
      // Back from a dashboard: its row shows the name as it is now.
      const int sel = Selected(panels);
      if (sel >= 0 && caption) panels->SetItemText(sel, caption->GetValue());
      if (instRows) instRows->SetEdit(false);
    }
    screen = s;
    page = p;
    const bool quick = s == kQuick;
    if (quick) BuildQuick();
    if (m_quick) m_quick->Show(quick);
    nb->Show(!quick);
    if (quick) {
      for (auto& b : m_rootButtons)
        if (b) b->setVisible(true);
      if (m_back) m_back->hide();
      if (m_edit) m_edit->hide();
      if (m_top && caption) m_top->setWindowTitle(Q(caption->GetValue()));
      Relayout();
      return;
    }
    if (nb->GetSelection() != (s == kPage ? p : 0)) nb->SetSelection(s == kPage ? p : 0);
    const bool root = s == kRoot, det = s == kDetail;
    if (panels) panels->Show(root);
    if (myAddPanel) myAddPanel->Show(root);
    if (nav) nav->Show(root);
    // The cards with their box (a hidden box still took its room).
    if (m_col && m_panelCard) m_col->Show(m_panelCard, root, true);
    if (m_col && m_navCard) m_col->Show(m_navCard, root, true);
    if (detail) {
      detail->Show(det);
      if (det) detail->Enable(true);
    }
    // From the quick screen, its "All Settings…" screen leads back to it.
    const bool back = !root || m_quickRow >= 0;
    // With a back button, Cancel left no room for the title (iOS shows one of them).
    for (auto& b : m_rootButtons)
      if (b) b->setVisible(root && !(back && b->objectName() == "ocpnios_sheet_cancel"));
    if (m_back) m_back->setVisible(back);
    if (m_edit) {
      m_edit->setVisible(det && inst && inst->GetItemCount() > 0);
      SetEditLabel(false);
    }
    QString title = rootTitle;
    if (det && caption) title = Q(caption->GetValue());
    if (s == kPage) title = Q(nb->GetPageText(p));
    if (m_top) m_top->setWindowTitle(title);
    Relayout();
  }

  void ToggleEdit() {
    if (!instRows) return;
    instRows->SetEdit(!instRows->Edit());
    SetEditLabel(instRows->Edit());
  }
  void SetEditLabel(bool editing) {
    if (!m_edit) return;
    m_edit->setText(editing ? Q(ocpnios_DoneText()) : EditText());
    m_edit->setProperty("ocpnios_prominent", editing);
    m_edit->style()->unpolish(m_edit);
    m_edit->style()->polish(m_edit);
  }

  // Lists as high as their rows, then the sheet again.
  void Relayout() {
    if (!Alive()) return;
    if (screen == kQuick) {
      if (wxWindow* scroll = nb->GetParent()) {
        if (m_quick) {
          const int w = scroll->GetClientSize().x - 4;
          if (w > 100) m_quick->SetMinSize(wxSize(w, m_quick->GetMinSize().y));
        }
        scroll->Layout();
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(scroll)) sw->FitInside();
      }
      dlg->Layout();
      QPointer<QWidget> top(m_top);
      QTimer::singleShot(0, qApp, [top] {
        if (top) ocpnios_UpdateSheetScroll(top);
      });
      return;
    }
    if (wxWindow* scroll = nb->GetParent()) WrapFormRows(scroll->GetClientSize().x - 4);
    FixChoiceRows();
    FixPickers();  // FitToWidth gives buttons on a card a grey fill
    const int h = RowHeight();
    for (wxListCtrl* l : {panels.get(), inst.get(), nav.get()}) {
      if (!l) continue;
      const int n = l->GetItemCount();  // none: no empty row above "+ Add"
      // A long name takes more lines: the rows as high as they draw.
      int sum = n * h;
      if (QTreeView* v = ViewOf(l)) {
        v->doItemsLayout();
        sum = 0;
        for (int k = 0; k < n; k++) sum += std::max(h, v->sizeHintForRow(k));
      }
      l->SetMinSize(wxSize(80, n ? sum + 2 : 0));
      l->SetMaxSize(wxSize(-1, n ? sum + 2 : 0));
      if (QTreeView* v = ViewOf(l)) v->viewport()->update();
    }
    if (m_edit && screen == kDetail) m_edit->setVisible(inst && inst->GetItemCount() > 0);
    if (instRows && inst && inst->GetItemCount() == 0 && instRows->Edit()) {
      instRows->SetEdit(false);
      SetEditLabel(false);
    }
    if (wxWindow* scroll = nb->GetParent(); scroll && screen == kPage)
      FitNarrowPage(nb->GetCurrentPage(), scroll->GetClientSize().x - 4 - 22);
    if (wxWindow* p0 = nb->GetPage(0)) p0->Layout();
    if (wxWindow* pg = nb->GetCurrentPage()) pg->Layout();
    // The book as wide as the sheet and as high as the page shown: wx makes it as
    // large as its largest page (Appearance), and the first screen scrolled on into
    // empty space and stood wider than the sheet.
    if (wxWindow* scroll = nb->GetParent(); scroll && nb->GetCurrentPage()) {
      wxWindow* pg = nb->GetCurrentPage();
      const int w = scroll->GetClientSize().x - 4;
      pg->InvalidateBestSize();
      const int ph = pg->GetSizer() ? pg->GetSizer()->CalcMin().y : pg->GetBestSize().y;
      if (w > 100) {
        // The other pages are not held to their sizer's minimum: the cards are painted
        // a little outside their sizers, and the last rows (Tactics' wind speed unit)
        // were cut off.
        const int h = screen == kPage ? ph + 64 : ph;
        nb->SetMinSize(wxSize(w, h));
        nb->SetMaxSize(wxSize(w, screen == kPage ? -1 : h));
        nb->SetSize(wxSize(w, h));
      }
    }
    if (wxWindow* scroll = nb->GetParent()) {
      scroll->Layout();
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(scroll)) sw->FitInside();
    }
    dlg->Layout();
    // "+ Add" in line with the instruments' pictures.
    // Measured once, with the page laid out at its border 0.
    if (!m_addAligned && bAdd && inst && bAdd->IsShown() && inst->IsShown()) {
      wxSizerItem* it = bAdd->GetContainingSizer() ? bAdd->GetContainingSizer()->GetItem(bAdd.get()) : nullptr;
      if (it) {
        m_addAligned = true;
        it->SetFlag(it->GetFlag() | wxLEFT);
        it->SetBorder(0);
        detail->Layout();
        const int dx = inst->GetPosition().x + 16 - bAdd->GetPosition().x;
        it->SetBorder(std::clamp(dx, 0, 60));
        detail->Layout();
      }
    }
    // Tactics has no scrolled window of its own: the sheet scrolls a taller page.
    QPointer<QWidget> top(m_top);
    QTimer::singleShot(0, qApp, [top] {
      if (top) ocpnios_UpdateSheetScroll(top);
    });
  }

  // ---- Actions (the dialog's own buttons) ------------------------------------------------
  void OpenPanel(int r) {
    if (!Alive()) return;
    Select(panels, r);
    Go(kDetail, 0);
  }
  void AddPanel() {
    if (!Alive() || !addPanel) return;
    Send(addPanel.get());
    const int n = panels->GetItemCount();
    if (n <= 0) return;
    Select(panels, n - 1);
    if (caption) panels->SetItemText(n - 1, caption->GetValue());
    Go(kDetail, 0);
  }
  void DeletePanel(int r) {
    if (!Alive() || !delPanel) return;
    Select(panels, r);
    // The dashboard this dialog was opened from cannot go (the plugin disables -).
    if (!delPanel->IsEnabled()) return;
    Send(delPanel.get());
    if (panels->GetItemCount() > 0) Select(panels, std::min(r, panels->GetItemCount() - 1));
    Relayout();
  }
  void EditInstrument(int r) {
    if (!Alive() || !bEdit) return;
    Select(inst, r);
    Send(bEdit.get());
  }
  void DeleteInstrument(int r) {
    if (!Alive() || !bDel) return;
    Select(inst, r);
    Send(bDel.get());
    Relayout();
  }
  void MoveInstrument(int from, int to) {
    if (!Alive() || !bUp || !bDown) return;
    const int img = ImageIndexOf(inst.get(), from);
    if (from < 0 || to < 0 || from >= inst->GetItemCount() || to >= inst->GetItemCount()) return;
    // Selected before each step: the plugin moves the selected row, and with none
    // (after its own Add, Delete) it inserted at row -2 and the app stopped.
    for (int k = from; k > to; k--) {
      Select(inst, k);
      Send(bUp.get());
    }
    for (int k = from; k < to; k++) {
      Select(inst, k);
      Send(bDown.get());
    }
    if (img >= 0) inst->SetItemImage(to, img);
    if (QTreeView* v = ViewOf(inst)) v->viewport()->update();
  }

 private:
  QPointer<QWidget> m_top;
  bool m_addAligned = false;
  wxSizer* m_col = nullptr;  // owned by the dialog's first page, as the cards
  wxSizer* m_panelCard = nullptr;
  wxSizer* m_navCard = nullptr;
  QPointer<QPushButton> m_back, m_edit;
  wxWeakRef<wxPanel> m_quick;
  std::vector<int> m_overlaysBefore;
  int m_quickRow = -1;
  bool m_probeQueued = false;
  std::vector<ocpnios_FieldItem> m_all;
  std::vector<QPointer<QPushButton>> m_rootButtons;
};

// The Dashboard and Tactics preferences: a notebook whose first page holds the list of
// dashboards with + and - (bitmap buttons) and a panel with the instruments' list and
// five buttons (Add, Edit, Delete, Up, Down).
bool Find(wxDialog* d, Prefs* p) {
  wxNotebook* nb = nullptr;
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (c->IsTopLevel() || nb) continue;
      if (auto* n = dynamic_cast<wxNotebook*>(c)) {
        nb = n;
        return;
      }
      walk(c);
    }
  };
  walk(d);
  if (!nb || nb->GetPageCount() < 1) {
    wxLogMessage("iOS dashprefs: no notebook in '%s'", d->GetTitle());
    return false;
  }
  wxWindow* page0 = nb->GetPage(0);
  wxListCtrl* panels = nullptr;
  std::vector<wxBitmapButton*> bmps;
  wxPanel* detail = nullptr;
  for (wxWindow* c : page0->GetChildren()) {
    if (auto* l = dynamic_cast<wxListCtrl*>(c); l && !panels) panels = l;
    else if (auto* b = dynamic_cast<wxBitmapButton*>(c)) bmps.push_back(b);
    else if (auto* pn = dynamic_cast<wxPanel*>(c); pn && !detail) detail = pn;
  }
  if (!panels || bmps.size() != 2 || !detail) {
    wxLogMessage("iOS dashprefs: page 0 of '%s': list %d, + and - %d, panel %d", d->GetTitle(),
                 panels ? 1 : 0, (int)bmps.size(), detail ? 1 : 0);
    return false;
  }
  wxListCtrl* inst = nullptr;
  wxTextCtrl* caption = nullptr;
  std::vector<wxButton*> buttons;
  for (wxWindow* c : detail->GetChildren()) {
    if (auto* l = dynamic_cast<wxListCtrl*>(c); l && !inst) inst = l;
    else if (auto* t = dynamic_cast<wxTextCtrl*>(c); t && !caption) caption = t;
    else if (auto* b = dynamic_cast<wxButton*>(c); b && !dynamic_cast<wxBitmapButton*>(b))
      buttons.push_back(b);
  }
  // Dashboard: Add, Edit, Delete, Up, Down. Tactics: no Edit (commented out there).
  if (!inst || !caption || (buttons.size() != 5 && buttons.size() != 4)) {
    wxLogMessage("iOS dashprefs: panel of '%s': list %d, name %d, buttons %d", d->GetTitle(),
                 inst ? 1 : 0, caption ? 1 : 0, (int)buttons.size());
    return false;
  }
  p->dlg = d;
  p->nb = nb;
  p->panels = panels;
  p->addPanel = bmps[0];
  p->delPanel = bmps[1];
  p->detail = detail;
  p->inst = inst;
  p->caption = caption;
  const bool edit = buttons.size() == 5;
  p->bAdd = buttons[0];
  if (edit) p->bEdit = buttons[1];
  p->bDel = buttons[edit ? 2 : 1];
  p->bUp = buttons[edit ? 3 : 2];
  p->bDown = buttons[edit ? 4 : 3];
  p->help = dynamic_cast<wxButton*>(d->FindWindow(wxID_HELP));
  return true;
}

}  // namespace

// A long press (or right click) on a Dashboard or Tactics panel (B-20, Xander 8 Dec
// 2026): the plugin's menu is not shown, its "Preferences..." opens at once, with the
// quick screen of that panel. The menu was asked for at the finger (context_menu_ios.mm).
//
// The menu closes without a choice and the preferences open once the menu and the long
// press are over, from the top event loop: the long press reaches the panel from wx's
// pending events, which run inside a Qt timer, and a modal dialog opened there (the
// preferences) could not open another one ("Add instrument"): Qt's iOS event dispatcher
// asserts (m_blockedRunLoopTimer) when that inner loop ends.
namespace {
// ID_DASH_PREFS in both plugins (dashboard_pi.h, tactics_pi.h): their windows handle it
// in OnContextMenuSelect, connected on the window itself.
constexpr int kInstrumentPrefsId = 999;

void OpenInstrumentPrefs(wxWeakRef<wxWindow> win, int menuLevel, int opened) {
  QMetaObject::invokeMethod(
      qApp,
      [win, menuLevel, opened] {
        if (!win) return;
        // The preferences were opened (and closed) since this request: a second request
        // from the same long press waited out their loop and opened them once more right
        // after Done, now that the switch shows within a second (OCI-176).
        if (g_prefsOpened != opened) return;
        // Still inside the menu's loop (or deeper): once more, from the loop below.
        if (QThread::currentThread()->loopLevel() >= menuLevel) {
          OpenInstrumentPrefs(win, menuLevel, opened);
          return;
        }
        wxCommandEvent ev(wxEVT_MENU, kInstrumentPrefsId);
        ev.SetEventObject(win.get());
        win->GetEventHandler()->ProcessEvent(ev);
      },
      Qt::QueuedConnection);
}
}  // namespace

// The Dashboard or Tactics panel at a place on the screen, or null.
static wxWindow* InstrumentPanelAt(const QPoint& at) {
  QWidget* under = QApplication::widgetAt(at);
  wxWindow* win = nullptr;
  for (QWidget* q = under; q && !win; q = q->parentWidget()) win = wxWindow::QtRetrieveWindowPointer(q);
  for (wxWindow* w = win; w && !w->IsTopLevel(); w = w->GetParent()) {
    const std::string n = typeid(*w).name();
    if (n.find("DashboardWindow") != std::string::npos ||
        n.find("TacticsWindow") != std::string::npos)
      return w;
  }
  return nullptr;
}

bool ocpnios_InstrumentMenuShortcut(QMenu* menu) {
  if (!menu) return false;
  wxWindow* panel = InstrumentPanelAt(menu->property("ocpnios_menu_at").toPoint());
  // Tactics opens its menu at the pointer, which after a long press can be elsewhere: then
  // the place of that long press.
  if (!panel) {
    wxWindow* t = InstrumentPanelAt(ocpnios_TacticsPressAt());
    if (t && std::string(typeid(*t).name()).find("TacticsWindow") != std::string::npos) panel = t;
  }
  if (!panel) return false;
  QStringList names;
  for (const char* domain : {"opencpn-dashboard_pi", "opencpn-tactics_pi", "opencpn"})
    names << Q(wxGetTranslation("Preferences...", domain));
  names << "Preferences...";
  bool found = false;
  for (QAction* a : menu->actions()) {
    QString t = a->text();
    t.remove('&');
    if (a->isEnabled() && names.contains(t.trimmed())) found = true;
  }
  if (!found) return false;
  // The menu's exec() is running: its loop and anything inside it are at this level.
  const int menuLevel = QThread::currentThread()->loopLevel();
  QPointer<QMenu> pm(menu);
  QTimer::singleShot(0, qApp, [pm] {
    if (pm) pm->close();
  });
  // Preferences already open (the quick screen covers only the lower half, and the panel
  // above it can be pressed again): no second one over it, which stacked two sheets.
  for (wxWindow* w : wxTopLevelWindows)
    if (PrefsDialog(w) && w->IsShown()) return true;
  OpenInstrumentPrefs(wxWeakRef<wxWindow>(panel), menuLevel, g_prefsOpened);
  return true;
}

// Called at the start of ocpnios_FitToWidth (fit_width.cpp), before its first pass:
// grids of pickers become form rows and long buttons leave their grids, so that pass
// lays out rows instead of stacking or turning them into list rows.
void ocpnios_DashboardPrefsEarly(wxWindow* root) {
  auto* d = root ? dynamic_cast<wxDialog*>(wxGetTopLevelParent(root)) : nullptr;
  QWidget* top = d ? d->GetHandle() : nullptr;
  if (!top || top->property("ocpnios_dashearly").isValid()) return;
  top->setProperty("ocpnios_dashearly", true);
  const bool prefs = PrefsDialog(d);
  wxWindow* owner = d->GetParent() ? wxGetTopLevelParent(d->GetParent()) : nullptr;
  const bool sub = owner && owner != d && owner->GetHandle() &&
                   owner->GetHandle()->findChild<QObject*>("ocpnios_dashprefs", Qt::FindDirectChildrenOnly);
  // The quick screen's own use of "Add instrument" (AutoAdd): out of sight.
  if (sub && AutoSub()) {
    top->setWindowOpacity(0.0);
    return;
  }
  if (prefs) {
    Prefs probe(nullptr);
    if (!Find(d, &probe)) return;
    // Out of sight until Build has made its first screen: the plugin's own page
    // (tabs, its list of dashboards) showed for a moment first. Shown again by
    // Build, or after a while if Build does not come.
    top->setWindowOpacity(0.0);
    QPointer<QWidget> shown(top);
    QTimer::singleShot(1500, qApp, [shown] {
      if (shown) shown->setWindowOpacity(1.0);
    });
    for (size_t p = 1; p < probe.nb->GetPageCount(); p++) {
      PickerRows(probe.nb->GetPage(p), true);
      ButtonsOutOfGrids(probe.nb->GetPage(p));
      ThreeColumnRows(probe.nb->GetPage(p));
      SwitchGridsOneColumn(probe.nb->GetPage(p));
    }
    // The book as wide as the sheet from the start: wx made it as wide as its widest
    // page, and FitToWidth then stacked the Units rows (label above value).
    if (wxWindow* scroll = probe.nb->GetParent()) {
      const int w = scroll->GetClientSize().x - 4;
      if (w > 100) {
        probe.nb->SetMinSize(wxSize(w, -1));
        probe.nb->SetMaxSize(wxSize(w, -1));
      }
    }
  } else if (sub) {
    // The edit dialog: its "label | picker" grid in a card of rows.
    wxSizer* main = d->GetSizer();
    wxFlexGridSizer* grid = nullptr;
    if (main)
      for (wxSizerItem* it : main->GetChildren())
        if (auto* g = it->IsSizer() ? dynamic_cast<wxFlexGridSizer*>(it->GetSizer()) : nullptr;
            g && g->GetCols() == 2)
          grid = g;
    bool pickers = false;
    if (grid)
      for (wxSizerItem* it : grid->GetChildren())
        if (it->IsWindow() && IsPicker(it->GetWindow())) pickers = true;
    if (!pickers) return;
    size_t at = 0;
    for (wxSizerItem* it : main->GetChildren()) {
      if (it->GetSizer() == grid) break;
      at++;
    }
    main->Detach(grid);
    wxStaticBoxSizer* card = PlainCard(d);
    main->Insert(at, card, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);
    card->Add(grid, 0, wxEXPAND | wxALL, 4);
    PickerRows(d);
    // The plugin's title is not marked for translation ("Edit Instrument", wxT).
    if (ClassIs(d, "EditDialog")) d->SetTitle(wxString::FromUTF8(IosTerm("Edit Instrument", "Instrument wijzigen")));
    d->Layout();
  }
}

// Called at the end of ocpnios_FitToWidth (fit_width.cpp) for every sheet.
void ocpnios_DashboardPrefsForm(wxWindow* root) {
  auto* d = root ? dynamic_cast<wxDialog*>(wxGetTopLevelParent(root)) : nullptr;
  QWidget* top = d ? d->GetHandle() : nullptr;
  if (!top) return;
  if (auto* p = static_cast<Prefs*>(top->findChild<QObject*>("ocpnios_dashprefs", Qt::FindDirectChildrenOnly))) {
    // Again after a rotation: the screen as it was.
    QPointer<Prefs> pp(p);
    QTimer::singleShot(0, p, [pp] {
      if (pp) pp->Go(pp->screen, pp->page);
    });
    return;
  }
  if (top->property("ocpnios_notdashprefs").toBool()) return;
  // A dialog opened from the preferences (Add instrument, Edit).
  if (wxWindow* owner = d->GetParent() ? wxGetTopLevelParent(d->GetParent()) : nullptr;
      owner && owner != d && owner->GetHandle() &&
      owner->GetHandle()->findChild<QObject*>("ocpnios_dashprefs", Qt::FindDirectChildrenOnly)) {
    wxWeakRef<wxDialog> wd(d);
    QTimer::singleShot(0, top, [wd] {
      if (wd) SubDialog(wd.get());
    });
    return;
  }
  if (!PrefsDialog(d)) {
    top->setProperty("ocpnios_notdashprefs", true);
    return;
  }
  auto* p = new Prefs(top);
  if (!Find(d, p)) {
    delete p;
    top->setProperty("ocpnios_notdashprefs", true);
    return;
  }
  p->rootTitle = top->windowTitle();
  // After the plugin's own selection of the first dashboard (a CallAfter in its
  // constructor) and after the sheet's header exists.
  QPointer<Prefs> pp(p);
  QTimer::singleShot(0, p, [pp] {
    if (pp) pp->Build();
  });
}

#endif  // __OCPN__IOS__

void ocpnios_RegisterTacticsOverlay(int (*overlay)(int which, int on)) {
  g_tacticsOverlay = overlay;
}

// Own tests only (test_actions_ios.cpp): Layout and Done in the open quick screen of a
// Dashboard or Tactics panel (OCI-117).
bool ocpnios_TestQuickLayout(int style) {
  for (QWidget* w : QApplication::topLevelWidgets())
    if (auto* p = static_cast<Prefs*>(w->findChild<QObject*>("ocpnios_dashprefs", Qt::FindDirectChildrenOnly)))
      return p->TestLayout(style);
  return false;
}
