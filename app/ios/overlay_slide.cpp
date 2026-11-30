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
std::vector<QRect> ocpnios_OverlayObstacles();  // map_controls_ios.cpp

namespace {

enum Edge { kLeft, kRight, kTop, kBottom };

QMainWindow* MainWindow() {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  return top ? qobject_cast<QMainWindow*>(top->GetHandle()) : nullptr;
}

class Slide;
std::map<QWidget*, QPointer<Slide>>& Slides();  // below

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
    if (!m_out) {
      m_tab->move(-1000, -1000);
      return inPlace;
    }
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
    m_tab->edge = m_edge;
    const bool side = m_edge == kLeft || m_edge == kRight;
    m_tab->resize(side ? QSize(44, 64) : QSize(64, 44));
    const QPoint c = inPlace.center();
    int x = 0, y = 0;
    switch (m_edge) {
      case kLeft: x = area.left(); y = c.y() - 32; break;
      case kRight: x = area.right() - 43; y = c.y() - 32; break;
      case kTop: x = c.x() - 32; y = area.top(); break;
      case kBottom: x = c.x() - 32; y = area.bottom() - 43; break;
    }
    x = std::clamp(x, area.left(), area.right() - m_tab->width() + 1);
    y = std::clamp(y, area.top(), area.bottom() - m_tab->height() + 1);
    y = ClearOfOthers(QRect(x, y, m_tab->width(), m_tab->height()), area);
    m_tab->move(x, y);
    m_tab->show();
    m_tab->raise();
    m_tab->update();
    return r;
  }

  bool IsOut() const { return m_out; }
  bool IsAutoOut() const { return m_out && m_auto; }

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
  // A tab's top so that it lies clear of the other bars and tabs: a box put away from
  // where it stood beside another bar (the status box dragged to the top, then against
  // the right edge) left its tab over that bar. First downward, else upward.
  int ClearOfOthers(QRect t, const QRect& area) const {
    QWidget* parent = m_w->parentWidget();
    std::vector<QRect> busy = ocpnios_OverlayObstacles();
    const QRect tb = ocpnios_ToolbarTabRect();
    if (tb.isValid() && parent)
      busy.push_back(QRect(parent->mapFromGlobal(tb.topLeft()), tb.size()));
    for (auto& [w, s] : Slides()) {
      if (!s || w == m_w.data()) continue;
      if (w->isVisible() && !s->m_out) busy.push_back(w->geometry());
      if (s->m_tab && s->m_tab->isVisible() && s->m_tab->x() > -1000)
        busy.push_back(s->m_tab->geometry());
    }
    auto hit = [&](const QRect& r) {
      for (const QRect& b : busy)
        if (b.adjusted(-4, -4, 4, 4).intersects(r)) return &b - busy.data();
      return std::ptrdiff_t(-1);
    };
    const int start = t.top();
    for (int i = 0; i < 8; i++) {  // downward
      const auto k = hit(t);
      if (k < 0) return t.top();
      t.moveTop(busy[k].bottom() + 9);
      if (t.bottom() > area.bottom()) break;
    }
    t.moveTop(start);
    for (int i = 0; i < 8; i++) {  // upward
      const auto k = hit(t);
      if (k < 0) return t.top();
      t.moveTop(busy[k].top() - 9 - t.height());
      if (t.top() < area.top()) break;
    }
    return start;  // no free room: where it was
  }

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
  bool m_out = false, m_auto = false, m_edgeKnown = false;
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

// A swipe on a bar towards its side (more than 30 pt, more along than across) puts it
// away; the press goes on to the button, the swipe cancels it (as the toolbar does). Only
// outward: a swipe up, down or inward does nothing (Xander, 30 Nov 2026).
class SwipeAway : public QObject {
 public:
  SwipeAway(QObject* parent, Slide* s) : QObject(parent), m_slide(s) {}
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

// Place a bar on the chart through its slide: returns where it goes now (in place, or
// beyond the edge with a tab). `swipe`: a swipe on the bar puts it away (the compass box
// and the zoom bar; the boxes use ocpnios_SlideDragEnd). `refresh` places it again.
QRect ocpnios_SlidePlace(QWidget* w, const char* key, bool swipe, const QRect& inPlace,
                         const QRect& area, std::function<void()> refresh) {
  Slide* s = SlideFor(w, key, swipe, std::move(refresh));
  return s->Apply(inPlace, area);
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
