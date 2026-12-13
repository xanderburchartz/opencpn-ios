// A position by a tap on the chart (Weather Routing's start and destination, OCI-91).
// The sheet that asks hides itself; a bar at the top of the chart says what to do. Moving
// and zooming the chart work as always; a tap (a press let go within 10 points and 0.8
// seconds) gives its position and does not reach the chart.
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gl_headers.h"  // Must come before anything using GL stuff

#include <cmath>

#include <QApplication>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <wx/intl.h>
#include <wx/window.h>

#include "chcanv.h"
#include "color_scheme.h"
#include "ocpn_frame.h"
#include "place_search.h"

int ocpnios_TextPx(int px);                              // ios_look.mm
int ocpnios_OverlayInsetLeft(wxWindow* canvas, int top, int bottom);   // window_fit.cpp
int ocpnios_OverlayInsetRight(wxWindow* canvas, int top, int bottom);  // window_fit.cpp

namespace {

ChartCanvas* CanvasAt(QWidget* w) {
  for (; w; w = w->parentWidget())
    if (wxWindow* x = wxWindow::QtRetrieveWindowPointer(w))
      if (auto* c = dynamic_cast<ChartCanvas*>(x)) return c;
  return nullptr;
}

class PickBar : public QWidget {
 public:
  PickBar(QWidget* parent, const QString& text, std::function<void(bool, double, double)> done)
      : QWidget(parent), m_text(text), m_done(std::move(done)) {
    setObjectName("ocpnios_pickbar");
    m_cancel = QString::fromUtf8(wxGetTranslation("Cancel", "opencpn").utf8_str().data());
    qApp->installEventFilter(this);
    parent->installEventFilter(this);
    Place();
    show();
    raise();
  }

 protected:
  void Place() {
    QWidget* p = parentWidget();
    QFont f = font();
    f.setPixelSize(ocpnios_TextPx(17));
    const QFontMetrics fm(f);
    m_cw = fm.horizontalAdvance(m_cancel) + 32;
    const int w = std::min(p->width() - 24, fm.horizontalAdvance(m_text) + 20 + 12 + m_cw);
    // Under the status bar and the island.
    const int top = p->windowHandle() ? p->windowHandle()->safeAreaMargins().top() : 0;
    const int h = std::max(50, ocpnios_TextPx(17) + 30);
    setGeometry((p->width() - w) / 2, top + 8, w, h);
    raise();
  }
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool night = ocpnios_UiNight(), dark = ocpnios_UiLook() != kUiLight;
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(0x1c, 0x1c, 0x1e, 240) : QColor(255, 255, 255, 240));
    p.drawRoundedRect(rect(), height() / 2.0, height() / 2.0);
    QFont f = font();
    f.setPixelSize(ocpnios_TextPx(17));
    p.setFont(f);
    // On the chart there is no red filter: the night's red itself.
    p.setPen(night ? QColor(0xd0, 0x60, 0x60) : dark ? QColor(Qt::white) : QColor(Qt::black));
    p.drawText(QRect(20, 0, width() - 20 - m_cw, height()), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(f).elidedText(m_text, Qt::ElideRight, width() - 20 - m_cw));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(QColor(QString(ocpnios_Accent())));
    p.drawText(QRect(width() - m_cw, 0, m_cw, height()), Qt::AlignCenter, m_cancel);
  }
  void mousePressEvent(QMouseEvent* e) override { e->accept(); }
  void mouseReleaseEvent(QMouseEvent* e) override {
    if (e->position().x() >= width() - m_cw) Finish(false, 0, 0);
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (obj == parentWidget() && ev->type() == QEvent::Resize) {
      QTimer::singleShot(0, this, [this] { Place(); });
      return false;
    }
    if (m_over || !obj->isWidgetType()) return false;
    if (ev->type() != QEvent::MouseButtonPress && ev->type() != QEvent::MouseButtonRelease) return false;
    auto* me = static_cast<QMouseEvent*>(ev);
    if (me->button() != Qt::LeftButton) return false;
    auto* w = static_cast<QWidget*>(obj);
    ChartCanvas* c = w->window() == window() ? CanvasAt(w) : nullptr;
    if (!c) return false;
    const QPointF g = me->globalPosition();
    if (ev->type() == QEvent::MouseButtonPress) {
      m_down = g;
      m_clock.start();
      return false;
    }
    if (!m_clock.isValid() || m_clock.elapsed() > 800 ||
        std::hypot(g.x() - m_down.x(), g.y() - m_down.y()) > 10)
      return false;
    const wxPoint at = c->ScreenToClient(wxPoint(int(std::lround(g.x())), int(std::lround(g.y()))));
    double lat = 0, lon = 0;
    // The canvas counts in physical pixels where the chart is drawn so.
    const double s = c->GetDisplayScale();
    c->GetCanvasPixPoint(at.x * s, at.y * s, lat, lon);
    while (lon > 180) lon -= 360;
    while (lon < -180) lon += 360;
    Finish(true, lat, lon);
    return false;  // the release also ends OpenCPN's own press
  }

 private:
  void Finish(bool ok, double lat, double lon) {
    if (m_over) return;
    m_over = true;
    hide();
    auto f = m_done;
    QTimer::singleShot(0, qApp, [f, ok, lat, lon] { f(ok, lat, lon); });
    deleteLater();
  }
  QString m_text, m_cancel;
  std::function<void(bool, double, double)> m_done;
  int m_cw = 80;
  bool m_over = false;
  QPointF m_down;
  QElapsedTimer m_clock;
};

}  // namespace

void ocpnios_PickOnChart(const QString& text, std::function<void(bool, double, double)> done) {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  QWidget* host = top ? top->GetHandle() : nullptr;
  if (!host) return done(false, 0, 0);
  for (QWidget* old : host->findChildren<QWidget*>("ocpnios_pickbar")) old->deleteLater();
  new PickBar(host->window(), text, std::move(done));
}
