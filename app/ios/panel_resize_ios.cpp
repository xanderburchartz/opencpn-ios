// Larger and smaller instrument panels on an iPad (OCI-169, tester Patrick, 12 Dec 2026: "Je
// kunt de dashboard en tactics windows niet goed resizen"). A floating panel of Dashboard or
// Tactics had no edge to pull and got its own size back at every start. It now has a grip in
// its lower right corner. The grip changes the scale of the panel: the plugin takes its fonts
// and dials at that scale ("ocpnios_panel_scale" on the instruments' window) and says how large
// the panel then is ("ocpnios_panel_natural"), so there is never an empty edge and the text
// grows with the dials. The scale is kept per panel (/Settings/iOS/PanelScale). Turned, a panel
// that no longer fits is shown smaller; turned back it has its own scale again.
// An iPhone has no grip and scale 1, as before.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <wx/aui/aui.h>
#include <wx/aui/floatpane.h>
#include <wx/fileconf.h>
#include <wx/log.h>
#include <wx/window.h>

#include "color_scheme.h"  // ocpnios_UiLook
#include "navutil.h"       // pConfig

QWidget* ocpnios_InstrumentsWidget(QWidget* top);  // window_fit.cpp
QRect ocpnios_UsableRect(QWidget* w);              // window_fit.cpp
void ocpnios_PanelImage(QWidget* w, const QSizeF& size);  // action_sheet.mm

namespace {

// Not below the size the plugin gives the panel itself: its smallest labels are 8 pt there.
constexpr double kMin = 1.0, kMax = 3.0;
constexpr int kGrip = 44;                 // an iOS touch target
constexpr int kEdge = 8;                  // free beside the panel at the edge of the screen

bool Large(const QRect& avail) { return std::min(avail.width(), avail.height()) >= 700; }

wxAuiPaneInfo* PaneOf(QWidget* top, wxWindow* panel) {
  auto* ff = dynamic_cast<wxAuiFloatingFrame*>(wxWindow::QtRetrieveWindowPointer(top));
  wxAuiManager* mgr = ff ? ff->GetOwnerManager() : nullptr;
  if (!mgr) return nullptr;
  wxAuiPaneInfo& p = mgr->GetPane(panel);
  return p.IsOk() ? &p : nullptr;
}

double ScaleOf(QWidget* panel) {
  const double s = panel->property("ocpnios_panel_scale").toDouble();
  return s > 0 ? s : 1.0;
}

// The size the instruments need at `scale`, which the panel then has.
wxSize NaturalAt(QWidget* panel, double scale) {
  const quintptr fn = panel->property("ocpnios_panel_natural").value<quintptr>();
  wxWindow* w = wxWindow::QtRetrieveWindowPointer(panel);
  if (!fn || !w) return wxSize();
  panel->setProperty("ocpnios_panel_scale", scale);
  return reinterpret_cast<wxSize (*)(wxWindow*)>(fn)(w);
}

// The panel at `scale`, or at the largest scale below it that fits in `room`, but not below
// `least`: what does not fit then scrolls (InstrumentScroller), as at scale 1.
bool Apply(QWidget* top, QWidget* panel, double scale, double least, const QSize& room) {
  wxSize need = NaturalAt(panel, scale);
  for (int i = 0; i < 6 && need.x > 0 && (need.x > room.width() || need.y > room.height()) && scale > least; i++) {
    const double f = std::min(room.width() / double(need.x), room.height() / double(need.y));
    scale = std::max(least, std::min(scale - 0.01, scale * f));
    need = NaturalAt(panel, scale);
  }
  if (need.x <= 0 || need.y <= 0) return false;
  wxWindow* frame = wxWindow::QtRetrieveWindowPointer(top);
  if (wxAuiPaneInfo* p = PaneOf(top, wxWindow::QtRetrieveWindowPointer(panel)))
    p->FloatingSize(need).MinSize(need).BestSize(need);
  if (frame) {
    frame->SetMinSize(wxDefaultSize);
    top->setMinimumSize(0, 0);
    frame->SetClientSize(need);
  }
  // Also when the frame had that size already (at a start): the plugin's own size handler
  // gives the instruments their heights at this scale.
  if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(panel)) w->SendSizeEvent();
  // The size the window layer gives it back after a turn or a resized app (window_fit.cpp).
  top->setProperty("ocpnios_wanted_size", top->size());
  return true;
}

