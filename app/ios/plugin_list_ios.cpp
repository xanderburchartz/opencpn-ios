// Options > Plugins as one grouped iOS list (review point 12): the core draws
// every plugin as its own rounded card with a gap (pluginmanager.cpp,
// PluginPanel::OnPaint). On iOS a list is one card with rows and a hairline
// between them, the top and bottom corners rounded. Painted here over the
// panel's own paint, so the core keeps its desktop look.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <fstream>
#include <map>
#include <functional>
#include <string>
#include <vector>

#include <wx/wx.h>
#include <wx/scrolwin.h>

#include <QCoreApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QVariant>
#include <QWidget>
#include <QTreeView>
#include <QHeaderView>
#include <QStyledItemDelegate>
#include <QPushButton>
#include <QStyle>
#include <QStyleOptionButton>
#include <QMouseEvent>
#include <QTabBar>
#include <QTimer>
#include <QApplication>
#include <QPointer>
#include <QDateTime>

#include "color_scheme.h"  // ocpnios_Accent

#include <wx/listctrl.h>
#include <wx/filename.h>
#include <wx/config.h>
#include <wx/weakref.h>
#include <wx/button.h>

#include "pluginmanager.h"
#include "navutil.h"  // pConfig

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

wxColour ocpnios_PluginPageBg();  // plugins_ios.cpp
bool ocpnios_PluginRowsActive(wxWindow* page);  // plugin_rows_ios.cpp
void ocpnios_SwipeActionLook(QPushButton* b, const char* symbol, const char* colour);  // glass_nav.cpp
void ocpnios_KeepColour(QWidget* w, const QColor& c);  // glass_nav.cpp
void ocpnios_RoundCorners(QWidget* w, int radius);  // glass_nav.cpp
wxColour ocpnios_PluginCardBg();  // plugins_ios.cpp
int ocpnios_TextPx(int px);  // ios_look.mm (Dynamic Type)
wxString ocpnios_DisplayPath(const wxString& path);  // display_path.cpp
bool ocpnios_PluginHasToolbarButton(const wxString& commonName);  // toolbar_ios.cpp
bool ocpnios_PluginToolbarShown(const wxString& commonName);      // toolbar_ios.cpp
void ocpnios_SetPluginToolbarShown(const wxString& commonName, bool shown);

QString ocpnios_ListDate(const QString& v);  // list_rows_ios.cpp
wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

int ocpnios_CatalogueFetchRow(double* frac, bool* reading);  // chartdldr_ios.cpp (OCI-220)

namespace {
// The number of charts downloaded from catalogue `row`: the entries of the plugin's
// chartdldr_pi.dat in that catalogue's folder (ChartSource::LoadUpdateData reads the same
// file). The folder from the saved setting "name|url|dir|..." by row: the plugin fills the
// list in the order of its sources, from that setting, unsorted (wxListCtrl without
// wxLC_SORT_*, no SortItems; ChartDldrPanel::FillFromFile). -1 when it is not known.
int DownloadedCharts(int row) {
  wxConfigBase* cfg = pConfig;
  if (!cfg || row < 0) return -1;
  wxString v;
  if (!cfg->Read("/Settings/ChartDnldr/ChartSources", &v) || v.empty()) return -1;
  const wxArrayString parts = wxSplit(v, '|', '\0');
  const size_t at = size_t(row) * 3 + 2;
  if (at >= parts.size()) return -1;
  wxFileName fn(parts[at], "chartdldr_pi.dat");
  if (!fn.FileExists()) return 0;
  // Read again only when the file changed (a download, a fetch): the list is painted
  // often. "<file> <time>" per line, as ChartSource::LoadUpdateData reads it.
  struct Seen {
    time_t when = 0;
    int n = 0;
  };
  static std::map<wxString, Seen> s_seen;
  const time_t when = fn.GetModificationTime().GetTicks();
  Seen& seen = s_seen[fn.GetFullPath()];
  if (seen.when == when && when != 0) return seen.n;
  std::ifstream in(fn.GetFullPath().fn_str());
  std::string key;
  long value;
  int n = 0;
  while (in >> key >> value) n++;
  seen = {when, n};
  return n;
}
}  // namespace

namespace {

QColor Q(const wxColour& c) { return QColor(c.Red(), c.Green(), c.Blue()); }

bool Dark() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}

constexpr int kSide = 5;     // as the core card: 5 pt from the list edge
constexpr int kRadius = 24;  // as the other iOS cards (iOS 26)

