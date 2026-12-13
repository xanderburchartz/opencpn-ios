// Knijpzoomen op iOS.
//
// Deze event-filter op QApplication rekent het knijpen uit de aanrakingen (factor =
// afstand nu / afstand bij het begin) en stuurt wxZoomGestureEvents met ID 0x51A7:
// begin, updates en einde. ChartCanvas::OnZoom (OpenCPN-patch) gebruikt begin/einde van
// deze filter en zoomt per update met de verandering ten opzichte van de vorige.
// Gemeten 8 nov 2026: op de iPhone komen de aanrakingen hier volledig binnen; in de
// simulator alleen begin en einde, daar komen de updates van wxQt (QPinchGesture).
// Muisbewegingen die iOS tegelijk van de eerste vinger maakt, worden tijdens het knijpen
// weggegooid, zodat de kaart niet ook nog meeschuift.
// Uitzetten met env OCPNIOS_NO_PINCH.
//
// Dezelfde filter herkent ook een dubbele tik en lang indrukken met één vinger. Op iOS
// komen die niet als wx-events aan (gemeten 8 nov 2026: dubbel tikken en lang drukken op
// een AIS-doel deden niets). Een dubbele tik wordt een wxEVT_LEFT_DCLICK (OpenCPN opent
// dan o.a. de AIS-info), lang indrukken een wxEVT_RIGHT_DOWN (OpenCPN opent het
// contextmenu). Uitzetten met env OCPNIOS_NO_TAPGESTURES.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <wx/event.h>
#include <wx/log.h>
#include <wx/window.h>

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPointer>
#include <QWindow>
#include <QTimer>
#include <QTouchEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <typeinfo>

namespace {

// Afstanden in punten (logische pixels). Factor per gebaar begrensd; OpenCPN begrenst
// de schaal daarnaast zelf (g_maxzoomin).
constexpr double kMinStartDist = 1.0;
constexpr double kMinFactor = 0.05;
constexpr double kMaxFactor = 20.0;
// Tikgebaren (punten en milliseconden), in de buurt van de iOS-standaard.
constexpr double kTapSlop = 12.0;         // max. verschuiving binnen één tik
constexpr double kDoubleTapDist = 30.0;   // max. afstand tussen twee tikken
constexpr qint64 kDoubleTapMs = 450;      // max. tijd tussen loslaten en volgende tik
constexpr qint64 kLongPressMs = 500;      // long press: the menu opens while still held

// Een wx-muisevent op de plek van een aanraking, via de wachtrij zodat het na de
// gewone (door Qt gesynthetiseerde) muis-events van dezelfde aanraking komt.
// Het event gaat naar het diepste wx-venster onder de vinger. Let op: de kaart
// (ChartCanvas) koppelt met gebaar-events geen dubbelklik in zijn event-tabel; de
// OpenCPN-patch koppelt wxEVT_LEFT_DCLICK daarom apart (chcanv.cpp).
// Queued, or with now == true handled here and now (it may run a dialog's event loop).
void PostMouse(QWidget* target, const QPointF& global, wxEventType type, bool now = false) {
  QWidget* at = QApplication::widgetAt(global.toPoint());
  if (!at) at = target;
  wxWindow* win = nullptr;
  for (QWidget* w = at; w && !win; w = w->parentWidget())
    win = wxWindow::QtRetrieveWindowPointer(w);
  if (!win || !win->GetHandle()) return;
  const QPoint local = win->GetHandle()->mapFromGlobal(global.toPoint());
  if (type != wxEVT_LEFT_UP)
    wxLogMessage("OCPNIOS tikgebaar %s op %d,%d",
                 type == wxEVT_LEFT_DCLICK ? "dubbel" : "lang", local.x(), local.y());
  wxMouseEvent* ev = new wxMouseEvent(type);
  ev->SetEventObject(win);
  ev->SetId(win->GetId());
  ev->m_x = local.x();
  ev->m_y = local.y();
  if (now) {
    win->GetEventHandler()->ProcessEvent(*ev);
    delete ev;
  } else {
    win->GetEventHandler()->QueueEvent(ev);
  }
}

// The right button down that opens a menu, from a posted Qt event and handled there.
// Not through wx's queue: wxQt runs its pending events from a Qt timer, and a dialog
// opened from the menu then could not open a second one (Qt's iOS event dispatcher
// asserts on m_blockedRunLoopTimer when the inner loop ends, OCI-81).
void PostRightDown(QWidget* target, const QPointF& global) {
  const QPointer<QWidget> t(target);
  QMetaObject::invokeMethod(
      qApp, [t, global] { if (t) PostMouse(t, global, wxEVT_RIGHT_DOWN, true); },
      Qt::QueuedConnection);
}

// The chart (ChartCanvas or a window inside it). A long press opens the chart's menu
// only there: on a button, slider, list or text field it would end their touch.
// A Dashboard or Tactics panel counts too: a floating one is not inside the chart, and
// its long press opens its preferences (B-20, dashboard_prefs_ios.cpp).
bool InWindowOf(QWidget* w, std::initializer_list<const char*> classes) {
  for (; w; w = w->parentWidget())
    if (wxWindow* win = wxWindow::QtRetrieveWindowPointer(w))
      for (wxWindow* x = win; x && !x->IsTopLevel(); x = x->GetParent()) {
        const std::string n = typeid(*x).name();
        for (const char* c : classes)
          if (n.find(c) != std::string::npos) return true;
      }
  return false;
}
wxWindow* TacticsAt(QWidget* w) {
  for (; w; w = w->parentWidget())
    if (wxWindow* win = wxWindow::QtRetrieveWindowPointer(w)) {
      for (wxWindow* x = win; x && !x->IsTopLevel(); x = x->GetParent())
        if (std::string(typeid(*x).name()).find("TacticsWindow") != std::string::npos) return x;
      return nullptr;
    }
  return nullptr;
}
bool OnPanel(QWidget* w) { return InWindowOf(w, {"DashboardWindow", "TacticsWindow"}); }
bool OnChart(QWidget* w) {
  return InWindowOf(w, {"ChartCanvas", "DashboardWindow", "TacticsWindow"});
}
}  // namespace

