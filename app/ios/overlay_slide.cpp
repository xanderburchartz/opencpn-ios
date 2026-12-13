// SPDX-License-Identifier: GPL-2.0-or-later
// iOS: the bars and boxes on the chart slide away like the toolbar (build 11, Xander:
// "ik wil dat alle werkbalkjes, dus ook voor sateliet, SOG/COG, en in/uit-zoomen ook weg
// te schuiven zijn"). Only to a side, outward (30 Nov 2026): the compass box and the zoom
// bar go with a swipe towards their side; the status and route boxes, which are dragged,
// go when they are dragged against the left or right edge. Each leaves a tab there; a
// tap on the tab brings it back. A new installation starts with all of them put away.
// With "Hide automatically" (Settings > Display > Toolbar) they also go after the
// toolbar's time without a touch, and a tap on the chart brings those back. Whether the
// user put a bar away is kept per bar (/Settings/iOS/<key>Out).
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <vector>

#include <QAbstractButton>
#include <QApplication>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QToolButton>

#include <wx/wx.h>

#include "model/config_vars.h"  // g_bAutoHideToolbar, g_nAutoHideToolbar
#include "navutil.h"            // pConfig

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

QColor ocpnios_BarColour();  // toolbar_ios.cpp
QColor ocpnios_BarIconColour();  // toolbar_ios.cpp

bool ocpnios_ToolbarMenuHeld();  // toolbar_ios.cpp
bool ocpnios_FreshInstall();     // toolbar_ios.cpp
QRect ocpnios_ToolbarTabRect();  // toolbar_ios.cpp
QRect ocpnios_ToolbarRect();     // toolbar_ios.cpp
QRect ocpnios_ScaleRect();       // map_controls_ios.cpp
int ocpnios_ChartBarReservePt();  // map_controls_ios.cpp
int ocpnios_TabInset(bool right, int top, int bottom);  // map_controls_ios.cpp
int ocpnios_DepthLabelBottom();  // map_controls_ios.cpp
int ocpnios_SideTabInset(const QRect& area, bool right);  // below
int ocpnios_TabSlotTop(const QRect& area, int barCentreY);  // below

namespace {

enum Edge { kLeft, kRight, kTop, kBottom };

QMainWindow* MainWindow() {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  return top ? qobject_cast<QMainWindow*>(top->GetHandle()) : nullptr;
}

class Slide;
std::map<QWidget*, QPointer<Slide>>& Slides();  // below
void LayoutTabs();                              // below

// The tab at the edge while a bar is away: 44 pt to tap, the visible part 22 pt.
class Tab : public QToolButton {
 public:
  Tab(QWidget* parent, Slide* s);
  Edge edge = kRight;

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(ocpnios_BarColour());
    QRect r = rect();
    // Only the half on the screen side is drawn; the other half is under the edge.
    switch (edge) {
      case kLeft: r = QRect(-12, 0, 22 + 12, height()); break;
      case kRight: r = QRect(width() - 22, 0, 22 + 12, height()); break;
      case kTop: r = QRect(0, -12, width(), 22 + 12); break;
      case kBottom: r = QRect(0, height() - 22, width(), 22 + 12); break;
    }
    p.drawRoundedRect(r, 10, 10);
    p.setPen(QPen(ocpnios_BarIconColour(), 3, Qt::SolidLine, Qt::RoundCap));
    if (edge == kLeft || edge == kRight) {
      const int x = edge == kLeft ? 10 : width() - 10;
      p.drawLine(x, height() / 2 - 12, x, height() / 2 + 12);
    } else {
      const int y = edge == kTop ? 10 : height() - 10;
      p.drawLine(width() / 2 - 12, y, width() / 2 + 12, y);
    }
  }

 private:
  Slide* m_slide;
};