// Position of a panel among the shown panels of its list: first and last get
// the rounded corners, all but the last a line at the bottom.
void Place(wxWindow* panel, bool* first, bool* last) {
  *first = *last = true;
  wxWindow* list = panel->GetParent();
  if (!list || !list->GetSizer()) return;
  std::vector<wxWindow*> shown;
  for (wxSizerItem* it : list->GetSizer()->GetChildren())
    if (it->IsWindow() && it->GetWindow()->IsShown()) shown.push_back(it->GetWindow());
  if (shown.empty()) return;
  *first = shown.front() == panel;
  *last = shown.back() == panel;
}

// Left edge of the texts in a row: the separator starts there, as in iOS.
int TextLeft(wxWindow* panel) {
  int x = -1;
  for (wxWindow* c : panel->GetChildren())
    if (dynamic_cast<wxStaticText*>(c) && c->IsShown() && c->GetHandle()) {
      const int cx = c->GetHandle()->mapTo(panel->GetHandle(), QPoint(0, 0)).x();
      x = x < 0 ? cx : std::min(x, cx);
    }
  return x < 0 ? 16 : x;
}

class RowPaint : public QObject {
public:
  explicit RowPaint(QObject* parent) : QObject(parent) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Paint) return false;
    auto* w = qobject_cast<QWidget*>(obj);
    wxWindow* panel = w ? wxWindow::QtRetrieveWindowPointer(w) : nullptr;
    if (!panel) return false;
    bool first, last;
    Place(panel, &first, &last);
    QPainter p(w);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(w->rect(), Q(ocpnios_PluginPageBg()));
    // A rounded rectangle that runs past the widget where the row continues in
    // the next or previous one: only the outer corners show as rounded.
    QRectF r(kSide, first ? kSide : -2 * kRadius, w->width() - 2 * kSide, 0);
    r.setBottom(last ? w->height() - kSide : w->height() + 2 * kRadius);
    QPainterPath path;
    path.addRoundedRect(r, kRadius, kRadius);
    p.setClipRect(w->rect());
    p.fillPath(path, Q(ocpnios_PluginCardBg()));
    if (!last) {
      QPen pen(Dark() ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8));
      pen.setWidthF(0.6);
      p.setPen(pen);
      const qreal y = w->height() - 0.5;
      p.drawLine(QPointF(TextLeft(panel), y), QPointF(w->width() - kSide, y));
    }
    return true;
  }
};

// A wrapped description ("Plugin voor o-charts-kaarten voor\nOpenCPN") kept the
// height of one line and its second line was cut off: as high as its lines.
bool FitLabelHeights(wxWindow* panel) {
  bool changed = false;
  for (wxWindow* c : panel->GetChildren()) {
    auto* st = dynamic_cast<wxStaticText*>(c);
    QWidget* q = st ? st->GetHandle() : nullptr;
    if (!q || !st->IsShown()) continue;
    q->ensurePolished();
    const int lines = st->GetLabel().Freq('\n') + 1;
    const int need = QFontMetrics(q->font()).lineSpacing() * lines + 4;
    if (st->GetMinSize().y < need) {
      st->SetMinSize(wxSize(st->GetMinSize().x, need));
      changed = true;
    }
  }
  return changed;
}

// Chart downloader (chartdldr_pi), list of catalogues (review point 12): a table with
// column headers (Catalog | Released | Local path) and a row of buttons under it. As an
// iOS list: one row per catalogue, its name and under it in grey the date and folder;
// swipe a row to the left for Edit and Delete (they select the row and press the
// plugin's own buttons, which are hidden); a short text when there are none.
QString TrDl(const char* msgid) {
  return QString::fromUtf8(
      wxGetTranslation(wxString::FromUTF8(msgid), "opencpn-chartdldr_pi").utf8_str().data());
}

