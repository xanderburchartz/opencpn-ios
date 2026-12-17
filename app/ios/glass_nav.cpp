// SPDX-License-Identifier: GPL-2.0-or-later
// iOS 26 header buttons (Liquid Glass): the buttons in the header of a sheet
// (property ocpnios_nav, set in touch_ui.cpp, options_ios.cpp, window_fit.cpp and
// others) are painted as glass: a round button with a chevron for "‹ Back", a capsule
// with the text for the others, and a filled capsule in the accent colour for Done.
// One event filter on the application, so every place that marks a header button gets
// the same look; the button keeps its text and size (wx measures it), only the
// painting changes.
#include <QApplication>
#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QIcon>
#include <QLineEdit>
#include <QPalette>
#include <QAbstractItemView>

#include <wx/intl.h>
#include <wx/toplevel.h>
#include <wx/window.h>

#include "color_scheme.h"

wxString ocpnios_DoneText();  // ios_tr.cpp

QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm
bool ocpnios_HasGlass(QWidget* w);                               // glass_layer.mm
bool ocpnios_NativeHeaderButton(QPushButton* b, int kind, bool bold);  // glass_layer.mm

namespace {

// Header buttons only: near the top of their window and not in a list (the Undo
// button in a struck-through row, the buttons of a notification row and Help at
// the bottom of a sheet are marked ocpnios_nav too).
bool IsHeaderButton(QPushButton* b) {
  if (!b->property("ocpnios_nav").toBool() || b->property("ocpnios_noglass").toBool())
    return false;
  // In a list (item view); a sheet that scrolls as a whole (connection editor) has its
  // header bar in a scroll area too.
  for (QWidget* p = b->parentWidget(); p; p = p->parentWidget())
    if (auto* sa = qobject_cast<QAbstractItemView*>(p->parentWidget()))
      if (sa->viewport() == p) return false;
  if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(b))
    if (w->GetId() == wxID_HELP) return false;
  return b->mapTo(b->window(), QPoint(0, 0)).y() < 140;
}

bool IsBack(const QString& t) {
  return t.startsWith(QChar(0x2039)) || t.startsWith(QLatin1Char('<'));
}

// Done (the prominent button): the dialog's default button, wxID_OK, or the text
// Done/OK (the headers relabel OK as Done; Settings uses its own ID).
bool IsDone(QPushButton* b) {
  if (b->property("ocpnios_prominent").toBool()) return true;
  if (b->isDefault()) return true;
  if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(b)) {
    if (w->GetId() == wxID_OK) return true;
    if (auto* tlw = dynamic_cast<wxTopLevelWindow*>(wxGetTopLevelParent(w)))
      if (tlw->GetDefaultItem() == w) return true;
  }
  const QString t = b->text().trimmed();
  if (t == QString::fromUtf8(ocpnios_DoneText().utf8_str().data())) return true;
  for (const char* d : {"Done", "OK", "Ok"})
    if (t == QString::fromUtf8(wxGetTranslation(d).utf8_str().data()) || t == d) return true;
  return false;
}

struct Colours {
  QColor fill, pressed, edge, text, disabled;
};

Colours Glass(bool prominent) {
  const int look = ocpnios_UiLook();
  const bool night = look >= kUiDusk;
  const bool dark = look != kUiLight;
  Colours c;
  // Done is glass like the other header buttons, in the label colour, not filled blue
  // (Xander, 28 Nov 2026, as "Wijzig" in iOS Settings); it keeps a heavier weight.
  (void)prominent;
  c.fill = QColor(!dark ? "#ffffff" : night ? "#1c1c1e" : "#2c2c2e");
  c.pressed = QColor(!dark ? "#e5e5ea" : night ? "#2a1c1c" : "#3a3a3c");
  c.edge = !dark ? QColor(0, 0, 0, 20) : QColor(255, 255, 255, 24);
  c.text = QColor(ocpnios_ButtonText());
  c.disabled = QColor(dark ? "#636366" : "#a0a0a5");
  return c;
}

