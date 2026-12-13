// Wide tables in plugin windows as iOS list rows (round 9 of the review: Weather
// Routing's positions and routings, and other plugins). A wxListCtrl in report mode
// with more columns than fit on the screen was a desktop table that ran off the right
// edge, with a horizontal scroll bar and a blue frame around the selected cell. On iOS
// such a list is one row per item: the name, and the other columns in grey under it,
// as in the Route & Mark Manager (route_manager_ios.cpp). Only lists that do not fit;
// a list with its own delegate (Route & Mark Manager, catalogue list) is left alone.
// The view and its model stay the plugin's: selection, taps and its buttons work as
// before.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <vector>

#include <wx/datetime.h>
#include <wx/intl.h>

#include <QAbstractItemModel>
#include <QDateTime>
#include <QApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QHeaderView>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeView>
#include <QBrush>
#include <QIcon>
#include <QMouseEvent>
#include <QImage>
#include <QPixmap>


#include "color_scheme.h"  // ocpnios_UiLook

#include "ios_datetime.h"  // ocpnios_FormatDateTime, ocpnios_FormatDate

int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)
QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm
// Weather Routing's State column (wr_progress_ios.cpp, opencpn-ios #8).
bool ocpnios_WrStateColumn(const QString& head);
int ocpnios_WrState(const QString& v, int* pct, QString* label);
QColor ocpnios_WrStateColour(int kind);
void ocpnios_WrDrawState(QPainter* p, const QRectF& r, int kind, int pct, const QColor& c);

// A date as a list gives it ("2026-11-12 20:01", Download Charts) in the order and form of
// the iOS region and in the time zone chosen under Units (testers, build 13); anything else
// as it is. Assumed: such a list shows the device's local time, as the chart downloader
// formats its catalogue dates (chartdldr_pi.cpp, wxDateTime::Format without a zone). A day
// without a time is that day, without a zone (as local midnight shown in UTC it was the
// day before in the Netherlands; review 2, B1). Cheap check first: this runs in paint.
QString ocpnios_ListDate(const QString& v) {
  const bool dateLike = (v.size() == 10 || v.size() == 16 || v.size() == 19) &&
                        v.at(4) == '-' && v.at(7) == '-' && v.at(0).isDigit();
  if (!dateLike) return v;
  if (v.size() == 10) {
    const QDate d = QDate::fromString(v, "yyyy-MM-dd");
    if (!d.isValid()) return v;
    const wxString out = ocpnios_FormatDate(d.year(), d.month(), d.day(), 0);
    return QString::fromUtf8(out.utf8_str().data());
  }
  for (const char* f : {"yyyy-MM-dd HH:mm", "yyyy-MM-dd HH:mm:ss"}) {
    const QDateTime d = QDateTime::fromString(v, f);
    if (d.isValid())
      return QString::fromUtf8(
          ocpnios_FormatDateTime(wxDateTime((time_t)d.toSecsSinceEpoch()), 'b', false)
              .utf8_str()
              .data());
  }
  return v;
}