class CatalogDelegate : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const override {
    return QSize(QStyledItemDelegate::sizeHint(o, i).width(), ocpnios_TextPx(60));
  }
  void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& i) const override {
    p->save();
    // Over the whole row, not only the first column's width (the plugin sets narrow
    // columns; the other two are hidden).
    QStyleOptionViewItem o = opt;
    if (auto* v = qobject_cast<QAbstractItemView*>(parent()))
      o.rect.setRight(std::max(o.rect.right(), v->viewport()->width() - 1));
    const bool sel = o.state & QStyle::State_Selected;
    // The card's rounded corners on its first and last row (with the list as high as its
    // rows a layer over it did not follow).
    {
      const int rows = i.model() ? i.model()->rowCount() : 1;
      const bool first = i.row() == 0, last = i.row() == rows - 1;
      p->fillRect(o.rect, Dark() ? QColor(0, 0, 0) : QColor(0xf2, 0xf2, 0xf7));
      QRectF card = o.rect;
      if (!first) card.setTop(card.top() - 40);
      if (!last) card.setBottom(card.bottom() + 40);
      QPainterPath path;
      path.addRoundedRect(card, 24, 24);
      p->setRenderHint(QPainter::Antialiasing);
      p->setClipRect(o.rect);
      p->fillPath(path, sel ? (Dark() ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea))
                            : Q(ocpnios_PluginCardBg()));
      p->setClipping(false);
    }
    QFont f = o.font;
    f.setPixelSize(ocpnios_TextPx(17));
    p->setFont(f);
    p->setPen(Dark() ? QColor(Qt::white) : QColor(Qt::black));
    const QRect r = o.rect.adjusted(14, 8, -36, -8);
    // Being fetched (OCI-220): a ring that fills in place of the chevron, a square in it to
    // stop, as a chart's download; then "Reading charts" under the name.
    double fetchFrac = -1;
    bool fetchReading = false;
    const bool fetching = ocpnios_CatalogueFetchRow(&fetchFrac, &fetchReading) == i.row();
    if (fetching && !fetchReading) {
      const QColor accent(ocpnios_Accent());
      const QRectF rr(o.rect.right() - 30, o.rect.center().y() - 11, 22, 22);
      p->setRenderHint(QPainter::Antialiasing);
      p->setPen(QPen(Dark() ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea), 3));
      p->drawEllipse(rr);
      p->setPen(QPen(accent, 3, Qt::SolidLine, Qt::RoundCap));
      if (fetchFrac >= 0) {
        p->drawArc(rr, 90 * 16, -int(360 * 16 * fetchFrac));
      } else {
        const int start = int(QDateTime::currentMSecsSinceEpoch() / 3) % 360;
        p->drawArc(rr, -start * 16, 90 * 16);
      }
      p->fillRect(QRectF(rr.center().x() - 3, rr.center().y() - 3, 6, 6), accent);
      p->setFont(f);
      p->setPen(Dark() ? QColor(Qt::white) : QColor(Qt::black));
    } else if (!fetching) {
    // A chevron: a tap opens the catalogue (chartdldr_ios.cpp).
    {
      QFont cf = o.font;
      cf.setPixelSize(ocpnios_TextPx(22));
      p->setFont(cf);
      p->setPen(Dark() ? QColor(0x5a, 0x5a, 0x5e) : QColor(0xc4, 0xc4, 0xc7));
      p->drawText(QRect(o.rect.right() - 30, o.rect.top(), 20, o.rect.height()), Qt::AlignCenter,
                  QString::fromUtf8("\u203a"));
      // Back to the name's font and colour.
      p->setFont(f);
      p->setPen(Dark() ? QColor(Qt::white) : QColor(Qt::black));
    }
    }
    // Under the name what a user looks for: how many charts were downloaded and the date
    // of the catalogue (build 13 work version: the folder path said little, and
    // "(Please update first)" read as a desktop message; the app fetches a catalogue
    // itself when it opens). Neither known: the name alone, centred.
    const QString released = i.sibling(i.row(), 1).data().toString().trimmed();
    QString sub = released.startsWith('(') ? QString() : ocpnios_ListDate(released);
    const int n = DownloadedCharts(i.row());
    if (n > 0) {
      const QString count =
          n == 1 ? QString::fromUtf8(ocpnios_Tr("1 chart", "1 kaart").utf8_str().data())
                 : QString::fromUtf8(ocpnios_Tr("%1 charts", "%1 kaarten").utf8_str().data()).arg(n);
      sub = sub.isEmpty() ? count : count + QString::fromUtf8("  \u00b7  ") + sub;
    }
    if (fetching && fetchReading)
      sub = QString::fromUtf8(ocpnios_Tr("Reading charts", "Kaarten inlezen").utf8_str().data());
    p->drawText(r, Qt::AlignLeft | (sub.isEmpty() ? Qt::AlignVCenter : Qt::AlignTop),
                QFontMetrics(f).elidedText(i.data().toString(), Qt::ElideRight, r.width()));
    f.setPixelSize(ocpnios_TextPx(13));
    p->setFont(f);
    p->setPen(QColor(0x8e, 0x8e, 0x93));
    p->drawText(r, Qt::AlignLeft | Qt::AlignBottom,
                QFontMetrics(f).elidedText(sub, Qt::ElideRight, r.width()));
    // A separator between rows, not under the last one (it ran past the rounded corner).
    if (i.model() && i.row() < i.model()->rowCount() - 1) {
      QPen pen(Dark() ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8));
      pen.setWidthF(0.6);
      p->setPen(pen);
      p->drawLine(QPointF(o.rect.left() + 14, o.rect.bottom() + 0.5),
                  QPointF(o.rect.right(), o.rect.bottom() + 0.5));
    }
    p->restore();
  }
};

