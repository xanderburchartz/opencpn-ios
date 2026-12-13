// Weather Routing progress on the iPhone and iPad (opencpn-ios #8). While routings
// computed, the list of routings ran off the screen and its State column with it, and the
// window covered the chart, so the route could not be seen growing. Here:
// - the state of a routing as a short label and a symbol (computing with its progress,
//   done, failed, waiting), for the list rows (list_rows_ios.cpp);
// - while routings compute, the sheet becomes a panel at the bottom at half the screen,
//   with a grabber to drag it to a third, half or almost all of the screen, as an iOS sheet
//   with detents (window_fit.cpp); the chart above it stays usable;
// - a block at the top of the sheet with the progress of the whole run: "Computing 2/6 ·
//   1830 NM", after the run "Done 8/8 · 2 failed".
// The progress text itself comes from the plugin (FIXUP in app/cmake/ios-plugins.cmake):
// "Computing... 42%, 1830 NM", the share of the great circle from start to destination
// done and the shortest distance from the isochrones to the destination so far.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <algorithm>
#include <vector>

#include <wx/frame.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/toplevel.h>
#include <wx/weakref.h>

#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <QVBoxLayout>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMouseEvent>
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <cstdlib>
#include <wx/log.h>
#include <wx/menu.h>
#include <wx/splitter.h>
#include <wx/gauge.h>

#include "color_scheme.h"  // ocpnios_UiLook
#include "wr_run_rows.h"   // kWr..., ocpnios_WrRunRows


int ocpnios_TextPx(int px);                                  // ios_look.mm
QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm
void ocpnios_SheetToHalfPanel(QWidget* w);                    // window_fit.cpp
void ocpnios_PanelToSheet(QWidget* w);                        // window_fit.cpp
bool ocpnios_IsHalfPanel(QWidget* w);                         // window_fit.cpp
bool ocpnios_PhoneLandscape(QWidget* w);                      // window_fit.cpp
int ocpnios_UsableHeight(QWidget* w);                         // window_fit.cpp
void ocpnios_SetPanelDetent(QWidget* w, int pct);             // window_fit.cpp
bool ocpnios_TestChooseMenu(const QString& text);             // context_menu_ios.mm
bool ocpnios_TestChooseSheet(const QString& text);            // action_sheet.mm
bool ocpnios_TestAnswer(const QString& text);  // action_sheet.mm
wxString ocpnios_Tr(const char* en, const char* nl);          // ios_tr.cpp


namespace {

const char* kDomain = "opencpn-weather_routing_pi";

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }
QString Tr(const char* s) { return Q(wxGetTranslation(s, kDomain)); }

}  // namespace

// The routings' State column: "State" in the plugin's language.
bool ocpnios_WrStateColumn(const QString& head) {
  return head == Tr("State") || head == "State";
}

// The kind of a State value, its progress (0-99, computing only) and a short label:
// "42 % · 1830 NM", "Done", "Failed", "Waiting". kWrNone for "Not Computed" and empty.
int ocpnios_WrState(const QString& v, int* pct, QString* label) {
  if (pct) *pct = 0;
  if (label) label->clear();
  const QString s = v.trimmed();
  if (s.isEmpty() || s == Tr("Not Computed") || s == "Not Computed") return kWrNone;
  for (const QString& comp : {Tr("Computing..."), QString("Computing...")}) {
    if (!s.startsWith(comp)) continue;
    static const QRegularExpression re("(\\d+)%,\\s*(.+)$");
    const auto m = re.match(s.mid(comp.size()));
    if (m.hasMatch()) {
      if (pct) *pct = m.captured(1).toInt();
      if (label) *label = m.captured(1) + QString::fromUtf8(" %  ·  ") + m.captured(2);
    } else if (label) {
      *label = Q(ocpnios_Tr("Computing", "Berekenen"));
    }
    return kWrBusy;
  }
  if (s == Tr("Complete") || s == "Complete") {
    if (label) *label = Q(ocpnios_Tr("Done", "Klaar"));
    return kWrDone;
  }
  if (s == Tr("Waiting...") || s == "Waiting...") {
    if (label) *label = Q(ocpnios_Tr("Waiting", "Wacht"));
    return kWrWaiting;
  }
  if (label) *label = Q(ocpnios_Tr("Failed", "Mislukt"));
  return kWrFailed;
}