class Slide : public QObject {
 public:
  Slide(QWidget* w, const QString& key) : QObject(w), m_w(w), m_key(key) {
    if (pConfig) {
      const wxString old = pConfig->GetPath();
      pConfig->SetPath("/Settings/iOS");
      long out = 0, edge = -1;
      const wxString k = wxString::FromUTF8(key.toUtf8().constData());
      // A new installation starts with every bar put away (Xander, 30 Nov 2026), as the
      // toolbar: a new user sees at once that the bars slide. ocpnios_FreshInstall writes
      // that for every bar on the first run.
      ocpnios_FreshInstall();
      pConfig->Read(k + "Out", &out, 0L);
      pConfig->Read(k + "Edge", &edge, -1L);
      pConfig->SetPath(old);
      m_out = out == 1;
      // Only a side: a top or bottom edge kept from before goes to the nearest side
      // (Apply).
      m_edge = edge == kLeft ? kLeft : kRight;
      m_edgeKnown = edge == kLeft || edge == kRight;
    }
    m_timer.setSingleShot(true);
    QObject::connect(&m_timer, &QTimer::timeout, this, [this]() {
      // Not while a context menu is open (as the toolbar, toolbar_ios.cpp): the tap that
      // closes the menu does not reach the chart, and the bars stayed away.
      if (ocpnios_ToolbarMenuHeld()) {
        m_timer.start(std::max(1, g_nAutoHideToolbar) * 1000);
        return;
      }
      if (g_bAutoHideToolbar && !m_out) {
        m_out = true;
        m_auto = true;
        if (!m_edgeKnown) m_edge = Nearest(m_lastIn, m_area);
        Refresh();
      }
    });
    Touched();
  }

  // Where the bar goes: `inPlace` when shown, beyond `area`'s edge when away; places the
  // tab.
  QRect Apply(const QRect& inPlace, const QRect& area) {
    m_lastIn = inPlace;
    m_area = area;
    // Auto-hide switched on (or off) since the last touch: the time starts now.
    if (g_bAutoHideToolbar && !m_out && !m_timer.isActive()) Touched();
    if (!g_bAutoHideToolbar && m_auto) {
      m_out = false;
      m_auto = false;
    }
    if (!m_edgeKnown) m_edge = Nearest(inPlace, area);
    if (!m_tab) m_tab = new Tab(m_w->parentWidget(), this);
    m_gone = false;
    LayoutTabs();
    if (!m_out) return inPlace;
    // Past the edge of the window, not only of the safe area: just outside the safe area
    // a box at the top lay over the iOS status bar (clock, battery) and showed there
    // (visual review build 13, I1/P5).
    QRect r = inPlace;
    const QRect win = m_w->parentWidget() ? m_w->parentWidget()->rect() : area;
    switch (m_edge) {
      case kLeft: r.moveLeft(std::min(area.left(), win.left()) - r.width() - 4); break;
      case kRight: r.moveLeft(std::max(area.right(), win.right()) + 4); break;
      case kTop: r.moveTop(std::min(area.top(), win.top()) - r.height() - 4); break;
      case kBottom: r.moveTop(std::max(area.bottom(), win.bottom()) + 4); break;
    }
    return r;
  }

  bool IsOut() const { return m_out; }
  bool IsAutoOut() const { return m_out && m_auto; }

  // For LayoutTabs.
  bool Shown() const { return !m_gone && !m_out && m_w && m_w->isVisible() && m_area.isValid(); }
  bool WantsTab() const { return !m_gone && m_out && m_tab && m_area.isValid(); }
  bool Right() const { return m_edge == kRight; }
  QRect InPlace() const { return m_lastIn; }
  QRect Area() const { return m_area; }
  const QString& Key() const { return m_key; }
  void MoveTab(const QPoint& at) {
    if (!m_tab) return;
    if (m_tab->edge != m_edge || m_tab->size() != QSize(44, 64)) {
      m_tab->edge = m_edge;
      m_tab->resize(44, 64);
      m_tab->update();
    }
    if (m_tab->pos() != at) m_tab->move(at);
    if (at.x() <= -1000) return;
    m_tab->show();
    m_tab->raise();
  }
  void RepaintTab() {
    if (m_tab) m_tab->update();
  }
  // The bar is not wanted now (the route box without an active route): no tab either.
  void Gone() {
    m_gone = true;
    LayoutTabs();
  }