class CatalogSwipe : public QObject {
public:
  CatalogSwipe(wxListCtrl* lc, QTreeView* tv, wxButton* edit, wxButton* del)
      : QObject(tv->viewport()), m_lc(lc), m_tv(tv), m_edit(edit), m_del(del) {
    QWidget* vp = tv->viewport();
    vp->setProperty("ocpnios_hswipe", true);
    vp->installEventFilter(this);
    auto make = [vp](const QString& text, const char* colour) {
      auto* b = new QPushButton(text, vp);
      b->setStyleSheet(QString("QPushButton { background: %1; color: white; border: none;"
                               " border-radius: 0px; font-weight: 600; padding: 0px 12px;"
                               " min-width: 0px; min-height: 0px; }").arg(colour));
      ocpnios_SwipeActionLook(b, QString(colour) == "#ff3b30" ? "trash" : "pencil", colour);
      b->hide();
      return b;
    };
    QString editText = m_edit ? QString::fromUtf8(m_edit->GetLabel().utf8_str().data())
                              : QString();
    while (editText.endsWith('.') || editText.endsWith(QChar(0x2026))) editText.chop(1);
    m_bEdit = make(editText, "#8e8e93");
    m_bDel = make(QString::fromUtf8(m_del ? m_del->GetLabel().utf8_str().data() : ""),
                  "#ff3b30");
    QObject::connect(m_bEdit, &QPushButton::clicked, [this] { Press(m_edit); });
    QObject::connect(m_bDel, &QPushButton::clicked, [this] { Press(m_del); });
  }

protected:
  bool eventFilter(QObject*, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::MouseButtonPress: {
        m_press = static_cast<QMouseEvent*>(ev)->position();
        m_tracking = true;
        if (m_row >= 0 && !m_bDel->geometry().contains(m_press.toPoint()) &&
            !m_bEdit->geometry().contains(m_press.toPoint())) {
          Close();
          m_tracking = false;
          return true;
        }
        return false;
      }
      case QEvent::MouseMove: {
        if (!m_tracking) return false;
        const QPointF d = static_cast<QMouseEvent*>(ev)->position() - m_press;
        if (d.x() < -30 && std::abs(d.x()) > 2 * std::abs(d.y())) {
          m_tracking = false;
          // The row at the left edge: the one column is narrower than the row drawn
          // over the full width (CatalogDelegate).
          Open(m_tv->indexAt(QPoint(5, int(m_press.y()))).row());
          return true;
        }
        return false;
      }
      case QEvent::MouseButtonRelease:
        m_tracking = false;
        return false;
      default:
        return false;
    }
  }

private:
  void Open(int row) {
    if (row < 0) return;
    m_row = row;
    const QRect r = m_tv->visualRect(m_tv->model()->index(row, 0));
    const int vw = m_tv->viewport()->width();
    const int wd = m_bDel->sizeHint().width() + 8, we = m_bEdit->sizeHint().width() + 8;
    m_bDel->setGeometry(vw - wd, r.top(), wd, r.height());
    m_bEdit->setGeometry(vw - wd - we, r.top(), we, r.height());
    m_bDel->show();
    m_bDel->raise();
    if (m_edit) {
      m_bEdit->show();
      m_bEdit->raise();
    }
  }
  void Close() {
    m_row = -1;
    m_bDel->hide();
    m_bEdit->hide();
  }
  void Press(wxButton* b) {
    const int row = m_row;
    Close();
    if (!b || row < 0) return;
    // Select only this catalogue, then the plugin's own button (Delete asks itself).
    wxWeakRef<wxListCtrl> lc(m_lc);
    wxWeakRef<wxButton> wb(b);
    QTimer::singleShot(0, qApp, [lc, wb, row] {
      if (!lc || !wb) return;
      for (long i = 0; i < lc->GetItemCount(); i++)
        lc->SetItemState(i, i == row ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
      wxCommandEvent click(wxEVT_BUTTON, wb->GetId());
      click.SetEventObject(wb.get());
      wb->GetEventHandler()->ProcessEvent(click);
    });
  }
  wxListCtrl* m_lc;
  QTreeView* m_tv;
  wxButton *m_edit, *m_del;
  QPushButton *m_bEdit, *m_bDel;
  QPointF m_press;
  bool m_tracking = false;
  int m_row = -1;
};