// Colour of a state in the list and the progress block. At dusk and night the night
// filter turns the window red, so the symbol's shape tells the states apart there.
QColor ocpnios_WrStateColour(int kind) {
  const bool dark = ocpnios_UiLook() != kUiLight;
  switch (kind) {
    case kWrBusy: return dark ? QColor(0x0a, 0x84, 0xff) : QColor(0x00, 0x7a, 0xff);
    case kWrDone: return dark ? QColor(0x30, 0xd1, 0x58) : QColor(0x34, 0xc7, 0x59);
    case kWrFailed: return dark ? QColor(0xff, 0x45, 0x3a) : QColor(0xff, 0x3b, 0x30);
    default: return QColor(0x8e, 0x8e, 0x93);
  }
}

// The state's symbol, centred in r (a square): a circle filling up while computing, a
// check, a cross, a stop sign, a clock.
void ocpnios_WrDrawState(QPainter* p, const QRectF& r, int kind, int pct, const QColor& c) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  if (kind == kWrBusy) {
    const qreal w = std::max<qreal>(1.5, r.width() / 9);
    const QRectF e = r.adjusted(w / 2, w / 2, -w / 2, -w / 2);
    p->setPen(QPen(c, w));
    p->setBrush(Qt::NoBrush);
    p->drawEllipse(e);
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    p->drawPie(e, 90 * 16, -(int)(360 * 16 * std::clamp(pct, 3, 100) / 100));
    p->restore();
    return;
  }
  const char* name = kind == kWrDone     ? "checkmark.circle.fill"
                     : kind == kWrFailed ? "xmark.circle.fill"
                     : kind == kWrStopped ? "stop.circle.fill"
                                          : "clock";
  QImage img = ocpnios_SymbolImage(name, std::max(8, (int)r.width()));
  if (!img.isNull()) {
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const qreal dpr = img.devicePixelRatio();
    QPainter ip(&img);
    ip.setCompositionMode(QPainter::CompositionMode_SourceIn);
    ip.fillRect(img.rect(), c);
    ip.end();
    img.setDevicePixelRatio(dpr);
    const QSizeF sz = QSizeF(img.size()) / dpr;
    p->drawImage(QPointF(r.center().x() - sz.width() / 2, r.center().y() - sz.height() / 2), img);
  }
  p->restore();
}

namespace {

bool IsWeatherRouting(wxWindow* top) {
  auto* f = dynamic_cast<wxFrame*>(top);
  if (!f) return false;
  const wxString t = f->GetTitle();
  return t.StartsWith(wxGetTranslation("Weather Routing", kDomain)) || t.StartsWith("Weather Routing");
}

// The routings list and its State column.
wxListCtrl* RoutingList(wxWindow* w, int* stateCol) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (auto* l = dynamic_cast<wxListCtrl*>(c)) {
      for (int k = 0; k < l->GetColumnCount(); k++) {
        wxListItem it;
        it.SetMask(wxLIST_MASK_TEXT);
        if (l->GetColumn(k, it) && ocpnios_WrStateColumn(Q(it.GetText()))) {
          *stateCol = k;
          return l;
        }
      }
    }
    if (wxListCtrl* l = RoutingList(c, stateCol)) return l;
  }
  return nullptr;
}

struct Run {
  WrStates kinds;  // per routing, last tick
  WrParts rows;    // per routing, its part in this run (kRunOut ...)
  int total = 0;           // routings in this run
  int finished = 0;        // of which finished (failed ones included)
  int failed = 0;          // of which failed
  int stopped = 0;         // of which stopped (Stop, Reset All): back to not computed
  bool busy = false;
  bool ended = false;      // a run ended while the window was open
  bool halved = false;     // the sheet was made a half panel for this run
  QString distance;        // of the first computing routing
  double progress = 0;     // of the whole run, 0-1
};
Run s_run;
wxWeakRef<wxWindow> s_wr;