namespace {

bool Dark() { return ocpnios_UiLook() != kUiLight; }

constexpr int kIconW = 44;  // tap area of the state column's eye

class TwoLineRows : public QStyledItemDelegate {
 public:
  TwoLineRows(QObject* parent, int title, int icon)
      : QStyledItemDelegate(parent), m_title(title), m_icon(icon) {}
  QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const override {
    const int base = ocpnios_TextPx(56);
    // The grey line gets a second line when it does not fit (OCI-61: with large text
    // Watchdog's "New Alarm" cut every description after a few words).
    return QSize(QStyledItemDelegate::sizeHint(o, i).width(),
                 SubWraps(o, i) ? base + SubFont(o).height() : base);
  }
  static QFontMetrics SubFont(const QStyleOptionViewItem& o) {
    QFont f = o.font;
    f.setPixelSize(ocpnios_TextPx(13));
    return QFontMetrics(f);
  }
  // The values after the title, as the grey line shows them. The Weather Routing state
  // is counted too (OCI-111: with the largest text its routing line was cut); the line
  // shows it only for a failure, so this may give a second line a little early.
  bool SubWraps(const QStyleOptionViewItem& o, const QModelIndex& i) const {
    if (i.column() != m_title) return false;
    const QAbstractItemModel* m = i.model();
    auto* tv = qobject_cast<QTreeView*>(parent());
    if (!m || !tv) return false;
    QStringList parts;
    for (int c = 0; c < m->columnCount(); c++) {
      if (c == m_title || c == m_icon) continue;
      // Weather Routing keeps one line at the standard text size (as before OCI-111).
      if (ocpnios_WrStateColumn(m->headerData(c, Qt::Horizontal).toString()) &&
          ocpnios_TextPx(13) <= 13)
        return false;
      const QString v = ocpnios_ListDate(i.sibling(i.row(), c).data().toString().trimmed());
      if (!v.isEmpty()) parts << v;
    }
    const int w = tv->header()->sectionSize(m_title) - (m_icon >= 0 ? 4 : 12) - 12;
    return w > 40 && SubFont(o).horizontalAdvance(parts.join(QString::fromUtf8("  ·  "))) > w;
  }
  void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override {
    if (i.column() != m_title) {  // the state column: an eye, on or off
      p->fillRect(o.rect, (o.state & QStyle::State_Selected)
                              ? (Dark() ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea))
                              : (Dark() ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white)));
      // A column headed "Visible" (Weather Routing: its image or none) as an eye; any
      // other state column (Watchdog's on/off box) shows its own image.
      const QString head = i.model()->headerData(i.column(), Qt::Horizontal).toString();
      if (head.size() <= 1) {
        const QVariant v = i.data(Qt::DecorationRole);
        QIcon icon = v.typeId() == QMetaType::QIcon ? qvariant_cast<QIcon>(v)
                     : v.typeId() == QMetaType::QPixmap ? QIcon(qvariant_cast<QPixmap>(v))
                     : v.typeId() == QMetaType::QImage ? QIcon(QPixmap::fromImage(qvariant_cast<QImage>(v)))
                                                       : QIcon();
        if (!icon.isNull())
          icon.paint(p, QRect(o.rect.center().x() - 11 + 6, o.rect.center().y() - 11, 22, 22));
        return;
      }
      const bool on = !i.data(Qt::DecorationRole).isNull();
      QImage img = ocpnios_SymbolImage(on ? "eye" : "eye.slash", 17);
      if (!img.isNull()) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const qreal dpr = img.devicePixelRatio();
        QPainter ip(&img);
        ip.setCompositionMode(QPainter::CompositionMode_SourceIn);
        ip.fillRect(img.rect(), on ? QColor(QString(ocpnios_Accent())) : QColor(0x8e, 0x8e, 0x93));
        ip.end();
        img.setDevicePixelRatio(dpr);
        const QSize sz = img.size() / dpr;
        p->drawImage(QPoint(o.rect.center().x() - sz.width() / 2 + 6,
                            o.rect.center().y() - sz.height() / 2),
                     img);
      }
      return;
    }
    p->save();
    const bool sel = o.state & QStyle::State_Selected;
    p->fillRect(o.rect, sel ? (Dark() ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea))
                            : (Dark() ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white)));
    const QRect r = o.rect.adjusted(m_icon >= 0 ? 4 : 12, 7, -12, -7);
    const QModelIndex t = i.sibling(i.row(), m_title);
    QFont f = o.font;
    f.setPixelSize(ocpnios_TextPx(17));
    p->setFont(f);
    QColor fg = ocpnios_UiNight() ? QColor(200, 200, 204)
                : Dark()          ? QColor(Qt::white)
                                  : QColor(Qt::black);
    // A colour the plugin gave the row (Watchdog: red for an alarm that went off).
    const QVariant fv = i.data(Qt::ForegroundRole);
    if (fv.canConvert<QBrush>()) {
      const QColor c = qvariant_cast<QBrush>(fv).color();
      if (c.isValid() && c.saturation() > 80) {
        // Dusk and night: the night filter makes every pixel its grey times the night red,
        // so a pure red would come out almost black. Full brightness and bold instead.
        if (ocpnios_UiNight()) {
          fg = QColor(Qt::white);
          f.setWeight(QFont::DemiBold);
          p->setFont(f);
        } else {
          fg = c;
        }
      }
    }
    // Weather Routing: the routing's state on the title line, at the right, with a symbol;
    // while computing its progress and a thin bar at the bottom of the row (opencpn-ios #8:
    // the state was the last grey item and ran off the iPhone).
    const QAbstractItemModel* m = i.model();
    int stateCol = -1, kind = 0, pct = 0;
    QString stateText, stateLabel;
    for (int c = 0; m && c < m->columnCount(); c++)
      if (c != m_title && c != m_icon &&
          ocpnios_WrStateColumn(m->headerData(c, Qt::Horizontal).toString())) {
        stateCol = c;
        stateText = i.sibling(i.row(), c).data().toString().trimmed();
        kind = ocpnios_WrState(stateText, &pct, &stateLabel);
        break;
      }
    QRect titleRect = r;
    if (kind) {
      QFont sf = f;
      sf.setPixelSize(ocpnios_TextPx(15));
      sf.setWeight(kind == 4 ? QFont::Normal : QFont::DemiBold);
      const QColor sc = ocpnios_WrStateColour(kind);
      const QFontMetrics sm(sf);
      const int lineH = QFontMetrics(f).height();
      const int sym = ocpnios_TextPx(15);
      const int tw = sm.horizontalAdvance(stateLabel);
      const int x = r.right() - tw;
      p->setFont(sf);
      p->setPen(sc);
      p->drawText(QRect(x, r.top(), tw + 1, lineH), Qt::AlignRight | Qt::AlignVCenter, stateLabel);
      ocpnios_WrDrawState(p, QRectF(x - sym - ocpnios_TextPx(5), r.top() + (lineH - sym) / 2.0, sym, sym),
                          kind, pct, sc);
      titleRect.setRight(x - sym - ocpnios_TextPx(12));
      if (kind == 1) {
        const qreal h = std::max(2, ocpnios_TextPx(3));
        const QRectF track(r.left(), o.rect.bottom() - h - 1, r.width(), h);
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(Dark() ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea));
        p->drawRoundedRect(track, h / 2, h / 2);
        p->setBrush(sc);
        p->drawRoundedRect(QRectF(track.left(), track.top(), track.width() * std::max(pct, 2) / 100.0, h),
                           h / 2, h / 2);
      }
      p->setFont(f);
    }
    p->setPen(fg);
    p->drawText(titleRect, Qt::AlignLeft | Qt::AlignTop,
                QFontMetrics(f).elidedText(t.data().toString(), Qt::ElideRight, titleRect.width()));
    QStringList parts;
    // A failure keeps its reason ("Land: Failed"), first in the grey line.
    if (kind == 3) parts << stateText;
    for (int c = 0; m && c < m->columnCount(); c++) {
      if (c == m_title || c == m_icon || (kind && c == stateCol)) continue;
      QString v = i.sibling(i.row(), c).data().toString().trimmed();
      v = ocpnios_ListDate(v);
      if (!v.isEmpty()) parts << v;
    }
    f.setPixelSize(ocpnios_TextPx(13));
    f.setWeight(o.font.weight());
    p->setFont(f);
    p->setPen(QColor(0x8e, 0x8e, 0x93));
    const QString sub = parts.join(QString::fromUtf8("  ·  "));
    const QFontMetrics sfm(f);
    if (SubWraps(o, i)) {
      // Two lines at most; what does not fit in two ends in "…".
      QRect two = r;
      two.setTop(r.bottom() - 2 * sfm.height() + 1);
      p->drawText(two, Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap,
                  sfm.elidedText(sub, Qt::ElideRight, 2 * r.width() - sfm.averageCharWidth() * 6));
    } else {
      p->drawText(r, Qt::AlignLeft | Qt::AlignBottom, sfm.elidedText(sub, Qt::ElideRight, r.width()));
    }
    p->restore();
  }

 private:
  int m_title;
  int m_icon;
};

