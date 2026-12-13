// Context menus as iOS menus (HIG review, round 3, point 4).
//
// OpenCPN opens its menus with wxWindow::PopupMenu, on iOS a QMenu run with exec(): the
// chart's context menu after a long press, a right click or a two-finger click on the
// trackpad (gui/src/canvas_menu.cpp), and menus of plugins and lists. They looked like a
// desktop menu: square, small system font, "..." after items, a fixed place on the right
// (Xander, 26 nov 2026: "ziet er ook nog heel erg desktop uit, ipv een iOS lettertype en
// ronde hoeken").
//
// Here: when such a QMenu is shown it stays open but out of sight (so exec() keeps waiting
// and OpenCPN does not delete the menu yet), and the same items appear as a UIMenu at the
// place where the menu was asked for, at the finger or the pointer. A choice triggers the
// item's QAction and closes the QMenu; wxQt then sends the menu event after exec() returns
// (patch in wxWidgets src/qt/window.cpp), so every action runs the normal OpenCPN way.
// Lines get an SF Symbol, delete actions are red and last, "..." goes, and the lines the
// compass box already covers are left out (context_menu_items.cpp).
// Off with env OCPNIOS_DESKTOP_MENUS (to compare).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QIcon>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethod>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <cstdlib>
#include <memory>

#include "color_scheme.h"  // ocpnios_UiNight

bool ocpnios_ContextMenuStartsRoute(const QString& text);  // context_menu_items.cpp
bool ocpnios_ContextMenuItem(const QString& text, QString* shown, QString* symbol,
                             bool* destructive);       // context_menu_items.cpp
QString ocpnios_ContextMenuText(const QString& text);  // context_menu_items.cpp
void ocpnios_SecondaryClick(const QPointF& global);    // pinch_zoom.cpp
bool ocpnios_AppIsOnMac();                             // app_window.mm
void ocpnios_ToolbarMenuHold(bool on);                 // toolbar_ios.cpp
void ocpnios_LongPressMenuOpened();                    // pinch_zoom.cpp
bool ocpnios_TakeMenuPressAt(QPoint* at);              // pinch_zoom.cpp
bool ocpnios_InstrumentMenuShortcut(QMenu* menu);     // dashboard_prefs_ios.cpp

// Secondary click: right mouse button on a Mac or a mouse on the iPad, two-finger click
// on a trackpad. iOS delivers it as a touch only with the button mask asked for; Qt does
// not, so OpenCPN never saw it (Xander 26 nov 2026: "de rechter muisknop of lange
// vingerdruk"). It sends the same right down as a long press (pinch_zoom.cpp).
@interface OcpnSecondaryClick : NSObject <UIGestureRecognizerDelegate>
- (void)clicked:(UITapGestureRecognizer*)g;
@end