// The progress of the run at the top of the sheet, under its header: a symbol, "Computing
// 2/6 · 1830 NM" or "Done 8/8 · 2 failed", and a bar for the whole run. In the window's
// own colours; at dusk and night the night filter makes it red as the rest.
class ProgressBlock : public QWidget {
 public:
  explicit ProgressBlock(QWidget* parent) : QWidget(parent) {
    setObjectName("ocpnios_wr_progress");
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedHeight(ocpnios_TextPx(70));
  }
  void SetState(int kind, double progress, const QString& text) {
    if (kind == m_kind && std::abs(progress - m_progress) < 0.002 && text == m_text &&
        m_look == ocpnios_UiLook())
      return;
    m_kind = kind, m_progress = progress, m_text = text, m_look = ocpnios_UiLook();
    setFixedHeight(ocpnios_TextPx(70));
    update();
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = ocpnios_UiLook() != kUiLight;
    const QRectF card = QRectF(rect()).adjusted(ocpnios_TextPx(16), ocpnios_TextPx(8),
                                                -ocpnios_TextPx(16), -ocpnios_TextPx(4));
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white));
    p.drawRoundedRect(card, ocpnios_TextPx(12), ocpnios_TextPx(12));
    const QColor c = ocpnios_WrStateColour(m_kind);
    const qreal pad = ocpnios_TextPx(14), sym = ocpnios_TextPx(17);
    const qreal lineY = card.top() + ocpnios_TextPx(22);
    ocpnios_WrDrawState(&p, QRectF(card.left() + pad, lineY - sym / 2, sym, sym), m_kind,
                        int(m_progress * 100), c);
    QFont f = font();
    f.setPixelSize(ocpnios_TextPx(15));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(m_kind == kWrFailed ? c : dark ? QColor(Qt::white) : QColor(Qt::black));
    const QRectF tr(card.left() + pad + sym + ocpnios_TextPx(8), lineY - ocpnios_TextPx(12),
                    card.width() - 2 * pad - sym - ocpnios_TextPx(8), ocpnios_TextPx(24));
    p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(f).elidedText(m_text, Qt::ElideRight, int(tr.width())));
    const qreal h = std::max(3, ocpnios_TextPx(4));
    const QRectF track(card.left() + pad, card.bottom() - pad - h + ocpnios_TextPx(2),
                       card.width() - 2 * pad, h);
    p.setPen(Qt::NoPen);  // the text's pen drew a dark line around the bar
    p.setBrush(dark ? QColor(0x3a, 0x3a, 0x3c) : QColor(0xe5, 0xe5, 0xea));
    p.drawRoundedRect(track, h / 2, h / 2);
    p.setBrush(m_kind == kWrBusy ? ocpnios_WrStateColour(kWrBusy) : c);
    p.drawRoundedRect(QRectF(track.left(), track.top(),
                             track.width() * std::clamp(m_progress, 0.02, 1.0), h),
                      h / 2, h / 2);
  }

 private:
  int m_kind = -1, m_look = -1;
  double m_progress = -1;
  QString m_text;
};
QPointer<ProgressBlock> s_block;

// The block in the window's header holder (window_fit.cpp: header and the hidden menu bar
// in one column, the frame's menu widget), under the header.
ProgressBlock* Block(QWidget* top) {
  if (s_block && s_block->window() == top) return s_block;
  QWidget* header = top->findChild<QWidget*>("ocpnios_sheet_header");
  QWidget* holder = header ? header->parentWidget() : nullptr;
  auto* col = holder ? qobject_cast<QVBoxLayout*>(holder->layout()) : nullptr;
  if (!col || holder == top) return nullptr;
  s_block = new ProgressBlock(holder);
  s_block->hide();
  col->insertWidget(col->indexOf(header) + 1, s_block);
  return s_block;
}

