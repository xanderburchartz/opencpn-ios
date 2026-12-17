// Maat van het eigen app-venster op het scherm.
//
// In de venstermodus van iPadOS 26 (app niet schermvullend) meldt Qt als scherm nog
// het hele beeldscherm, terwijl de app maar een deel heeft. Vensters die op het scherm
// werden gecentreerd, vielen zo rechts en onder buiten het app-venster ("Safe Restart",
// Xander 10 nov 2026). Qt-coördinaten zijn relatief aan het app-venster (UIWindow).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <unistd.h>

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QRect>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <cmath>

#include <functional>

#include <wx/log.h>
#include <wx/string.h>

QRect ocpnios_AppWindowRect() {
  UIWindowScene* best = nil;
  for (UIScene* sc in [UIApplication sharedApplication].connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    if (!best || sc.activationState == UISceneActivationStateForegroundActive)
      best = (UIWindowScene*)sc;
  }
  if (!best) return QRect();
  // Het venster van Qt: het grootste normale venster (de bezig-melding van
  // startup_busy.mm staat op een hoger niveau en telt niet mee).
  UIWindow* win = nil;
  for (UIWindow* w in best.windows) {
    if (w.windowLevel != UIWindowLevelNormal || w.hidden) continue;
    if (!win || w.bounds.size.width * w.bounds.size.height >
                    win.bounds.size.width * win.bounds.size.height)
      win = w;
  }
  const CGRect b = win ? win.bounds : best.coordinateSpace.bounds;
  const CGRect s = best.screen.bounds;
  // Schermvullend: geen beperking (de veilige zones regelt window_fit.cpp zelf).
  if (b.size.width >= s.size.width - 1 && b.size.height >= s.size.height - 1)
    return QRect(0, 0, (int)b.size.width, (int)b.size.height);
  // Venster: de strook met de vensterknopjes (●●●) bovenin en de afgeronde hoeken
  // vrijhouden (safeAreaInsets van het venster).
  const UIEdgeInsets in = win ? win.safeAreaInsets : UIEdgeInsetsZero;
  return QRect((int)in.left, (int)in.top, (int)(b.size.width - in.left - in.right),
               (int)(b.size.height - in.top - in.bottom));
}

// Draait de app in een venster (niet schermvullend)?
// Vergelijkt met het scherm van de eigen scene, niet met het hoofdscherm: op een extern scherm
// viel de ruimte voor de vensterknoppen anders verkeerd uit. Op een Mac nooit: daar heeft het
// venster een echte titelbalk (OCI-208).
bool ocpnios_AppIsOnMac();
bool ocpnios_AppIsWindowed() {
  if (ocpnios_AppIsOnMac()) return false;
  const QRect r = ocpnios_AppWindowRect();
  UIScreen* scr = nil;
  for (UIScene* sc in [UIApplication sharedApplication].connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    if (!scr || sc.activationState == UISceneActivationStateForegroundActive)
      scr = ((UIWindowScene*)sc).screen;
  }
  if (!scr) scr = [UIScreen mainScreen];
  if (!r.isValid() || !scr) return false;
  return r.x() + r.width() < scr.bounds.size.width - 1 ||
         r.y() + r.height() < scr.bounds.size.height - 1 || r.y() > 0;
}

// iPad app on a Mac ("Designed for iPad"): the window has a real macOS title bar with
// its own buttons, so no strip for the iPadOS window buttons is needed inside the app.
// Without this the app kept an empty grey strip of 66 pt at the top (Mac, 26 Nov 2026).
bool ocpnios_AppIsOnMac() {
  if (@available(iOS 14.0, *)) return [NSProcessInfo processInfo].isiOSAppOnMac;
  return false;
}

// Own tests only (test_screen_ios.cpp, Documents/ocpnios_test_quit): the app is ended as
// iOS ends it (swiped away, Cmd-Q on a Mac): UIKit's will-terminate notification, on which
// Qt leaves the event loop and OpenCPN runs its own exit (wxEntry cleanup, ~MyFrame).
// Posted from the run loop, as iOS does: posted in a Qt timer's callback, Qt ended the app
// inside that callback and the timer then used what was gone (a crash in
// QSingleShotTimer::timerEvent that only the test had).
// iOS ends the process once the notification is handled; the test does the same, or the
// app would keep running after its own exit and its timers would use what was gone.
void ocpnios_TestTerminate() {
  dispatch_async(dispatch_get_main_queue(), ^{
    UIApplication* app = [UIApplication sharedApplication];
    [[NSNotificationCenter defaultCenter] postNotificationName:UIApplicationWillTerminateNotification
                                                        object:app];
    NSLog(@"ocpnios test: will-terminate handled, process ends");
    _exit(0);
  });
}