@implementation OcpnSecondaryClick
// Only a real secondary click of a mouse or trackpad. In the simulator a finger tap also
// reached the recognizer, and with cancelsTouchesInView it swallowed taps on the toolbar
// (every tap became a long press, 26 nov 2026).
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g shouldReceiveEvent:(UIEvent*)event {
  return (event.buttonMask & UIEventButtonMaskSecondary) != 0;
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g shouldReceiveTouch:(UITouch*)touch {
  return touch.type == UITouchTypeIndirectPointer;
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g
    shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer*)other {
  return YES;
}
- (void)clicked:(UITapGestureRecognizer*)g {
  if (g.state != UIGestureRecognizerStateEnded) return;
  CGPoint p = [g locationInView:nil];  // window points = Qt global points
  const QPointF at(p.x, p.y);
  QTimer::singleShot(0, qApp, [at]() { ocpnios_SecondaryClick(at); });
}
@end

@interface OcpnMacRightClick : NSObject <UIContextMenuInteractionDelegate>
@end

@implementation OcpnMacRightClick
- (UIContextMenuConfiguration*)contextMenuInteraction:(UIContextMenuInteraction*)interaction
                       configurationForMenuAtLocation:(CGPoint)location {
  CGPoint p = [interaction.view convertPoint:location toView:nil];
  const QPointF at(p.x, p.y);
  QTimer::singleShot(0, qApp, [at]() { ocpnios_SecondaryClick(at); });
  return nil;  // OpenCPN's own menu comes through PopupMenu (above)
}
@end

// A button that tells when its menu goes away, also without a choice.
@interface OcpnMenuButton : UIButton
@property(nonatomic, copy) void (^onEnd)(void);
@end

@implementation OcpnMenuButton
- (void)contextMenuInteraction:(UIContextMenuInteraction*)interaction
       willEndForConfiguration:(UIContextMenuConfiguration*)configuration
                      animator:(id<UIContextMenuInteractionAnimating>)animator {
  [super contextMenuInteraction:interaction
        willEndForConfiguration:configuration
                       animator:animator];
  // No ARC: keep the block alive past clearing the property (it is copied into the
  // completion below).
  void (^done)(void) = [[self.onEnd retain] autorelease];
  self.onEnd = nil;
  if (!done) return;
  if (animator)
    [animator addCompletion:^{ done(); }];
  else
    done();
}
@end

void ocpnios_NoteTap();  // window_fit.cpp: the times in the log start at this choice

namespace {

struct Session {
  QPointer<QMenu> menu;
  bool chosen = false;
  QPoint at;  // where the menu was asked for, Qt global points
};

// "Route from here": OpenCPN's New Route waits for the first tap on the chart; give it
// that tap at the spot where the menu was opened.
void TapAt(const QPoint& global) {
  QWidget* w = QApplication::widgetAt(global);
  if (!w) return;
  const QPointF local = w->mapFromGlobal(QPointF(global));
  QMouseEvent press(QEvent::MouseButtonPress, local, QPointF(global), Qt::LeftButton,
                    Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(w, &press);
  QMouseEvent release(QEvent::MouseButtonRelease, local, QPointF(global), Qt::LeftButton,
                      Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(w, &release);
}

// The QMenu that waits in exec() for the iOS menu. If iOS takes the menu away without
// telling (the app was put in the background, another window came up), it would wait
// for ever and no new menu could open. Then the next press on the app closes it: while
// the iOS menu is up, UIKit keeps presses away from Qt.
QPointer<QMenu> s_waiting;
// The button whose iOS menu is open (no ARC: cleared when the menu ends), for the test hook.
OcpnMenuButton* s_openButton = nil;

UIView* HostView() {
  UIWindow* key = nil;
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)sc).windows)
      if (w.isKeyWindow) key = w;
    if (!key && ((UIWindowScene*)sc).windows.count) key = ((UIWindowScene*)sc).windows.firstObject;
  }
  // The topmost controller whose view is in a window: one still being presented (an
  // alert for the question a long press's left up asked) has none yet, and UIKit stops
  // the app when a menu is shown from there (opencpn-ios issue 7).
  UIViewController* vc = key.rootViewController;
  // viewIfLoaded: asking for the view would load it.
  UIView* host = vc.viewIfLoaded.window ? vc.viewIfLoaded : key;
  for (vc = vc.presentedViewController; vc; vc = vc.presentedViewController)
    if (vc.viewIfLoaded.window) host = vc.viewIfLoaded;
  return host;
}

// A menu never brings the keyboard. A text field that had the focus (Route Manager's
// search field) kept it under the menu and iOS showed the keyboard over the menu's lower
// half; when the window became active again Qt gave the field its focus back (review
// build 13, I9/P4). The field loses the focus; a tap on it brings the keyboard again.
QPointer<QWidget> DropTextFocus() {
  QWidget* f = QApplication::focusWidget();
  if (!f || !f->testAttribute(Qt::WA_InputMethodEnabled)) return nullptr;
  QPointer<QWidget> was(f);
  f->clearFocus();
  if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
  return was;
}