wxString Key(QWidget* top, QWidget* panel) {
  wxAuiPaneInfo* p = PaneOf(top, wxWindow::QtRetrieveWindowPointer(panel));
  return p && !p->name.empty() ? "/Settings/iOS/PanelScale/" + p->name : wxString();
}

double Saved(QWidget* top, QWidget* panel) {
  // The panel gets another name when it changes between a column and a row: what the window
  // itself has goes first.
  const double own = panel->property("ocpnios_panel_wanted").toDouble();
  if (own > 0) return own;
  double s = 1.0;
  const wxString key = Key(top, panel);
  if (pConfig && !key.empty()) pConfig->Read(key, &s, 1.0);
  return std::isfinite(s) ? std::clamp(s, kMin, kMax) : 1.0;
}

void Save(QWidget* top, QWidget* panel, double scale) {
  panel->setProperty("ocpnios_panel_wanted", scale);
  const wxString key = Key(top, panel);
  if (pConfig && !key.empty()) pConfig->Write(key, scale);
}

// While it is pulled a picture of the panel follows the finger; the instruments get their new scale
// when it is let go (OCI-199).
class Grip : public QWidget {
 public:
  ~Grip() override { Drop(); }
  explicit Grip(QWidget* top) : QWidget(top) {
    setObjectName("ocpnios_panel_grip");
    setProperty("ocpnios_panel_grip", true);  // no drag of the panel, no menu
    setAttribute(Qt::WA_NoSystemBackground);
    setFixedSize(kGrip, kGrip);
    top->installEventFilter(this);
    Place();
    show();
  }

 protected:
  void Place() {
    if (QWidget* t = parentWidget()) move(t->width() - width(), t->height() - height());
    raise();
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (obj == parentWidget() && (ev->type() == QEvent::Resize || ev->type() == QEvent::Show ||
                                  ev->type() == QEvent::ChildAdded))
      Place();
    if (obj == parentWidget() && ev->type() == QEvent::Hide) Drop();
    return false;
  }
  // An arc along the rounded corner, as the windows of iPadOS have.
  void paintEvent(QPaintEvent*) override {
    const int look = ocpnios_UiLook();
    const QColor c = look == kUiNight  ? QColor(0x90, 0x38, 0x38)
                     : look == kUiDusk ? QColor(0xc0, 0x58, 0x58)
                     : look == kUiDark ? QColor(0xae, 0xae, 0xb2)
                                       : QColor(0x6c, 0x6c, 0x70);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, m_down ? 5 : 3.5, Qt::SolidLine, Qt::RoundCap));
    const qreal r = 14, m = 5;
    p.drawArc(QRectF(width() - m - 2 * r, height() - m - 2 * r, 2 * r, 2 * r), -80 * 16, 70 * 16);
  }
  void mousePressEvent(QMouseEvent* e) override {
    QWidget* top = parentWidget();
    m_panel = ocpnios_InstrumentsWidget(top);
    if (!m_panel || e->button() != Qt::LeftButton) return;
    m_down = true;
    m_start = e->globalPosition();
    m_size = top->size();
    m_scale = m_now = ScaleOf(m_panel);
    m_moves = 0;
    m_longest = 0;
    // The finger places the corner: no fitting in between.
    top->setProperty("ocpnios_dragging", true);
    update();
  }
  // The size the panel gets at a scale, between two sizes the plugin gave.
  QSizeF SizeAt(double s) const {
    const double f = (s - m_scale) / (m_other - m_scale);
    return QSizeF(m_size.width() + f * (m_otherSize.x - m_size.width()), m_size.height() + f * (m_otherSize.y - m_size.height()));
  }
  void mouseMoveEvent(QMouseEvent* e) override {
    QWidget* top = parentWidget();
    if (!m_down || !m_panel || !top) return;
    const QPointF d = e->globalPosition() - m_start;
    QElapsedTimer t;
    t.start();
    if (!m_moves) {
      if (d.manhattanLength() < 3) return;
      ocpnios_PanelImage(top, m_size);  // before the plugin is asked for another size
      m_other = m_scale < 2 ? kMax : kMin;
      m_otherSize = NaturalAt(m_panel, m_other);
      NaturalAt(m_panel, m_scale);  // as it was
      if (m_otherSize.x == m_size.width() || m_otherSize.y == m_size.height()) return Drop();
    }
    // The scale for the width and that for the height where the finger is: the larger change of
    // the two, so a pull to the side or down is followed as well as one along the diagonal.
    const double per = m_other - m_scale;
    const double x = per * d.x() / (m_otherSize.x - m_size.width()), y = per * d.y() / (m_otherSize.y - m_size.height());
    double s = m_scale + (x * y <= 0 ? x + y : std::abs(x) > std::abs(y) ? x : y);
    // Not off the screen.
    const QRect avail = ocpnios_UsableRect(top);
    s = std::min({s, m_scale + per * (avail.right() - kEdge - top->x() - m_size.width()) / (m_otherSize.x - m_size.width()),
                  m_scale + per * (avail.bottom() - kEdge - top->y() - m_size.height()) / (m_otherSize.y - m_size.height())});
    m_now = std::clamp(s, kMin, kMax);
    ocpnios_PanelImage(top, SizeAt(m_now));
    (m_moves++ ? m_longest : m_first) = std::max(m_moves > 1 ? m_longest : 0, t.nsecsElapsed() / 1000);
  }
  void mouseReleaseEvent(QMouseEvent*) override {
    QWidget* top = parentWidget();
    if (!m_down || !top) return;
    m_down = false;
    if (m_panel && m_moves) {
      const QSizeF shown = SizeAt(m_now);
      const QRect avail = ocpnios_UsableRect(top);
      Apply(top, m_panel, std::round(m_now * 100) / 100, kMin,
            QSize(avail.right() - kEdge - top->x(), avail.bottom() - kEdge - top->y()));
      Place();
      Save(top, m_panel, ScaleOf(m_panel));
      m_panel->setProperty("ocpnios_panel_room", avail.size());
      if (pConfig) pConfig->Flush();
      wxLogMessage("ocpnios panel: scale %.2f, %d x %d, pulled to %.0f x %.0f, %d moves, first %.1f ms, longest after that %.1f ms", ScaleOf(m_panel), top->width(),
                   top->height(), shown.width(), shown.height(), m_moves, m_first / 1000.0, m_longest / 1000.0);
    }
    top->setProperty("ocpnios_dragging", false);
    update();
    // The picture until the panel has drawn itself at its new size.
    QTimer::singleShot(120, this, [this] {
      if (!m_down) Drop();
    });
  }
  static void Drop() { ocpnios_PanelImage(nullptr, QSizeF()); }

 private:
  bool m_down = false;
  QPointer<QWidget> m_panel;
  QPointF m_start;
  QSize m_size;
  double m_scale = 1, m_now = 1, m_other = kMax;
  wxSize m_otherSize;
  int m_moves = 0;
  qint64 m_first = 0, m_longest = 0;
};

}  // namespace