  // Away to `edge` (or the nearest side with -1), put away by the user.
  void Out(int edge) {
    m_edge = edge == kLeft || edge == kRight ? Edge(edge) : Nearest(m_lastIn, m_area);
    m_edgeKnown = true;
    m_out = true;
    m_auto = false;
    Save();
    Refresh();
  }
  void In() {
    if (!m_out) return;
    const bool wasAuto = m_auto;
    m_out = false;
    m_auto = false;
    if (!wasAuto) Save();
    Refresh();
    Touched();
  }
  void Touched() {
    if (g_bAutoHideToolbar)
      m_timer.start(std::max(1, g_nAutoHideToolbar) * 1000);
    else {
      m_timer.stop();
      if (m_auto) In();  // auto-hide switched off: back
    }
  }
  // The side nearest to the finger at `p` (main window coordinates), for a box dragged
  // against it; -1 when the finger is not near one. Only the sides (Xander, 30 Nov
  // 2026: "alleen naar buiten klappen"): against the top or bottom a box just stays there.
  int EdgeAt(const QPoint& p) const {
    const int d = 24;
    if (p.x() <= m_area.left() + d) return kLeft;
    if (p.x() >= m_area.right() - d) return kRight;
    return -1;
  }
  // The side the bar goes to with a swipe: the one it stands nearest to.
  int Outward() const { return Nearest(m_lastIn, m_area); }
  std::function<void()> refresh;  // places the bar again (its module's Place/Update)

 private:
  // The nearest side; never the top or bottom, where a bar lay over the chart's middle
  // or under the clock (Xander, 30 Nov 2026).
  static Edge Nearest(const QRect& r, const QRect& a) {
    return r.left() - a.left() < a.right() - r.right() ? kLeft : kRight;
  }
  void Save() {
    if (!pConfig) return;
    const wxString old = pConfig->GetPath();
    pConfig->SetPath("/Settings/iOS");
    const wxString k = wxString::FromUTF8(m_key.toUtf8().constData());
    pConfig->Write(k + "Out", m_out ? 1L : 0L);
    pConfig->Write(k + "Edge", (long)m_edge);
    pConfig->SetPath(old);
    pConfig->Flush();
  }
  void Refresh() {
    if (refresh) refresh();
  }

  QPointer<QWidget> m_w;
  QString m_key;
  QPointer<Tab> m_tab;
  bool m_out = false, m_auto = false, m_edgeKnown = false, m_gone = false;
  Edge m_edge = kRight;
  QRect m_lastIn, m_area;
  QTimer m_timer;
};

Tab::Tab(QWidget* parent, Slide* s) : QToolButton(parent), m_slide(s) {
  setAttribute(Qt::WA_NoMousePropagation);
  setAccessibleName(QString::fromUtf8(ocpnios_Tr("Show", "Tonen").utf8_str().data()));
  QPointer<Slide> sp(s);
  // After the tap is handled (see the toolbar's tab, toolbar_ios.cpp).
  QObject::connect(this, &QToolButton::clicked, this, [sp, this]() {
    QTimer::singleShot(0, this, [sp]() { if (sp) sp->In(); });
  });
}

std::map<QWidget*, QPointer<Slide>>& Slides() {
  static std::map<QWidget*, QPointer<Slide>> m;
  return m;
}

// The bars and boxes that are shown, in main window coordinates, where they stand or go to
// now.
std::vector<QRect> ShownBars() {
  std::vector<QRect> out;
  QMainWindow* mw = MainWindow();
  const QRect tb = ocpnios_ToolbarRect();
  if (mw && tb.isValid()) out.push_back(QRect(mw->mapFromGlobal(tb.topLeft()), tb.size()));
  for (auto& [w, s] : Slides())
    if (s && s->Shown()) out.push_back(s->InPlace());
  if (const QRect sc = ocpnios_ScaleRect(); sc.isValid()) out.push_back(sc);
  return out;
}