// Own tests only (test_screen_ios.cpp, Documents/ocpnios_test_rotate): turn the app to
// landscape or portrait, as a turn of the device, without the simulator's window.
void ocpnios_TestRotate(bool landscape) {
  for (UIScene* sc in [UIApplication sharedApplication].connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    auto* prefs = [[UIWindowSceneGeometryPreferencesIOS alloc]
        initWithInterfaceOrientations:landscape ? UIInterfaceOrientationMaskLandscapeRight
                                                : UIInterfaceOrientationMaskPortrait];
    [(UIWindowScene*)sc requestGeometryUpdateWithPreferences:prefs
                                            errorHandler:^(NSError* e) {
                                   NSLog(@"ocpnios test rotate: %@", e.localizedDescription);
                                 }];
  }
}

// No "Undo / Redo" alert on shaking the device (OCI-109, build 14 on an iPhone): the
// action UIKit put on its undo stack for a Qt text field was replayed after its target
// was gone, an unrecognized selector and an abort. On a moving boat a shake is also
// easily made by accident.
void ocpnios_NoShakeToUndo() {
  [UIApplication sharedApplication].applicationSupportsShakeToEdit = NO;
}

// The Qt window a finger at `at` touches (the order of the native views, which is not always
// Qt's own: OCI-150), and with "log" set that order, from the back to the front. Test hook.
QWindow* ocpnios_TouchedWindow(const QPoint& at, bool log) {
  QWindow* found = nullptr;
  UIWindow* win = nil;
  for (QWindow* w : QGuiApplication::topLevelWindows())
    if (w->isVisible() && w->handle()) win = reinterpret_cast<UIView*>(w->winId()).window ?: win;
  if (!win) return nullptr;
  for (UIView* v = [win hitTest:CGPointMake(at.x(), at.y()) withEvent:nil]; v && !found;
       v = v.superview)
    for (QWindow* w : QGuiApplication::topLevelWindows())
      if (w->handle() && reinterpret_cast<UIView*>(w->winId()) == v) found = w;
  if (log) {
    std::function<void(UIView*)> walk = [&walk](UIView* p) {
      for (UIView* v in p.subviews) {
        for (QWindow* w : QGuiApplication::topLevelWindows())
          if (w->handle() && w->isVisible() && reinterpret_cast<UIView*>(w->winId()) == v)
            wxLogMessage("ocpnios native order: '%s' flags %x parent '%s' at z %.0f",
                         wxString::FromUTF8(w->title().toUtf8().constData()), int(w->flags()),
                         w->transientParent()
                             ? wxString::FromUTF8(w->transientParent()->title().toUtf8().constData())
                             : wxString("-"),
                         v.layer.zPosition);
        walk(v);
      }
    };
    walk(win);
  }
  return found;
}

// The grabber of a sheet takes touches from a little above the sheet's edge as well, around the
// middle: a finger that came down just over the edge moved the chart (OCI-152). iOS gives such
// a touch to the sheet's own view, so it also works for a sheet that blocks the app under it;
// beside the middle the chart keeps it.
static const char kGrabAbove = 0;
static BOOL (*s_pointInside)(id, SEL, CGPoint, UIEvent*) = nullptr;
static BOOL PointInsideOrGrab(id self, SEL sel, CGPoint p, UIEvent* ev) {
  if (s_pointInside(self, sel, p, ev)) return YES;
  if (p.y >= 0 || !objc_getAssociatedObject(self, &kGrabAbove)) return NO;
  return p.y >= -22 && std::abs(p.x - ((UIView*)self).bounds.size.width / 2) <= 90;
}
void ocpnios_GrabAbove(QWidget* sheet, bool on) {
  QWindow* w = sheet ? sheet->windowHandle() : nullptr;
  if (!w || !w->handle()) return;
  UIView* v = reinterpret_cast<UIView*>(w->winId());
  if (!s_pointInside) {
    const SEL sel = @selector(pointInside:withEvent:);
    Method m = class_getInstanceMethod([v class], sel);
    s_pointInside = reinterpret_cast<BOOL (*)(id, SEL, CGPoint, UIEvent*)>(method_getImplementation(m));
    class_replaceMethod([v class], sel, reinterpret_cast<IMP>(PointInsideOrGrab),
                        method_getTypeEncoding(m));
  }
  objc_setAssociatedObject(v, &kGrabAbove, on ? @YES : nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

// A window that came up while the app was still busy starting was sometimes never drawn: Qt's
// first paint got lost, later ones waited for it, and the sheet took the touches but could not
// be seen (Settings opened right after the start, 6 of 16 times; OCI-162). Its layer then has no
// picture size yet. Looked at a few times after each window shows; drawn at once if so.
namespace {
bool NeverDrawn(QWidget* w) {
  if (!w->isVisible() || !w->windowHandle() || !w->windowHandle()->isExposed()) return false;
  CALayer* l = reinterpret_cast<UIView*>(w->windowHandle()->winId()).layer;
  if (![l isKindOfClass:[CAMetalLayer class]]) return false;
  return static_cast<CAMetalLayer*>(l).drawableSize.width < 1;
}

class FirstPaint : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::Show || !obj->isWidgetType()) return false;
    auto* w = static_cast<QWidget*>(obj);
    if (!w->isWindow()) return false;
    for (int ms : {300, 800, 1500, 3000, 5000})
      QTimer::singleShot(ms, w, [w, ms] {
        if (!NeverDrawn(w)) return;
        w->repaint();
        wxLogMessage("ocpnios: '%s' was not drawn %d ms after it showed, drawn now: %d",
                     wxString::FromUTF8(w->windowTitle().toUtf8().constData()), ms, int(!NeverDrawn(w)));
      });
    return false;
  }
};