void CatalogList(wxWindow* page) {
  const QString cat = TrDl("Catalog");
  std::vector<wxListCtrl*> lists;
  std::vector<wxButton*> buttons;
  std::function<void(wxWindow*)> find = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (auto* lc = dynamic_cast<wxListCtrl*>(c)) {
        wxListItem col;
        col.SetMask(wxLIST_MASK_TEXT);
        if (lc->GetColumnCount() >= 3 && lc->GetColumn(0, col) &&
            QString::fromUtf8(col.GetText().utf8_str().data()) == cat)
          lists.push_back(lc);
      }
      if (auto* b = dynamic_cast<wxButton*>(c)) buttons.push_back(b);
      find(c);
    }
  };
  find(page);
  for (wxListCtrl* lc : lists) {
    auto* tv = qobject_cast<QTreeView*>(lc->GetHandle());
    if (!tv || tv->property("ocpnios_cataloglist").toBool()) continue;
    tv->setProperty("ocpnios_cataloglist", true);
    // The plugin's Delete and Edit buttons, next to this list.
    wxButton *del = nullptr, *edit = nullptr;
    // Without "..." on both sides: the action rows (fit_width.cpp) already took it off.
    auto bare = [](QString t) {
      t = t.trimmed();
      while (t.endsWith('.') || t.endsWith(QChar(0x2026))) t.chop(1);
      return t.trimmed();
    };
    const QString delText = bare(TrDl("Delete")), editText = bare(TrDl("Edit..."));
    for (wxButton* b : buttons) {
      if (b->GetParent() != lc->GetParent()) continue;
      const QString l = bare(QString::fromUtf8(b->GetLabel().utf8_str().data()));
      if (l == delText) del = b;
      if (l == editText) edit = b;
    }
    // The heading above the list as a grey section header, on the card's text edge.
    for (wxWindow* c : lc->GetParent()->GetChildren())
      if (auto* st = dynamic_cast<wxStaticText*>(c))
        if (QString::fromUtf8(st->GetLabel().utf8_str().data()) == TrDl("Chart Catalogs Available")) {
          st->SetForegroundColour(wxColour(0x6d, 0x6d, 0x72));
          // Also after a change of light/dark mode (the sheet's look set it to black).
          ocpnios_KeepColour(st->GetHandle(), QColor(0x6d, 0x6d, 0x72));
          if (wxSizer* cs = st->GetContainingSizer())
            if (wxSizerItem* si = cs->GetItem(st)) {
              si->SetFlag(si->GetFlag() | wxLEFT);
              si->SetBorder(std::max(si->GetBorder(), 16));
            }
        }
    tv->header()->hide();
    tv->setColumnHidden(1, true);
    tv->setColumnHidden(2, true);
    // The one visible column over the full width (the plugin sets widths for three).
    tv->header()->setStretchLastSection(false);
    tv->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tv->setItemDelegate(new CatalogDelegate(tv));
    tv->setUniformRowHeights(true);
    tv->setRootIsDecorated(false);
    tv->setStyleSheet("QTreeView { border: none; }");
    ocpnios_RoundCorners(tv, 24);  // iOS 26 card corners (glass_nav.cpp)
    if (del) del->Hide();
    if (edit) edit->Hide();
    if (del) new CatalogSwipe(lc, tv, edit, del);
    // Empty list: a short text.
    auto* hint = new QLabel(tv->viewport());
    hint->setText(QString::fromUtf8(ocpnios_Tr("No catalogues", "Geen catalogi").utf8_str().data()));
    hint->setAlignment(Qt::AlignCenter);
    hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    hint->setStyleSheet(QString("QLabel { color: #8e8e93; background: transparent; font-size: %1px; }").arg(ocpnios_TextPx(17)));
    QPointer<QTreeView> v(tv);
    QPointer<QLabel> h(hint);
    auto update = [v, h]() {
      if (!v || !h) return;
      h->setGeometry(v->viewport()->rect());
      h->setVisible(!v->model() || v->model()->rowCount() == 0);
    };
    auto* t = new QTimer(hint);
    QObject::connect(t, &QTimer::timeout, hint, update);
    t->start(1000);
    update();
    if (lc->GetParent()) lc->GetParent()->Layout();
  }
  // Tab names of the downloader ("Select Catalog...", "Download Charts..."): no "...".
  if (QWidget* q = page->GetHandle())
    for (QTabBar* tb : q->findChildren<QTabBar*>())
      for (int i = 0; i < tb->count(); i++) {
        QString t = tb->tabText(i);
        bool cut = false;
        while (t.endsWith("...") || t.endsWith(QChar(0x2026))) {
          t.chop(t.endsWith("...") ? 3 : 1);
          cut = true;
        }
        if (cut) tb->setTabText(i, t.trimmed());
      }
}

