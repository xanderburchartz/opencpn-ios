// Real Liquid Glass (UIGlassEffect, iOS 26) behind the controls on the chart.
//
// The design review of 28 Nov 2026 found no glass in the app: the toolbar, the buttons on
// the chart and the boxes were opaque painted blocks (HIG Materials: controls above
// content use the glass material, which refracts the content below). The controls are Qt
// widgets painted into the main window's own layer, above which every UIKit subview would
// lie. Here such a control becomes a native child window (its own UIView, transparent),
// and a UIVisualEffectView with UIGlassEffect goes right below it: the chart in the main
// window's layer shows through the glass, the control's symbols lie on it. The glass
// follows the control (moves, resizes, hides). Before iOS 26 a system material blur.
//
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QPointer>
#include <QVariant>
#include <QWidget>

#include "color_scheme.h"

#include <vector>

int ocpnios_BarStyle();  // toolbar_ios.cpp
bool ocpnios_IsMainWindowWidget(QWidget* w);  // window_fit.cpp

namespace {

int BarStyleNow() { return ocpnios_BarStyle(); }

// A control on the chart (a child of the main window), not a button in a sheet.
bool OverChart(QWidget* w) { return w && ocpnios_IsMainWindowWidget(w->window()); }

int BarStyleNow();

UIVisualEffect* GlassEffect(bool overChart) {
  if (@available(iOS 26.0, *)) {
    UIGlassEffect* g = [UIGlassEffect effectWithStyle:UIGlassEffectStyleRegular];
    // Dusk and night: a dark red tint, so the glass is no bright patch over the dark
    // chart. On the chart by day with the dark bars (the default, Settings > Display): a
    // dark tint, as the white symbols need; with the light bars the plain glass, which
    // follows the content below by itself. Dark mode on the chart: the same dark tint. The
    // chart keeps its day colours there, and the plain glass over them turned light blue
    // with the white figures on it (visual review build 13 r2, B10).
    // At 55 % the yellow land of the dusk and night chart showed through as olive, with
    // the red figures on it hard to read (review 13.1, R3): as dense as the dark tint.
    if (ocpnios_UiNight())
      g.tintColor = [UIColor colorWithRed:0.06 green:0.01 blue:0.01 alpha:0.72];
    else if (overChart && (ocpnios_UiLook() == kUiDark ||
                           (ocpnios_UiLook() == kUiLight && BarStyleNow() == 0)))
      g.tintColor = [UIColor colorWithWhite:0.08 alpha:0.62];
    return g;
  }
  return [UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemMaterial];
}

class GlassFollow : public QObject {
 public:
  GlassFollow(QWidget* w, UIVisualEffectView* glass, int radius, QRect part = QRect())
      : QObject(w), m_w(w), m_glass(glass), m_radius(radius), m_part(part) {
    [m_glass retain];
    w->installEventFilter(this);
    Sync();
  }
  ~GlassFollow() override {
    [m_glass removeFromSuperview];
    [m_glass release];
  }
  void Restyle() {
    m_glass.effect = GlassEffect(OverChart(m_w));
    Sync();
  }
  bool eventFilter(QObject*, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::Move:
      case QEvent::Resize:
      case QEvent::Show:
      case QEvent::Hide:
      case QEvent::ZOrderChange:
        Sync();
        break;
      default:
        break;
    }
    return false;
  }
  void Sync() {
    if (!m_w) return;
    UIView* v = reinterpret_cast<UIView*>(m_w->winId());
    if (!v) return;
    if (m_glass.superview != v.superview || ![v.superview.subviews containsObject:m_glass]) {
      [m_glass removeFromSuperview];
      [v.superview insertSubview:m_glass belowSubview:v];
    }
    CGRect f = v.frame;
    // Only part of the widget (a header button: its circle or capsule, not its tap room).
    if (m_part.isValid() && m_part.width() <= m_w->width())
      f = CGRectMake(f.origin.x + m_part.x(), f.origin.y + m_part.y(), m_part.width(),
                     m_part.height());
    else if (m_part.isValid())
      f = CGRectMake(f.origin.x, f.origin.y + m_part.y(), f.size.width, m_part.height());
    m_glass.frame = f;
    m_glass.layer.cornerRadius = m_radius;
    m_glass.layer.cornerCurve = kCACornerCurveContinuous;
    m_glass.clipsToBounds = YES;
    // At dusk and night a sheet's content is drawn through the red filter
    // (night_filter.cpp), which a native view below it escapes: no glass there, the
    // button paints its own (glass_nav.cpp).
    m_glass.hidden = !m_w->isVisible() || (ocpnios_UiNight() && !OverChart(m_w));
  }

