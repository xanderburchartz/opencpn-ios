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

#include <QAbstractItemModel>
#include <QIcon>
#include <QPixmap>
#include <QImage>
#include <QStyle>
#include <QApplication>
#include <QBoxLayout>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScroller>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTimer>
#include <QTreeView>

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
  QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override {
    return QSize(100, RowHeight());
  }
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
  QFont f = o.font;
  f.setPixelSize(ocpnios_TextPx(17));
  f.setWeight(QFont::Normal);
  p->setFont(f);
  const QColor fg = ocpnios_UiNight() ? QColor(200, 200, 204)
                    : dark            ? QColor(Qt::white)
                                      : QColor(Qt::black);
  p->setPen(fg);
  const QRect tr(x, r.top(), std::max(10, right - x), r.height());
  p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
              QFontMetrics(f).elidedText(i.data().toString(), Qt::ElideRight, tr.width()));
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
    const int valueW = std::max(r.value->GetMinSize().x, r.value->GetBestSize().x);
    const int room = width - 64 - valueW - 8;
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
  const int room = std::max(160, page->GetParent()->GetClientSize().x - 64 - 70);
  for (wxWindow* c : page->GetChildren()) {
    auto* cb = dynamic_cast<wxCheckBox*>(c);
    if (!cb || cb->GetLabel().Contains("\n")) continue;
    const wxString text = cb->GetLabel();
    const wxString out = WrapText(cb, text, room);
    if (out != text) {
      cb->SetLabel(out);
      cb->InvalidateBestSize();
    }
  }
}

void PressOk(wxDialog* d) {
  if (auto* ok = dynamic_cast<wxButton*>(d->FindWindow(wxID_OK))) Send(ok);
}

// The dialogs opened from the preferences: "Add instrument" (a list; a tap adds the
// instrument, as an iOS picker, instead of a blue selection bar and Done) and an
// instrument's "Edit" (fonts and colours: one card of rows instead of a bare grid).
void SubDialog(wxDialog* d) {
  QWidget* top = d->GetHandle();
  if (!top || top->property("ocpnios_dashsub").toBool()) return;
  top->setProperty("ocpnios_dashsub", true);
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

class Prefs : public QObject {
 public:
  enum Screen { kRoot, kDetail, kPage };

  Prefs(QWidget* top) : QObject(top), m_top(top) { setObjectName("ocpnios_dashprefs"); }
  // The plugin rebuilds the instrument panes when the dialog closes; a new instrument
  // stayed black until its next data (Position without a fix: until a restart). Every
  // visible window is painted once more after that.
  ~Prefs() override {
    if (!m_top) return;  // the probe in ocpnios_DashboardPrefsEarly
    QTimer::singleShot(300, qApp, [] {
      for (QWidget* t : QApplication::topLevelWidgets()) {
        if (!t->isVisible()) continue;
        t->update();
        for (QWidget* c : t->findChildren<QWidget*>())
          if (c->isVisible()) c->update();
      }
    });
  }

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
    Go(kRoot, 0);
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
    QObject::connect(m_back, &QPushButton::clicked, this, [this] { Go(kRoot, 0); });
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
    for (auto& b : m_rootButtons)
      if (b) b->setVisible(root);
    if (m_back) m_back->setVisible(!root);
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
    m_edit->setText(editing ? Q(wxGetTranslation("Done", "opencpn")) : EditText());
    m_edit->setProperty("ocpnios_prominent", editing);
    m_edit->style()->unpolish(m_edit);
    m_edit->style()->polish(m_edit);
  }

  // Lists as high as their rows, then the sheet again.
  void Relayout() {
    if (!Alive()) return;
    if (wxWindow* scroll = nb->GetParent()) WrapFormRows(scroll->GetClientSize().x - 4);
    FixChoiceRows();
    FixPickers();  // FitToWidth gives buttons on a card a grey fill
    const int h = RowHeight();
    for (wxListCtrl* l : {panels.get(), inst.get(), nav.get()}) {
      if (!l) continue;
      const int n = l->GetItemCount();  // none: no empty row above "+ Add"
      l->SetMinSize(wxSize(80, n ? n * h + 2 : 0));
      l->SetMaxSize(wxSize(-1, n ? n * h + 2 : 0));
      if (QTreeView* v = ViewOf(l)) v->viewport()->update();
    }
    if (m_edit && screen == kDetail) m_edit->setVisible(inst && inst->GetItemCount() > 0);
    if (instRows && inst && inst->GetItemCount() == 0 && instRows->Edit()) {
      instRows->SetEdit(false);
      SetEditLabel(false);
    }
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
    Select(inst, from);
    for (int k = from; k > to; k--) Send(bUp.get());
    for (int k = from; k < to; k++) Send(bDown.get());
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
  if (prefs) {
    Prefs probe(nullptr);
    if (!Find(d, &probe)) return;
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
