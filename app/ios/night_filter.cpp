// Dusk and night: every sheet, panel and dialog in one dimmed red, also icons, switch
// knobs and plugin windows.
//
// The design review of 28 Nov 2026 found the night look not night-safe: titles and
// buttons were red, but row labels were near white, icons in full colour and switch knobs
// white (color_scheme.h promises "never bright at night"). Colouring each control by hand
// misses what a plugin or OpenCPN draws itself. Instead each window above the chart gets an
// effect on its content in dusk and night: its picture as grey, times the night red, so
// white becomes the red, black stays black and no pixel has more green or blue than red.
// (Qt's QGraphicsColorizeEffect maps black to the colour and white to white: the dark
// sheet turned bright red.) The chart (the main window) keeps OpenCPN's own night colours; its
// overlays (toolbar, buttons, boxes) colour themselves: an effect on them cost a full
// software pass per chart frame (100 % cpu at dusk, measured with sample).
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <functional>
#include <vector>

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QGraphicsEffect>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <wx/window.h>

#include "color_handler.h"  // GetGlobalColor

#include "color_scheme.h"

bool ocpnios_IsMainWindowWidget(QWidget* w);  // window_fit.cpp
bool ocpnios_HoldsInstruments(wxWindow* w);    // window_fit.cpp

namespace {

class NightEffect : public QGraphicsEffect {
 public:
  explicit NightEffect(QObject* parent) : QGraphicsEffect(parent) {}
  QColor color;
  // Dark look (not dusk or night): light and dark turned round, colours kept. For the
  // instrument panels (Dashboard, Tactics), which draw OpenCPN's day colours: white
  // panels on a dark screen (visual review build 13, I2).
  bool invert = false;
  // Dusk and night on an instrument panel: lightness by a table over each pixel's
  // distance from OpenCPN's instrument background (DASHB). The night palette draws the
  // values in grey 50 to 64 on black, which the red made about 2:1, dimmer than the
  // buttons (visual review build 13 r2, D5). Three anchors (review 13.1, B2): the
  // background stays black; up to DASHL (the panel around and between the instruments,
  // title bars) the old lightness; from DASHL to the values stretched to the full red.
  // Monotonic on purpose (review 13.1, regie): no exceptions per colour or area, which
  // broke another instrument each round. Saved day colours and the needles are set right
  // where they are drawn (dashboard_pi, OpenCPN patch 0049). Empty: no stretch.
  // A pixel's distance from the background is its difference in luminance. Only where
  // that is below DASHL's, a colour apart from the background in hue alone, its largest
  // channel difference counts, at most halfway to the values: at dusk OpenCPN draws the
  // compass rose in DASH1 (76,76,113) on DASHB (77,77,77), apart only in blue, and by
  // luminance it became near black (review 13.1, R2). The channel difference for every
  // pixel made the red sector (DASHR) and the illustrations (DASH2) as bright as the
  // values at night (review build13.2-nacht). For greys both are the same.
  std::vector<uchar> levels;
  QColor background;
  int bgLum = 0;      // DASHB's luminance
  int labelDist = 0;  // |DASHL - DASHB| in luminance
  int hueCap = 0;     // the largest distance a difference in hue alone can give

  // The table for background `bg`, label `label` and foreground `fg` luminance.
  void SetLevels(int bg, int label, int fg) {
    levels.clear();
    if (bg < 0 || label < 0 || fg < 0) return;
    const int dL = std::abs(label - bg);
    // At most 50: Dashboard's value font (black by default) is grey 50 at night
    // (GetColourSchemeFont), below DASHF; the values, not the dial, are to be brightest.
    const int span = std::min(std::abs(fg - bg), 50);
    if (span <= dL + 1) return;
    bgLum = bg;
    labelDist = dL;
    hueCap = (dL + span) / 2;
    levels.resize(256);
    for (int d = 0; d < 256; d++) {
      int out;
      if (d <= dL)
        out = dL > 0 ? d * label / dL : 0;
      else if (d < span)
        out = label + (d - dL) * (255 - label) / (span - dL);
      else
        out = 255;
      levels[d] = uchar(std::clamp(out, 0, 255));
    }
  }

 private:
  // Distance of a pixel (channels and luminance, not premultiplied) from the background.
  int Distance(int pr, int pg, int pb, int pl, int bgR, int bgG, int bgB) const {
    const int dl = std::abs(pl - bgLum);
    if (dl >= labelDist) return dl;
    const int dc = std::max(std::abs(pr - bgR), std::max(std::abs(pg - bgG), std::abs(pb - bgB)));
    return std::max(dl, std::min(dc, hueCap));
  }