// A first column with images (Weather Routing's eye: a tap there switches the routing
// on or off, by its width) stays as a column of its own.
int IconColumn(QTreeView* tv) {
  // Narrow first column as the plugin set it (Weather Routing: 28 pt), seen before the
  // columns were rearranged.
  if (tv->property("ocpnios_iconcol").isValid()) return tv->property("ocpnios_iconcol").toInt();
  const QAbstractItemModel* m = tv->model();
  for (int r = 0; r < m->rowCount(); r++)
    if (!m->index(r, 0).data(Qt::DecorationRole).isNull()) return 0;
  return -1;
}

// The column that names the row: one headed Name; otherwise the first whose values
// differ between rows (Weather Routing's routings start with "Visible" in every row).
int TitleColumn(QTreeView* tv, int icon) {
  const QAbstractItemModel* m = tv->model();
  const int cols = m->columnCount();
  for (int c = 0; c < cols; c++) {
    if (c == icon) continue;
    const QString h = m->headerData(c, Qt::Horizontal).toString().toLower();
    // Also "Name" in the app's language (Spanish "Nombre").
    if (h.contains("naam") || h.contains("name") ||
        h.contains(QString::fromUtf8(wxString(wxGetTranslation("Name")).Lower().utf8_str().data())))
      return c;
  }
  for (int c = 0; c < cols; c++) {
    if (c == icon) continue;
    QString first;
    bool varies = false;
    for (int r = 0; r < std::min(m->rowCount(), 50); r++) {
      const QString v = m->index(r, c).data().toString();
      if (r == 0) first = v;
      else if (v != first) varies = true;
    }
    if (varies && !first.isEmpty()) return c;
  }
  return icon == 0 ? 1 : 0;
}

