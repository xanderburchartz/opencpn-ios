// Laag 1 van de iOS-bediening (9 nov 2026): gedrag en maat voor de hele app, via Qt.
//
// 1. Vingerscrollen met naloop (QScroller) in alle scrollgebieden:
//    - lijsten, tabellen, bomen, tekstvakken: QScroller::grabGesture (Qt doet tikken en
//      selecteren zelf goed);
//    - wx-schuifvensters (instellingenpagina's e.d., QScrollArea met echte knoppen erin):
//      eigen afhandeling, want een sleep die op een knop begint, komt nooit bij het
//      scrollgebied aan. Na 10 pt beweging wordt de druk op het kind geannuleerd en gaat
//      de beweging naar de QScroller van het scrollgebied.
//    De kaart is geen scrollgebied (ChartCanvas zonder wxVSCROLL) en blijft ongemoeid.
// 2. Aanraakmaten en iOS-achtige vormgeving via een app-stylesheet. Kleuren via palette(),
//    zodat OpenCPN's eigen kleuren (dag/schemer/nacht, DimeControl) blijven gelden.
//    Uitzetten: OCPNIOS_NO_TOUCH_STYLE=1 (stijl), OCPNIOS_NO_KINETIC=1 (scrollen).
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QMenu>
#include <QCoreApplication>
#include <QDir>
#include <QEasingCurve>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QStyle>
#include <QScroller>
#include <wx/scrolwin.h>
#include <wx/window.h>
#include <QTabBar>
#include <QKeyEvent>
#include <QScrollerProperties>
#include <QTextEdit>
#include <QTimer>
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <vector>
#include <QWheelEvent>
#include <QWidget>

#include <cstdio>
#include <cstdlib>
#include <QColor>

// canvas_ios.cpp: trackpad scrolling over the chart pans it.
bool ocpnios_TrackpadPanChart(QWidget* w, const QPoint& delta);

void ocpnios_InstallGlassNav();  // glass_nav.cpp
void ocpnios_InstallNumberPad();  // number_pad.mm

namespace {

void TuneScroller(QScroller* s) {
  QScrollerProperties p = s->scrollerProperties();
  // iOS-achtig: kleine drempel, naloop, geen overschieten buiten de randen (wx
  // verwerkt negatieve schuifposities niet netjes).
  p.setScrollMetric(QScrollerProperties::DragStartDistance, 0.002);
  p.setScrollMetric(QScrollerProperties::MousePressEventDelay, 0.15);
  // Rustiger dan Qt's standaard (Xander, video 9 nov 2026: in de OpenGL-opties schoot
  // de lijst zo ver door dat een schakelaar moeilijk te raken was): sneller afremmen,
  // lagere topsnelheid, en geen versnelling bij herhaald vegen (standaard tot 3x).
  // Tweede ronde (Xander, 19:50: nog te snel): nog sneller afremmen en lager maximum.
  p.setScrollMetric(QScrollerProperties::DecelerationFactor, 0.6);
  p.setScrollMetric(QScrollerProperties::MaximumVelocity, 0.15);
  p.setScrollMetric(QScrollerProperties::AcceleratingFlickSpeedupFactor, 1.0);
  p.setScrollMetric(QScrollerProperties::AcceleratingFlickMaximumTime, 0.0);
  QVariant off = QVariant::fromValue<QScrollerProperties::OvershootPolicy>(
      QScrollerProperties::OvershootAlwaysOff);
  p.setScrollMetric(QScrollerProperties::HorizontalOvershootPolicy, off);
  p.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy, off);
  s->setScrollerProperties(p);
}

bool CanScroll(QAbstractScrollArea* sa) {
  return (sa->verticalScrollBar() && sa->verticalScrollBar()->maximum() > 0) ||
         (sa->horizontalScrollBar() && sa->horizontalScrollBar()->maximum() > 0);
}

// Dichtstbijzijnde wx-schuifvenster (QScrollArea) waarvan w in de viewport zit.
QAbstractScrollArea* ScrollAreaFor(QWidget* w) {
  for (QWidget* p = w; p; p = p->parentWidget()) {
    if (p->isWindow() && p != w) return nullptr;  // niet buiten het eigen venster zoeken
    auto* sa = qobject_cast<QScrollArea*>(p);
    if (sa && sa != w && CanScroll(sa) && sa->viewport()->isAncestorOf(w)) return sa;
    if (sa && sa->viewport() == w && CanScroll(sa)) return sa;
  }
  return nullptr;
}