// The keyboard away when no field that takes text has the focus.
void NoStrayKeyboard() {
  const QWidget* f = QApplication::focusWidget();
  if (f && f->testAttribute(Qt::WA_InputMethodEnabled)) return;
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes)
    if ([sc isKindOfClass:[UIWindowScene class]])
      for (UIWindow* w in ((UIWindowScene*)sc).windows) [w endEditing:YES];
  if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
}

UIImage* SymbolImage(const QString& name) {
  if (name.isEmpty()) return nil;
  return [UIImage systemImageNamed:name.toNSString()];
}

// An item's own picture (mark icons in a choice list), at the size of a menu image.
UIImage* IconImage(const QIcon& icon) {
  const CGFloat scale = UIScreen.mainScreen.scale;
  QImage img = icon.pixmap(QSize(24, 24), scale).toImage();
  if (img.isNull()) return nil;
  // Dusk and night: in red like the lines; the red filter (night_filter.cpp) does not reach
  // an iOS menu.
  if (ocpnios_UiNight()) {
    img = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); y++) {
      QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
      for (int x = 0; x < img.width(); x++) {
        const int g = qGray(line[x]);
        line[x] = qRgba(g * 85 / 100, g * 35 / 100, g * 35 / 100, qAlpha(line[x]));
      }
    }
  }
  CGImageRef cg = img.toCGImage();
  if (!cg) return nil;
  UIImage* ui = [UIImage imageWithCGImage:cg scale:scale orientation:UIImageOrientationUp];
  CGImageRelease(cg);
  return [ui imageWithRenderingMode:UIImageRenderingModeAlwaysOriginal];
}