// Where a tab comes that stands at `t` when there is room: clear of `busy`, first towards the
// middle of the screen, then the other way; with no room at the edge (the toolbar over the
// whole height in landscape) against the inner side of the bar that is in the way.
QPoint FreePlace(const QRect& t, bool right, const QRect& area, const std::vector<QRect>& busy) {
  constexpr int kGap = 8;
  auto hit = [&](const QRect& r) -> const QRect* {
    for (const QRect& b : busy)
      if (b.adjusted(0, -kGap, 0, kGap).intersects(r)) return &b;
    return nullptr;
  };
  auto column = [&](int x, QPoint* at) {
    const bool down = t.center().y() < area.center().y();
    for (bool d : {down, !down}) {
      QRect r(QPoint(x, t.top()), t.size());
      for (size_t i = 0; i <= busy.size(); i++) {
        const QRect* b = hit(r);
        if (!b) {
          *at = r.topLeft();
          return true;
        }
        r.moveTop(d ? b->bottom() + 1 + kGap : b->top() - kGap - r.height());
        if (r.top() < area.top() || r.bottom() > area.bottom()) break;
      }
    }
    return false;
  };
  QPoint at;
  if (column(t.left(), &at)) return at;
  for (const QRect& b : busy)
    if (b.intersects(QRect(t.left(), area.top(), t.width(), area.height())) &&
        column(right ? b.left() - t.width() : b.right() + 1, &at))
      return at;
  return t.topLeft();
}

// All tabs at once. Each stands in one of the two places of its side (ocpnios_TabSlotTop); a
// second one in the same place, or one with a shown bar there, comes next to it (OCI-158: the
// route box's tab lay exactly on the zoom bar's, and behind the zoom bar once that was back).
// Always in the same order, so a tab does not change places with another.
void LayoutTabs() {
  std::vector<Slide*> all;
  for (const char* key : {"CompassBox", "ZoomBar", "StatusBox", "RouteBox"})
    for (auto& [w, s] : Slides())
      if (s && s->Key() == key) all.push_back(s);
  std::vector<QRect> busy = ShownBars();
  QMainWindow* mw = MainWindow();
  const QRect tb = ocpnios_ToolbarTabRect();
  if (mw && tb.isValid()) {
    const QRect r(mw->mapFromGlobal(tb.topLeft()), tb.size());
    if (mw->rect().intersects(r)) busy.push_back(r);
  }
  for (Slide* s : all) {
    if (!s->WantsTab()) {
      s->MoveTab(QPoint(-1000, -1000));
      continue;
    }
    const QRect a = s->Area();
    const int in = ocpnios_SideTabInset(a, s->Right());
    const QRect want(s->Right() ? a.right() - 43 - in : a.left() + in,
                     ocpnios_TabSlotTop(a, s->InPlace().center().y()), 44, 64);
    const QPoint at = FreePlace(want, s->Right(), a, busy);
    s->MoveTab(at);
    busy.push_back(QRect(at, want.size()));
  }
}