QString TouchStyleSheet();

// The Done button of a sheet's header bar (window_fit.cpp, "ocpnios_sheet_header"): the
// rightmost visible, enabled button. Not the "..." menu button.
QPushButton* HeaderDoneButton(QWidget* win) {
  if (!win) return nullptr;
  auto* header = win->findChild<QWidget*>("ocpnios_sheet_header");
  if (!header || !header->isVisible()) return nullptr;
  QPushButton* best = nullptr;
  int bestX = -1;
  for (QPushButton* b : header->findChildren<QPushButton*>()) {
    if (!b->isVisible() || !b->isEnabled() || b->text().isEmpty() ||
        b->objectName() == "ocpnios_menu_button")
      continue;
    const int x = b->mapTo(header, QPoint(0, 0)).x();
    if (x > bestX) bestX = x, best = b;
  }
  // Only a header with a button on the right half: a lone Cancel on the left is not Done.
  if (best && bestX < header->width() / 2) return nullptr;
  return best;
}

// A choice list opens the iOS menu with a check mark at the chosen line (QMenu shown as
// UIMenu, context_menu_ios.mm), not Qt's desktop drop-down list (grey list without a check
// mark, square, Eenheden 27 Nov 2026). On release, so a drag that starts on the list still
// scrolls the page (KineticFilter then sends a release far outside it).
class ComboMenu : public QObject {
 public:
  explicit ComboMenu(QObject* parent) : QObject(parent) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* cb = qobject_cast<QComboBox*>(obj);
    if (!cb || cb->isEditable() || !cb->isEnabled()) return false;
    switch (ev->type()) {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonDblClick:
        return static_cast<QMouseEvent*>(ev)->button() == Qt::LeftButton;
      case QEvent::MouseButtonRelease: {
        auto* me = static_cast<QMouseEvent*>(ev);
        if (me->button() != Qt::LeftButton) return false;
        if (cb->rect().contains(me->position().toPoint())) {
          QPointer<QComboBox> pc(cb);
          // After this event: the menu waits in exec().
          QTimer::singleShot(0, cb, [pc]() {
            if (pc) Open(pc);
          });
        }
        return true;
      }
      case QEvent::KeyPress: {
        const int k = static_cast<QKeyEvent*>(ev)->key();
        if (k == Qt::Key_Space || k == Qt::Key_Return || k == Qt::Key_Enter) {
          Open(cb);
          return true;
        }
        return false;
      }
      default:
        return false;
    }
  }

  static void Open(QComboBox* cb) {
    QMenu menu;
    menu.setProperty("ocpnios_plain", true);
    QPointer<QComboBox> pc(cb);
    for (int i = 0; i < cb->count(); i++) {
      QAction* a = menu.addAction(cb->itemIcon(i), cb->itemText(i));
      a->setCheckable(true);
      a->setChecked(i == cb->currentIndex());
      QObject::connect(a, &QAction::triggered, [pc, i]() {
        if (!pc || i == pc->currentIndex()) return;
        pc->setCurrentIndex(i);
        emit pc->activated(i);  // wxChoice sends its wxEVT_CHOICE on activated
        emit pc->textActivated(pc->itemText(i));
      });
    }
    // Opens at the value (right side of the row).
    menu.exec(cb->mapToGlobal(QPoint(cb->width() - 16, cb->height() / 2)));
  }
};