// One QMenu as UIMenu children: sections between separators, red lines in a last section.
NSArray<UIMenuElement*>* Elements(QMenu* m, std::shared_ptr<Session> s) {
  emit m->aboutToShow();  // wx brings the state of the items up to date here
  const bool plain = m->property("ocpnios_plain").toBool();
  NSMutableArray<UIMenuElement*>* out = [NSMutableArray array];
  NSMutableArray<UIMenuElement*>* section = [NSMutableArray array];
  NSMutableArray<UIMenuElement*>* red = [NSMutableArray array];
  auto flush = [&]() {
    if (section.count == 0) return;
    [out addObject:[UIMenu menuWithTitle:@""
                                   image:nil
                              identifier:nil
                                 options:UIMenuOptionsDisplayInline
                                children:[section copy]]];
    [section removeAllObjects];
  };
  for (QAction* a : m->actions()) {
    if (!a->isVisible()) continue;
    if (a->isSeparator()) {
      flush();
      continue;
    }
    QString shown, symbol;
    bool destructive = false;
    // A choice list (touch_ui.cpp, ComboMenu): its own texts, nothing left out.
    if (plain) {
      shown = a->text();
    } else if (!ocpnios_ContextMenuItem(a->text(), &shown, &symbol, &destructive)) {
      continue;
    }
    // A menu of the iOS layer names its symbols itself (wr_sheet_ios.cpp).
    if (const QString own = a->property("ocpnios_symbol").toString(); !own.isEmpty()) {
      symbol = own;
      destructive = own == "trash";
    }
    if (QMenu* sub = a->menu()) {
      NSArray<UIMenuElement*>* kids = Elements(sub, s);
      if (kids.count == 0) continue;
      [section addObject:[UIMenu menuWithTitle:shown.toNSString()
                                         image:SymbolImage(symbol)
                                    identifier:nil
                                       options:0
                                      children:kids]];
      continue;
    }
    QPointer<QAction> pa(a);
    std::shared_ptr<Session> ss = s;
    const bool startsRoute = ocpnios_ContextMenuStartsRoute(a->text());
    UIImage* image = SymbolImage(symbol);
    if (!image && !a->icon().isNull()) image = IconImage(a->icon());
    UIAction* act = [UIAction actionWithTitle:shown.toNSString()
                                        image:image
                                   identifier:nil
                                      handler:^(__kindof UIAction*) {
                                        ss->chosen = true;
                                        ocpnios_NoteTap();
                                        // Via Qt, after UIKit is done with the tap: the
                                        // choice is stored (wxQt patch) and runs once exec()
                                        // has returned.
                                        QTimer::singleShot(0, qApp, [pa, ss, startsRoute]() {
                                          // Only while exec() still waits: once the menu
                                          // is closed, wxQt keeps the QMenu and its actions
                                          // but the wxMenu and its handler may be gone
                                          // (OCI-97).
                                          if (!ss->menu || !ss->menu->isVisible()) return;
                                          if (pa && pa->isEnabled()) pa->trigger();
                                          if (ss->menu) ss->menu->close();
                                          // After exec() has returned and OpenCPN
                                          // started the route.
                                          if (startsRoute) {
                                            const QPoint at = ss->at;
                                            QTimer::singleShot(150, qApp, [at]() { TapAt(at); });
                                          }
                                        });
                                      }];
    // Own tests only: OCPNIOS_TEST_MENU_ROUTE=1 chooses "Route from Here" as a tap would.
    if (startsRoute && getenv("OCPNIOS_TEST_MENU_ROUTE") && a->isEnabled())
      QTimer::singleShot(800, qApp, [pa, ss]() {
        if (!ss->menu || !ss->menu->isVisible()) return;
        ss->chosen = true;
        if (@available(iOS 17.4, *))
          if (s_openButton) [s_openButton.contextMenuInteraction dismissMenu];
        if (pa) pa->trigger();
        if (ss->menu) ss->menu->close();
        const QPoint at = ss->at;
        QTimer::singleShot(150, qApp, [at]() { TapAt(at); });
      });
    if (!a->isEnabled()) act.attributes |= UIMenuElementAttributesDisabled;
    // Dusk and night: every line red, as the rest of the interface (design review 28 Nov
    // 2026). A UIMenu line takes no text colour; the destructive style is the only red.
    if (destructive || ocpnios_UiNight()) act.attributes |= UIMenuElementAttributesDestructive;
    if (a->isCheckable()) act.state = a->isChecked() ? UIMenuElementStateOn : UIMenuElementStateOff;
    [(destructive ? red : section) addObject:act];
  }
  flush();
  if (red.count) {
    [out addObject:[UIMenu menuWithTitle:@""
                                   image:nil
                              identifier:nil
                                 options:UIMenuOptionsDisplayInline
                                children:[red copy]]];
  }
  return out;
}

