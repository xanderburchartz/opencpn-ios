// Settings > Charts and Tides > Download Charts as in the mockup Xander approved
// (28 Nov 2026): the catalogues as a list; a tap opens the catalogue's charts, each with
// its name, under it its status and date, and on the right a cloud (download it), a
// ring while it downloads (tap to stop) or a check mark (on the device). No tabs and no
// buttons to select charts first.
// The plugin (chartdldr_pi) keeps doing the work: its two tabs, its list of catalogues
// and its "Download selected charts" stay, hidden; a cloud checks only that chart and
// presses the plugin's button. Its catalogue list is styled in plugin_list_ios.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <functional>

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <wx/weakref.h>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QRegularExpression>
#include <QTabBar>
#include <QTabWidget>
#include <QAbstractScrollArea>
#include <QTimer>
#include <QScrollBar>
#include <QScroller>
#include <QTreeView>
#include <wx/config.h>

#include "navutil.h"  // pConfig
#include <wx/filename.h>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QWidget>

#ifdef __OCPN__IOS__

#include "color_scheme.h"  // ocpnios_Accent
#include "ocpn_plugin.h"   // OCPN_downloadFileBackground (catalogue fetch)

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
void ocpnios_ShowBusyHudText(const QString& text, QWidget* under);  // startup_busy.mm
void ocpnios_HideBusyHud();                         // startup_busy.mm

int ocpnios_TextPx(int px);                           // ios_look.mm
QImage ocpnios_SymbolImage(const char* name, int pt);  // ios_look.mm
void ocpnios_SetSettingsTitle(const wxString& t);     // options_ios.cpp
void ocpnios_RefitSettingsPage(wxWindow* page);       // options_ios.cpp
void ocpnios_ListRow(wxButton* b, int kind, int pos, const wxString& value);  // connections_ios.cpp
void ocpnios_SettingsSheetRefit();                     // options_ios.cpp
void ocpnios_RoundCorners(QWidget* w, int radius);    // glass_nav.cpp

namespace {

QString Tr(const char* msgid) {
  return QString::fromUtf8(
      wxGetTranslation(wxString::FromUTF8(msgid), "opencpn-chartdldr_pi").utf8_str().data());
}
QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }
QString Bare(QString t) {
  t = t.trimmed();
  if (t.startsWith("+")) t = t.mid(1).trimmed();
  while (t.endsWith('.') || t.endsWith(QChar(0x2026))) t.chop(1);
  return t.trimmed();
}
bool Dark() {
  return QCoreApplication::instance() &&
         QCoreApplication::instance()->property("ocpnios_dark").toBool();
}

// The plugin's controls on its page.
struct Parts {
  wxNotebook* nb = nullptr;
  wxListCtrl* catalogues = nullptr;
  wxScrolledWindow* charts = nullptr;
  wxButton *add = nullptr, *update = nullptr, *updateAll = nullptr, *download = nullptr, *download2 = nullptr,
           *selNew = nullptr, *selUpd = nullptr, *selAll = nullptr;
  wxCheckBox* all = nullptr;
  wxStaticText *info = nullptr, *chartsLabel = nullptr, *summary = nullptr;
};

bool Find(wxWindow* page, Parts& p) {
  const QString cat = Tr("Catalog");
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
      if (!p.nb)
        if (auto* nb = dynamic_cast<wxNotebook*>(c))
          if (nb->GetPageCount() == 2 && Bare(Q(nb->GetPageText(0))) == Bare(Tr("Select Catalog...")))
            p.nb = nb;
      if (auto* lc = dynamic_cast<wxListCtrl*>(c)) {
        wxListItem col;
        col.SetMask(wxLIST_MASK_TEXT);
        if (lc->GetColumnCount() >= 3 && lc->GetColumn(0, col) && Q(col.GetText()) == cat)
          p.catalogues = lc;
      }
      if (auto* b = dynamic_cast<wxButton*>(c)) {
        const QString l = Bare(Q(b->GetLabel()));
        if (l == Bare(Tr("Update"))) p.update = b;
        else if (l == Bare(Tr("Add Catalog"))) p.add = b;
        else if (l == Bare(Tr("Update All"))) p.updateAll = b;
        else if (l == Bare(Tr("Download selected charts")) || l == Bare(Tr("Abort download")))
          (p.download ? p.download2 : p.download) = b;
        else if (l == Bare(Tr("Select New"))) p.selNew = b;
        else if (l == Bare(Tr("Select Updated"))) p.selUpd = b;
        else if (l == Bare(Tr("Select All")) || l == Bare(Tr("Select None"))) p.selAll = b;
      }
      if (auto* cb = dynamic_cast<wxCheckBox*>(c)) {
        // The page code may have wrapped the label and kept the original in the name.
        const QString l = Q(cb->GetName().StartsWith("ocpnios:") ? cb->GetName().Mid(8) : cb->GetLabel());
        if (Bare(l) == Bare(Tr("Select all"))) p.all = cb;
      }
      if (auto* st = dynamic_cast<wxStaticText*>(c)) {
        const QString l = Q(st->GetName().StartsWith("ocpnios:") ? st->GetName().Mid(8) : st->GetLabel());
        // "Charts: %s" with the catalogue's name (the heading of the charts tab).
        const QString head = Tr("Charts: %s").section("%s", 0, 0).trimmed();
        if ((!head.isEmpty() && l.startsWith(head)) || l == Tr("Charts")) p.chartsLabel = st;
      }
      if (auto* sw = dynamic_cast<wxScrolledWindow*>(c))
        if (p.nb && p.nb->GetPageCount() == 2 && sw->GetParent() == p.nb->GetPage(1)) {
          p.charts = sw;
          continue;  // only chart rows in it, thousands with a large catalogue (OCI-220)
        }
      walk(c);
    }
  };
  walk(page);
  // The info line ("Downloading chart 1 of 1 ...") and the summary are the texts of the
  // charts tab without a fixed label: the last two static texts there that are not the
  // heading.
  if (p.nb && p.nb->GetPageCount() == 2)
    for (wxWindow* c : p.nb->GetPage(1)->GetChildren())
      if (auto* st = dynamic_cast<wxStaticText*>(c))
        if (st != p.chartsLabel) {
          if (Q(st->GetLabel()).contains("%u")) p.summary = st;
          else p.info = st;
        }
  // The chart list sizes its own rows (StyleRows); the page code leaves it out
  // (fit_width.cpp, ocpnios_FitRowHeights). It laid the list out once per row: minutes
  // with a large catalogue (OCI-220).
  if (p.charts && p.charts->GetHandle()) p.charts->GetHandle()->setProperty("ocpnios_dllist", true);
  return p.nb && p.catalogues && p.charts && p.download;
}

wxWindow* s_page = nullptr;
// The catalogue being fetched (OCI-220): its row, how far (0..1, -1 unknown), a tap asked to
// stop, and the plugin reading its charts after the fetch.
int s_fetchRow = -1;
double s_fetchFrac = -1;
bool s_fetchCancel = false;
// How the last fetch ended.
_OCPN_DLStatus s_fetchResult = OCPN_DL_NO_ERROR;
bool s_fetchReading = false;
wxString s_catalogue;  // name of the catalogue shown, empty: the list of catalogues
wxString s_busy;       // the chart that downloads, by its name
bool s_fresh = true;   // the page was opened anew: the catalogues

// What a chart row shows: its name, its status and date, and what a tap does.
struct RowText {
  QString name, status, date;
};
RowText Split(wxCheckBox* cb) {
  wxString all = cb->GetName().StartsWith("ocpnios:") ? cb->GetName().Mid(8) : cb->GetLabel();
  RowText r;
  // The plugin writes "name\nstatus   date", but the text kept for wrapping has its line
  // breaks as spaces (ocpnios_OrigLabel): find the status by its words at the end, or the
  // row never showed "Up to date" and kept its cloud after a download (GSHHG, 29 Nov).
  {
    const QString flat = Q(all).replace('\n', ' ');
    for (const char* id : {"Up to date", "Out of date", "New"}) {
      const QRegularExpression re("^(.*\\S)\\s+(" + QRegularExpression::escape(Tr(id)) +
                                  ")(?:\\s{2,}(.+?))?\\s*$");
      const QRegularExpressionMatch m = re.match(flat);
      if (!m.hasMatch()) continue;
      r.name = m.captured(1).simplified();
      r.status = m.captured(2);
      r.date = m.captured(3);
      return r;
    }
  }
  QStringList lines = Q(all).split('\n');
  if (lines.size() >= 2) {
    const QString last = lines.takeLast().trimmed();
    r.name = lines.join(' ').simplified();
    const QStringList parts = last.split(QRegularExpression("\\s{2,}"), Qt::SkipEmptyParts);
    r.status = parts.value(0).trimmed();
    r.date = parts.value(1).trimmed();
  } else {
    r.name = Q(all).simplified();
  }
  return r;
}