void PaintGlass(QPushButton* b) {
  QPainter p(b);
  p.setRenderHint(QPainter::Antialiasing);
  const QString text = b->text();
  // A button with only a symbol ("..." for more, an action from the window) is a
  // circle like the back button.
  const bool iconOnly = text.isEmpty() && !b->icon().isNull();
  const bool back = IsBack(text) || iconOnly;
  const bool prominent = !back && IsDone(b);
  const Colours c = Glass(prominent);
  const int h = std::min(44, b->height());
  const int y = (b->height() - h) / 2;
  // The back button is a circle at the left; the rest of its width is room to tap.
  const qreal cx = iconOnly ? (b->width() - h) / 2.0 : 0;
  const QRectF r = back ? QRectF(cx + 0.5, y + 0.5, h - 1, h - 1)
                        : QRectF(0.5, y + 0.5, b->width() - 1, h - 1);
  QPainterPath path;
  path.addRoundedRect(r, r.height() / 2, r.height() / 2);
  // Real glass (UIGlassEffect, glass_layer.mm) behind the button: only the pressed state
  // is painted here. (Not used for header buttons yet: a native button view in a sheet
  // drew a square background over the glass; the sheet buttons keep the painted glass.)
  if (ocpnios_HasGlass(b)) {
    if (b->isDown()) p.fillPath(path, QColor(128, 128, 128, 60));
  } else {
    p.fillPath(path, b->isDown() ? c.pressed : c.fill);
    if (c.edge.alpha() > 0) {
      p.setPen(QPen(c.edge, 1));
      p.drawPath(path);
    }
  }
  const QColor fg = b->isEnabled() ? c.text : c.disabled;
  if (back) {
    QImage img = iconOnly ? b->icon().pixmap(b->iconSize(), b->devicePixelRatioF()).toImage()
                          : ocpnios_SymbolImage("chevron.left", 19);
    if (!img.isNull()) {
      // Tint: the symbol's alpha in the text colour.
      QImage tinted(img.size(), QImage::Format_ARGB32_Premultiplied);
      tinted.setDevicePixelRatio(img.devicePixelRatio());
      tinted.fill(Qt::transparent);
      QPainter tp(&tinted);
      tp.drawImage(0, 0, img);
      tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
      tp.fillRect(tinted.rect(), fg);
      tp.end();
      const QSizeF s = QSizeF(tinted.size()) / tinted.devicePixelRatio();
      p.drawImage(QRectF(r.center().x() - s.width() / 2, r.center().y() - s.height() / 2,
                         s.width(), s.height()),
                  tinted);
    }
    return;
  }
  QFont f = b->font();
  f.setWeight(prominent ? QFont::DemiBold : QFont::Medium);
  p.setFont(f);
  p.setPen(fg);
  p.drawText(r, Qt::AlignCenter, text);
}

// iOS 26 swipe actions: a round button with a symbol (trash, pencil) on the row,
// instead of a full-height coloured block with a word.
void PaintSwipeAction(QPushButton* b) {
  QPainter p(b);
  p.setRenderHint(QPainter::Antialiasing);
  const bool dark = ocpnios_UiLook() != kUiLight;
  p.fillRect(b->rect(), QColor(dark ? "#1c1c1e" : "#ffffff"));  // over the row's text
  // Centred in the part that shows: a row can reach past the edge of its card (chart
  // folders), and the circle was cut off there.
  QRect vis = b->visibleRegion().boundingRect();
  if (vis.isEmpty()) vis = b->rect();
  const int d = std::min(38, b->height() - 8);
  const QRectF c(vis.x() + std::max(0, vis.width() - d) / 2.0, (b->height() - d) / 2.0, d, d);
  QColor fill(b->property("ocpnios_swipecolour").toString());
  if (ocpnios_UiNight()) fill = fill.darker(160);
  if (b->isDown()) fill = fill.darker(130);
  p.setPen(Qt::NoPen);
  p.setBrush(fill);
  p.drawEllipse(c);
  const QByteArray sym = b->property("ocpnios_swipesym").toByteArray();
  QImage img = ocpnios_SymbolImage(sym.constData(), 17);
  if (img.isNull()) return;
  QImage tinted(img.size(), QImage::Format_ARGB32_Premultiplied);
  tinted.setDevicePixelRatio(img.devicePixelRatio());
  tinted.fill(Qt::transparent);
  QPainter tp(&tinted);
  tp.drawImage(0, 0, img);
  tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
  tp.fillRect(tinted.rect(), QColor(ocpnios_UiNight() ? "#f0d0d0" : "#ffffff"));
  tp.end();
  const QSizeF s = QSizeF(tinted.size()) / tinted.devicePixelRatio();
  p.drawImage(QRectF(c.center().x() - s.width() / 2, c.center().y() - s.height() / 2,
                     s.width(), s.height()),
              tinted);
}