void PresentFor(QMenu* menu) {
  // A Dashboard or Tactics panel: its preferences at once (B-20), not the menu.
  if (ocpnios_InstrumentMenuShortcut(menu)) {
    ocpnios_LongPressMenuOpened();  // the haptic tap of a long press
    return;
  }
  auto s = std::make_shared<Session>();
  s->menu = menu;
  // Where the menu was asked for (finger, pointer), in Qt's global points; kept when
  // it was shown (MenuFilter), before it was moved out of sight.
  const QPoint at = menu->property("ocpnios_menu_at").toPoint();
  s->at = at;
  // Out of sight but still open: exec() keeps waiting for the choice.
  menu->setWindowOpacity(0.0);
  menu->move(-20000, -20000);
  s_waiting = menu;
  const QPointer<QWidget> field = DropTextFocus();

  UIView* host = HostView();
  NSArray<UIMenuElement*>* kids = Elements(menu, s);
  if (!host || kids.count == 0) {
    QTimer::singleShot(0, menu, [s]() { if (s->menu) s->menu->close(); });
    return;
  }
  NSString* title = ocpnios_ContextMenuText(menu->title()).toNSString();
  UIMenu* um = [UIMenu menuWithTitle:title children:kids];

  if (@available(iOS 17.4, *)) {
    OcpnMenuButton* b = [OcpnMenuButton buttonWithType:UIButtonTypeCustom];
    CGPoint p = [host convertPoint:CGPointMake(at.x(), at.y()) fromView:nil];
    b.frame = CGRectMake(p.x - 1, p.y - 1, 2, 2);
    b.menu = um;
    b.showsMenuAsPrimaryAction = YES;
    // Same order above or below the finger: delete actions stay at the bottom (iOS turns
    // the order round when the menu opens upwards, iPad 26 nov 2026).
    b.preferredMenuElementOrder = UIContextMenuConfigurationElementOrderFixed;
    __block OcpnMenuButton* wb = b;  // no ARC: __block keeps no reference
    ocpnios_ToolbarMenuHold(true);  // the toolbar stays while the menu is open
    b.onEnd = ^{
      if (s_openButton == wb) s_openButton = nil;
      ocpnios_ToolbarMenuHold(false);
      // No choice (tap beside the menu): close the waiting QMenu. After a choice the
      // action closes it; give UIKit the moment to call the action first.
      QTimer::singleShot(300, qApp, [s, field]() {
        if (!s->chosen && s->menu) s->menu->close();
        // Qt gives the window's last focus back when it is active again. Not after a
        // choice: an item may give a field the focus itself (rename, search; review 2 of
        // the popovers, B4).
        if (!s->chosen && field && field->hasFocus()) DropTextFocus();
      });
      [wb removeFromSuperview];
    };
    [host addSubview:b];
    s_openButton = b;
    // Nothing in the window asks for text (DropTextFocus), yet the waiting QMenu becoming the
    // active window made Qt's view the first responder and iOS brought the keyboard with it
    // (Weather Routing's menu, OCI-91). Without one before the menu comes, there is none.
    [host.window endEditing:YES];
    for (UIWindow* w in host.window.windowScene.windows) [w endEditing:YES];
    if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
    [b performPrimaryAction];
    ocpnios_LongPressMenuOpened();  // a haptic tap, if a long press asked for this menu
    return;
  }
  // Older iOS: the action sheet of the toolbar's "More" (action_sheet.mm).
  QTimer::singleShot(0, menu, [s]() { if (s->menu) s->menu->close(); });
}

}  // namespace

// Own tests only (wr_progress_ios.cpp, "choose:"): chooses a line of the open menu by its
// text, as a tap on it.
bool ocpnios_TestChooseMenu(const QString& text) {
  QPointer<QMenu> menu = s_waiting;
  if (!menu) return false;
  for (QAction* a : menu->actions()) {
    if (a->text().trimmed() != text.trimmed() || !a->isEnabled()) continue;
    if (@available(iOS 17.4, *))
      if (s_openButton) [s_openButton.contextMenuInteraction dismissMenu];
    a->trigger();
    if (menu) menu->close();
    return true;
  }
  return false;
}