// The chart's name in the room of a row: one line, or two when it does not fit; what
// does not fit on the second line is cut in the middle, so that the end (the week,
// the number) stays readable (B-48: titles were cut off at the end in portrait).
QStringList NameLines(const QString& name, const QFontMetrics& fm, int room) {
  if (room <= 0 || fm.horizontalAdvance(name) <= room) return {name};
  const QStringList words = name.split(' ', Qt::SkipEmptyParts);
  QString first;
  int i = 0;
  for (; i < words.size(); i++) {
    const QString t = first.isEmpty() ? words[i] : first + ' ' + words[i];
    if (fm.horizontalAdvance(t) > room) break;
    first = t;
  }
  if (first.isEmpty()) return {fm.elidedText(name, Qt::ElideMiddle, room)};
  const QString rest = words.mid(i).join(' ');
  return {first, fm.elidedText(rest, Qt::ElideMiddle, room)};
}

// The fonts and room of a chart row (Paint and StyleRows measure the same way).
QFont NameFont(QWidget* q) {
  QFont f = q->font();
  f.setPixelSize(ocpnios_TextPx(17));
  return f;
}
QFont SubFont(QWidget* q) {
  QFont f = q->font();
  f.setPixelSize(std::max(11, ocpnios_TextPx(13)));
  return f;
}
int NameRoom(int rowWidth) { return rowWidth - 30 - 14 - 12 - 8; }

// Progress of the download from the plugin's info line "(1.2 MB / 3.4 MB)"; -1 unknown.
double Progress(const Parts& p) {
  if (!p.nb || p.nb->GetPageCount() < 2) return -1;
  static const QRegularExpression re("\\(([\\d.,]+)\\s*([KMG]?B)\\s*/\\s*([\\d.,]+)\\s*([KMG]?B)");
  QRegularExpressionMatch m;
  for (wxWindow* c : p.nb->GetPage(1)->GetChildren())
    if (auto* st = dynamic_cast<wxStaticText*>(c)) {
      m = re.match(Q(st->GetLabel()));
      if (m.hasMatch()) break;
    }
  if (!m.hasMatch()) return -1;
  auto bytes = [](QString n, const QString& u) {
    double v = n.replace(',', '.').toDouble();
    if (u == "KB") v *= 1024;
    if (u == "MB") v *= 1024 * 1024;
    if (u == "GB") v *= 1024.0 * 1024 * 1024;
    return v;
  };
  const double done = bytes(m.captured(1), m.captured(2)), total = bytes(m.captured(3), m.captured(4));
  return total > 0 ? std::clamp(done / total, 0.0, 1.0) : -1;
}

void PressButton(wxButton* b) {
  if (!b) return;
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
}

// No chart checked: the plugin checks all new charts each time it fills the list (its
// "preselect new" default), after every download; a cloud checks only its own chart
// (B-16).
void UncheckAll(const Parts& p) {
  for (wxWindow* c : p.charts->GetChildren())
    for (wxWindow* k : c->GetChildren())
      if (auto* cb = dynamic_cast<wxCheckBox*>(k); cb && cb->GetValue()) cb->SetValue(false);
}

// The page's scroll position, kept over a download or a fetch: the plugin builds the
// list again and the page was fitted while the list was short, which put the page back
// at the top (B-47).
int PageScrollY() {
  auto* sw = dynamic_cast<wxScrolledWindow*>(s_page);
  if (!sw) return 0;
  int px = 0, py = 0, ux = 0, uy = 0;
  sw->GetViewStart(&px, &py);
  sw->GetScrollPixelsPerUnit(&ux, &uy);
  return py * std::max(1, uy);
}
void KeepScrollY(int y) {
  if (y <= 0) return;
  // Again after the fits that follow the refit (0 ms, and the page code's 300, 500 and
  // 1200 ms passes), as far as the page reaches now.
  for (int ms : {0, 250, 700, 1400})
    QTimer::singleShot(ms, qApp, [y]() {
      auto* sw = dynamic_cast<wxScrolledWindow*>(s_page);
      if (!sw || !sw->IsShownOnScreen()) return;
      int ux = 0, uy = 0, px = 0, py = 0;
      sw->GetScrollPixelsPerUnit(&ux, &uy);
      uy = std::max(1, uy);
      const int want = std::min(y, std::max(0, sw->GetVirtualSize().y - sw->GetClientSize().y)) / uy;
      sw->GetViewStart(&px, &py);
      if (py != want) sw->Scroll(-1, want);
    });
}