// A swipe on a bar towards its side (more than 30 pt, more along than across) puts it
// away; the press goes on to the button, the swipe cancels it (as the toolbar does). Only
// outward: a swipe up, down or inward does nothing (Xander, 30 Nov 2026).
class SwipeAway : public QObject {
 public:
  // `takePress`: for a widget that does not take a press itself (the scale label next to
  // the zoom bar): the press is kept here so the moves that follow come to it.
  SwipeAway(QObject* parent, Slide* s, bool takePress = false)
      : QObject(parent), m_slide(s), m_takePress(takePress) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    const auto t = ev->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::MouseMove &&
        t != QEvent::MouseButtonRelease)
      return false;
    if (!m_slide) return false;
    auto* me = static_cast<QMouseEvent*>(ev);
    const QPoint gp = me->globalPosition().toPoint();
    if (t == QEvent::MouseButtonPress) {
      m_press = gp;
      m_swiping = false;
      m_slide->Touched();
      if (m_takePress) {
        me->accept();
        return true;
      }
      return false;
    }
    if (t == QEvent::MouseMove && !m_swiping) {
      const QPoint d = gp - m_press;
      // Any swipe of more than 30 pt cancels the press, so a swipe up, down or inward
      // that ends on the same button is no tap (a zoom, a change of the chart's
      // orientation; review of 13.1, wegklappen B2). Only a swipe outward puts the bar
      // away.
      int edge = -1;
      const bool swipe = std::abs(d.x()) > 30 || std::abs(d.y()) > 30;
      if (std::abs(d.x()) > 30 && std::abs(d.x()) > std::abs(d.y()))
        edge = d.x() > 0 ? kRight : kLeft;
      if (swipe) {
        m_swiping = true;
        QPointF far(-100000, -100000);
        QMouseEvent rel(QEvent::MouseButtonRelease, far, far, Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
        QCoreApplication::sendEvent(obj, &rel);
        if (auto* b = qobject_cast<QAbstractButton*>(obj)) b->setDown(false);
        if (edge >= 0 && edge == m_slide->Outward()) {
          QPointer<Slide> sp(m_slide);
          QTimer::singleShot(0, this, [sp, edge]() { if (sp) sp->Out(edge); });
        }
        return true;
      }
    }
    if (t == QEvent::MouseButtonRelease && m_swiping) {
      m_swiping = false;
      return true;
    }
    return m_swiping;
  }

 private:
  QPointer<Slide> m_slide;
  QPoint m_press;
  bool m_swiping = false;
  bool m_takePress = false;
};

// With auto-hide, a tap on the chart brings the bars it hid back.
class ChartTap : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::MouseButtonPress || !obj->isWidgetType()) return false;
    auto* w = static_cast<QWidget*>(obj);
    if (w->window() != MainWindow()) return false;
    for (auto& [bar, s] : Slides()) {
      if (!s) continue;
      if (bar == w || bar->isAncestorOf(w)) continue;
      if (s->IsAutoOut()) s->In();
      else if (!s->IsOut()) s->Touched();
    }
    return false;
  }
};

Slide* SlideFor(QWidget* w, const char* key, bool swipe, std::function<void()> refresh) {
  auto& m = Slides();
  auto it = m.find(w);
  if (it != m.end() && it->second) return it->second;
  static bool tapFilter = false;
  if (!tapFilter && qApp) {
    tapFilter = true;
    qApp->installEventFilter(new ChartTap(qApp));
  }
  auto* s = new Slide(w, key);
  s->refresh = std::move(refresh);
  m[w] = s;
  if (swipe) {
    auto* f = new SwipeAway(w, s);
    w->installEventFilter(f);
    for (QWidget* c : w->findChildren<QWidget*>()) c->installEventFilter(f);
  }
  return s;
}

}  // namespace

// The top of a side tab (64 pt high): two fixed places, the same on the left and the
// right, so the tabs of the bars put away stand level (OCI-99, Xander 10 Dec 2026: "niet
// mooi uitgelijnd"). The upper one 12 pt below the safe area, the lower one 12 pt above
// the chart bar; a bar that stood in the upper half of `area` gets the upper one.
int ocpnios_TabSlotTop(const QRect& area, int barCentreY) {
  // Below the depth unit too, on both sides alike (in landscape the safe area starts at
  // the top of the screen and "Feet" lay over the tab at the top right).
  const int depth = ocpnios_DepthLabelBottom();
  const int upper = std::max(area.top(), depth) + 12;
  // The room of the chart bar while it is wanted, also while it is hidden: it goes when
  // a single chart is in view and comes back with more, and the lower tabs jumped with it
  // while the chart was moved or zoomed (OCI-99, Xander 11 Dec 2026: "verspringen nog
  // regelmatig").
  const int lower = area.bottom() + 1 - ocpnios_ChartBarReservePt() - 12 - 64;
  return barCentreY < area.center().y() ? upper : std::max(upper, lower);
}