 protected:
  void draw(QPainter* painter) override {
    QPoint offset;
    const QPixmap pm = sourcePixmap(Qt::DeviceCoordinates, &offset, NoPad);
    if (pm.isNull()) return;
    QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int r = color.red(), g = color.green(), b = color.blue();
    const int bgR = background.red(), bgG = background.green(), bgB = background.blue();
    for (int y = 0; y < img.height(); y++) {
      auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
      if (invert) {
        // Lightness the other way round with the same hue: each channel moves by
        // (alpha - max - min), in premultiplied values. White becomes black, black white,
        // light blue dark blue; a pure red stays red.
        for (int x = 0; x < img.width(); x++) {
          const QRgb px = line[x];
          const int pr = qRed(px), pg = qGreen(px), pb = qBlue(px), a = qAlpha(px);
          const int d = a - std::max({pr, pg, pb}) - std::min({pr, pg, pb});
          line[x] = qRgba(std::clamp(pr + d, 0, a), std::clamp(pg + d, 0, a),
                          std::clamp(pb + d, 0, a), a);
        }
        continue;
      }
      const bool stretch = !levels.empty();
      for (int x = 0; x < img.width(); x++) {
        const QRgb px = line[x];
        // Luminance of the (premultiplied) pixel, then times the red; alpha unchanged.
        int lum = (qRed(px) * 77 + qGreen(px) * 150 + qBlue(px) * 29) >> 8;
        if (stretch) {
          const int a = qAlpha(px);
          if (a == 255) {
            lum = levels[Distance(qRed(px), qGreen(px), qBlue(px), lum, bgR, bgG, bgB)];
          } else if (a > 0) {
            // Un-premultiplied against the background.
            const int ur = std::min(255, qRed(px) * 255 / a);
            const int ug = std::min(255, qGreen(px) * 255 / a);
            const int ub = std::min(255, qBlue(px) * 255 / a);
            const int ul = (ur * 77 + ug * 150 + ub * 29) >> 8;
            lum = levels[Distance(ur, ug, ub, ul, bgR, bgG, bgB)] * a / 255;
          }
        }
        line[x] = qRgba(lum * r / 255, lum * g / 255, lum * b / 255, qAlpha(px));
      }
    }
    img.setDevicePixelRatio(pm.devicePixelRatio());
    painter->save();
    painter->setWorldTransform(QTransform());
    painter->drawImage(offset, img);
    painter->restore();
  }
};

QColor NightRed() {
  // White text becomes this; the same red as the night accent, a little darker at night.
  return ocpnios_UiLook() == kUiNight ? QColor(0xb0, 0x48, 0x48) : QColor(0xd0, 0x60, 0x60);
}

}  // namespace

// A colour as the filter draws it (its grey, times the night red): for native views the
// filter does not reach, such as a popover's arrow (popover_ios.mm).
QColor ocpnios_NightTint(const QColor& c) {
  const QColor red = NightRed();
  const int lum = (c.red() * 77 + c.green() * 150 + c.blue() * 29) >> 8;
  return QColor(lum * red.red() / 255, lum * red.green() / 255, lum * red.blue() / 255);
}