void InstallFirstPaint() {
  if (QCoreApplication* app = QCoreApplication::instance())
    app->installEventFilter(new FirstPaint(app));
}
}  // namespace

Q_COREAPP_STARTUP_FUNCTION(InstallFirstPaint)

void ocpnios_ChartTakeScale();  // app/ios/canvas_ios.cpp

// The app on a screen that is not the main one: a Mac window on an external display, which comes
// up on the main display and is moved right after (OCI-205, the window stayed white). Three
// things in Qt 6.12 go wrong there:
// - QIOSViewController makes the screen of the app's scene Qt's primary screen, but compares the
//   scene's role by address. On a Mac the role can be another copy of the same string; new windows
//   then still went to the main display, where the app has no window to put them in.
// - QIOSDesktopManagerView hides the app's window when its last Qt window goes away on another
//   screen than the main one ("back to mirroring"). Between the start-up window and the main
//   window that is always so. Only right for a screen that shows something beside the app.
// - A view takes the scale of the screen when it is put in the window, not when the window goes to
//   another screen: from an external display to a Retina one the picture stayed coarse. Set before
//   Qt tells its windows about the new screen, which is when it asks for their scale.
namespace {
void ScaleViews(UIView* v, CGFloat scale) {
  for (UIView* sub in v.subviews) {
    if (![sub isKindOfClass:NSClassFromString(@"QUIView")]) continue;
    if (sub.contentScaleFactor != scale) {
      sub.contentScaleFactor = scale;
      [sub setNeedsDisplay];
    }
    ScaleViews(sub, scale);
  }
}

void InstallOtherScreen() {
  if (Method m = class_getInstanceMethod([UISceneSession class], @selector(role))) {
    using Fn = UISceneSessionRole (*)(id, SEL);
    static Fn original = reinterpret_cast<Fn>(method_getImplementation(m));
    method_setImplementation(m, imp_implementationWithBlock(^UISceneSessionRole(id self_) {
      UISceneSessionRole role = original(self_, @selector(role));
      return [role isEqualToString:UIWindowSceneSessionRoleApplication]
                 ? UIWindowSceneSessionRoleApplication
                 : role;
    }));
  }
  const SEL sel = @selector(willRemoveSubview:);
  if (Method m = class_getInstanceMethod(NSClassFromString(@"QIOSDesktopManagerView"), sel)) {
    using Fn = void (*)(id, SEL, UIView*);
    static Fn original = reinterpret_cast<Fn>(method_getImplementation(m));
    method_setImplementation(m, imp_implementationWithBlock(^(UIView* self_, UIView* sub) {
      if (self_.window.windowScene.session.role == UIWindowSceneSessionRoleApplication) return;
      original(self_, @selector(willRemoveSubview:), sub);
    }));
  }
  const SEL update = NSSelectorFromString(@"updatePlatformScreen");
  if (Method m = class_getInstanceMethod(NSClassFromString(@"QIOSViewController"), update)) {
    using Fn = void (*)(id, SEL);
    static Fn original = reinterpret_cast<Fn>(method_getImplementation(m));
    method_setImplementation(m, imp_implementationWithBlock(^(UIViewController* self_) {
      UIWindow* win = self_.viewIfLoaded.window;
      if (win.windowScene) ScaleViews(self_.viewIfLoaded, win.windowScene.screen.scale);
      original(self_, NSSelectorFromString(@"updatePlatformScreen"));
      ocpnios_ChartTakeScale();
    }));
  }
}
}  // namespace

Q_COREAPP_STARTUP_FUNCTION(InstallOtherScreen)