 private:
  QPointer<QWidget> m_w;
  UIVisualEffectView* m_glass;
  int m_radius;
  QRect m_part;
};

std::vector<QPointer<QWidget>>& Registry() {
  static std::vector<QPointer<QWidget>> r;
  return r;
}

}  // namespace

// Glass behind `w` (a child of a window) with corner radius `radius`, over all of `w` or
// over `part` of it (in its coordinates). The widget must paint no background of its own
// (only its symbols). Safe to call again.
void ocpnios_GlassBehindRect(QWidget* w, const QRect& part, int radius) {
  if (!w || w->property("ocpnios_glass").toBool()) return;
  w->setProperty("ocpnios_glass", true);
  // Only this widget native, not its siblings (the chart).
  QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
  w->setAttribute(Qt::WA_NativeWindow);
  w->setAttribute(Qt::WA_TranslucentBackground);
  UIView* v = reinterpret_cast<UIView*>(w->winId());
  if (!v) return;
  v.opaque = NO;
  v.backgroundColor = UIColor.clearColor;
  v.layer.opaque = NO;
  UIVisualEffectView* glass =
      [[[UIVisualEffectView alloc] initWithEffect:GlassEffect(OverChart(w))] autorelease];
  glass.userInteractionEnabled = NO;
  new GlassFollow(w, glass, radius, part);
  Registry().push_back(w);
}

void ocpnios_GlassBehind(QWidget* w, int radius) { ocpnios_GlassBehindRect(w, QRect(), radius); }

// The look changed (dusk, night): the glass tint again.
void ocpnios_GlassRestyle(QWidget* w) {
  if (!w) return;
  for (QObject* o : w->children())
    if (auto* f = dynamic_cast<GlassFollow*>(o)) f->Restyle();
}

// The look or the bar style changed: every glass (color_scheme.mm, toolbar_ios.cpp).
void ocpnios_GlassRestyleAll() {
  for (const QPointer<QWidget>& w : Registry())
    if (w) ocpnios_GlassRestyle(w);
}

// Whether `w` has glass behind it now (its paintEvent leaves the background out).
bool ocpnios_HasGlass(QWidget* w) {
  return w && w->property("ocpnios_glass").toBool() && (!ocpnios_UiNight() || OverChart(w));
}

// ---- Header buttons of sheets as native iOS 26 glass buttons ---------------------------
//
// A sheet's header buttons (Back, Done, Cancel, "...") are Qt buttons painted to look like
// glass (glass_nav.cpp). Real glass under them did not work: a native Qt child view gets
// its ancestors' background painted into it, the header colour covered the glass. Here a
// UIButton with the iOS 26 glass configuration lies over the Qt button in the sheet's own
// view, with the same text or symbol; a tap clicks the Qt button, so wx handles it as
// before. The Qt button paints nothing while it has such a twin (design review 28 Nov).

#include <QAbstractButton>
#include <QIcon>
#include <QImage>
#include <QPushButton>