// The text of the first button in a row of buttons ("Preferences") starts at the
// texts above it, as in an iOS cell (the core puts the button 2 px in, the texts 5 px).
bool AlignPrefButton(wxWindow* panel) {
  for (wxWindow* k : panel->GetChildren()) {
    auto* b = dynamic_cast<wxButton*>(k);
    auto* qb = b && b->IsShown() ? qobject_cast<QPushButton*>(b->GetHandle()) : nullptr;
    wxSizer* line = b ? b->GetContainingSizer() : nullptr;
    if (!qb || !line || line->GetItemCount() == 0) continue;
    wxSizerItem* first = line->GetItem(size_t(0));
    const bool lead = first->GetWindow() == b ||
                      (first->IsSpacer() && line->GetItemCount() > 1 &&
                       line->GetItem(size_t(1))->GetWindow() == b);
    if (!lead) continue;
    QStyleOptionButton opt;
    opt.initFrom(qb);
    opt.text = qb->text();
    const QRect cr = qb->style()->subElementRect(QStyle::SE_PushButtonContents, &opt, qb);
    const int tw = qb->fontMetrics().horizontalAdvance(qb->text());
    const int textX =
        qb->mapTo(panel->GetHandle(), QPoint(0, 0)).x() + cr.x() + (cr.width() - tw) / 2;
    const int diff = TextLeft(panel) - textX;
    const int now = first->IsSpacer() ? first->GetSize().x : 0;
    if (diff == 0 || now + diff < 0) return false;
    if (first->IsSpacer())
      first->AssignSpacer(now + diff, 0);
    else
      line->Insert(0, diff, 0);
    panel->Layout();
    return true;
  }
  return false;
}

class ButtonShowWatch : public QObject {
public:
  ButtonShowWatch(QObject* parent, wxWindow* panel) : QObject(parent), m_panel(panel) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Show && !m_pending) {
      m_pending = true;
      QTimer::singleShot(0, this, [this] {
        m_pending = false;
        if (m_panel && AlignPrefButton(m_panel.get()) && m_panel->GetParent()) {
          m_panel->GetParent()->Layout();
          if (m_panel->GetHandle()) m_panel->GetHandle()->update();
        }
      });
    }
    return false;
  }

private:
  wxWeakRef<wxWindow> m_panel;
  bool m_pending = false;
};

void LookAgain(wxWindow* page);

class ListWatch : public QObject {
public:
  ListWatch(QObject* parent, wxWindow* page) : QObject(parent), m_page(page) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::ChildAdded && !m_pending) {
      m_pending = true;
      QTimer::singleShot(0, this, [this] {
        m_pending = false;
        if (m_page) LookAgain(m_page.get());
      });
    }
    return false;
  }

private:
  wxWeakRef<wxWindow> m_page;
  bool m_pending = false;
};

}  // namespace