// In the half panel the routings matter: the positions part of the window goes, and comes
// back with the full sheet (the plugin's splitter: positions above, routings below).
wxSplitterWindow* Splitter(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (auto* sp = dynamic_cast<wxSplitterWindow*>(c)) return sp;
    if (wxSplitterWindow* sp = Splitter(c)) return sp;
  }
  return nullptr;
}
// The positions pane comes back at the sash it had. On iOS the splitter is always split
// horizontally, positions above the routings (FIXUP in WeatherRoutingUI.cpp).
wxWeakRef<wxWindow> s_positions;
int s_sash = 0;
// With the iOS sheet (wr_sheet_ios.cpp) the plugin's panel is hidden as a whole.
bool HasSheet(wxWindow* wr) {
  return wr->GetHandle() && wr->GetHandle()->property("ocpnios_wrsheet").toBool();
}
void ShowPositions(wxWindow* wr, bool show) {
  if (HasSheet(wr)) return;
  wxSplitterWindow* sp = Splitter(wr);
  if (!sp) return;
  if (!show && sp->IsSplit()) {
    s_positions = sp->GetWindow1();
    s_sash = sp->GetSashPosition();
    sp->Unsplit(sp->GetWindow1());
  } else if (show && !sp->IsSplit() && s_positions) {
    s_positions->Show();
    sp->SplitHorizontally(s_positions.get(), sp->GetWindow1(), s_sash);
  }
}
// The splitter has a sash gravity (0.35 on iOS): back from the half panel to the taller
// sheet the positions grew by part of the difference. The sheet's sash is kept when it
// becomes a half panel and put back the first time it is a sheet again, scaled to the
// sheet's height then (after a turn of the device, another text size).
int s_sheetSash = 0, s_sheetHeight = 0;
void SaveSheetSash(wxWindow* wr) {
  if (HasSheet(wr)) return;
  wxSplitterWindow* sp = Splitter(wr);
  if (s_sheetSash || !sp || !sp->IsSplit() || sp->GetSize().y <= 0) return;
  s_sheetSash = sp->GetSashPosition();
  s_sheetHeight = sp->GetSize().y;
}
void RestoreSheetSash(wxWindow* wr) {
  wxSplitterWindow* sp = Splitter(wr);
  // Kept until a tick that finds the splitter laid out.
  if (!s_sheetSash || !sp || !sp->IsSplit() || sp->GetSize().y <= 0) return;
  sp->SetSashPosition(s_sheetSash * sp->GetSize().y / s_sheetHeight);
  s_sheetSash = 0;
}

// The plugin's own bar under the list counts finished routings only; while the block shows
// the run it is left out (at night it was a wide bright bar under the list).
void ShowGauge(wxWindow* w, bool show) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (auto* g = dynamic_cast<wxGauge*>(c)) {
      if (g->IsShown() != show) {
        g->Show(show);
        if (g->GetParent()) g->GetParent()->Layout();
      }
      continue;
    }
    ShowGauge(c, show);
  }
}

void Tick();