namespace {

bool Filtered(QWidget* top) {
  if (!top || !top->isWindow()) return false;
  switch (top->windowType()) {
    case Qt::ToolTip:
    case Qt::SplashScreen:
    case Qt::Desktop:
    case Qt::SubWindow:
      return false;
    default:
      break;
  }
  return !ocpnios_IsMainWindowWidget(top);
}

// An instrument panel of Dashboard or Tactics (a floating pane, window_fit.cpp kind 4,
// holding their DashboardWindow or TacticsWindow), which draws OpenCPN's day colours.
// Not other floating panes (Navico's autopilot, display-only windows): they draw their
// own dark look and turned round they were light (review of block 3, point 1). By class
// name: plugins may not share the app's type info.
bool InstrumentPanel(QWidget* top) {
  if (top->property("ocpnios_sheet").toInt() != 4 || top->property("ocpnios_floating").toBool())
    return false;
  // Only a found panel is remembered: the instrument window may be hung in after the
  // panel first shows (review of block 3, round 2).
  if (top->property("ocpnios_instruments").toBool()) return true;
  const bool found = ocpnios_HoldsInstruments(wxWindow::QtRetrieveWindowPointer(top));
  if (found) top->setProperty("ocpnios_instruments", true);
  return found;
}

int Luminance(const char* name) {
  const wxColour c = GetGlobalColor(name);
  return c.IsOk() ? (c.Red() * 77 + c.Green() * 150 + c.Blue() * 29) >> 8 : -1;
}

// Luminance of DASHB, DASHL and DASHF; -1 each when not an instrument panel at dusk or
// night.
struct Levels {
  int bg = -1, label = -1, fg = -1;
  QColor background;  // DASHB itself
};

void ApplyTo(QWidget* child, bool night, bool invert, const Levels& lv) {
  if (!child || child->isWindow()) return;
  if (child->property("ocpnios_panel_grip").toBool()) return;  // has the colours of the look
  auto* mine = dynamic_cast<NightEffect*>(child->graphicsEffect());
  if (night || invert) {
    if (child->graphicsEffect() && !mine) return;  // an effect of its own: leave it
    if (!mine) {
      mine = new NightEffect(child);
      child->setGraphicsEffect(mine);
    }
    const bool inv = !night && invert;
    const int key = ((lv.bg + 1) << 18) | ((lv.label + 1) << 9) | (lv.fg + 1);
    if (mine->color != NightRed() || mine->invert != inv ||
        mine->property("ocpnios_levels").toInt() != key ||
        mine->background != lv.background) {
      mine->color = NightRed();
      mine->invert = inv;
      mine->SetLevels(lv.bg, lv.label, lv.fg);
      mine->background = lv.background;
      mine->setProperty("ocpnios_levels", key);
      mine->update();
    }
  } else if (mine) {
    child->setGraphicsEffect(nullptr);
  }
}

void ApplyWindow(QWidget* top) {
  if (!top) return;
  const bool night = ocpnios_UiNight();
  if (!Filtered(top)) return;
  const bool instruments = (night || ocpnios_UiLook() == kUiDark) && InstrumentPanel(top);
  const bool invert = ocpnios_UiLook() == kUiDark && instruments;
  Levels lv;
  if (night && instruments) {  // once per window, not per child (review 13.1, B5)
    lv = {Luminance("DASHB"), Luminance("DASHL"), Luminance("DASHF")};
    const wxColour b = GetGlobalColor("DASHB");
    if (b.IsOk()) lv.background = QColor(b.Red(), b.Green(), b.Blue());
  }
  for (QObject* o : top->children())
    if (auto* c = qobject_cast<QWidget*>(o)) ApplyTo(c, night, invert, lv);
  // Only on the window's own children: a child that got the effect and was then moved
  // into a scroll area (a sheet opened at night, window_fit.cpp) kept it under the
  // scroll area's, and its content was red times red, almost black (Climatology, 28 Nov
  // 2026). Not in a window of its own below this one: on the iPhone GRIB's "Verwachting
  // ophalen" sheet is a child of the GRIB panel, and after a switch to dusk the panel, done
  // second, took the sheet's effects off again; it stayed in day colours (review 13.1).
  for (QWidget* d : top->findChildren<QWidget*>()) {
    if (d->parentWidget() == top || d->window() != top) continue;
    if (dynamic_cast<NightEffect*>(d->graphicsEffect())) d->setGraphicsEffect(nullptr);
  }
}

class NightFilter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* w = qobject_cast<QWidget*>(obj);
    if (!w) return false;
    if (ev->type() == QEvent::Show && w->isWindow()) {
      QPointer<QWidget> g(w);
      QTimer::singleShot(0, w, [g]() { if (g) ApplyWindow(g); });
    } else if (ev->type() == QEvent::ChildPolished && w->isWindow() && w->isVisible()) {
      // A header, page or overlay added after the window was shown.
      if (qobject_cast<QWidget*>(static_cast<QChildEvent*>(ev)->child())) {
        QPointer<QWidget> g(w);
        QTimer::singleShot(0, w, [g]() { if (g) ApplyWindow(g); });
      }
    }
    return false;
  }
};

void Install() {
  if (QCoreApplication* app = QCoreApplication::instance())
    app->installEventFilter(new NightFilter(app));
}

}  // namespace

// One window now (window_fit.cpp: a progress window). Its own Show event queues the
// effect, but a progress window blocks the event loop while it runs (wx yields only for
// input and paint), so the queued call came after the window had gone: it stayed light at
// night (Climatology's loading window, 28 Nov 2026).
void ocpnios_NightFilterWindow(QWidget* top) { ApplyWindow(top); }

// The look changed (fit_width.cpp, ocpnios_RefreshSheetLooks): all open windows.
void ocpnios_NightFilterAll() {
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible()) ApplyWindow(top);
}

Q_COREAPP_STARTUP_FUNCTION(Install)