// How far the tabs on one side keep in from the edge: the same for the upper and the
// lower place, the larger of the two (a rounded corner reached only the upper one in
// landscape, which stood 10 pt in and the lower one at the edge; regie review OCI-99).
int ocpnios_SideTabInset(const QRect& area, bool right) {
  int in = 0;
  for (int y : {ocpnios_TabSlotTop(area, area.top()), ocpnios_TabSlotTop(area, area.bottom())})
    in = std::max(in, ocpnios_TabInset(right, y, y + 64));
  return in;
}

// The top of the toolbar's tab (toolbar_ios.cpp): the upper place at the left, clear of a box
// that stands there.
int ocpnios_ToolbarTabTop(const QRect& area) {
  const QRect want(area.left() + ocpnios_SideTabInset(area, false),
                   ocpnios_TabSlotTop(area, area.top()), 44, 64);
  return FreePlace(want, false, area, ShownBars()).y();
}

// The bar of this widget is not wanted now: without its tab until it is placed again.
void ocpnios_SlideGone(QWidget* w) {
  auto& m = Slides();
  auto it = m.find(w);
  if (it != m.end() && it->second) it->second->Gone();
}

// Back, as a tap on its tab does.
void ocpnios_SlideIn(QWidget* w) {
  auto& m = Slides();
  auto it = m.find(w);
  if (it != m.end() && it->second) it->second->In();
}

// Place a bar on the chart through its slide: returns where it goes now (in place, or
// beyond the edge with a tab). `swipe`: a swipe on the bar puts it away (the compass box
// and the zoom bar; the boxes use ocpnios_SlideDragEnd). `refresh` places it again.
QRect ocpnios_SlidePlace(QWidget* w, const char* key, bool swipe, const QRect& inPlace,
                         const QRect& area, std::function<void()> refresh) {
  Slide* s = SlideFor(w, key, swipe, std::move(refresh));
  return s->Apply(inPlace, area);
}

// A swipe on `other` puts `bar` away as a swipe on the bar does: the chart scale next to
// the zoom bar goes with it (OCI-99, Xander 10 Dec 2026: "ook via de zoomwaarde"). A tap
// on `other` stays a tap.
void ocpnios_SlideSwipeAlso(QWidget* bar, QWidget* other) {
  auto& m = Slides();
  auto it = m.find(bar);
  if (it == m.end() || !it->second || !other || other->property("ocpniosSwipe").toBool())
    return;
  other->setProperty("ocpniosSwipe", true);
  other->installEventFilter(new SwipeAway(other, it->second, true));
}

// A dragged box let go: when the finger is at an edge of the chart, the box goes away
// there. True when it did.
bool ocpnios_SlideDragEnd(QWidget* w, const QPoint& fingerInMainWindow) {
  auto& m = Slides();
  auto it = m.find(w);
  if (it == m.end() || !it->second) return false;
  const int edge = it->second->EdgeAt(fingerInMainWindow);
  if (edge < 0) return false;
  it->second->Out(edge);
  return true;
}

// A touch on a box (drag start): restarts its auto-hide time.
void ocpnios_SlideTouched(QWidget* w) {
  auto& m = Slides();
  auto it = m.find(w);
  if (it != m.end() && it->second) it->second->Touched();
}

bool ocpnios_SlideIsOut(QWidget* w) {
  auto& m = Slides();
  auto it = m.find(w);
  return it != m.end() && it->second && it->second->IsOut();
}

// A context menu has gone (toolbar_ios.cpp, ocpnios_ToolbarMenuHold): the bars' time
// starts again; a bar that went away by itself just before comes back.
void ocpnios_SlidesMenuEnded() {
  for (auto& [w, sl] : Slides()) {
    if (!sl) continue;
    if (sl->IsAutoOut()) sl->In();
    else if (!sl->IsOut()) sl->Touched();
  }
}