// Opened again while computing: at once the half panel, not a second later with the
// timer; dragged to another detent: the positions at once (Tick).
class ShowWatch : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    // Once per turn of the event loop: a drag on the grabber resizes on every frame.
    if ((ev->type() == QEvent::Show || ev->type() == QEvent::Resize) && !m_pending) {
      m_pending = true;
      QTimer::singleShot(0, this, [this]() {
        m_pending = false;
        Tick();
      });
    }
    return QObject::eventFilter(obj, ev);
  }

 private:
  bool m_pending = false;
};

}  // namespace
// Ticks so far and the time they took. Always counted (a timer, cheap); read only by the
// drag hook in test_screen_ios.cpp, to count them per drag.
int ocpnios_wr_ticks = 0;
qint64 ocpnios_wr_tick_ns = 0;
namespace {

void TickBody();
void Tick() {
  ocpnios_wr_ticks++;
  QElapsedTimer el;
  el.start();
  TickBody();
  ocpnios_wr_tick_ns += el.nsecsElapsed();
}

void TickBody() {
  wxWindow* wr = s_wr.get();
  if (!wr) {
    for (wxWindow* w : wxTopLevelWindows)
      if (IsWeatherRouting(w)) {
        s_wr = wr = w;
        break;
      }
  }
  if (!wr) return;
  QWidget* top = wr->GetHandle();
  if (top && !top->property("ocpnios_wr_watch").toBool()) {
    top->setProperty("ocpnios_wr_watch", true);
    top->installEventFilter(new ShowWatch(top));
  }
  int col = -1;
  wxListCtrl* list = RoutingList(wr, &col);
  if (!list || !top) return;

  std::vector<WrRow> kinds;
  int busy = 0;
  double running = 0;
  QString firstDist;
  for (int i = 0; i < list->GetItemCount(); i++) {
    int pct = 0;
    QString label;
    const int k = ocpnios_WrState(Q(list->GetItemText(i, col)), &pct, &label);
    kinds.push_back({static_cast<std::uintptr_t>(list->GetItemData(i)), k});
    if (k == kWrBusy || k == kWrWaiting) busy++;
    if (k == kWrBusy) {
      running += pct / 100.0;
      const int dot = label.lastIndexOf(QString::fromUtf8("·"));
      if (firstDist.isEmpty() && dot >= 0) firstDist = label.mid(dot + 1).trimmed();
    }
  }
  // Rows that went from finished or failed to not computed (Reset All after a run).
  bool cleared = false;
  if (busy && !s_run.busy) {
    // A new run; the states of the last tick stay, so a routing started and done since then
    // counts on this first tick too.
    WrStates was = std::move(s_run.kinds);
    s_run = Run();
    s_run.kinds = std::move(was);
    s_run.busy = true;
  }
  cleared = ocpnios_WrRunRows(s_run.rows, s_run.kinds, kinds, s_run.busy);
  if (s_run.busy) {
    const WrRunCount c = ocpnios_WrRunCount(s_run.rows);
    s_run.total = c.total;
    s_run.finished = c.finished;
    s_run.failed = c.failed;
    s_run.stopped = c.stopped;
    if (!firstDist.isEmpty()) s_run.distance = firstDist;
    s_run.progress = s_run.total ? (s_run.finished + running) / s_run.total : 0;
    if (!busy) {
      s_run.busy = false;
      s_run.ended = wr->IsShown();
      // Stopped rows did not get there: the bar as far as the run went.
      s_run.progress = s_run.stopped && s_run.total ? double(s_run.finished) / s_run.total : 1;
    }
  }
  // After the run, Reset All: computed routings back to not computed, the block has nothing
  // to say. Rows only stopped show "Stopped".
  if (!busy && s_run.ended && cleared) s_run.ended = false;
  s_run.kinds = ocpnios_WrStates(kinds);
  // wxQt changes the list's text without a repaint of its rows: the state shown stood still
  // until something else redrew the list. While computing, once a second.
  if ((busy || s_run.busy) && wr->IsShown())
    if (auto* view = qobject_cast<QAbstractScrollArea*>(list->GetHandle()))
      view->viewport()->update();

  if (!wr->IsShown()) {
    // Closed: the next time it opens it is the sheet it was, without the block.
    s_run.ended = false;
    s_run.halved = false;
    if (ocpnios_IsHalfPanel(top)) {
      ShowPositions(wr, true);
      ocpnios_PanelToSheet(top);
    }
    if (s_block) s_block->hide();
    ShowGauge(wr, true);
    return;
  }
  // Computing: the sheet becomes a half panel once per run (or per opening), so the route
  // is seen on the chart; a drag on the grabber to the large detent is kept.
  if (!ocpnios_IsHalfPanel(top)) RestoreSheetSash(wr);
  bool halvedNow = false;
  if (s_run.busy && !s_run.halved) {
    s_run.halved = halvedNow = true;
    if (!ocpnios_IsHalfPanel(top)) SaveSheetSash(wr);
    ShowPositions(wr, false);
    ocpnios_SheetToHalfPanel(top);
  }
  // As an iOS sheet: dragged to the large detent it shows all it holds, the positions too;
  // at the smaller ones only the routings. Not on the tick that made the half panel: the
  // window may still have the sheet's height (Resize brings the next tick).
  if (ocpnios_IsHalfPanel(top) && !halvedNow) {
    const int avail = ocpnios_UsableHeight(top);
    // Not on a phone in landscape: there the positions left room for one routing only.
    ShowPositions(wr, !ocpnios_PhoneLandscape(top) && top->height() > avail * 3 / 4);
  }
  ProgressBlock* block = Block(top);
  if (!block) return;
  if (!(s_run.busy || s_run.ended) || s_run.total == 0) {
    if (block->isVisible()) block->hide();
    ShowGauge(wr, true);
    return;
  }
  ShowGauge(wr, false);
  const QString count = QString(" %1/%2").arg(s_run.finished).arg(s_run.total);
  QString text;
  int kind = kWrBusy;
  if (s_run.busy) {
    text = Q(ocpnios_Tr("Computing", "Berekenen")) + count;
    if (!s_run.distance.isEmpty()) text += QString::fromUtf8("  ·  ") + s_run.distance;
  } else {
    kind = s_run.failed ? kWrFailed : s_run.stopped ? kWrStopped : kWrDone;
    // Stopped before any routing finished: "Stopped"; else "Done 5/8 · 3 stopped".
    if (s_run.stopped && !s_run.finished)
      text = Q(ocpnios_Tr("Stopped", "Gestopt"));
    else
      text = Q(ocpnios_Tr("Done", "Klaar")) + count;
    if (s_run.stopped && s_run.finished)
      text += QString::fromUtf8("  ·  ") + QString::number(s_run.stopped) + " " +
              Q(ocpnios_Tr("stopped", "gestopt"));
    if (s_run.failed)
      text += QString::fromUtf8("  ·  ") + QString::number(s_run.failed) + " " +
              Q(ocpnios_Tr("failed", "mislukt"));
  }
  block->SetState(kind, s_run.progress, text);
  if (!block->isVisible()) block->show();
}

}  // namespace