namespace {

// Whether a modal window other than `w`'s own (or one it opened) is open: Qt then gives
// `w` no input, but the UIButton below lies outside Qt and would still click (Done of the
// Polar window under its View popover closed the window and left the popover, B-15).
// Every visible window, not QApplication::activeModalWidget(): that was null with the
// popover open (measured).
bool BlockedByModal(QWidget* w) {
  QWidget* own = w ? w->window() : nullptr;
  if (!own) return false;
  for (QWidget* m : QApplication::topLevelWidgets()) {
    if (m == own || !m->isVisible() || m->windowModality() == Qt::NonModal) continue;
    bool inside = false;  // a window the modal one opened (its menu, a sheet on top)
    for (QWidget* p = own->parentWidget(); p && !inside; p = p->parentWidget())
      inside = p->window() == m;
    if (inside) continue;
    if (m->windowModality() == Qt::ApplicationModal) return true;
    for (QWidget* p = m->parentWidget(); p; p = p->parentWidget())  // window modal: its parents
      if (p->window() == own) return true;
  }
  return false;
}

UIColor* NightRedUI() { return [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1]; }

UIImage* ToUIImage(const QImage& in) {
  if (in.isNull()) return nil;
  QImage img = in.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
  CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
  CGContextRef ctx = CGBitmapContextCreate(img.bits(), img.width(), img.height(), 8,
                                           img.bytesPerLine(), cs,
                                           kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
  CGImageRef cg = CGBitmapContextCreateImage(ctx);
  UIImage* ui = [UIImage imageWithCGImage:cg scale:img.devicePixelRatio()
                              orientation:UIImageOrientationUp];
  CGImageRelease(cg);
  CGContextRelease(ctx);
  CGColorSpaceRelease(cs);
  return [ui imageWithRenderingMode:UIImageRenderingModeAlwaysTemplate];
}

class NativeTwin : public QObject {
 public:
  NativeTwin(QPushButton* b, int kind) : QObject(b), m_b(b), m_kind(kind) {
    if (@available(iOS 26.0, *)) {
      m_ui = [[UIButton buttonWithType:UIButtonTypeSystem] retain];
      QPointer<QPushButton> guard(b);
      [m_ui addAction:[UIAction actionWithHandler:^(UIAction*) {
              if (guard && guard->isEnabled() && !BlockedByModal(guard)) guard->click();
            }]
          forControlEvents:UIControlEventPrimaryActionTriggered];
    }
    b->installEventFilter(this);
    if (QWidget* w = b->window()) w->installEventFilter(this);
    Update();
  }
  ~NativeTwin() override {
    [m_ui removeFromSuperview];
    [m_ui release];
  }
  bool eventFilter(QObject* obj, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::Move:
      case QEvent::Resize:
      case QEvent::Show:
      case QEvent::Hide:
      case QEvent::EnabledChange:
      case QEvent::Paint:
      case QEvent::ParentChange:
        if (obj == m_b || ev->type() != QEvent::Paint) Update();
        break;
      default:
        break;
    }
    return false;
  }
  void Update() {
    if (!m_ui || !m_b) return;
    QWidget* win = m_b->window();
    UIView* host = win ? reinterpret_cast<UIView*>(win->winId()) : nil;
    if (!host) return;
    if (m_ui.superview != host) {
      [m_ui removeFromSuperview];
      [host addSubview:m_ui];
    }
    const QPoint p = m_b->mapTo(win, QPoint(0, 0));
    const int h = std::min(44, m_b->height());
    const int y = p.y() + (m_b->height() - h) / 2;
    const bool round = m_kind != 0;  // back, symbol: a circle
    const CGRect f = round ? CGRectMake(p.x() + (m_kind == 2 ? (m_b->width() - h) / 2 : 0), y, h, h)
                           : CGRectMake(p.x(), y, m_b->width(), h);
    if (!CGRectEqualToRect(m_ui.frame, f)) m_ui.frame = f;
    m_ui.hidden = !m_b->isVisible() || !win->isVisible();
    m_ui.enabled = m_b->isEnabled();
    const QString text = m_b->text();
    const int look = ocpnios_UiLook();
    if (text == m_text && look == m_look && m_ui.configuration != nil) return;
    m_text = text;
    m_look = look;
    if (@available(iOS 26.0, *)) {
      UIButtonConfiguration* c = [UIButtonConfiguration glassButtonConfiguration];
      const bool night = ocpnios_UiNight();
      c.baseForegroundColor = night ? NightRedUI() : UIColor.labelColor;
      if (m_kind == 1) {
        c.image = [UIImage systemImageNamed:@"chevron.left"
                          withConfiguration:[UIImageSymbolConfiguration
                                                configurationWithPointSize:17
                                                                    weight:UIImageSymbolWeightSemibold]];
      } else if (m_kind == 2) {
        c.image = ToUIImage(m_b->icon().pixmap(m_b->iconSize(), m_b->devicePixelRatioF()).toImage());
      } else {
        NSString* t = text.toNSString();
        // 17 pt fixed, as the bar buttons of an iOS navigation bar: they do not grow with
        // large text (Done wrapped over two lines at an accessibility size, and the Qt
        // button under it is measured at 18 px, window_fit.cpp).
        UIFont* font = [UIFont systemFontOfSize:17
                                         weight:m_b->property("ocpnios_twinbold").toBool()
                                                    ? UIFontWeightSemibold
                                                    : UIFontWeightRegular];
        c.attributedTitle = [[[NSAttributedString alloc]
            initWithString:t
                attributes:@{NSFontAttributeName : font}] autorelease];
      }
      c.cornerStyle = UIButtonConfigurationCornerStyleCapsule;
      // One line, as a navigation bar's buttons: the configuration still scaled the title
      // with Dynamic Type and "Gereed" broke into "Gere / ed" (visual review build 13, B3).
      c.titleLineBreakMode = NSLineBreakByClipping;
      c.titleTextAttributesTransformer = ^NSDictionary*(NSDictionary* in) {
        NSMutableDictionary* out = [[in mutableCopy] autorelease];
        UIFont* f = in[NSFontAttributeName];
        out[NSFontAttributeName] = [UIFont systemFontOfSize:17
                                                     weight:f.fontDescriptor.symbolicTraits &
                                                                    UIFontDescriptorTraitBold
                                                                ? UIFontWeightSemibold
                                                                : UIFontWeightRegular];
        return out;
      };
      if (@available(iOS 17.0, *))
        m_ui.traitOverrides.preferredContentSizeCategory = UIContentSizeCategoryLarge;
      m_ui.configuration = c;
      // Disabled: the label colour dimmed, red at dusk and night (the system grey is not
      // night-safe).
      m_ui.configurationUpdateHandler = ^(UIButton* btn) {
        UIButtonConfiguration* cc = btn.configuration;
        UIColor* base = ocpnios_UiNight() ? NightRedUI() : UIColor.labelColor;
        UIColor* fg = btn.enabled ? base : [base colorWithAlphaComponent:0.35];
        cc.baseForegroundColor = fg;
        // The symbol in that colour itself: a glass button drew it white otherwise.
        if (cc.image)
          cc.image = [[cc.image imageWithRenderingMode:UIImageRenderingModeAlwaysTemplate]
              imageWithTintColor:fg
                   renderingMode:UIImageRenderingModeAlwaysOriginal];
        btn.configuration = cc;
        btn.tintColor = fg;
      };
      [m_ui setNeedsUpdateConfiguration];
      // Dark glass in dark mode, dusk and night (the app sets its own look, not the
      // system's, on its windows).
      m_ui.overrideUserInterfaceStyle =
          look == kUiLight ? UIUserInterfaceStyleLight : UIUserInterfaceStyleDark;
      m_ui.accessibilityLabel = (m_kind == 0 ? text : m_b->accessibleName()).toNSString();
    }
  }

 private:
  QPointer<QPushButton> m_b;
  UIButton* m_ui = nil;
  int m_kind;  // 0 text, 1 back (chevron), 2 symbol
  QString m_text;
  int m_look = -1;
};

}  // namespace

// Gives a header button its native twin (glass_nav.cpp). kind: 0 text, 1 back, 2 symbol;
// bold: the Done button. False before iOS 26 (the painted glass stays).
bool ocpnios_NativeHeaderButton(QPushButton* b, int kind, bool bold) {
  if (@available(iOS 26.0, *)) {
    if (!b || b->property("ocpnios_twin").toBool()) return b && b->property("ocpnios_twin").toBool();
    b->setProperty("ocpnios_twin", true);
    b->setProperty("ocpnios_twinbold", bold);
    new NativeTwin(b, kind);
    return true;
  }
  return false;
}

// The look changed: every twin repaints its text colour and glass.
void ocpnios_NativeHeaderButtonsRestyle() {
  for (QWidget* top : QApplication::topLevelWidgets())
    for (QPushButton* b : top->findChildren<QPushButton*>())
      for (QObject* o : b->children())
        if (auto* t = dynamic_cast<NativeTwin*>(o)) t->Update();
}