// Called after Options laid out a page (options_ios.cpp, IosFitPage).
void ocpnios_PluginListLook(wxWindow* page) {
  std::vector<PluginListPanel*> lists;
  std::function<void(wxWindow*)> find = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (auto* l = dynamic_cast<PluginListPanel*>(c)) lists.push_back(l);
      else find(c);
    }
  };
  find(page);
  CatalogList(page);
  for (PluginListPanel* list : lists) {
    // The iOS list stands in for it (plugin_rows_ios.cpp): it stays hidden.
    if (ocpnios_PluginRowsActive(page)) {
      list->Hide();
      continue;
    }
    bool changed = false;
    // Turning a plugin on or off rebuilds the list (ReloadPluginPanels): new panels with
    // the gaps again. Look again once the new panels are there.
    if (QWidget* lq = list->GetHandle())
      if (!lq->property("ocpnios_listwatch").toBool()) {
        lq->setProperty("ocpnios_listwatch", true);
        lq->installEventFilter(new ListWatch(lq, page));
      }
    // The core puts a 1 mm spacer after every plugin (the gap between the
    // cards); rows of one list follow each other directly.
    if (wxSizer* sz = list->GetSizer())
      for (wxSizerItem* it : sz->GetChildren())
        if (it->IsSpacer() && it->GetMinSize().y > 0) {
          it->SetMinSize(wxSize(0, 0));
          changed = true;
        }
    for (wxWindow* c : list->GetChildren()) {
      auto* panel = dynamic_cast<PluginPanel*>(c);
      QWidget* q = panel ? panel->GetHandle() : nullptr;
      if (!q) continue;
      if (!q->property("ocpnios_rowpaint").toBool()) {
        q->setProperty("ocpnios_rowpaint", true);
        q->installEventFilter(new RowPaint(q));
      }
      // The version beside the name stays on one line (with large text "0.1.1+ios" was
      // broken in two by the page's wrapping, options_ios.cpp).
      for (wxWindow* k : panel->GetChildren())
        if (auto* st = dynamic_cast<wxStaticText*>(k))
          if (st->GetForegroundColour() == wxColour(128, 128, 128) && st->GetHandle() &&
              !st->GetHandle()->property("ocpnios_nowrap").toBool()) {
            st->GetHandle()->setProperty("ocpnios_nowrap", true);
            wxString one = st->GetLabel();
            if (one.Replace("\n", "")) {
              st->SetLabel(one);
              st->InvalidateBestSize();
            }
          }
      // Icon beside the texts, also with large text: a name of one long word
      // ("NavicoAutopilot") made the row wider than the screen and the page fit put
      // the icon above the texts. The name breaks inside the word instead, as a
      // UILabel does, at the room beside the icon, the version and the switch.
      if (wxSizer* top = panel->GetSizer()) {
        wxBoxSizer* iconRow = nullptr;
        for (wxSizerItem* it : top->GetChildren())
          if (auto* bs = dynamic_cast<wxBoxSizer*>(it->GetSizer()))
            for (wxSizerItem* x : bs->GetChildren())
              if (dynamic_cast<wxStaticBitmap*>(x->GetWindow())) iconRow = bs;
        const int pageW = page->GetClientSize().x;
        if (iconRow && pageW > 200) {
          wxStaticText* name = nullptr;
          wxStaticText* version = nullptr;
          for (wxWindow* k : panel->GetChildren())
            if (auto* st = dynamic_cast<wxStaticText*>(k)) {
              if (!name && st->GetFont().GetWeight() == wxFONTWEIGHT_BOLD) name = st;
              if (st->GetForegroundColour() == wxColour(128, 128, 128)) version = st;
            }
          if (name && name->GetHandle()) {
            QFont nf = name->GetHandle()->font();
            nf.setBold(true);  // the name is bold (wx font); Qt's font said regular
            const QFontMetrics fm(nf);
            const int verW = version && version->IsShown() && version->GetHandle()
                                 ? QFontMetrics(version->GetHandle()->font())
                                       .horizontalAdvance(QString::fromUtf8(
                                           version->GetLabel().utf8_str().data()))
                                 : 0;
            // From where the name starts: the version (8 pt after it), the switch
            // (51 pt with its margins) and the card edge after it.
            const int nameX = name->GetHandle()->mapTo(panel->GetHandle(), QPoint(0, 0)).x();
            const int rowW = std::min(pageW - 2 * kSide, panel->GetHandle()->width());
            int room = rowW - std::max(nameX, 60) - verW - 8 - 51 - 48;
            wxString orig = name->GetLabel();
            orig.Replace("\n", "");
            // Name and version do not fit on one line: the version on a line of its own
            // under the name ("Weathe / rRoutin / g" beside "1.15.45.9").
            wxSizer* line1 = name->GetContainingSizer();
            if (version && line1 && line1->GetItem(version) &&
                fm.horizontalAdvance(QString::fromUtf8(orig.utf8_str().data())) > room) {
              std::function<wxSizer*(wxSizer*)> holder = [&](wxSizer* sz) -> wxSizer* {
                for (wxSizerItem* it : sz->GetChildren())
                  if (it->IsSizer()) {
                    if (it->GetSizer() == line1) return sz;
                    if (wxSizer* f = holder(it->GetSizer())) return f;
                  }
                return nullptr;
              };
              if (wxSizer* col = holder(panel->GetSizer())) {
                size_t at = 0;
                for (wxSizerItem* it : col->GetChildren()) {
                  ++at;
                  if (it->GetSizer() == line1) break;
                }
                line1->Detach(version);
                col->Insert(at, version, 0, wxLEFT, 5);
                room += verW + 8 + 24;  // no version beside it: less gap needed
                changed = true;
              }
            } else if (version && line1 && !line1->GetItem(version)) {
              room += verW + 8 + 24;  // moved on an earlier pass
            }
            // The core broke the name at 45% of the screen when it built the row
            // (ocpnios_PluginWrap): on one line again when it fits.
            if (room > 60 && !orig.Contains(" ")) {
              wxString out, line;
              for (wxUniChar ch : orig) {
                const wxString trial = line + ch;
                if (!line.empty() &&
                    fm.horizontalAdvance(QString::fromUtf8(trial.utf8_str().data())) > room) {
                  out += line + "\n";
                  line = wxString(ch);
                } else {
                  line = trial;
                }
              }
              out += line;
              if (out != name->GetLabel()) {
                name->SetLabel(out);
                name->InvalidateBestSize();
                name->GetHandle()->setProperty("ocpnios_nowrap", true);
                changed = true;
              }
            }
          }
          if (iconRow->GetOrientation() != wxHORIZONTAL) {
            iconRow->SetOrientation(wxHORIZONTAL);
            changed = true;
          }
          if (changed) {
            panel->InvalidateBestSize();
            panel->Layout();
          }
        }
      }
      // "Toolbar button": whether the plugin's buttons are on the toolbar, in its own
      // row (it was a list in Options > Toolbar; Xander 27 Nov 2026). Only for an
      // enabled plugin that has a button.
      if (!q->property("ocpnios_tbswitch").toBool() && panel->GetPlugin() &&
          panel->GetPlugin()->m_enabled && panel->GetSizer() &&
          (ocpnios_PluginHasToolbarButton(panel->GetPlugin()->m_common_name) ||
           (panel->GetPlugin()->m_cap_flag & INSTALLS_TOOLBAR_TOOL))) {
        q->setProperty("ocpnios_tbswitch", true);
        const wxString name = panel->GetPlugin()->m_common_name;
        // Text under the description, the switch on the right as in the other rows.
        const int left = TextLeft(panel);
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* label = new wxStaticText(panel, wxID_ANY,
                                       ocpnios_Tr("Toolbar button", "Knop in werkbalk"));
        auto* cb = new wxCheckBox(panel, wxID_ANY, wxEmptyString);
        cb->SetValue(ocpnios_PluginToolbarShown(name));
        cb->Bind(wxEVT_CHECKBOX, [name](wxCommandEvent& e) {
          e.Skip();
          ocpnios_SetPluginToolbarShown(name, e.IsChecked());
        });
        row->Add(label, 1, wxALIGN_CENTER_VERTICAL);
        row->Add(cb, 0, wxALIGN_CENTER_VERTICAL);
        panel->GetSizer()->Add(row, 0, wxEXPAND | wxBOTTOM, 10);
        row->Insert(0, left, 0);  // indent to the texts above
        wxSizerItem* rightGap = row->Add(16, 0);  // room on the right, as the switch above
        panel->InvalidateBestSize();
        panel->Layout();
        // Line the switch up with the plugin's own switch above it: the core places
        // that one with its own margins, which differ per device.
        for (wxWindow* k : panel->GetChildren())
          if (k != cb && dynamic_cast<wxCheckBox*>(k) && k->IsShown()) {
            const int diff = (k->GetRect().GetRight()) - (cb->GetRect().GetRight());
            if (diff != 0 && 16 - diff >= 0) {
              rightGap->AssignSpacer(16 - diff, 0);
              panel->Layout();
            }
            break;
          }
        changed = true;
      }
      // The text of "Preferences" starts at the texts above it. The core shows the
      // button only for the selected plugin: align it again whenever it appears.
      for (wxWindow* k : panel->GetChildren())
        if (dynamic_cast<wxButton*>(k) && k->GetHandle() &&
            !k->GetHandle()->property("ocpnios_btnalign").toBool()) {
          k->GetHandle()->setProperty("ocpnios_btnalign", true);
          k->GetHandle()->installEventFilter(new ButtonShowWatch(k->GetHandle(), panel));
        }
      if (AlignPrefButton(panel)) changed = true;
      if (FitLabelHeights(panel)) {
        panel->InvalidateBestSize();
        panel->Layout();
        changed = true;
      }
      q->update();
    }
    if (changed) {
      list->Layout();
      list->FitInside();
    }
  }
}

namespace {
void LookAgain(wxWindow* page) { ocpnios_PluginListLook(page); }
}  // namespace