namespace {
// Own tests only, with OCPNIOS_TEST_SCREEN set (test_screen_ios.cpp): a script writes one
// command into Documents/ocpnios_test_wr, as the user's taps would do:
//   compute-all  the menu's "Compute All";   reset-all  "Reset All"
//   states       logs each row's state and part in the run
//   compute      "Compute" (the selected routings);   stop  "Stop" (the selected ones);   select-all, select:<n>  every routing, row n
//   close        Done;   open  the toolbar's globe (shows the window again)
//   choose:<text> a button of the open message, or a line of the open iOS menu or action
//                sheet; without a text: closes the share sheet
//   answer:<text> that text in the open question, and OK
//   detent:<pct> the panel at <pct> % of the screen, as after a drag on the grabber
//   probe        logs which window takes a tap on the chart above the panel
//   tap:<x>,<y>  a tap at that screen point (in points), as a finger there
void TestCommand(const QString& cmd) {
  wxWindow* wr = s_wr.get();
  auto* frame = dynamic_cast<wxFrame*>(wr);
  if (!frame) return;
  QWidget* top = wr->GetHandle();
  auto menu = [frame](const char* msgid) {
    wxMenuBar* mb = frame->GetMenuBar();
    const wxString want = wxStripMenuCodes(wxGetTranslation(msgid, kDomain));
    for (size_t m = 0; mb && m < mb->GetMenuCount(); m++)
      for (wxMenuItem* it : mb->GetMenu(m)->GetMenuItems())
        if (it->GetItemLabelText() == want) {
          // The plugin binds its handlers on the menu (WeatherRoutingUI.cpp).
          return it->GetMenu()->SendEvent(it->GetId());
        }
    return false;
  };
  bool ok = true;
  if (cmd == "compute-all") ok = menu("Compute &All");
  else if (cmd == "reset-all") ok = menu("&Reset All");
  else if (cmd == "stop") ok = menu("&Stop");
  else if (cmd == "compute") ok = menu("&Compute");
  else if (cmd == "states") {
    QStringList k, r;
    for (const auto& v : s_run.kinds) k << QString::number(v.second);
    for (const auto& v : s_run.rows) r << QString::number(v.second);
    wxLogMessage("ocpnios test wr: states kinds %s rows %s total %d finished %d stopped %d busy %d",
                 k.join(',').toUtf8().constData(), r.join(',').toUtf8().constData(), s_run.total,
                 s_run.finished, s_run.stopped, int(s_run.busy));
  }
  else if (cmd == "select-all" || cmd.startsWith("select:")) {
    int col = -1;
    wxListCtrl* list = RoutingList(wr, &col);
    ok = list != nullptr;
    const int only = cmd == "select-all" ? -1 : cmd.mid(7).toInt();
    for (int i = 0; list && i < list->GetItemCount(); i++)
      list->SetItemState(i, only < 0 || i == only ? wxLIST_STATE_SELECTED : 0,
                         wxLIST_STATE_SELECTED);
  }
  else if (cmd.startsWith("choose:")) {
    const QString want = cmd.mid(7);
    ok = false;
    if (QWidget* m = want.isEmpty() ? nullptr : QApplication::activeModalWidget())
      for (QAbstractButton* b : m->findChildren<QAbstractButton*>())
        if (!ok && QString(b->text()).remove('&') == want) {
          ok = true;
          QTimer::singleShot(0, b, [b] { b->click(); });
        }
    ok = ok || ocpnios_TestChooseMenu(want) || ocpnios_TestChooseSheet(want);
  }
  else if (cmd.startsWith("answer:")) ok = ocpnios_TestAnswer(cmd.mid(7));
  else if (cmd == "close") wr->Show(false);
  else if (cmd == "open") { wr->Show(true); wr->Raise(); }
  else if (cmd.startsWith("detent:")) ocpnios_SetPanelDetent(top, cmd.mid(7).toInt());
  else if (cmd.startsWith("sheet:") && top) {
    QObject* s = top->findChild<QObject*>("ocpnios_wrsheet");
    ok = s != nullptr;
    if (s) s->setProperty("ocpnios_test", QVariant()), s->setProperty("ocpnios_test", cmd.mid(6));
  }
  else if (cmd == "probe" && top) {
    const QRect g = top->frameGeometry();
    const QPoint at(g.center().x(), g.top() - 60);
    QWidget* hit = QApplication::widgetAt(at);
    QWidget* win = hit ? hit->window() : nullptr;
    wxLogMessage("ocpnios test wr: probe (%d,%d) panel top %d: %s in %s", at.x(), at.y(),
                 g.top(), hit ? hit->metaObject()->className() : "nothing",
                 win == top ? "Weather Routing" : win ? win->metaObject()->className() : "-");
  } else if (cmd.startsWith("tap:")) {
    const QStringList xy = cmd.mid(4).split(',');
    const QPoint at(xy.value(0).toInt(), xy.value(1).toInt());
    QWidget* hit = QApplication::widgetAt(at);
    ok = hit != nullptr;
    if (hit) {
      const QPointF local = hit->mapFromGlobal(QPointF(at));
      for (QEvent::Type t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent ev(t, local, QPointF(at), Qt::LeftButton,
                       t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(hit, &ev);
      }
      wxLogMessage("ocpnios test wr: tap (%d,%d) on %s", at.x(), at.y(), hit->metaObject()->className());
    }
  } else ok = false;
  wxLogMessage("ocpnios test wr: %s %s", cmd.toUtf8().constData(), ok ? "done" : "failed");
}
}  // namespace

// Started with the Weather Routing window (wr_ios.cpp); runs as long as the app.
void ocpnios_WeatherRoutingProgress() {
  static QTimer* timer = nullptr;
  if (timer) return;
  timer = new QTimer(qApp);
  timer->setInterval(1000);
  QObject::connect(timer, &QTimer::timeout, [] { Tick(); });
  timer->start();
  const char* test = std::getenv("OCPNIOS_TEST_SCREEN");
  if (test && *test) {
    auto* poll = new QTimer(qApp);
    poll->setInterval(500);
    QObject::connect(poll, &QTimer::timeout, [] {
      QFile f(QDir::homePath() + "/Documents/ocpnios_test_wr");
      if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
      const QString cmd = QString::fromUtf8(f.readAll()).trimmed();
      f.close();
      f.remove();
      TestCommand(cmd);
    });
    poll->start();
  }
}

#endif  // __OCPN__IOS__