void ocpnios_HapticTap();  // ios_sound.mm

// Where the last long press on a Tactics panel was, in global points. Tactics opens its
// menu with PopupMenu() at the pointer, and after a touch the pointer was elsewhere (on
// the toolbar, iPhone mini, 9 Dec 2026): the quick screen then did not find the panel.
static QPoint s_tacticsPressAt;
QPoint ocpnios_TacticsPressAt() { return s_tacticsPressAt; }

// Where the finger (long press) or the pointer (secondary click) asked for the chart's menu,
// in Qt's global points. The menu's own place is moved by Qt to fit on the screen: a menu
// asked for low on an iPhone came up to 223 pt higher, and "Route from Here" started the
// route there (OCI-101). Taken once by context_menu_ios.mm, and only within a second, so
// that a later menu elsewhere (toolbar, plugin) does not get it.
static QPoint s_menuPressAt;
static QElapsedTimer s_menuPressTime;
static void MenuPressAt(const QPointF& global) {
  s_menuPressAt = global.toPoint();
  s_menuPressTime.start();
}
bool ocpnios_TakeMenuPressAt(QPoint* at) {
  const bool fresh = s_menuPressTime.isValid() && s_menuPressTime.elapsed() < 1000;
  s_menuPressTime.invalidate();
  if (fresh && at) *at = s_menuPressAt;
  return fresh;
}

// Secondary click (right mouse button, two-finger click on a trackpad): the same right
// down as a long press, at a point in global Qt coordinates (context_menu_ios.mm). Qt on
// iOS does not pass the secondary button on, so this never reached OpenCPN before.
void ocpnios_SecondaryClick(const QPointF& global) {
  QWidget* at = QApplication::widgetAt(global.toPoint());
  if (!at) return;
  MenuPressAt(global);
  PostRightDown(at, global);
}