// The catalogue of row `row` fetched more than a day ago (or not on the device): the
// source gives charts new download addresses each week, and the old one fails at once
// (B-16). The rows are the sources of ChartSources (name|url|dir) in that order.
wxDateTime CatalogueTime(int row) {
  wxString v;
  // OpenCPN's own config, the one the plugin writes its sources to.
  if (!pConfig || !pConfig->Read("/Settings/ChartDnldr/ChartSources", &v)) return wxDateTime();
  const wxArrayString cfg = wxSplit(v, '|', '\0');
  if (row < 0 || size_t(row + 1) * 3 > cfg.size()) return wxDateTime();
  // The file name as the plugin forms it (FillFromFile): the URL's last part.
  const wxFileName fn(cfg[row * 3 + 2], cfg[row * 3 + 1].AfterLast('/'));
  return fn.FileExists() ? fn.GetModificationTime() : wxDateTime();
}
bool CatalogueStale(int row) {
  const wxDateTime t = CatalogueTime(row);
  return !t.IsValid() || t < wxDateTime::Now() - wxTimeSpan::Day();
}
long SelectedCatalogue(const Parts& p) {
  return p.catalogues->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

// While a download that may be tried again runs: the plugin's "%d out of %d charts failed
// to download" closed unseen, the failure noted. A second failure shows the message.
class QuietFailure : public QObject {
 public:
  bool seen = false;
  bool eventFilter(QObject* o, QEvent* ev) override {
    if (ev->type() != QEvent::Show || !o->isWidgetType()) return false;
    auto* w = static_cast<QWidget*>(o);
    if (!w->isWindow() || w->property("ocpnios_dlquiet").toBool()) return false;
    QString all;
    for (QLabel* l : w->findChildren<QLabel*>()) all += l->text() + ' ';
    static const QRegularExpression fail = [] {
      // Its first line, the numbers as digits.
      QStringList parts =
          Tr("%d out of %d charts failed to download.\nCheck the list, verify there is a "
             "working Internet connection and repeat the operation if needed.")
              .section('\n', 0, 0)
              .simplified()
              .split("%d");
      for (QString& part : parts) part = QRegularExpression::escape(part);
      return QRegularExpression(parts.join("\\d+"));
    }();
    if (!fail.match(all.simplified()).hasMatch()) return false;
    seen = true;
    w->setProperty("ocpnios_dlquiet", true);
    w->setProperty("ocpnios_nativealert", true);  // not as an iOS alert (alert_ios.mm)
    w->setWindowOpacity(0);
    QPointer<QWidget> pw(w);
    QTimer::singleShot(0, w, [pw]() {
      if (!pw) return;
      for (QAbstractButton* b : pw->findChildren<QAbstractButton*>())
        if (b->isVisibleTo(pw)) {
          b->click();  // its only button, OK
          return;
        }
      pw->close();
    });
    return true;
  }
};

void HideTabTexts(const Parts& p);  // below

// A chart row: painted as an iOS cell; a tap on the symbol on the right acts.
class ChartRow : public QObject {
 public:
  explicit ChartRow(QWidget* q) : QObject(q), m_q(q) { q->installEventFilter(this); }

  bool eventFilter(QObject*, QEvent* ev) override {
    auto* cb = dynamic_cast<wxCheckBox*>(wxWindow::QtRetrieveWindowPointer(m_q));
    if (!cb) return false;
    switch (ev->type()) {
      case QEvent::Paint:
        Paint(cb);
        return true;
      case QEvent::MouseButtonPress:
        m_down = static_cast<QMouseEvent*>(ev)->position().toPoint();
        return true;  // never toggles the switch
      case QEvent::MouseButtonRelease: {
        const QPoint up = static_cast<QMouseEvent*>(ev)->position().toPoint();
        if ((up - m_down).manhattanLength() < 12 && Symbol().contains(up)) Act(cb);
        return true;
      }
      case QEvent::MouseButtonDblClick:
        return true;
      default:
        return false;
    }
  }

 private:
  QRect Symbol() const {
    const int s = 30;
    return QRect(m_q->width() - s - 14, (m_q->height() - s) / 2, s, s).adjusted(-10, -10, 10, 10);
  }

  void Paint(wxCheckBox* cb) {
    QPainter p(m_q);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Dark();
    const RowText t = Split(cb);
    const QColor text = dark ? QColor(0xf2, 0xf2, 0xf7) : QColor(0x1c, 0x1c, 0x1e);
    const QColor accent(ocpnios_Accent());  // blue by day, dimmed red at dusk and night
    const int s = 30, sx = m_q->width() - s - 14, sy = (m_q->height() - s) / 2;
    const int room = NameRoom(m_q->width());
    const QFont f = NameFont(m_q), sf = SubFont(m_q);
    const QFontMetrics fm(f), sm(sf);
    const QStringList name = NameLines(t.name, fm, room);
    const int h = int(name.size()) * fm.height() + 2 + sm.height();
    const int y = (m_q->height() - h) / 2;
    p.setFont(f);
    p.setPen(text);
    for (int i = 0; i < name.size(); i++)
      p.drawText(QRect(12, y + i * fm.height(), room, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 name[i]);
    p.setFont(sf);
    p.setPen(QColor(0x8e, 0x8e, 0x93));
    QString sub = t.status;
    if (!t.date.isEmpty()) sub += QString::fromUtf8(" · ") + t.date;
    p.drawText(QRect(12, y + int(name.size()) * fm.height() + 2, room, sm.height()),
               Qt::AlignLeft | Qt::AlignVCenter, sm.elidedText(sub, Qt::ElideRight, room));
    const QRectF r(sx + 4, sy + 4, s - 8, s - 8);
    if (s_busy == wxString::FromUTF8(t.name.toUtf8().constData()) && !s_busy.empty()) {
      // Downloading: a ring that fills, a square in it to stop.
      Parts parts;
      const double frac = s_page && Find(s_page, parts) ? Progress(parts) : -1;
      p.setPen(QPen(dark ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea), 3));
      p.drawEllipse(r);
      p.setPen(QPen(accent, 3, Qt::SolidLine, Qt::RoundCap));
      if (frac >= 0) {
        p.drawArc(r, 90 * 16, -int(360 * 16 * frac));
      } else {
        const int start = int(QDateTime::currentMSecsSinceEpoch() / 3) % 360;
        p.drawArc(r, -start * 16, 90 * 16);
      }
      p.fillRect(QRectF(r.center().x() - 3, r.center().y() - 3, 6, 6), accent);
    } else if (t.status == Tr("Up to date")) {
      QPainterPath c;
      c.addEllipse(r);
      p.fillPath(c, dark ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea));
      p.setPen(QPen(text, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.drawPolyline(QPolygonF({QPointF(r.left() + 6, r.center().y()),
                                QPointF(r.center().x() - 1, r.bottom() - 6),
                                QPointF(r.right() - 5, r.top() + 6)}));
    } else {
      const QImage cloud = ocpnios_SymbolImage("icloud.and.arrow.down", 20);
      if (!cloud.isNull()) {
        QImage tinted = cloud;
        QPainter tp(&tinted);
        tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tp.fillRect(tinted.rect(), accent);
        tp.end();
        const QSizeF ss = QSizeF(tinted.size()) / tinted.devicePixelRatio();
        p.drawImage(QRectF(sx + (s - ss.width()) / 2, sy + (s - ss.height()) / 2, ss.width(), ss.height()),
                    tinted);
      }
    }
    // The line under the row starts at the text; none under the last row shown (it ran
    // along the card's rounded bottom).
    bool last = true;
    if (QWidget* par = m_q->parentWidget())
      for (QObject* o : par->children())
        if (auto* w = qobject_cast<QWidget*>(o); w && w != m_q && w->isVisible() &&
                                               w->metaObject() == m_q->metaObject() && w->y() > m_q->y())
          last = false;
    if (!last) {
      QPen pen(dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8));
      pen.setWidthF(0.6);
      p.setPen(pen);
      p.drawLine(QPointF(12, m_q->height() - 0.5), QPointF(m_q->width(), m_q->height() - 0.5));
    }
  }

 public:
  void Act(wxCheckBox* cb) {
    Parts p;
    if (!s_page || !Find(s_page, p)) return;
    const RowText t = Split(cb);
    if (!s_busy.empty()) {
      // A download runs: a tap on its ring stops it (the plugin's button is "Abort").
      if (s_busy == wxString::FromUTF8(t.name.toUtf8().constData())) PressButton(p.download);
      return;
    }
    if (t.status == Tr("Up to date")) return;
    // Only this chart, then the plugin's own download.
    for (wxWindow* c : p.charts->GetChildren())
      for (wxWindow* k : c->GetChildren())
        if (auto* other = dynamic_cast<wxCheckBox*>(k)) other->SetValue(other == cb);
    if (auto* own = dynamic_cast<wxCheckBox*>(cb)) own->SetValue(true);
    s_busy = wxString::FromUTF8(t.name.toUtf8().constData());
    QPointer<QWidget> self(m_q);
    // Repaint the ring while the plugin downloads (it yields to the event loop).
    auto* timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, timer, [self, timer]() {
      if (s_busy.empty()) {
        timer->deleteLater();
        return;
      }
      if (self) self->update();
      // The plugin shows its own progress line under the list: hidden again. The rows
      // repainted: after a fetch (a second try) the ring is in a new row.
      Parts pp;
      if (s_page && Find(s_page, pp)) {
        HideTabTexts(pp);
        if (QWidget* q = pp.charts->GetHandle())
          for (QWidget* w : q->findChildren<QWidget*>())
            if (w->property("ocpnios_dlrow").toBool()) w->update();
      }
    });
    timer->start(100);
    wxWeakRef<wxButton> b(p.download), upd(p.update);  // Settings may be closed before this runs
    const int keepY = PageScrollY();
    const long row = SelectedCatalogue(p);
    wxTheApp->CallAfter([b, upd, keepY, row]() {
      // A failure the first time is not shown: the catalogue is fetched again and the
      // chart tried once more, with the address of this week (B-16).
      QuietFailure quiet;
      qApp->installEventFilter(&quiet);
      if (b) PressButton(b.get());  // returns when the download is over (the plugin's own loop)
      qApp->removeEventFilter(&quiet);
      if (quiet.seen && b && upd) {
        const wxDateTime before = CatalogueTime(row);
        PressButton(upd.get());  // the plugin fills the list again
        const wxDateTime after = CatalogueTime(row);
        Parts q;
        // Only with a new catalogue (the fetch showed its own message when it failed).
        if (after.IsValid() && (!before.IsValid() || after > before) && s_page && Find(s_page, q)) {
          wxCheckBox* again = nullptr;
          for (wxWindow* c : q.charts->GetChildren())
            for (wxWindow* k : c->GetChildren())
              if (auto* cb = dynamic_cast<wxCheckBox*>(k)) {
                const RowText rt = Split(cb);
                if (wxString::FromUTF8(rt.name.toUtf8().constData()) == s_busy &&
                    rt.status != Tr("Up to date"))
                  again = cb;
              }
          if (again) {
            UncheckAll(q);
            again->SetValue(true);
            PressButton(b.get());
          }
        }
      }
      s_busy.clear();
      Parts q;
      if (s_page && Find(s_page, q)) UncheckAll(q);
      if (s_page) { ocpnios_RefitSettingsPage(s_page); ocpnios_SettingsSheetRefit(); }
      KeepScrollY(keepY);
    });
  }

 private:
  QWidget* m_q;
  QPoint m_down;
};

// The plugin's own texts on the charts tab (its heading, "Downloading chart 1 of 1 ...",
// the totals): not on this page; it shows them again while it works.
void HideTabTexts(const Parts& p) {
  if (!p.nb || p.nb->GetPageCount() < 2) return;
  bool hid = false;
  for (wxWindow* c : p.nb->GetPage(1)->GetChildren())
    if (auto* st = dynamic_cast<wxStaticText*>(c)) {
      // It shows the progress line again many times a second while it downloads: on
      // the Qt side without height and colour, so showing it changes nothing.
      if (QWidget* q = st->GetHandle(); q && !q->property("ocpnios_dlgone").toBool()) {
        q->setProperty("ocpnios_dlgone", true);
        q->setMaximumHeight(0);
        q->setStyleSheet("QLabel { color: transparent; background: transparent; }");
      }
      if (st->IsShown()) {
        st->Hide();
        hid = true;
      }
    }
  if (hid) p.nb->GetPage(1)->Layout();
}

// The charts as high as their rows, "Update Catalogue" right under them (the plugin
// gives the list 160 pt and lets it fill the tab).
// True while the plugin's panel handles a resize (the sheet was resized): the heights are
// put right in that event, and asking the sheet to fit again from there never ended.
static bool s_inResize = false;

// The notebook not higher than the tab on screen: it kept the height of a taller state
// (measured 438 pt while its panel was 239 pt). On iPad, where the sheet follows the page,
// 75 pt stayed empty under the catalogues, and the charts could be scrolled over 48 pt of
// empty space. Only a maximum: a minimum here made the sheet and the page resize each
// other without end (100 % cpu).
void NotebookFit(const Parts& p) {
  wxWindow* cur = p.nb->GetCurrentPage();
  if (!cur || !cur->GetSizer() || cur->GetSize().y <= 0) return;
  // The catalogues as high as their rows first: the plugin sets the list back to 160 pt on
  // every resize (ChartDldrPanel::OnSize), and fitted at that moment the page came out
  // 20 pt too low and squeezed "Add new catalogue" under three catalogues.
  if (p.catalogues && p.catalogues->GetParent() == cur) {
    const int want = std::max(1, p.catalogues->GetItemCount()) * std::max(44, ocpnios_TextPx(60));
    if (p.catalogues->GetMinSize().y != want) {
      p.catalogues->SetMinSize(wxSize(-1, want));
      if (wxSizer* cs = p.catalogues->GetContainingSizer())
        if (wxSizerItem* it = cs->GetItem(p.catalogues)) it->SetMinSize(wxSize(-1, want));
    }
    // Laid out at that height also when the notebook keeps its height (back from a
    // catalogue's charts the list stood at 160 pt and cut the last row).
    if (p.catalogues->GetSize().y != want) cur->Layout();
  }
  // The page's content plus what the notebook needs around it: with only the content the
  // page came out lower than its rows and squeezed the last one ("Add new catalogue" at
  // 24 pt with three catalogues, its text cut off).
  const int chrome = std::max(0, p.nb->GetSize().y - cur->GetSize().y);
  const int h = cur->GetSizer()->GetMinSize().y + chrome;
  if (h <= chrome || p.nb->GetMaxSize().y == h) return;
  p.nb->SetMaxSize(wxSize(-1, h));
  if (p.nb->GetSize().y > h) p.nb->SetSize(p.nb->GetSize().x, h);
  if (s_page) {
    s_page->Layout();
    if (auto* sw = dynamic_cast<wxScrolledWindow*>(s_page)) sw->FitInside();
  }
}