class KineticFilter : public QObject {
 public:
  KineticFilter(QObject* parent, bool style, bool kinetic)
      : QObject(parent), m_style(style), m_kinetic(kinetic) {}

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    // Stylesheet vóór het eerste widget opgemaakt wordt: wx rekent knopmaten bij het
    // aanmaken uit (sizeHint); later gezet viel de tekst buiten de knop (9 nov 2026).
    if (m_style && ev->type() == QEvent::Polish) {
      m_style = false;
      if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()))
        app->setStyleSheet(app->styleSheet() + TouchStyleSheet());
    }
    // Hardwaretoetsenbord: Enter/Escape sluit een dialoog al bij het indrukken. iOS
    // levert het loslaten daarna aan het venster dat dan al weg is, en Qt crasht
    // (QUIView pressesEnded -> QPlatformWindow::window(), simulator 9 nov 2026).
    // Daarom bij een dialoog het indrukken pas na het loslaten afhandelen.
    if ((ev->type() == QEvent::KeyPress || ev->type() == QEvent::KeyRelease) &&
        obj->isWidgetType()) {
      auto* ke = static_cast<QKeyEvent*>(ev);
      const int k = ke->key();
      QWidget* win = static_cast<QWidget*>(obj)->window();
      if ((k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape) && win &&
          win->windowType() == Qt::Dialog) {  // eigen (geposte) events zijn niet spontaan
        if (ke->spontaneous() && ev->type() == QEvent::KeyPress) return true;
        if (ke->spontaneous() && ev->type() == QEvent::KeyRelease && !ke->isAutoRepeat()) {
          // Return in a sheet with a header bar (window_fit.cpp) means Done. Qt would
          // press its default button instead, and with the original OK hidden that is
          // the first header button, Cancel: "Add catalog" in the chart downloader
          // closed without a catalog after the keyboard's return key (issue #1).
          if (k != Qt::Key_Escape && !qobject_cast<QTextEdit*>(obj) &&
              !qobject_cast<QPlainTextEdit*>(obj))
            if (QPushButton* done = HeaderDoneButton(win)) {
              QPointer<QPushButton> d(done);
              QTimer::singleShot(0, d, [d] {
                if (d && d->isEnabled()) d->click();
              });
              return true;
            }
          auto* press = new QKeyEvent(QEvent::KeyPress, k, ke->modifiers(), ke->text());
          QCoreApplication::postEvent(obj, press);
          return true;
        }
      }
    }
    if (!m_kinetic) return QObject::eventFilter(obj, ev);
    switch (ev->type()) {
      case QEvent::Polish:
      case QEvent::Show:
        if (auto* w = qobject_cast<QWidget*>(obj)) Prepare(w);
        break;
      case QEvent::MouseButtonPress:
        return OnPress(obj, static_cast<QMouseEvent*>(ev));
      case QEvent::MouseMove:
        return OnMove(obj, static_cast<QMouseEvent*>(ev));
      case QEvent::MouseButtonRelease:
        return OnRelease(obj, static_cast<QMouseEvent*>(ev));
      case QEvent::Wheel:
        return OnWheel(obj, static_cast<QWheelEvent*>(ev));
      default:
        break;
    }
    return QObject::eventFilter(obj, ev);
  }

 private:
  void Prepare(QWidget* w) {
    if (auto* cb = qobject_cast<QComboBox*>(w)) {
      if (!cb->property("ocpnios_combomenu").toBool() && !std::getenv("OCPNIOS_DESKTOP_MENUS")) {
        cb->setProperty("ocpnios_combomenu", true);
        cb->installEventFilter(new ComboMenu(cb));
      }
      return;
    }
    // wx-schuifvensters (QScrollArea, bv. de pagina's van Instellingen) vullen hun
    // achtergrond niet zelf; dan schijnt Qt's lichte standaardachtergrond door,
    // ook in de nachtstand, terwijl OpenCPN hun palet al donker had gezet (gemeten
    // per widget met een pixelopname, 9 nov 2026). Zelf laten vullen met hun palet.
    // Alleen bij een donker schema: overdag geeft OpenCPN die vlakken een zwart
    // palet dat dan juist niet getoond moet worden (gemeten: zwarte pagina).
    if (auto* sa = qobject_cast<QScrollArea*>(w)) {
      const bool dark =
          QCoreApplication::instance()->property("ocpnios_dark").toBool();
      sa->setAutoFillBackground(dark);
      if (sa->viewport()) sa->viewport()->setAutoFillBackground(dark);
    }
    // Tabbladen: namen niet inkorten (met inkorten werd het bij Kaarten "Kaa...",
    // "Ka..."). Passen de tabs niet, dan schuiven met de pijltjes; die zijn via de
    // stylesheet groter gemaakt (QTabBar QToolButton).
    if (auto* tb = qobject_cast<QTabBar*>(w)) {
      if (!tb->property("ocpnios_tabs").toBool()) {
        tb->setProperty("ocpnios_tabs", true);
        tb->setUsesScrollButtons(true);
        tb->setElideMode(Qt::ElideNone);
        tb->setExpanding(true);
      }
      return;
    }
    // Lijsten en tekst: standaard QScroller.
    if (qobject_cast<QAbstractItemView*>(w) || qobject_cast<QTextEdit*>(w) ||
        qobject_cast<QPlainTextEdit*>(w)) {
      auto* sa = static_cast<QAbstractScrollArea*>(w);
      // Uitgevouwen lijst (fit_width.cpp, FlattenInnerScroll): schuift niet zelf, de
      // veeg is voor het blad eromheen.
      if (sa->viewport()->property("ocpnios_flat").toBool()) return;
      if (!sa->viewport()->property("ocpnios_kinetic").toBool()) {
        sa->viewport()->setProperty("ocpnios_kinetic", true);
        QScroller::grabGesture(sa->viewport(), QScroller::LeftMouseButtonGesture);
        TuneScroller(QScroller::scroller(sa->viewport()));
        if (auto* iv = qobject_cast<QAbstractItemView*>(w)) {
          iv->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
          iv->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        }
      }
    }
  }

  // wx-schuifvensters rekenen hun schuifbalk in "eenheden" van meerdere pixels
  // (OpenCPN-instellingen: 5 tot 15). QScroller gaat uit van pixels; de pagina
  // liep daardoor sneller dan de vinger en verspringend (Xander, 9 nov 2026).
  // Daarom bij de eerste veeg 1 pixel per eenheid, zoals OpenCPN op Android.
  // Schuifpositie in pixels (onafhankelijk van de wx-eenheid op dat moment).
  static QPoint PixelPos(QWidget* area) {
    wxWindow* ww = nullptr;
    for (QWidget* q = area; q && !ww; q = q->parentWidget())
      ww = wxWindow::QtRetrieveWindowPointer(q);
    auto* sh = dynamic_cast<wxScrollHelperBase*>(ww);
    if (!sh) return QPoint(-1, -1);
    int ux = 0, uy = 0, vx = 0, vy = 0;
    sh->GetScrollPixelsPerUnit(&ux, &uy);
    sh->GetViewStart(&vx, &vy);
    return QPoint(ux ? vx * ux : -1, uy ? vy * uy : -1);
  }

  static void PixelScrollUnits(QWidget* area) {
    wxWindow* ww = nullptr;
    for (QWidget* q = area; q && !ww; q = q->parentWidget())
      ww = wxWindow::QtRetrieveWindowPointer(q);
    auto* sh = dynamic_cast<wxScrollHelperBase*>(ww);
    if (!sh) return;
    int ux = 0, uy = 0;
    sh->GetScrollPixelsPerUnit(&ux, &uy);
    if (ux <= 1 && uy <= 1) return;
    int vx = 0, vy = 0;
    sh->GetViewStart(&vx, &vy);
    sh->SetScrollRate(ux ? 1 : 0, uy ? 1 : 0);
    sh->Scroll(vx * ux, vy * uy);
  }

  bool OnPress(QObject* obj, QMouseEvent* e) {
    if (m_area || e->button() != Qt::LeftButton) return false;
    StopCoast();
    auto* w = qobject_cast<QWidget*>(obj);
    if (!w) return false;
    // Lijsten/tekst regelt hun eigen QScroller.
    for (QWidget* p = w; p; p = p->parentWidget())
      if (p->property("ocpnios_kinetic").toBool()) return false;
    // A drag grip on the right of a list (priorities, connections_ios.cpp):
    // the finger moves the row, not the page.
    for (QWidget* p = w; p; p = p->parentWidget()) {
      const int grip = p->property("ocpnios_grip_right").toInt();
      if (grip > 0 &&
          p->mapFromGlobal(e->globalPosition().toPoint()).x() >= p->width() - grip)
        return false;
    }
    // A wheel for day and time on a page (wr_form_view.h): the finger turns it.
    for (QWidget* p = w; p; p = p->parentWidget())
      if (const QRect own = p->property("ocpnios_own_drag").toRect();
          own.isValid() && own.contains(p->mapFromGlobal(e->globalPosition().toPoint())))
        return false;
    QAbstractScrollArea* sa = ScrollAreaFor(w);
    if (!sa) return false;
    m_area = sa;
    m_child = w;
    m_start = e->globalPosition();
    // A slider moves only by its knob, as a UISlider: a press on its track beside the
    // knob stepped the value towards the finger (Qt's page step, repeated while held),
    // also when the finger then scrolled the page. That press does not go to the slider.
    m_slider = nullptr;
    for (QWidget* p = w; p && !m_slider; p = p->parentWidget())
      if (auto* sl = qobject_cast<QSlider*>(p)) m_slider = sl;
    if (m_slider && m_slider->orientation() == Qt::Horizontal &&
        m_slider->maximum() > m_slider->minimum()) {
      const int knob = std::max(28, m_slider->style()->pixelMetric(QStyle::PM_SliderLength,
                                                                   nullptr, m_slider));
      const int x = QStyle::sliderPositionFromValue(
                        m_slider->minimum(), m_slider->maximum(), m_slider->value(),
                        m_slider->width() - knob, m_slider->invertedAppearance()) +
                    knob / 2;
      const int at = m_slider->mapFromGlobal(e->globalPosition().toPoint()).x();
      if (std::abs(at - x) > knob) return true;  // the page may still scroll (m_area)
    }
    // Positie bij het indrukken: wx schuift bij focus op een element zelf de
    // pagina om het element in beeld te brengen (gemeten: 100 punten sprong
    // vóór het slepen begon). Bij slepen terug naar deze positie.
    m_pressPos = PixelPos(sa);
    m_scrolling = false;
    return false;  // druk gaat gewoon door naar het kind
  }

  bool OnMove(QObject* obj, QMouseEvent* e) {
    if (!m_area || !(e->buttons() & Qt::LeftButton)) return false;
    QPointF d = e->globalPosition() - m_start;
    if (!m_scrolling) {
      if (std::abs(d.x()) < 10 && std::abs(d.y()) < 10) return false;
      // Rows that are swiped sideways (connections list, connections_ios.cpp), and a
      // slider: a horizontal move is for them, not for the page. A slider on a page that
      // scrolls got a release after 10 points and could not be dragged (Chart display,
      // build 13 work version).
      if (std::abs(d.x()) > std::abs(d.y())) {
        for (QWidget* p = m_child; p; p = p->parentWidget())
          if (p->property("ocpnios_hswipe").toBool() || qobject_cast<QSlider*>(p)) {
            m_area = nullptr;
            m_child = nullptr;
            return false;
          }
      }
      m_scrolling = true;
      // Druk op het kind annuleren: loslaten ver buiten het kind, dus geen klik.
      if (m_child) {
        QPointF far(-100000, -100000);
        QMouseEvent rel(QEvent::MouseButtonRelease, far, far, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
        // Gaat zelf ook door dit filter: niet als echte loslating behandelen
        // (anders was m_area daarna leeg; crash 9 nov 2026).
        m_synthetic = true;
        QCoreApplication::sendEvent(m_child, &rel);
        m_synthetic = false;
      }
      if (!m_area) return false;
      PixelScrollUnits(m_area);
      StopCoast();
      if (m_pressPos.y() >= 0 && m_area->verticalScrollBar())
        m_area->verticalScrollBar()->setValue(m_pressPos.y());
      if (m_pressPos.x() >= 0 && m_area->horizontalScrollBar())
        m_area->horizontalScrollBar()->setValue(m_pressPos.x());
      // Vanaf hier volgt de pagina de vinger 1:1: startpunt = huidige vinger.
      m_start = e->globalPosition();
      m_startX = m_area->horizontalScrollBar() ? m_area->horizontalScrollBar()->value() : 0;
      m_startY = m_area->verticalScrollBar() ? m_area->verticalScrollBar()->value() : 0;
      m_samples.clear();
      d = QPointF(0, 0);
    }
    if (!m_area) return false;
    // Direct de schuifbalk zetten (1 eenheid = 1 pixel na PixelScrollUnits):
    // QScroller liet de pagina ~1,5x zo ver gaan als de vinger (gemeten).
    // As a scroll bar action: a wx page that is not a plain wxScrolledWindow (a plugin's
    // notebook tab, Download Charts) only moves on that, not on a plain setValue; its bar
    // value changed and the page stood still (29 Nov 2026).
    auto to = [](QScrollBar* sb, int v) {
      if (!sb) return;
      v = std::clamp(v, sb->minimum(), sb->maximum());
      if (sb->value() == v) return;
      sb->setSliderPosition(v);
      sb->triggerAction(QAbstractSlider::SliderMove);
    };
    to(m_area->verticalScrollBar(), m_startY - int(std::lround(d.y())));
    to(m_area->horizontalScrollBar(), m_startX - int(std::lround(d.x())));
    m_samples.push_back({e->globalPosition(), m_clock.elapsed()});
    while (m_samples.size() > 6) m_samples.erase(m_samples.begin());
    return true;  // beweging niet meer naar het kind
  }

  // Trackpad scrolling with two fingers and the mouse wheel (iPad with trackpad,
  // iPad app on a Mac). Qt delivers them as wheel events with the scroll distance
  // in pixels (QUIView handleScroll). Without this, wx turned them into wheel
  // "rotations" that scrolled a settings page a few units at most and zoomed the
  // chart a full step per event. Now: lists and pages follow the fingers 1:1, the
  // chart pans (canvas_ios.cpp). The macOS setting for scroll direction is already
  // in the pixel delta.
  bool OnWheel(QObject* obj, QWheelEvent* e) {
    auto* w = qobject_cast<QWidget*>(obj);
    if (!w || m_area) return false;
    QPoint d = e->pixelDelta();
    if (d.isNull()) d = e->angleDelta() / 3;  // mouse wheel: 120 per notch = 40 pt
    if (e->modifiers() & Qt::ShiftModifier) d = QPoint(d.y(), d.x());
    if (ocpnios_TrackpadPanChart(w, d)) return true;
    QAbstractScrollArea* sa = nullptr;
    for (QWidget* p = w; p && !sa; p = p->parentWidget()) {
      if (p->isWindow() && p != w) break;
      if (!p->property("ocpnios_kinetic").toBool()) continue;
      if (auto* a = qobject_cast<QAbstractScrollArea*>(p->parentWidget()))
        if (CanScroll(a)) sa = a;
    }
    if (!sa) {
      sa = ScrollAreaFor(w);
      if (sa) PixelScrollUnits(sa);
    }
    if (!sa) return false;
    StopCoast();
    if (d.isNull()) return true;
    // wx (wxQtScrollArea) only moves the page on a scroll bar action, not on a
    // plain setValue.
    auto step = [](QScrollBar* sb, int delta) {
      if (!sb || !delta) return;
      sb->setSliderPosition(sb->value() - delta);
      sb->triggerAction(QAbstractSlider::SliderMove);
    };
    step(sa->verticalScrollBar(), d.y());
    step(sa->horizontalScrollBar(), d.x());
    return true;
  }

  bool OnRelease(QObject* obj, QMouseEvent* e) {
    if (m_synthetic || !m_area) return false;
    bool was = m_scrolling;
    if (was) StartCoast();
    m_area = nullptr;
    m_child = nullptr;
    m_scrolling = false;
    return was;  // na scrollen geen klik op het kind
  }

  // Naloop na loslaten, zoals iOS: snelheid uit de laatste ~100 ms van de vinger,
  // daarna exponentieel afremmen (tijdconstante ~0,33 s, iOS "normal").
  void StartCoast() {
    StopCoast();
    if (m_samples.size() < 2) return;
    const auto& b = m_samples.back();
    size_t k = 0;
    for (size_t i = 0; i < m_samples.size(); i++)
      if (b.t - m_samples[i].t <= 100) { k = i; break; }
    const auto& a = m_samples[k];
    const double dt = (b.t - a.t) / 1000.0;
    if (dt <= 0.01 || m_clock.elapsed() - b.t > 80) return;  // stilgehouden: geen naloop
    m_vel = -(b.p - a.p) / dt;  // pixels per seconde, richting van de inhoud
    if (std::hypot(m_vel.x(), m_vel.y()) < 150) return;
    m_coastArea = m_area;
    m_coastPos = QPointF(m_coastArea->horizontalScrollBar() ? m_coastArea->horizontalScrollBar()->value() : 0,
                         m_coastArea->verticalScrollBar() ? m_coastArea->verticalScrollBar()->value() : 0);
    m_coastLast = m_clock.elapsed();
    if (!m_coastTimer) {
      m_coastTimer = new QTimer(this);
      m_coastTimer->setInterval(16);
      connect(m_coastTimer, &QTimer::timeout, this, [this]() { CoastStep(); });
    }
    m_coastTimer->start();
  }
  void StopCoast() {
    if (m_coastTimer) m_coastTimer->stop();
  }
  void CoastStep() {
    if (!m_coastArea) { StopCoast(); return; }
    const qint64 now = m_clock.elapsed();
    const double dt = (now - m_coastLast) / 1000.0;
    m_coastLast = now;
    m_coastPos += m_vel * dt;
    m_vel *= std::exp(-dt / 0.33);
    bool moved = false;
    if (auto* sb = m_coastArea->verticalScrollBar()) {
      int v = int(std::lround(m_coastPos.y()));
      if (v < sb->minimum() || v > sb->maximum()) m_vel.setY(0);
      v = std::clamp(v, sb->minimum(), sb->maximum());
      if (sb->value() != v) {  // as a scroll bar action (OnMove)
        sb->setSliderPosition(v);
        sb->triggerAction(QAbstractSlider::SliderMove);
      }
      moved = true;
    }
    if (auto* sb = m_coastArea->horizontalScrollBar()) {
      int v = int(std::lround(m_coastPos.x()));
      if (v < sb->minimum() || v > sb->maximum()) m_vel.setX(0);
      v = std::clamp(v, sb->minimum(), sb->maximum());
      if (sb->value() != v) {  // as a scroll bar action (OnMove)
        sb->setSliderPosition(v);
        sb->triggerAction(QAbstractSlider::SliderMove);
      }
      moved = true;
    }
    if (!moved || std::hypot(m_vel.x(), m_vel.y()) < 20) StopCoast();
  }

  struct Sample { QPointF p; qint64 t; };
  std::vector<Sample> m_samples;
  QElapsedTimer m_clock = [] { QElapsedTimer t; t.start(); return t; }();
  int m_startX = 0, m_startY = 0;
  QPoint m_pressPos{-1, -1};
  QPointF m_vel, m_coastPos;
  qint64 m_coastLast = 0;
  QPointer<QAbstractScrollArea> m_coastArea;
  QTimer* m_coastTimer = nullptr;

  bool m_style;
  bool m_kinetic;
  bool m_synthetic = false;
  QPointer<QAbstractScrollArea> m_area;
  QPointer<QWidget> m_child;
  QPointer<QSlider> m_slider;  // the slider the press began on (see OnPress)
  QPointF m_start;
  bool m_scrolling = false;
};