namespace {

class PinchFilter : public QObject {
 public:
  using QObject::QObject;

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    // After a long press has opened the menu, the rest of that touch (moving, lifting)
    // goes nowhere on the app's own windows: the chart did not pan under the menu, and
    // lifting the finger chose nothing. The menu's own windows still get it.
    // A new touch ends the swallowing of the one that opened the menu (its end may never
    // come, see TapTouch).
    if (m_longFired) {
      bool fresh = ev->type() == QEvent::TouchBegin;
      if (ev->type() == QEvent::TouchUpdate)
        for (const QEventPoint& p : static_cast<QTouchEvent*>(ev)->points())
          if (p.id() != m_staleId && p.state() == QEventPoint::State::Pressed) fresh = true;
      if (fresh) m_longFired = false;
    }
    if (ev->type() == QEvent::TouchBegin) m_staleId = -1;  // Qt starts afresh
    if (m_longFired) {
      switch (ev->type()) {
        case QEvent::MouseButtonRelease:
          // The end of the touch reaches the QWindow first, the release then the QWindow
          // and after it the widget: swallowing lasts until the widget's copy, else the
          // chart still got a left button up after the right button down.
          if (obj->isWidgetType()) m_longFired = false;
          [[fallthrough]];
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
          m_tapDown = false;
          [[fallthrough]];
        case QEvent::TouchUpdate:
        case QEvent::MouseMove:
          if (obj->isWidgetType() && !static_cast<QWidget*>(obj)->window()->inherits("QMenu"))
            return true;
          break;
        default:
          break;
      }
    }
    switch (ev->type()) {
      case QEvent::TouchBegin:
      case QEvent::TouchUpdate:
        // A floating Dashboard or Tactics panel takes no touch events itself: only its
        // QWindow gets the touch, so its long press is followed from there.
        if (!obj->isWidgetType() && obj->isWindowType()) {
          auto* touch = static_cast<QTouchEvent*>(ev);
          if (!touch->points().isEmpty())
            if (QWidget* at = QApplication::widgetAt(touch->points()[0].globalPosition().toPoint()))
              if (at->window()->windowHandle() == obj && OnPanel(at)) TapTouch(at, touch);
        }
        if (obj->isWidgetType()) {
          auto* touch = static_cast<QTouchEvent*>(ev);
          TapTouch(static_cast<QWidget*>(obj), touch);
          HandleTouch(static_cast<QWidget*>(obj), touch);
        }
        break;
      case QEvent::TouchEnd:
      case QEvent::TouchCancel:
        m_touchEnds++;
        // Het einde kan bij het QWindow aankomen in plaats van bij een widget; daarom
        // hier op elk object het knijpen afsluiten.
        if (m_active) EndPinch();
        TapEnd(ev->type() == QEvent::TouchCancel);
        break;
      case QEvent::MouseButtonRelease:
        // Vangnet: geen vinger meer op het scherm betekent geen knijpen meer.
        if (m_active) EndPinch();
        break;
      case QEvent::MouseMove:
        if (m_tapDown) {
          const QPointF g = static_cast<QMouseEvent*>(ev)->globalPosition();
          if (QLineF(g, m_tapStart).length() > kTapSlop) m_tapMoved = true;
        }
        // Tijdens het knijpen geen verschuiven met de eerste vinger.
        if (m_active) return true;
        break;
      default:
        break;
    }
    return QObject::eventFilter(obj, ev);
  }

 private:
  // The touch points without the one that opened the iOS menu: UIKit took that touch
  // over and Qt may keep it as a finger that is still down, so that the next finger came
  // as a second one (no long press, a pinch). Forgotten once Qt ends it.
  QList<QEventPoint> Live(QTouchEvent* touch) {
    QList<QEventPoint> out;
    for (const QEventPoint& p : touch->points()) {
      if (m_staleId >= 0 && p.id() == m_staleId) {
        if (p.state() == QEventPoint::State::Released) m_staleId = -1;
        continue;
      }
      out.push_back(p);
    }
    return out;
  }

  // --- dubbele tik en lang indrukken -------------------------------------------------
  void TapTouch(QWidget* widget, QTouchEvent* touch) {
    if (!m_tapsEnabled) return;
    const QList<QEventPoint> pts = Live(touch);
    if (pts.size() >= 2) {  // tweede vinger: geen tikgebaar
      m_tapDown = false;
      m_tapMulti = true;
      m_lastTapValid = false;
      return;
    }
    if (pts.isEmpty()) return;
    const QPointF g = pts[0].globalPosition();
    // A new finger: a touch begin, or a pressed point in an update. When the iOS menu opens
    // while the finger is down, UIKit takes that touch over and Qt never ends it; the next
    // finger then came as an update of it and no long press was seen any more.
    const bool pressed = touch->type() == QEvent::TouchBegin ||
                         pts[0].state() == QEventPoint::State::Pressed;
    if (pressed) {
      m_tapDown = true;
      m_tapMoved = false;
      m_tapMulti = false;
      m_tapStart = g;
      m_tapId = pts[0].id();
      m_tapTarget = widget;
      m_tapTimer.start();
      m_longPending = false;
      // The menu as on iOS: after the threshold, while the finger is still down (it came
      // only on lifting the finger). Only on the chart.
      if (!OnChart(widget)) {
        if (m_longTimer) m_longTimer->stop();
        return;
      }
      if (!m_longTimer) {
        m_longTimer = new QTimer(this);
        m_longTimer->setSingleShot(true);
        QObject::connect(m_longTimer, &QTimer::timeout, this, [this]() { LongPressNow(); });
      }
      m_longTimer->start(kLongPressMs);
    } else if (m_tapDown && QLineF(g, m_tapStart).length() > kTapSlop) {
      m_tapMoved = true;
    }
  }