void FitChartsHeight(const Parts& p) {
  int h = 0;
  for (wxWindow* c : p.charts->GetChildren())
    if (c->IsShown())
      // A styled row has a fixed height (StyleRows); its best size varied with the width
      // it was last laid out at, and the sheet on iPad went up and down with it.
      h += c->GetMaxSize().y > 0 ? c->GetMinSize().y
                                 : std::max(c->GetMinSize().y, c->GetBestSize().y);
  h = std::max(h, 44);
  // Not on screen (the catalogues are): small, or the sheet on iPad, which follows the
  // page and so the larger of the two tabs, stood as high as the hidden charts.
  if (p.nb->GetSelection() != 1) h = 44;
  // The search field and "Update Catalogue" only with the charts, so that the hidden tab
  // does not count in the notebook's height while the catalogues are on screen.
  bool shown = false;
  if (wxWindow* tab = p.nb->GetPage(1)) {
    const bool want = p.nb->GetSelection() == 1;
    for (const char* name : {"ocpnios_dlsearch", "ocpnios_dlall", "ocpnios_dlupdate"})
      if (wxWindow* w = tab->FindWindowByName(name); w && w->IsShown() != want) {
        w->Show(want);
        shown = true;
      }
    if (shown) {
      tab->Layout();
      for (wxWindow* w = tab; w && w != s_page; w = w->GetParent()) w->InvalidateBestSize();
    }
  }
  if (shown || p.charts->GetMinSize().y != h || p.charts->GetMaxSize().y != h) {
    p.charts->SetMinSize(wxSize(-1, h));
    p.charts->SetMaxSize(wxSize(-1, h));
    if (wxSizer* cs = p.charts->GetContainingSizer()) {
      if (wxSizerItem* it = cs->GetItem(p.charts)) {
        it->SetProportion(0);
        it->SetMinSize(wxSize(-1, h));
      }
      if (wxWindow* tab = p.charts->GetParent(); tab && tab->GetSizer())
        if (wxSizerItem* it = tab->GetSizer()->GetItem(cs, true)) it->SetProportion(0);
    }
    p.charts->GetParent()->Layout();
    NotebookFit(p);
    // The notebook keeps its best size (the larger tab) until told: the sheet stayed as
    // high as the charts after going back to the catalogues.
    for (wxWindow* w = p.charts; w && w != s_page; w = w->GetParent()) w->InvalidateBestSize();
    // On iPad the sheet follows the page's height.
    if (s_page && s_page->IsShownOnScreen() && !s_inResize) ocpnios_SettingsSheetRefit();
  }
}

bool StyleRows(const Parts& p) {
  const int h1 = std::max(56, ocpnios_TextPx(17) + ocpnios_TextPx(13) + 22);
  // The width a row gets: the list's (it is as high as its rows, so without a scroll bar)
  // less the plugin's margins (2 on both sides of a row, 4 on both sides of its switch).
  // Measured at the row's width of the moment, the heights changed while the list was laid
  // out (with and without a scroll bar), and a large catalogue (NOAA, 7280 charts) was laid
  // out again for each change, a second each (OCI-220).
  const int rowW = p.charts->GetSize().x - 12;
  bool changed = false;
  for (wxWindow* c : p.charts->GetChildren())
    for (wxWindow* k : c->GetChildren())
      if (auto* cb = dynamic_cast<wxCheckBox*>(k)) {
        QWidget* q = cb->GetHandle();
        if (!q) continue;
        if (!q->property("ocpnios_dlrow").toBool()) {
          q->setProperty("ocpnios_dlrow", true);
          // Not a settings row: the page code (fit_width.cpp, RowSwitch) leaves it alone.
          // Its switch filter, installed after ours while the plugin's failure message was
          // open, painted switches over these rows (B-16).
          q->setProperty("ocpnios_row", true);
          new ChartRow(q);
          // Every row as wide as the list (each was as wide as its own label, and the
          // symbols on the right stood at different places).
          if (wxSizer* cs = cb->GetContainingSizer())
            if (wxSizerItem* it = cs->GetItem(cb)) {
              it->SetFlag(it->GetFlag() | wxEXPAND);
              it->SetProportion(1);
            }
          if (wxSizer* ps = c->GetContainingSizer())
            if (wxSizerItem* it = ps->GetItem(c)) it->SetFlag(it->GetFlag() | wxEXPAND);
          q->update();
          changed = true;
        }
        // One height per row, also after the plugin sized a row for a label of two lines
        // again (it does so when it lays the list out); a name on two lines one line
        // higher (B-48).
        int h = h1;
        // Measured at the row's width, as Paint draws it (the poll below corrects it after
        // a turn of the device). Once per width: measured on every poll, the names of a
        // large catalogue kept the app busy (OCI-220).
        if (const int w = rowW; w > 100) {
          if (q->property("ocpnios_dlw").toInt() == w && q->property("ocpnios_dlh1").toInt() == h1) {
            h = q->property("ocpnios_dlh").toInt();
          } else {
            const QFontMetrics fm(NameFont(q));
            if (NameLines(Split(cb).name, fm, NameRoom(w)).size() > 1) h += fm.height();
            q->setProperty("ocpnios_dlw", w);
            q->setProperty("ocpnios_dlh1", h1);
            q->setProperty("ocpnios_dlh", h);
          }
        }
        for (wxWindow* w : std::initializer_list<wxWindow*>{cb, c})
          if (w->GetMinSize().y != h || w->GetMaxSize().y != h) {
            w->SetMinSize(wxSize(w == cb ? 80 : -1, h));
            w->SetMaxSize(wxSize(-1, h));
            changed = true;
          }
      }
  if (changed) p.charts->Layout();
  return changed;
}

// The search field stays at the top of the page while the charts scroll under it (OCI-242):
// it moves down in its tab as far as the page is scrolled past it, over a strip in the
// page's colour, and never past the end of the charts, so that "Update Catalogue" under
// them can still be reached. The tab is as high as all its rows (the page scrolls, not
// the list), so the field can move inside it.
// The strip behind the field: it paints itself, because a style sheet of the page painted a
// filled background transparent in dark mode and the rows showed through.
class SearchStrip : public QWidget {
 public:
  using QWidget::QWidget;
  QColor colour = Qt::white;

 protected:
  void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), colour); }
};