// Aanraakmaten (Apple: minstens 44 pt; hier iets kleiner waar OpenCPN veel rijen onder
// elkaar zet) en een rustige, afgeronde vormgeving. Schakelaars voor vinkjes.
// Geen min-height op knoppen e.d.: wx geeft sommige knoppen een vaste maat (Raymarine-
// paneel) en een minimum laat ze dan overlappen. Opvulling vergroot alleen de sizeHint.
// Buttons in iOS 26 glass: a translucent grey capsule, text in the label colour of the
// palette, no frame and no blue (Xander, 28 Nov 2026).
// Fields as iOS fields: a filled translucent grey, no frame. The frame in the light
// palette's colour was a white line round every field in the dark look (visual review
// build 13, I2); the grey works on light and dark cards alike.
QString TouchStyleSheet() {
  const QString ui = QCoreApplication::applicationDirPath() + "/SharedSupport/uidata/ios/";
  return QString(R"(
QPushButton {
  padding: 8px 6px;
  border: none; border-radius: 17px;
  background-color: rgba(118,118,128,0.18); color: palette(button-text);
}
QPushButton:pressed { background-color: rgba(118,118,128,0.36); }
QPushButton:default { font-weight: 600; }
QPushButton:disabled { color: palette(mid); }
QPushButton[ocpnios_nav="true"] {
  border: none; background: transparent; color: palette(button-text); font-size: 18px;
  padding: 12px 14px;
}
QPushButton[ocpnios_nav="true"]:pressed { color: palette(mid); }
QPushButton[ocpnios_nav="true"]:disabled { color: palette(mid); }
QCheckBox { spacing: 10px; padding: 3px 0px; }
QCheckBox[ocpnios_row="true"] { padding: 9px 0px; }
QCheckBox::indicator { width: 46px; height: 28px; image: url(%1switch_off.svg); }
QCheckBox::indicator:checked { image: url(%1switch_on.svg); }
QCheckBox::indicator:disabled { image: url(%1switch_disabled.svg); }
QCheckBox::indicator:checked:disabled { image: url(%1switch_on_disabled.svg); }
QRadioButton { spacing: 10px; padding: 6px 0px; }
QRadioButton::indicator { width: 22px; height: 22px; }
QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox {
  padding: 6px 4px;
  border: none; border-radius: 8px; background-color: rgba(118,118,128,0.16);
}
QComboBox::drop-down {
  subcontrol-origin: padding; subcontrol-position: center right;
  width: 28px; border: none; background: transparent;
}
QComboBox::down-arrow { image: url(%1chevron_updown.svg); width: 10px; height: 16px; }
QComboBox::down-arrow:disabled { image: url(%1chevron_updown.svg); }
QComboBox[ocpnios_formvalue="true"] {
  border: none; background: transparent; color: #8e8e93;
}
QFrame[frameShape="4"], QFrame[frameShape="5"] { color: #c8c8cc; }
QSlider { min-height: 32px; }
QSlider::groove:horizontal { height: 4px; background: #d1d1d6; border-radius: 2px; }
QSlider::sub-page:horizontal { background: #007aff; border-radius: 2px; }
QSlider::handle:horizontal {
  width: 26px; height: 26px; margin: -11px 0px; border-radius: 13px;
  background: #ffffff; border: 1px solid #c7c7cc;
}
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { width: 0px; border: none; }
QAbstractSpinBox::up-arrow, QAbstractSpinBox::down-arrow { width: 0px; height: 0px; }
QComboBox QAbstractItemView::item { min-height: 40px; }
QAbstractItemView::item { min-height: 36px; }
QAbstractItemView::indicator { width: 24px; height: 24px; image: url(%1check_off.svg); }
QAbstractItemView::indicator:checked { image: url(%1check_on.svg); }
QAbstractItemView::indicator:disabled { image: url(%1check_disabled.svg); }
QTabBar::tab { padding: 8px 8px; }
QTabBar QToolButton { width: 34px; border: 1px solid palette(mid); border-radius: 6px; background-color: palette(button); }
QMenu::item { padding: 10px 24px 10px 16px; }
QAbstractScrollArea::corner { background: transparent; border: none; }
QScrollBar:vertical { width: 6px; background: transparent; margin: 2px; }
QScrollBar:horizontal { height: 6px; background: transparent; margin: 2px; }
QScrollBar::handle { background: rgba(128,128,128,140); border-radius: 3px; min-height: 30px; min-width: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0px; height: 0px; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
)")
      .arg(ui);
}

void InstallTouchUi() {
  QCoreApplication* app = QCoreApplication::instance();
  if (!app) return;
  ocpnios_InstallGlassNav();  // glass_nav.cpp: iOS 26 header buttons
  ocpnios_InstallNumberPad();  // number_pad.mm: number pad by day, red pad at night (B-35)
  bool style = !std::getenv("OCPNIOS_NO_TOUCH_STYLE");
  bool kinetic = !std::getenv("OCPNIOS_NO_KINETIC");
  if (style || kinetic) app->installEventFilter(new KineticFilter(app, style, kinetic));
}

}  // namespace

Q_COREAPP_STARTUP_FUNCTION(InstallTouchUi)