class GlassFilter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Paint) return false;
    auto* b = qobject_cast<QPushButton*>(obj);
    if (!b) return false;
    if (b->property("ocpnios_swipesym").isValid()) {
      PaintSwipeAction(b);
      return true;
    }
    if (!IsHeaderButton(b)) return false;
    // iOS 26: a native glass button over this one (glass_layer.mm); it paints nothing.
    if (b->isVisible() && b->height() > 20) {
      const bool iconOnly = b->text().isEmpty() && !b->icon().isNull();
      const int kind = iconOnly ? 2 : IsBack(b->text()) ? 1 : 0;
      if (ocpnios_NativeHeaderButton(b, kind, kind == 0 && IsDone(b))) return true;
    }
    PaintGlass(b);
    return true;
  }
};

}  // namespace

void ocpnios_InstallGlassNav() {
  static bool done = false;
  if (done || !qApp) return;
  done = true;
  qApp->installEventFilter(new GlassFilter(qApp));
}

// Marks a swipe action button (the lists in Settings, Route Manager, Connections): a
// round button with an SF Symbol; the word stays as its accessible name. Its size hint
// is the circle with some room around it.
void ocpnios_SwipeActionLook(QPushButton* b, const char* symbol, const char* colour) {
  if (!b) return;
  if (!b->text().isEmpty()) b->setAccessibleName(b->text());
  b->setText(QString());
  b->setProperty("ocpnios_swipesym", QByteArray(symbol));
  b->setProperty("ocpnios_swipecolour", QString(colour));
  b->setStyleSheet("QPushButton { background: transparent; border: none; padding: 0px 10px;"
                   " margin: 0px; min-width: 36px; min-height: 0px; }");
}

namespace {

// A layer over a list that paints the sheet's colour outside a rounded rectangle:
// lists (QTreeView, wxGrid) paint their rows square up to the corners, and a style
// sheet radius does not clip the rows.
class CornerLayer : public QWidget {
 public:
  CornerLayer(QWidget* target, int radius) : QWidget(target), m_radius(radius) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    target->installEventFilter(this);
    setGeometry(target->rect());
    raise();
  }

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (obj == parent() && (ev->type() == QEvent::Resize || ev->type() == QEvent::Show ||
                            ev->type() == QEvent::ChildAdded)) {
      setGeometry(static_cast<QWidget*>(obj)->rect());
      raise();
    }
    return false;
  }
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath outside;
    outside.addRect(QRectF(rect()));
    QPainterPath card;
    card.addRoundedRect(QRectF(rect()), m_radius, m_radius);
    const bool dark = ocpnios_UiLook() != kUiLight;
    p.fillPath(outside.subtracted(card), dark ? QColor(0, 0, 0) : QColor(0xf2, 0xf2, 0xf7));
  }

 private:
  int m_radius;
};

}  // namespace

void ocpnios_RoundCorners(QWidget* w, int radius) {
  if (!w || w->property("ocpnios_corners").toBool()) return;
  w->setProperty("ocpnios_corners", true);
  new CornerLayer(w, radius);
}

namespace {

// Keeps a colour that the iOS layer gave a label (grey footnotes, a value beside a
// slider) or the placeholder of a field ("Search"): OpenCPN's DimeControl sets every
// static text to the scheme's text colour whenever a dialog is shown again, and
// Settings' notes turned black the second time it opened.
class KeepColour : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::PaletteChange && ev->type() != QEvent::Show &&
        ev->type() != QEvent::StyleChange)
      return false;
    auto* w = qobject_cast<QWidget*>(obj);
    const QVariant v = w ? w->property("ocpnios_keepcolour") : QVariant();
    if (!v.isValid()) return false;
    const QColor c = v.value<QColor>();
    const QPalette::ColorRole role =
        qobject_cast<QLineEdit*>(w) ? QPalette::PlaceholderText : QPalette::WindowText;
    if (w->palette().color(role) == c) return false;
    QPalette p = w->palette();
    p.setColor(role, c);
    if (role == QPalette::WindowText) p.setColor(QPalette::Text, c);
    w->setPalette(p);
    return false;
  }
};

}  // namespace

void ocpnios_KeepColour(QWidget* w, const QColor& c) {
  if (!w) return;
  static KeepColour* filter = nullptr;
  if (!filter && qApp) filter = new KeepColour(qApp);
  w->setProperty("ocpnios_keepcolour", c);
  if (!w->property("ocpnios_keepfilter").toBool()) {
    w->setProperty("ocpnios_keepfilter", true);
    w->installEventFilter(filter);
  }
  QEvent ev(QEvent::PaletteChange);
  filter->eventFilter(w, &ev);
}