class StickySearch : public QObject {
 public:
  StickySearch(QLineEdit* le, QWidget* charts) : QObject(le), le_(le), charts_(charts) {
    le->installEventFilter(this);
    nat_ = le->y();
    // Again twice a second while it is on screen: a change of colour scheme restyles the page
    // without scrolling it, and left the strip in the old colour or under the rows.
    auto* t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this]() {
      if (le_->isVisible()) Place();
    });
    t->start(500);
  }

  bool eventFilter(QObject* o, QEvent* e) override {
    if (o != le_) return false;
    if (e->type() == QEvent::Move && !self_) {
      nat_ = le_->y();  // laid out again by the sizer
      Queue();
    } else if (e->type() == QEvent::Show || e->type() == QEvent::StyleChange ||
               e->type() == QEvent::PaletteChange) {
      Queue();
    } else if (e->type() == QEvent::Hide) {
      MoveTo(nat_);
      if (strip_) strip_->hide();
    }
    return false;
  }

 private:
  void Hook() {
    if (area_) return;
    for (QWidget* w = le_->parentWidget(); w; w = w->parentWidget())
      if (auto* sa = qobject_cast<QAbstractScrollArea*>(w)) {
        area_ = sa;
        break;
      }
    if (area_)
      connect(area_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        Place();
        Queue();  // again once the page has moved its children
      });
  }
  void Queue() {
    if (queued_) return;
    queued_ = true;
    QTimer::singleShot(0, this, [this]() {
      queued_ = false;
      Place();
    });
  }
  void MoveTo(int y) {
    if (le_->y() == y) return;
    self_ = true;
    le_->move(le_->x(), y);
    self_ = false;
  }
  // The colour the page is painted in, taken from the page itself: its left edge, beside the
  // cards and away from the strip. The palettes of the widgets around the page did not give
  // it (night: a red one, while the page is black).
  QColor PageColour(int stripTop, int stripBottom) {
    QWidget* vp = area_->viewport();
    const int y = stripBottom + 4 < vp->height() ? stripBottom + 4 : std::max(0, stripTop - 4);
    const bool shown = strip_ && strip_->isVisible();
    if (shown) strip_->hide();  // not measured in its own colour
    const QImage img = vp->grab(QRect(1, y, 1, 1)).toImage();
    if (shown) strip_->show();
    if (!img.isNull()) {
      // Opaque: in dark mode the page is transparent over the black sheet, and a transparent
      // strip let the rows show through.
      colour_ = img.pixelColor(0, 0);
      colour_.setAlpha(255);
    }
    return colour_;
  }
  void Place() {
    Hook();
    QWidget* parent = le_->parentWidget();
    if (!area_ || !parent || !charts_ || !le_->isVisible()) {
      if (strip_) strip_->hide();
      return;
    }
    QWidget* vp = area_->viewport();
    const int gap = 8;
    const int parentTop = parent->mapTo(vp, QPoint(0, 0)).y();
    const int chartsEnd = charts_->mapTo(vp, QPoint(0, charts_->height())).y();
    int top = std::max(parentTop + nat_, gap);              // in the page's view
    top = std::min(top, chartsEnd - le_->height());         // not past the charts
    const int y = std::max(nat_, top - parentTop);
    MoveTo(y);
    if (y <= nat_) {
      if (strip_) strip_->hide();
      return;
    }
    if (!strip_) {
      strip_ = new SearchStrip(parent);
      strip_->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    const int stripTop = parent->mapTo(area_->viewport(), QPoint(0, y - gap)).y();
    const QColor c = PageColour(stripTop, stripTop + le_->height() + 2 * gap);
    if (strip_->colour != c) {
      strip_->colour = c;
      strip_->update();
    }
    strip_->setGeometry(0, y - gap, parent->width(), le_->height() + 2 * gap);
    strip_->show();
    strip_->raise();
    le_->raise();
  }

  QLineEdit* le_;
  QPointer<QWidget> charts_;
  QPointer<QAbstractScrollArea> area_;
  QPointer<SearchStrip> strip_;
  QColor colour_ = Qt::white;
  int nat_ = 0;
  bool self_ = false, queued_ = false;
};

// The search field above the charts: only the charts whose name holds what is typed.
void ApplyFilter(const Parts& p) {
  if (!p.nb || p.nb->GetPageCount() < 2) return;
  auto* field = dynamic_cast<wxTextCtrl*>(p.nb->GetPage(1)->FindWindowByName("ocpnios_dlsearch"));
  const QString q = field ? Q(field->GetValue()).trimmed() : QString();
  bool changed = false;
  for (wxWindow* c : p.charts->GetChildren())
    for (wxWindow* k : c->GetChildren())
      if (auto* cb = dynamic_cast<wxCheckBox*>(k)) {
        // The name once per row: split on every key, a large catalogue (NOAA, 7280 charts)
        // made typing slow (OCI-220).
        QString name;
        if (QWidget* w = cb->GetHandle()) {
          const QVariant v = w->property("ocpnios_dlname");
          if (v.isValid()) {
            name = v.toString();
          } else {
            name = Split(cb).name;
            w->setProperty("ocpnios_dlname", name);
          }
        } else {
          name = Split(cb).name;
        }
        const bool show = q.isEmpty() || name.contains(q, Qt::CaseInsensitive);
        if (c->IsShown() != show) {
          c->Show(show);
          changed = true;
        }
      }
  if (changed) {
    // The new height first and then one layout of the list: the other way round a large
    // list was laid out twice per key.
    p.charts->SetAutoLayout(false);
    FitChartsHeight(p);
    p.charts->SetAutoLayout(true);
    p.charts->Layout();
    // The list's own scroll area as high as the rows left (OCI-242): it kept the height of
    // the whole catalogue, scrolled itself instead of the page and showed empty space under
    // the last row, with the buttons under it out of reach.
    p.charts->FitInside();
    p.charts->Scroll(0, 0);
  }
}

// A tap on a catalogue: its charts (after fetching the catalogue the first time).
class CatalogueTap : public QObject {
 public:
  CatalogueTap(QTreeView* tv) : QObject(tv->viewport()), m_tv(tv) {
    tv->viewport()->installEventFilter(this);
  }
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::MouseButtonPress) m_down = static_cast<QMouseEvent*>(ev)->position().toPoint();
    if (ev->type() == QEvent::MouseButtonRelease) {
      const QPoint up = static_cast<QMouseEvent*>(ev)->position().toPoint();
      if ((up - m_down).manhattanLength() >= 12) return false;
      const int row = m_tv->indexAt(QPoint(5, up.y())).row();  // the column is narrower
      if (row < 0) return false;
      // A catalogue is being fetched (the plugin waits in its own loop): a tap on its row
      // stops it, other rows wait (OCI-220).
      if (s_fetchRow >= 0) {
        if (row == s_fetchRow && !s_fetchReading) s_fetchCancel = true;
        return true;
      }
      wxTheApp->CallAfter([row]() { Open(row); });
    }
    return false;
  }
  static void Open(int row) {
    Parts p;
    if (!s_page || !Find(s_page, p)) return;
    wxListCtrl* lc = p.catalogues;
    if (row >= lc->GetItemCount()) return;
    {
      // Selected without the plugin's selection event: on it the plugin reads the catalogue
      // and fills the chart list, which took seconds for a large catalogue (NOAA) before the
      // fetch below began, and was done again after it (OCI-220).
      auto* view = qobject_cast<QAbstractItemView*>(lc->GetHandle());
      QSignalBlocker quiet(view ? view->selectionModel() : nullptr);
      for (long i = 0; i < lc->GetItemCount(); i++)
        lc->SetItemState(i, i == row ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
    }
    // The chart list laid out once, when the plugin has filled it and the page is styled: a
    // layout of the list of a large catalogue (NOAA, 7280 charts) took about a second, and
    // on the way the list got a new size a dozen times (the room of its tab while the page
    // grew), each laying it out again (OCI-220).
    wxWindow* list = p.charts;
    list->SetAutoLayout(false);
    struct Relayout {
      wxWindow* list;
      ~Relayout() {
        Parts q;
        if (!s_page || !Find(s_page, q) || q.charts != list) return;
        list->SetAutoLayout(true);
        list->Layout();
      }
    } relayout{list};
    s_catalogue = lc->GetItemText(row, 0);
    if (auto* field = dynamic_cast<wxTextCtrl*>(p.nb->GetPage(1)->FindWindowByName("ocpnios_dlsearch")))
      field->ChangeValue("");
    // Not fetched yet ("(Please update first)") or fetched more than a day ago: fetch it;
    // the plugin then shows its charts tab itself. A fetch that fails (no connection)
    // shows its message and then the charts of the catalogue on the device (B-16).
    const wxString released = lc->GetItemText(row, 1);
    const bool first = released.StartsWith("(");
    const bool fetch = (first || CatalogueStale(row)) && p.update;
    if (fetch) {
      s_fetchResult = OCPN_DL_FAILED;
      PressButton(p.update);
    }
    // The plugin loads the catalogue on its selection event; after a fetch it has done so.
    if ((!fetch || s_fetchResult != OCPN_DL_NO_ERROR) && Find(s_page, p) && p.catalogues == lc) {
      wxListEvent sel(wxEVT_LIST_ITEM_SELECTED, lc->GetId());
      sel.SetEventObject(lc);
      sel.m_itemIndex = row;
      lc->GetEventHandler()->ProcessEvent(sel);
    }
    if (Find(s_page, p) && !first && p.nb->GetSelection() != 1) p.nb->SetSelection(1);
    if (Find(s_page, p)) UncheckAll(p);
    if (Find(s_page, p) && p.nb->GetSelection() == 1) {
      ocpnios_SetSettingsTitle(lc->GetItemText(row, 0));
      { ocpnios_RefitSettingsPage(s_page); ocpnios_SettingsSheetRefit(); }
    } else {
      s_catalogue.clear();
    }
  }

 private:
  QTreeView* m_tv;
  QPoint m_down;
};

}  // namespace

// Called after Options laid out a page (options_ios.cpp, IosFitPage).
// Whether a Settings page is the Chart Downloader's, by its parts (its catalogue list and
// tabs, in the plugin's own catalogue), not by the page's translated name: in Spanish the
// page is "Descargador de cartografía" and it was put among the other plugins' pages
// (options_ios.cpp, IosPageName; review of the manual, 29 Nov 2026).
bool ocpnios_IsChartDldrPage(wxWindow* page) {
  Parts p;
  return page && Find(page, p) && p.nb;
}