// The state column is noted with the header text of column 0: a plugin that changes its
// columns (Weather Routing with "Visible" switched off) gets it judged again.
void MarkIconColumn(QTreeView* tv) {
  tv->setProperty("ocpnios_iconcol", 0);
  tv->setProperty("ocpnios_iconhead",
                  tv->model()->headerData(0, Qt::Horizontal).toString());
}

void ApplyNow(QTreeView* tv);
void Apply(QTreeView* tv) {
  if (!tv) return;
  tv->setProperty("ocpnios_applying", true);
  ApplyNow(tv);
  tv->setProperty("ocpnios_applying", false);
}

// At most one Apply waiting per list: a plugin that inserts its rows one by one (Weather
// Routing reading its file) or refreshes a virtual list (AIS targets) would otherwise
// queue one for every signal.
void Schedule(QTreeView* tv) {
  if (!tv || tv->property("ocpnios_applypending").toBool()) return;
  tv->setProperty("ocpnios_applypending", true);
  QPointer<QTreeView> q(tv);
  QTimer::singleShot(0, tv, [q] {
    if (!q) return;
    q->setProperty("ocpnios_applypending", false);
    Apply(q);
  });
}

// Follow a plain list's model from the first look at it: plugins fill, empty and refill
// their lists (Weather Routing after each computation) and add columns later.
void WatchRows(QTreeView* tv) {
  if (tv->property("ocpnios_rowwatch").toBool()) return;
  tv->setProperty("ocpnios_rowwatch", true);
  QPointer<QTreeView> q(tv);
  auto again = [q] { Schedule(q); };
  QAbstractItemModel* m = tv->model();
  QObject::connect(m, &QAbstractItemModel::modelReset, tv, again);
  QObject::connect(m, &QAbstractItemModel::rowsInserted, tv, again);
  QObject::connect(m, &QAbstractItemModel::rowsRemoved, tv, again);
  QObject::connect(m, &QAbstractItemModel::columnsInserted, tv, again);
}