// For every instrument panel that is shown or fitted to the screen (window_fit.cpp,
// FitToScreen): its grip and its scale. Does nothing when both are as they should be.
void ocpnios_PanelScaleFit(QWidget* top) {
  QWidget* panel = top ? ocpnios_InstrumentsWidget(top) : nullptr;
  if (!panel || !panel->property("ocpnios_panel_natural").isValid()) return;
  const QRect avail = ocpnios_UsableRect(top);
  if (!avail.isValid()) return;
  QWidget* grip = top->findChild<QWidget*>("ocpnios_panel_grip", Qt::FindDirectChildrenOnly);
  const bool large = Large(avail);
  if (large && !grip) new Grip(top);
  if (!large && grip) grip->deleteLater();
  const double want = large ? Saved(top, panel) : 1.0;
  if (!large && ScaleOf(panel) == 1.0) return;  // an iPhone: the panel as the plugin made it
  // Asked again for the same scale on the same screen (it runs at every fit).
  if (panel->property("ocpnios_panel_room").toSize() == avail.size() &&
      panel->property("ocpnios_panel_asked").toDouble() == want &&
      top->property("ocpnios_panel_for").value<quintptr>() == reinterpret_cast<quintptr>(panel))
    return;
  if (!Apply(top, panel, want, kMin, avail.size() - QSize(2 * kEdge, 2 * kEdge))) return;
  panel->setProperty("ocpnios_panel_room", avail.size());
  panel->setProperty("ocpnios_panel_asked", want);
  panel->setProperty("ocpnios_panel_wanted", want);
  top->setProperty("ocpnios_panel_for", QVariant::fromValue(reinterpret_cast<quintptr>(panel)));
  // Under the name it has now (a panel changed between a column and a row has a new one).
  if (want != 1.0) Save(top, panel, want);
}