void ocpnios_ChartDldrLook(wxWindow* page) {
  Parts p;
  if (!page || !Find(page, p)) return;
  s_page = page;
  // The tabs are the two pages of this flow, not tabs to pick.
  // Hidden and without height: wxQt adds the tab bar's height to the notebook's size even
  // when it is hidden (wxNotebook::CalcSizeFromPage).
  if (auto* tw = qobject_cast<QTabWidget*>(p.nb->GetHandle())) {
    QTabBar* tb = tw->tabBar();
    tb->hide();
    if (tb->maximumHeight() != 0) {
      tb->setMaximumHeight(0);
      tb->resize(tb->width(), 0);
      p.nb->InvalidateBestSize();
    }
  }
  if (QWidget* q = page->GetHandle(); q && !q->property("ocpnios_dlpage").toBool()) {
    q->setProperty("ocpnios_dlpage", true);
    page->Bind(wxEVT_DESTROY, [page](wxWindowDestroyEvent& e) {
      e.Skip();
      if (e.GetEventObject() == page) s_page = nullptr;
    });
  }
  // The plugin shows the charts itself after adding a catalogue (it fetches it): its
  // name in the bar and the page laid out for it.
  if (QWidget* q = p.nb->GetHandle(); q && !q->property("ocpnios_dlnb").toBool()) {
    q->setProperty("ocpnios_dlnb", true);
    p.nb->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [](wxBookCtrlEvent& e) {
      e.Skip();
      if (e.GetSelection() != 1 || !s_page) return;
      wxTheApp->CallAfter([]() {
        Parts q;
        if (!s_page || !Find(s_page, q) || q.nb->GetSelection() != 1) return;
        const long sel = q.catalogues->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        if (sel >= 0) {
          s_catalogue = q.catalogues->GetItemText(sel, 0);
          ocpnios_SetSettingsTitle(s_catalogue);
        }
        { ocpnios_RefitSettingsPage(s_page); ocpnios_SettingsSheetRefit(); }
      });
    });
  }
  // The catalogue list: a tap opens it.
  if (auto* tv = qobject_cast<QTreeView*>(p.catalogues->GetHandle()))
    if (!tv->property("ocpnios_dltap").toBool()) {
      tv->setProperty("ocpnios_dltap", true);
      new CatalogueTap(tv);
    }
  // What the flow does itself: fetching (when a catalogue opens), selecting, downloading.
  for (wxWindow* w : std::initializer_list<wxWindow*>{p.update, p.updateAll, p.download, p.download2,
                                                      p.selNew, p.selUpd, p.selAll, p.all,
                                                      p.chartsLabel, p.summary, p.info})
    if (w) w->Hide();
  // A search field above the charts, as in the mockup (a catalogue can hold hundreds).
  if (wxWindow* tab = p.nb->GetPage(1); tab && tab->GetSizer() && !tab->FindWindowByName("ocpnios_dlsearch")) {
    auto* field = new wxTextCtrl(tab, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, 0,
                                 wxDefaultValidator, "ocpnios_dlsearch");
    tab->GetSizer()->Insert(0, field, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 8);
    if (auto* le = qobject_cast<QLineEdit*>(field->GetHandle())) {
      // It fills the width through the sizer: not held at the width of the first, wider
      // layout by the narrowing in fit_width.cpp, which kept it at its portrait width in
      // landscape (OCI-104).
      le->setProperty("ocpnios_noclamp", true);
      le->setStyleSheet("QLineEdit { border: none; border-radius: 18px; padding: 7px 10px;"
                        " background: rgba(118,118,128,0.12); }");
      le->setClearButtonEnabled(true);
      le->setPlaceholderText(QString::fromUtf8(ocpnios_Tr("Search", "Zoeken").utf8_str().data()));
      if (QWidget* list = p.charts->GetHandle()) new StickySearch(le, list);
    }
    field->Bind(wxEVT_TEXT, [](wxCommandEvent& e) {
      e.Skip();
      Parts q;
      if (s_page && Find(s_page, q)) ApplyFilter(q);
    });
  }
  StyleRows(p);
  HideTabTexts(p);
  FitChartsHeight(p);
  ApplyFilter(p);
  if (QWidget* q = p.charts->GetHandle(); q && !q->property("ocpnios_dlround").toBool()) {
    q->setProperty("ocpnios_dlround", true);
    ocpnios_RoundCorners(q, 24);  // a card, as the other lists
  }
  // The plugin builds the rows again after a download, a fetch or adding a catalogue
  // (also while the page is not laid out again): while its charts are on screen, look
  // for new rows a few times a second and style them at once.
  if (QWidget* q = page->GetHandle(); q && !q->property("ocpnios_dlpoll").toBool()) {
    q->setProperty("ocpnios_dlpoll", true);
    auto* t = new QTimer(q);
    QObject::connect(t, &QTimer::timeout, q, []() {
      Parts r;
      if (!s_page || !s_page->IsShownOnScreen() || !Find(s_page, r) || r.nb->GetSelection() != 1)
        return;
      if (StyleRows(r)) {
        HideTabTexts(r);
        ApplyFilter(r);
        FitChartsHeight(r);
      }
    });
    t->start(400);
  }
  // Under the charts: every chart that is new or out of date in one go (OCI-85), the
  // plugin's "Select All" and "Download selected charts". A tap while it runs stops it.
  if (wxWindow* tab = p.nb->GetPage(1); tab && tab->GetSizer() && p.download &&
                                        !tab->FindWindowByName("ocpnios_dlall")) {
    auto* all = new wxButton(tab, wxID_ANY, ocpnios_Tr("Download All", "Alles downloaden"),
                             wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ocpnios_dlall");
    tab->GetSizer()->AddSpacer(20);
    tab->GetSizer()->Add(all, 0, wxEXPAND);
    ocpnios_ListRow(all, 2, 0, wxString());
    all->SetMinSize(wxSize(-1, std::max(44, ocpnios_TextPx(60))));
    wxWeakRef<wxButton> self(all);
    all->Bind(wxEVT_BUTTON, [self](wxCommandEvent&) {
      Parts q;
      if (!s_page || !Find(s_page, q)) return;
      static bool running = false;
      if (running) {  // the plugin's button is "Abort" while it downloads
        PressButton(q.download);
        return;
      }
      if (!s_busy.empty()) return;  // one chart is downloading
      int n = 0;
      for (wxWindow* c : q.charts->GetChildren())
        for (wxWindow* k : c->GetChildren())
          if (auto* cb = dynamic_cast<wxCheckBox*>(k)) {
            const bool want = Split(cb).status != Tr("Up to date");
            cb->SetValue(want);
            n += want;
          }
      if (n == 0) return;
      const int keepY = PageScrollY();
      wxWeakRef<wxButton> b(q.download);
      wxTheApp->CallAfter([b, self, keepY]() {
        if (!b) return;
        running = true;
        if (self) self->SetLabel(ocpnios_Tr("Stop Download", "Download stoppen"));
        PressButton(b.get());  // returns when the downloads are over (the plugin's own loop)
        running = false;
        if (self) self->SetLabel(ocpnios_Tr("Download All", "Alles downloaden"));
        Parts r;
        if (s_page && Find(s_page, r)) UncheckAll(r);  // B-16
        // The plugin showed its own controls again while it worked ("Select all", its
        // progress): this page's look once more.
        if (s_page) {
          ocpnios_ChartDldrLook(s_page);
          ocpnios_RefitSettingsPage(s_page);
          ocpnios_SettingsSheetRefit();
        }
        KeepScrollY(keepY);
      });
    });
  }
  // Under the charts: fetch the catalogue again (the plugin's "Update").
  if (wxWindow* tab = p.nb->GetPage(1); tab && tab->GetSizer() && p.update &&
                                        !tab->FindWindowByName("ocpnios_dlupdate")) {
    auto* again = new wxButton(tab, wxID_ANY,
                               ocpnios_Tr("Update Catalog", "Catalogus bijwerken"),
                               wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ocpnios_dlupdate");
    tab->GetSizer()->AddSpacer(20);
    tab->GetSizer()->Add(again, 0, wxEXPAND);
    // A row of its own card, as "Add new catalogue" (not loose text under the charts).
    ocpnios_ListRow(again, 2, 0, wxString());
    // As high as a catalogue row, also with large text (as "Add new catalogue").
    again->SetMinSize(wxSize(-1, std::max(44, ocpnios_TextPx(60))));
    wxButton* upd = p.update;
    again->Bind(wxEVT_BUTTON, [upd](wxCommandEvent&) {
      const int keepY = PageScrollY();  // B-47
      PressButton(upd);
      Parts q;
      if (s_page && Find(s_page, q)) UncheckAll(q);  // B-16
      if (s_page) { ocpnios_RefitSettingsPage(s_page); ocpnios_SettingsSheetRefit(); }
      KeepScrollY(keepY);
    });
  }
  // The catalogues as high as their rows (the list filled the page), the one column
  // over the full width.
  if (auto* tv = qobject_cast<QTreeView*>(p.catalogues->GetHandle())) {
    // No scroll bars: the list is as high as its rows and as wide as the card. With three
    // catalogues the one column became wider than the card, a horizontal scroll bar took
    // room from the last row and the list covered half of "Add new catalogue" under it
    // (build 13 work version).
    tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tv->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // A swipe on the list scrolls the page around it (touch_ui.cpp, "ocpnios_flat"): with
    // large text the list is taller than the screen and a swipe on it did nothing.
    if (!tv->viewport()->property("ocpnios_flat").toBool()) {
      tv->viewport()->setProperty("ocpnios_flat", true);
      if (tv->viewport()->property("ocpnios_kinetic").toBool()) {
        QScroller::ungrabGesture(tv->viewport());
        tv->viewport()->setProperty("ocpnios_kinetic", false);
      }
    }
    const int rows = std::max(1, p.catalogues->GetItemCount());
    const int rowH = std::max(44, ocpnios_TextPx(60));  // CatalogDelegate's row
    p.catalogues->SetMinSize(wxSize(-1, rows * rowH));
    p.catalogues->SetMaxSize(wxSize(-1, rows * rowH));
    tv->setMaximumHeight(rows * rowH);
    // The list and the sizer around it (both stretched to fill the page on iOS).
    if (wxSizer* cs = p.catalogues->GetContainingSizer()) {
      if (wxSizerItem* it = cs->GetItem(p.catalogues)) it->SetProportion(0);
      if (wxWindow* tab = p.catalogues->GetParent(); tab && tab->GetSizer())
        if (wxSizerItem* it = tab->GetSizer()->GetItem(cs, true)) it->SetProportion(0);
    }
    wxWeakRef<wxListCtrl> lr(p.catalogues);
    QPointer<QTreeView> tr(tv);
    (void)rows;
    // Again after the rest of the page code, which gives lists a larger minimum height
    // (and after the sheet has fitted the page).
    auto again = [lr, tr, rowH]() {
      if (!lr || !tr) return;
      // As many rows as there are catalogues now (one was added or removed meanwhile).
      const int h = std::max(1, lr->GetItemCount()) * rowH;
      lr->SetMaxSize(wxSize(-1, h));
      tr->setMaximumHeight(h);
      {
        Parts q;
        if (s_page && Find(s_page, q)) FitChartsHeight(q);
      }
      if (!lr || !tr) return;
      if (tr->viewport()->width() > 100 && lr->GetColumnWidth(0) != tr->viewport()->width())
        lr->SetColumnWidth(0, tr->viewport()->width());
      // SetColumnWidth switches the column to a fixed width: back to the card's width.
      if (QHeaderView* hv = tr->header())
        if (hv->sectionResizeMode(0) != QHeaderView::Stretch)
          hv->setSectionResizeMode(0, QHeaderView::Stretch);
      ocpnios_RoundCorners(tr.data(), 24);  // the card's corners at its new height
      if (lr->GetMinSize().y != h) {
        lr->SetMinSize(wxSize(-1, h));
        if (wxSizer* cs = lr->GetContainingSizer())
          if (wxSizerItem* it = cs->GetItem(lr.get())) it->SetMinSize(wxSize(-1, h));
        lr->GetParent()->Layout();
        {
          // The notebook as high as the taller list (it was fitted before the rows came).
          Parts q;
          if (s_page && Find(s_page, q)) NotebookFit(q);
        }
        if (s_page && s_page->IsShownOnScreen() && !s_inResize) ocpnios_SettingsSheetRefit();
      }
    };
    QTimer::singleShot(0, tv, again);
    // A catalogue added or removed (swiped away): the height again.
    if (tv->model() && !tv->property("ocpnios_dlrows").toBool()) {
      tv->setProperty("ocpnios_dlrows", true);
      QObject::connect(tv->model(), &QAbstractItemModel::rowsRemoved, tv, [again]() {
        QTimer::singleShot(0, again);
      });
      QObject::connect(tv->model(), &QAbstractItemModel::rowsInserted, tv, [again]() {
        QTimer::singleShot(0, again);
      });
    }
    // The plugin's panel sets 160 pt again on every resize (ChartDldrPanel::OnSize): right
    // after it, in the same event, the height of the rows again. Done later (a timer),
    // the sheet on iPad measured the page with 160 pt in between, resized itself, and
    // the two heights alternated without end.
    // A handler in front of the panel's own (wx calls the first handler of the chain first):
    // it runs the plugin's OnSize and puts the heights right straight after it. Bound
    // with Bind instead, it ran before OnSize (wx calls the last bound handler first);
    // a Qt event filter missed the size events wx sends itself.
    if (wxWindow* panel = p.nb->GetParent())
      if (QWidget* pq = panel->GetHandle(); pq && !pq->property("ocpnios_dlresize").toBool()) {
        pq->setProperty("ocpnios_dlresize", true);
        struct AfterSize : wxEvtHandler {
          std::function<void()> fn;
          wxWindow* win = nullptr;
          bool inside = false;
          bool ProcessEvent(wxEvent& e) override {
            if (e.GetEventType() == wxEVT_DESTROY && e.GetEventObject() == win) {
              win->RemoveEventHandler(this);  // the window checks its chain when it goes
              bool done = GetNextHandler() ? GetNextHandler()->ProcessEvent(e) : false;
              wxTheApp->CallAfter([h = this]() { delete h; });
              return done;
            }
            if (e.GetEventType() != wxEVT_SIZE || inside || !GetNextHandler())
              return wxEvtHandler::ProcessEvent(e);
            inside = true;
            s_inResize = true;  // the sheet's own resize: no new fit from here
            GetNextHandler()->ProcessEvent(e);  // the plugin's OnSize first
            fn();
            s_inResize = false;
            inside = false;
            return true;
          }
        };
        auto* h = new AfterSize;
        h->fn = again;
        h->win = panel;
        panel->PushEventHandler(h);
      }
  }
  // The plugin opened a catalogue's charts itself (after adding one it fetches it and
  // shows them): its name in the bar, and Back to the catalogues.
  if (s_fresh) {
    s_fresh = false;
    s_catalogue.clear();
  } else if (s_catalogue.empty() && p.nb->GetSelection() == 1) {
    const long sel = p.catalogues->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (sel >= 0) {
      s_catalogue = p.catalogues->GetItemText(sel, 0);
      ocpnios_SetSettingsTitle(s_catalogue);
    }
  }
  // Back on the list when Settings opens it again; no catalogue marked there (the
  // selected row was drawn grey).
  if (s_catalogue.empty()) {
    if (p.nb->GetSelection() != 0) p.nb->SetSelection(0);
    for (long i = 0; i < p.catalogues->GetItemCount(); i++)
      p.catalogues->SetItemState(i, 0, wxLIST_STATE_SELECTED);
  }
  // "Add Catalog" right under the catalogues (in the plugin's row of buttons the hidden
  // ones left a gap above it).
  if (p.add)
    if (wxSizer* listSizer = p.catalogues->GetContainingSizer(); listSizer && p.add->GetContainingSizer() != listSizer) {
      if (wxSizer* old = p.add->GetContainingSizer()) old->Detach(p.add);
      listSizer->Add(p.add, 0, wxEXPAND);
    }
  // A row of its own card in iOS style, not loose text under the list (build 13
  // work version). Not an action row of fit_width.cpp any more: that would style it
  // back to plain text on its next pass. At least an iOS row high: at its own best height
  // (24 pt) its text was cut in half under three catalogues.
  if (p.add && p.add->GetHandle() && !p.add->GetHandle()->property("ocpnios_dladdrow").toBool()) {
    QWidget* q = p.add->GetHandle();
    q->setProperty("ocpnios_dladdrow", true);
    q->setProperty("ocpnios_actionrow", false);
    q->setStyleSheet(QString());
    ocpnios_ListRow(p.add, 2, 0, wxString());
  }
  // As high as a catalogue row (CatalogDelegate), also with large text.
  if (const int rowH = std::max(44, ocpnios_TextPx(60)); p.add && p.add->GetMinSize().y < rowH)
    p.add->SetMinSize(wxSize(-1, rowH));
  // The same width as the catalogue card above it: no side border (the page code gives
  // action rows 16 pt on both sides), the gap above it as a spacer.
  if (p.add)
    if (wxSizer* ls = p.catalogues->GetContainingSizer())
      if (wxSizerItem* ai = ls->GetItem(p.add); ai && (ai->GetFlag() & (wxLEFT | wxRIGHT | wxTOP))) {
        ai->SetFlag(wxEXPAND);
        ai->SetBorder(0);
        // The spacer once; the page code may set the border again on a later pass.
        if (!p.add->GetHandle()->property("ocpnios_dladdgap").toBool()) {
          p.add->GetHandle()->setProperty("ocpnios_dladdgap", true);
          int at = 0;
          for (wxSizerItem* it : ls->GetChildren()) {
            if (it == ai) break;
            at++;
          }
          ls->InsertSpacer(at, 20);
        }
      }
  // Both tabs laid out again with the sizes above.
  for (size_t i = 0; i < p.nb->GetPageCount(); i++) p.nb->GetPage(i)->Layout();
  NotebookFit(p);
  page->Layout();
  if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) sw->FitInside();
}