namespace {

class MenuFilter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() == QEvent::Show) {
      if (auto* m = qobject_cast<QMenu*>(obj)) {
        // Only menus that pop up on their own (PopupMenu), not submenus while they open.
        if (m->isWindow() && !qobject_cast<QMenu*>(m->parentWidget()) &&
            !m->property("ocpnios_ios_menu").toBool()) {
          m->setProperty("ocpnios_ios_menu", true);
          // Out of sight before it is drawn: the desktop menu flashed for a moment
          // before the iOS menu opened (Xander, 27 Nov 2026). Its place is where the
          // finger or pointer asked for it; Qt's place may be moved to fit (OCI-101).
          QPoint at = m->pos();
          ocpnios_TakeMenuPressAt(&at);
          m->setProperty("ocpnios_menu_at", at);
          m->setWindowOpacity(0.0);
          m->move(-20000, -20000);
          QPointer<QMenu> pm(m);
          // After Qt has placed it (pos() is then the requested place).
          QTimer::singleShot(0, m, [pm]() {
            if (pm && pm->isVisible()) PresentFor(pm);
          });
        }
      }
    } else if (ev->type() == QEvent::Hide) {
      if (auto* m = qobject_cast<QMenu*>(obj)) {
        m->setProperty("ocpnios_ios_menu", false);
        if (s_waiting == m) {
          s_waiting = nullptr;
          // Qt closes its menus when the app is not active for a moment (a question of iOS,
          // a look at another app). The iOS menu stayed on the screen and a choice in it did
          // nothing (OCI-166): it goes as well. Refusing to close makes Qt try for ever.
          if (QGuiApplication::applicationState() != Qt::ApplicationActive && s_openButton)
            if (@available(iOS 17.4, *)) [s_openButton.contextMenuInteraction dismissMenu];
        }
      }
    } else if ((ev->type() == QEvent::MouseButtonPress || ev->type() == QEvent::TouchBegin) &&
               s_waiting) {
      // Now, before Qt handles the press: a press beside an open QMenu closes it and is
      // posted again, but not its release. UIKit hands over a tap that closed its menu in one
      // go, so the button under it saw only a press and its long press fired ("Customise
      // Toolbar" for every short tap on Settings, OCI-155).
      QPointer<QMenu> m = s_waiting;
      s_waiting = nullptr;
      if (m) m->close();
      // Qt's view became the first responder again and an iPad brought the keyboard, with
      // nothing that takes text.
      for (int ms : {0, 300, 1000, 1800}) QTimer::singleShot(ms, qApp, []() { NoStrayKeyboard(); });
    }
    return false;
  }
};

// The recognizer on every app window, once (also windows that come later).
void AttachSecondaryClick() {
  static OcpnSecondaryClick* target = [[OcpnSecondaryClick alloc] init];
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)sc).windows) {
      bool has = false;
      for (UIGestureRecognizer* r in w.gestureRecognizers)
        if ([r.name isEqualToString:@"ocpnios_secondary"]) has = true;
      if (has) continue;
      UITapGestureRecognizer* tap =
          [[[UITapGestureRecognizer alloc] initWithTarget:target action:@selector(clicked:)] autorelease];
      tap.name = @"ocpnios_secondary";
      tap.buttonMaskRequired = UIEventButtonMaskSecondary;
      tap.cancelsTouchesInView = NO;
      tap.delegate = target;
      [w addGestureRecognizer:tap];
      // The iPad app on a Mac gets a right click as a context menu request, not as a
      // secondary tap. Only there: on iPhone and iPad this also fires on a long press,
      // which pinch_zoom.cpp already turns into the menu.
      if (ocpnios_AppIsOnMac()) {
        static OcpnMacRightClick* mac = [[OcpnMacRightClick alloc] init];
        [w addInteraction:[[[UIContextMenuInteraction alloc] initWithDelegate:mac] autorelease]];
      }
    }
  }
}

void Install() {
  // Right click opens the menu also with OCPNIOS_DESKTOP_MENUS (to compare menus).
  // Timers only once the event loop runs: starting one here (during QApplication's
  // own setup) crashed in CFRunLoopAddTimer on the Mac.
  QMetaObject::invokeMethod(
      qApp,
      []() {
        AttachSecondaryClick();
        auto* t = new QTimer(qApp);
        QObject::connect(t, &QTimer::timeout, qApp, []() { AttachSecondaryClick(); });
        t->start(2000);
      },
      Qt::QueuedConnection);
  if (std::getenv("OCPNIOS_DESKTOP_MENUS")) return;
  qApp->installEventFilter(new MenuFilter(qApp));
}

}  // namespace

// Own tests only (test_screen_ios.cpp): close the iOS menu that is open, as a tap beside it
// does. True if there was one.
bool ocpnios_DismissIosMenu() {
  if (!s_openButton) return false;
  if (@available(iOS 17.4, *)) [s_openButton.contextMenuInteraction dismissMenu];
  return true;
}

Q_COREAPP_STARTUP_FUNCTION(Install)