  void LongPressNow() {
    if (!m_tapDown || m_tapMoved || m_tapMulti || !m_tapTarget || m_active) return;
    if (m_tapTarget->property("ocpnios_panel_grip").toBool()) return;  // panel_resize_ios.cpp
    m_lastTapValid = false;
    m_longPending = true;
    // The left button up ends the touch on the chart, so its rest is swallowed from here,
    // not only once the menu is open: lifting the finger before that came as a second left
    // up, which asked a question again inside the first (making a route: "Use nearby
    // waypoint?") and Qt stopped the app.
    m_longFired = true;
    m_staleId = m_tapId;
    // As ChartCanvas::OnLongPress on the desktop: the left button up first, so that the
    // chart does not stay in a drag (m_leftdown), then the right button down. The left up
    // is handled before the right down is queued: a question it asks is answered before the
    // menu opens. With both queued, the question's event loop opened the menu over it, and
    // a choice there (End Route, Drop Mark) changed the route under the question, which
    // went on with it after the answer (opencpn-ios issue 7).
    const QPointer<QWidget> target(m_tapTarget);
    const QPointF at = m_tapStart;
    PostMouse(target, at, wxEVT_LEFT_UP, true);
    if (wxWindow* tactics = TacticsAt(target)) {
      s_tacticsPressAt = at.toPoint();
      // Tactics' instruments turn a right button down into the panel's menu only on
      // macOS (instrument.cpp, __WXOSX__); the Dashboard's do it everywhere.
      auto* ctx = new wxContextMenuEvent(wxEVT_CONTEXT_MENU, tactics->GetId(),
                                         wxPoint(at.x(), at.y()));
      ctx->SetEventObject(tactics);
      tactics->GetEventHandler()->QueueEvent(ctx);
    } else if (target) {
      MenuPressAt(at);
      PostRightDown(target, at);
    }
  }

 public:
  int TouchEnds() const { return m_touchEnds; }

  // The iOS menu opens (context_menu_ios.mm). After a long press: the haptic tap; the
  // rest of the touch is swallowed already (LongPressNow), and UIKit now has it.
  void MenuOpened() {
    if (!m_longPending) return;
    m_longPending = false;
    ocpnios_HapticTap();
    if (!m_tapDown) return;
    m_longFired = true;
    m_staleId = m_tapId;
  }

 private:

  void TapEnd(bool cancelled) {
    if (m_longTimer) m_longTimer->stop();
    m_longPending = false;  // a menu opened later is not this long press's any more
    if (!m_tapDown) return;
    m_tapDown = false;
    if (cancelled || m_tapMoved || m_tapMulti || !m_tapTarget) {
      m_lastTapValid = false;
      return;
    }
    // Held long without the timer having fired (the event loop was busy): no menu on
    // lifting the finger any more; nor a tap.
    if (m_tapTimer.elapsed() >= kLongPressMs) {
      m_lastTapValid = false;
      return;
    }
    // Testhaak: env OCPNIOS_DOUBLETAP_MS verlengt de tijd tussen twee tikken (de
    // simulatortool tikt te langzaam voor een echte dubbele tik).
    static const qint64 doubleTapMs = [] {
      const char* v = std::getenv("OCPNIOS_DOUBLETAP_MS");
      return v ? std::atoll(v) : kDoubleTapMs;
    }();
    if (m_lastTapValid && m_sinceLastTap.elapsed() <= doubleTapMs &&
        QLineF(m_tapStart, m_lastTapPos).length() <= kDoubleTapDist) {
      m_lastTapValid = false;
      PostMouse(m_tapTarget, m_tapStart, wxEVT_LEFT_DCLICK);
      return;
    }
    m_lastTapValid = true;
    m_lastTapPos = m_tapStart;
    m_sinceLastTap.start();
  }