// Back from a catalogue's charts to the catalogues (options_ios.cpp, IosBack).
bool ocpnios_ChartDldrBack() {
  if (!s_page || !s_busy.empty()) return false;
  // By what is on screen: the plugin also shows the charts itself (after adding a
  // catalogue).
  Parts p;
  if (!s_page->IsShownOnScreen() || !Find(s_page, p) || p.nb->GetSelection() != 1) {
    s_catalogue.clear();
    return false;
  }
  s_catalogue.clear();
  p.nb->SetSelection(0);
  ocpnios_SetSettingsTitle(ocpnios_Tr("Download Charts", "Kaarten downloaden"));
  { ocpnios_RefitSettingsPage(s_page); ocpnios_SettingsSheetRefit(); }
  return true;
}

// Own tests only (test_actions_ios.cpp, OCPNIOS_TEST_SCREEN): as a user's taps.
// The catalogue by its name in the list or in the ChartSources setting: opened as a tap.
bool ocpnios_TestOpenCatalogue(const wxString& name) {
  Parts p;
  if (!s_page || !s_page->IsShownOnScreen() || !Find(s_page, p) || !p.catalogues) return false;
  wxString v;
  wxArrayString cfg;
  if (pConfig && pConfig->Read("/Settings/ChartDnldr/ChartSources", &v))
    cfg = wxSplit(v, '|', '\0');
  // Row i is source i of ChartSources: the plugin fills the list in that order and does not
  // sort it (as DownloadedCharts in plugin_list_ios.cpp).
  for (long i = 0; i < p.catalogues->GetItemCount(); i++) {
    const bool byCfg = size_t(i) * 3 < cfg.size() && cfg[i * 3] == name;
    if (p.catalogues->GetItemText(i, 0) == name || byCfg) {
      // Later: fetching may end in a modal message, which waits.
      const int row = int(i);
      wxTheApp->CallAfter([row]() { CatalogueTap::Open(row); });
      return true;
    }
  }
  return false;
}
// The charts of a catalogue on screen, with rows.
bool ocpnios_TestChartsShown() {
  Parts p;
  return s_page && s_page->IsShownOnScreen() && Find(s_page, p) && p.nb->GetSelection() == 1 &&
         p.charts && !p.charts->GetChildren().empty();
}
bool ocpnios_TestDownloading() { return !s_busy.empty(); }
// "Update Catalog" under the charts, or "Add new catalogue" under the catalogues.
bool ocpnios_TestPress(bool add) {
  Parts p;
  if (!s_page || !Find(s_page, p) || !p.nb || p.nb->GetPageCount() < 2) return false;
  if (add) {
    if (!p.add) return false;
    wxWeakRef<wxButton> b(p.add);
    wxTheApp->CallAfter([b]() { if (b) PressButton(b.get()); });  // the form waits modally
    return true;
  }
  wxButton* again = dynamic_cast<wxButton*>(p.nb->GetPage(1)->FindWindowByName("ocpnios_dlupdate"));
  if (!again) return false;
  wxWeakRef<wxButton> b(again);
  wxTheApp->CallAfter([b]() { if (b) PressButton(b.get()); });
  return true;
}
// The first chart that is not up to date: downloaded as a tap on its symbol.
bool ocpnios_TestDownloadFirst() {
  Parts p;
  if (!ocpnios_TestChartsShown() || !Find(s_page, p)) return false;
  for (wxWindow* c : p.charts->GetChildren())
    for (wxWindow* k : c->GetChildren()) {
      auto* cb = dynamic_cast<wxCheckBox*>(k);
      if (!cb || !cb->IsShown() || !cb->GetHandle()) continue;
      if (Split(cb).status == Tr("Up to date")) continue;
      for (QObject* o : cb->GetHandle()->children())
        if (auto* row = dynamic_cast<ChartRow*>(o)) {
          row->Act(cb);
          return true;
        }
    }
  return false;
}