// Once a list is shown as rows, also follow its header: in Qt a column width set again
// (Weather Routing after every update) shows a hidden column again.
// Not before: a list that is still being set up gets its widths one by one, and judged in
// between, a narrow state column could still be wide.
void WatchColumns(QTreeView* tv) {
  if (tv->property("ocpnios_colwatch").toBool()) return;
  tv->setProperty("ocpnios_colwatch", true);
  QPointer<QTreeView> q(tv);
  QObject::connect(tv->header(), &QHeaderView::sectionResized, tv, [q](int, int, int) {
    if (q && !q->property("ocpnios_applying").toBool()) Schedule(q);
  });
}

void ApplyNow(QTreeView* tv) {
  // Lists with rows of their own: the Route & Mark Manager and the MMSI list
  // (options_ios.cpp), which hides its header itself.
  if (!tv->model() || tv->property("ocpnios_rmlist").toBool() ||
      tv->property("ocpnios_mmsirows").toBool())
    return;
  if (tv->property("ocpnios_iconcol").isValid() &&
      tv->model()->headerData(0, Qt::Horizontal).toString() !=
          tv->property("ocpnios_iconhead").toString())
    tv->setProperty("ocpnios_iconcol", QVariant());
  const bool mine = tv->property("ocpnios_listrows").toBool();
  // A list already shown as rows that gets a narrow state column (again) as its first.
  if (mine && !tv->property("ocpnios_iconcol").isValid() &&
      tv->model()->columnCount() >= 2 && tv->header()->sectionSize(0) <= 40 &&
      TitleColumn(tv, -1) != 0)
    MarkIconColumn(tv);
  if (!mine) {
    // Only a plain list that does not fit.
    if (!tv->itemDelegate() ||
        qstrcmp(tv->itemDelegate()->metaObject()->className(), "QStyledItemDelegate") != 0)
      return;
    // Follow it from the start: a list that gets its columns or rows later (the AIS target
    // list fills a virtual model) is judged again then.
    WatchRows(tv);
    // A narrow first column (a state column: the AIS list's "Trk", Weather Routing's eye) as
    // the plugin set it, seen before anything here changes the header: once an empty list
    // has hidden its header, wx sets the width again (the AIS list opened without targets
    // showed "No" instead of the eye once they came in).
    // Not a name column that is still narrow because wx has not set its width yet (Weather
    // Routing's positions).
    if (!tv->property("ocpnios_iconcol").isValid() && !tv->header()->isHidden() &&
        tv->model()->columnCount() >= 2 && tv->header()->sectionSize(0) <= 40 &&
        TitleColumn(tv, -1) != 0)
      MarkIconColumn(tv);
    if (tv->model()->columnCount() < 2) return;
    if (tv->viewport()->width() < 100) return;
    // An empty list is a white area, as on iOS, not a desktop table header (Weather
    // Routing on a new installation). Once it has rows it is judged as any other list.
    if (tv->model()->rowCount() == 0) {
      if (!tv->header()->isHidden()) {
        tv->header()->hide();
        tv->setProperty("ocpnios_emptyhdr", true);
      }
      return;
    }
    if (tv->property("ocpnios_emptyhdr").toBool()) {
      tv->setProperty("ocpnios_emptyhdr", false);
      tv->header()->show();
    }
    // A list without header: only one with a narrow state column first and two or
    // more values after it (Watchdog's alarms).
    const bool stateList = tv->header()->isHidden() && tv->model()->columnCount() >= 3 &&
                           tv->header()->sectionSize(0) <= 40;
    if (tv->header()->isHidden() && !stateList) return;
    // Wider than the list, or a column whose texts are cut off (Watchdog's "New alarm":
    // "Alerts when boat drifts..." in two columns that just fit).
    bool cut = tv->header()->length() > tv->viewport()->width() + 8;
    const QFontMetrics fm(tv->font());
    for (int c = 0; !cut && c < tv->model()->columnCount(); c++) {
      if (tv->isColumnHidden(c)) continue;
      for (int r = 0; r < std::min(tv->model()->rowCount(), 50); r++)
        if (fm.horizontalAdvance(tv->model()->index(r, c).data().toString()) + 12 >
            tv->header()->sectionSize(c)) {
          cut = true;
          break;
        }
    }
    if (!cut && !stateList) return;
    tv->setProperty("ocpnios_listrows", true);
    WatchColumns(tv);
    if (tv->header()->sectionSize(0) <= 40) {
      MarkIconColumn(tv);
    }
  }
  const int icon = IconColumn(tv);
  const int title = TitleColumn(tv, icon);
  const int key = title * 10 + icon + 1;
  if (!dynamic_cast<TwoLineRows*>(tv->itemDelegate()) || tv->property("ocpnios_title").toInt() != key) {
    tv->setProperty("ocpnios_title", key);
    tv->setItemDelegate(new TwoLineRows(tv, title, icon));
  }
  tv->header()->hide();
  for (int c = 0; c < tv->model()->columnCount(); c++)
    tv->setColumnHidden(c, c != title && c != icon);
  tv->header()->setStretchLastSection(false);
  QHeaderView* h = tv->header();
  for (int c : {icon, title})
    if (c >= 0 && h->sectionResizeMode(c) != QHeaderView::Interactive)
      h->setSectionResizeMode(c, QHeaderView::Interactive);
  // wxQt gives the header a minimum section size of the whole list width (as in the
  // Route & Mark Manager): the state column could not be made narrow.
  const int w = tv->viewport()->width();
  // The state column stays, as wide as a finger: the plugin finds a tap in it by its
  // width (Weather Routing switches a routing on or off there).
  if (h->minimumSectionSize() > 20) h->setMinimumSectionSize(20);
  // A list that draws its state itself (Watchdog's switches, watchdog_ios.cpp) sets the
  // state column's width ("ocpnios_iconw") and keeps room at the right ("ocpnios_rightroom").
  const QVariant iwv = tv->property("ocpnios_iconw");
  const int iw = iwv.isValid() ? iwv.toInt() : kIconW;
  if (icon >= 0 && h->sectionSize(icon) != iw) h->resizeSection(icon, iw);
  const int tw = w - (icon >= 0 ? iw : 0) - tv->property("ocpnios_rightroom").toInt();
  if (tw > 60 && h->sectionSize(title) != tw) h->resizeSection(title, tw);
  // The shown columns first: a hidden column before the name still took its place in
  // wxQt's header and pushed the name to the right.
  if (icon >= 0 && h->visualIndex(icon) != 0) h->moveSection(h->visualIndex(icon), 0);
  const int at = icon >= 0 ? 1 : 0;
  if (h->visualIndex(title) != at) h->moveSection(h->visualIndex(title), at);
  tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  tv->setRootIsDecorated(false);
  if (tv->horizontalScrollBar()->value()) tv->horizontalScrollBar()->setValue(0);
  tv->viewport()->update();
}

class Watch : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Show && ev->type() != QEvent::Resize) return false;
    auto* tv = qobject_cast<QTreeView*>(obj);
    if (!tv) return false;
    // wxQt's list header can get a minimum section size of the whole list width; a
    // first column then pushed the rest out of view (Route & Mark Manager > Marks,
    // Watchdog's only row). Every list: a small minimum.
    if (tv->header()->minimumSectionSize() > 40) tv->header()->setMinimumSectionSize(20);
    // Judged after the event; the model and header are followed from then on (WatchRows).
    Schedule(tv);
    return false;
  }
};

void Install() {
  QMetaObject::invokeMethod(
      qApp, [] { qApp->installEventFilter(new Watch(qApp)); }, Qt::QueuedConnection);
}

}  // namespace

Q_COREAPP_STARTUP_FUNCTION(Install)