  void HandleTouch(QWidget* widget, QTouchEvent* touch) {
    const QList<QEventPoint> pts = Live(touch);
    const bool ending = touch->type() == QEvent::TouchEnd ||
                        touch->type() == QEvent::TouchCancel;

    if (!ending && pts.size() >= 2) {
      const QPointF a = pts[0].globalPosition();
      const QPointF b = pts[1].globalPosition();
      const double dist = QLineF(a, b).length();
      const QPointF center = (a + b) / 2.0;
      if (!m_active) {
        // Pas beginnen als de vingers echt uit elkaar staan. Met een begin-afstand
        // van een paar punten (twee vingers die tegelijk neerkomen) werd de factor
        // enorm en raakte de kaart op de iPhone in een onbruikbare stand
        // ("OverZoom", wxRound-asserts, leeg scherm; schermopname 8 nov 2026).
        if (dist < kMinStartDist) return;
        m_active = true;
        m_target = widget;
        m_startDist = dist;
        Send(center, 1.0, true, false);
      } else {
        double factor = dist / m_startDist;
        if (!std::isfinite(factor)) return;
        factor = std::clamp(factor, kMinFactor, kMaxFactor);
        Send(center, factor, false, false);
      }
      return;
    }

    if (m_active && (ending || pts.size() < 2)) EndPinch();
  }

  void EndPinch() {
    m_active = false;
    Send(m_lastCenter, m_lastFactor, false, true);
    m_target.clear();
  }

  void Send(const QPointF& globalCenter, double factor, bool start, bool end) {
    m_lastCenter = globalCenter;
    m_lastFactor = factor;
    if (!m_target) return;
    // De aanraking kan op een kindwidget vallen (bv. de viewport van een scrollarea):
    // loop omhoog naar het eerste widget dat bij een wx-venster hoort.
    wxWindow* win = nullptr;
    for (QWidget* w = m_target; w && !win; w = w->parentWidget())
      win = wxWindow::QtRetrieveWindowPointer(w);
    if (!win) return;
    const QPoint local = m_target->mapFromGlobal(globalCenter.toPoint());
    // Vaste ID 0x51A7: ChartCanvas::OnZoom (OpenCPN-patch) gebruikt op iOS alleen deze
    // events, niet de eigen zoom-events van wxQt.
    wxZoomGestureEvent evt(0x51A7);
    evt.SetEventObject(win);
    evt.SetPosition(wxPoint(local.x(), local.y()));
    evt.SetZoomFactor(factor);
    if (start) evt.SetGestureStart();
    if (end) evt.SetGestureEnd();
    win->GetEventHandler()->ProcessEvent(evt);
  }

  int m_touchEnds = 0;

  // Tikgebaren
  bool m_tapsEnabled = std::getenv("OCPNIOS_NO_TAPGESTURES") == nullptr;
  bool m_tapDown = false;
  bool m_tapMoved = false;
  bool m_tapMulti = false;
  QPointF m_tapStart;
  QPointer<QWidget> m_tapTarget;
  QElapsedTimer m_tapTimer;
  QTimer* m_longTimer = nullptr;
  bool m_longPending = false;  // a long press asked for the menu; not open yet
  bool m_longFired = false;  // a long press fired; the rest of this touch is swallowed
  int m_tapId = -1;          // touch point of the present tap
  int m_staleId = -1;        // the point UIKit took over for the menu (see Live)
  bool m_lastTapValid = false;
  QPointF m_lastTapPos;
  QElapsedTimer m_sinceLastTap;

  bool m_active = false;
  QPointer<QWidget> m_target;
  double m_startDist = 1.0;
  QPointF m_lastCenter;
  double m_lastFactor = 1.0;
};

PinchFilter* g_pinch = nullptr;

void InstallPinch() {
  if (std::getenv("OCPNIOS_NO_PINCH")) return;
  QCoreApplication* app = QCoreApplication::instance();
  if (!app) return;
  g_pinch = new PinchFilter(app);
  app->installEventFilter(g_pinch);
}

}  // namespace

// Counts the touches that ended or were cancelled. A cancelled touch gives no mouse release, so
// a long press timed from the mouse press asks here whether the finger is still down (OCI-155).
int ocpnios_TouchEnds() { return g_pinch ? g_pinch->TouchEnds() : 0; }

void ocpnios_LongPressMenuOpened() {
  if (g_pinch) g_pinch->MenuOpened();
}

// Own tests only (test_screen_ios.cpp): what a long press on the chart at `global` sends.
void ocpnios_TestLongPress(QWidget* target, const QPointF& global) {
  PostMouse(target, global, wxEVT_LEFT_UP, true);
  MenuPressAt(global);
  PostRightDown(target, global);
}

Q_COREAPP_STARTUP_FUNCTION(InstallPinch)