// The plugin's "Update" (chartdldr_pi.cpp, UpdateChartList): the catalogue fetched without
// the download window of the desktop. The catalogue's row shows a ring that fills (painted
// by CatalogDelegate, plugin_list_ios.cpp); a tap on it stops the fetch. Then "Reading
// charts" in the row while the plugin fills its list. Input elsewhere waits: the plugin
// waits here and the page must not go away under it (the window it had was modal).
namespace {
struct FetchEvents : wxEvtHandler {
  bool done = false, ok = false;
  long long total = -1, got = 0;
  void OnEvent(OCPN_downloadEvent& ev) {
    if (ev.getDLEventCondition() == OCPN_DL_EVENT_TYPE_END) {
      done = true;
      ok = ev.getDLEventStatus() == OCPN_DL_NO_ERROR;
    } else if (ev.getDLEventCondition() == OCPN_DL_EVENT_TYPE_PROGRESS) {
      total = ev.getTotal();
      got = ev.getTransferred();
    }
  }
};
// Taps, keys and the wheel go only to the catalogue list while it fetches. Touch events
// pass: blocked on a parent of the list, the parent took the touch over, its end went
// there and the list never got the tap that stops the fetch (OCI-220). A tap still reaches
// other controls as the mouse events made from it, and those are blocked.
class FetchInputGate : public QObject {
 public:
  QPointer<QWidget> list;
  bool eventFilter(QObject* o, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonRelease:
      case QEvent::MouseButtonDblClick:
      case QEvent::KeyPress:
      case QEvent::Wheel:
        break;
      default:
        return false;
    }
    // Only widgets: the window passes the event on to them. The catalogue list itself
    // (its tap stops the fetch) gets it.
    if (!o->isWidgetType()) return false;
    auto* w = static_cast<QWidget*>(o);
    return !(list && (w == list || list->isAncestorOf(w)));
  }
};
void RepaintCatalogues() {
  Parts p;
  if (s_page && Find(s_page, p))
    if (auto* tv = qobject_cast<QTreeView*>(p.catalogues->GetHandle())) tv->viewport()->repaint();
}
}  // namespace

_OCPN_DLStatus ocpnios_FetchCatalogue(const wxString& url, const wxString& path) {
  static FetchEvents* events = [] {
    auto* e = new FetchEvents;  // kept: a late event of a stopped fetch still finds it
    e->Connect(wxEVT_DOWNLOAD_EVENT,
               (wxObjectEventFunction)(wxEventFunction)&FetchEvents::OnEvent);
    return e;
  }();
  events->done = events->ok = false;
  events->total = -1;
  events->got = 0;
  Parts p;
  QTreeView* tv = nullptr;
  if (s_page && Find(s_page, p)) {
    s_fetchRow = int(SelectedCatalogue(p));
    tv = qobject_cast<QTreeView*>(p.catalogues->GetHandle());
  }
  if (s_fetchRow < 0) s_fetchRow = 0;
  s_fetchFrac = -1;
  s_fetchCancel = false;
  s_fetchReading = false;
  FetchInputGate gate;
  if (tv) gate.list = tv->viewport();
  qApp->installEventFilter(&gate);
  long handle = 0;
  OCPN_downloadFileBackground(url, path, events, &handle);
  while (!events->done && !s_fetchCancel) {
    s_fetchFrac = events->total > 0 ? double(events->got) / double(events->total) : -1;
    RepaintCatalogues();
    wxTheApp->ProcessPendingEvents();
    wxYield();
    wxMilliSleep(20);
  }
  qApp->removeEventFilter(&gate);
  _OCPN_DLStatus ret = OCPN_DL_ABORTED;
  if (s_fetchCancel) {
    OCPN_cancelDownloadFileBackground(handle);
  } else {
    ret = events->ok ? OCPN_DL_NO_ERROR : OCPN_DL_FAILED;
  }
  // `path` is the plugin's temporary file, which it copies over the catalogue whatever
  // the outcome: stopped or failed, the copy would leave a part of the file, or none, as
  // the catalogue. Without the file the copy fails and the catalogue stays (OCI-220).
  if (ret != OCPN_DL_NO_ERROR && wxFileExists(path)) wxRemoveFile(path);
  s_fetchResult = ret;
  if (ret == OCPN_DL_NO_ERROR) {
    // The plugin reads the catalogue and fills its list now, without returning to the
    // event loop: the text is painted before that, and goes once the loop runs again.
    s_fetchReading = true;
    RepaintCatalogues();
    // Reading a large one takes seconds (NOAA, 7280 charts: 8 to 14 s in the simulator).
    // The app's busy box shows it, under the catalogues and their buttons: its spinner is a
    // Core Animation animation and turns on while the main thread reads (OCI-220).
    Parts q;  // again: the page may have changed during the download
    QWidget* under = s_page && Find(s_page, q) && q.add ? q.add->GetHandle() : nullptr;
    ocpnios_ShowBusyHudText(QString::fromUtf8(ocpnios_Tr("Loading Catalog…", "Catalogus laden…").utf8_str().data()),
                            under);
  }
  QTimer::singleShot(0, qApp, [] {
    ocpnios_HideBusyHud();
    s_fetchRow = -1;
    s_fetchReading = false;
    s_fetchCancel = false;
    RepaintCatalogues();
  });
  if (ret != OCPN_DL_NO_ERROR) {
    s_fetchRow = -1;
    RepaintCatalogues();
  }
  return ret;
}
// For CatalogDelegate (plugin_list_ios.cpp): the row being fetched and how far, -1 none.
int ocpnios_CatalogueFetchRow(double* frac, bool* reading) {
  if (frac) *frac = s_fetchFrac;
  if (reading) *reading = s_fetchReading;
  return s_fetchRow;
}

// Settings opens the page anew: the list of catalogues.
void ocpnios_ChartDldrReset() {
  s_catalogue.clear();
  s_fresh = true;
}

#endif  // __OCPN__IOS__
