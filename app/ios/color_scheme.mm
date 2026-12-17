// Kleuren van menubalk, statusregel en de iOS-statusbalk volgens het
// kleurenschema van OpenCPN (dag/schemer/nacht).
//
// OpenCPN kleurt bij een ander schema de kaart, de werkbalk en dialogen, maar niet
// de menubalk en statusregel: die tekent Qt zelf, en op iOS bleven ze (en de
// iOS-statusbalk met klok en batterij) fel wit in de nachtstand (8 nov 2026).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <QApplication>
#include <QToolTip>
#include <QMainWindow>
#include <QPalette>
#include <QScrollArea>
#include <QString>
#include <QWidget>

#include "color_scheme.h"

void ocpnios_RefreshSheetLooks();  // fit_width.cpp
void ocpnios_GlassRestyleAll();    // glass_layer.mm
void ocpnios_NativeHeaderButtonsRestyle();  // glass_layer.mm

// The system's light or dark mode. The app's windows carry an override (below), so
// their own traits say what the app shows, not what the system is set to: read the
// scene's, which the override does not touch.
bool ocpnios_SystemDark() {
  for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
    if (![scene isKindOfClass:[UIWindowScene class]]) continue;
    return ((UIWindowScene*)scene).traitCollection.userInterfaceStyle ==
           UIUserInterfaceStyleDark;
  }
  return UIScreen.mainScreen.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark;
}

// Dusk and night: no iOS status bar. Its clock and battery are white and cannot be
// tinted; at night every pixel must be dimmed red (design review 28 Nov 2026). Qt's view
// controller decides whether the bar shows; its answer is extended once here.
// On a Mac the iPad status bar is never shown, but while Qt thought it there it kept 16 pt
// for it on one display and not on another, until a window opened (OCI-208): report it hidden.
bool ocpnios_AppIsOnMac();  // app_window.mm
static void HideStatusBarAtNight() {
  static bool done = false;
  if (done) return;
  Class cls = NSClassFromString(@"QIOSViewController");
  if (!cls) return;
  SEL sel = @selector(prefersStatusBarHidden);
  Method m = class_getInstanceMethod(cls, sel);
  if (!m) return;
  done = true;
  using Fn = BOOL (*)(id, SEL);
  static Fn original = (Fn)method_getImplementation(m);
  IMP mine = imp_implementationWithBlock(^BOOL(id self_) {
    return ocpnios_UiNight() || ocpnios_AppIsOnMac() || original(self_, sel);
  });
  method_setImplementation(m, mine);
}

// The root of the app's own windows over Qt's (busy box, start-up box, the cover while
// the screen turns). A plain UIViewController shows the status bar: while such a window
// was up, dusk and night got the white clock back for a moment, and on a screen whose safe
// area depends on it the controls moved and moved back (OCI-82).
@interface OcpnIosOverlayViewController : UIViewController
@end

@implementation OcpnIosOverlayViewController
- (BOOL)prefersStatusBarHidden {
  return ocpnios_UiNight() || ocpnios_AppIsOnMac();
}
@end

// Retained (+1): the caller releases or autoreleases it.
UIViewController* ocpnios_CreateOverlayViewController() {
  return [[OcpnIosOverlayViewController alloc] init];
}

void OcpnIosApplyUiColors(QWidget* mainWindow, int bgR, int bgG, int bgB, int fgR,
                          int fgG, int fgB, bool dark) {
  if (!mainWindow) return;
  const QString bg = QString("rgb(%1,%2,%3)").arg(bgR).arg(bgG).arg(bgB);
  const QString fg = QString("rgb(%1,%2,%3)").arg(fgR).arg(fgG).arg(fgB);
  // OpenCPN applies its colour scheme again after Settings › Done and when the status
  // bar is made again, mostly with the same scheme. Restyling every window then held
  // the app for 2.3 s after Done (OCI-130: the style sheet below and the sheets'
  // refresh, with Settings still open). Only when the look really changed; the iOS
  // windows' style below is cheap and stays on every call.
  static QString s_lastLook;
  const QString lookKey = bg + fg + (dark ? "d" : "l");
  const bool changed = lookKey != s_lastLook;
  s_lastLook = lookKey;
  // Op het hoofdvenster; Qt laat de regels doorwerken naar menubalk, statusregel en
  // de uitklapmenu's. De eigen stylesheet van de menubalk (padding voor de veilige
  // zone, window_fit.cpp) blijft daarnaast gelden.
  const QString sheet =
      QString("QMainWindow { background-color: %1; }"
              " QMenuBar { background-color: %1; color: %2; }"
              " QMenuBar::item { background: transparent; color: %2; }"
              " QMenu { background-color: %1; color: %2; }"
              " QStatusBar { background-color: %1; }"
              " QStatusBar QLabel { color: %2; }")
          .arg(bg, fg);
  if (mainWindow->styleSheet() != sheet) mainWindow->setStyleSheet(sheet);

  // The system text colour (wxSYS_COLOUR_WINDOWTEXT): wxHtmlWindow writes a page
  // without colours in it (Weather Routing's report) in this colour. Black on the dark
  // card was unreadable in dark mode, dusk and night.
  {
    QPalette ap = QApplication::palette();
    const QColor want = !dark ? QColor(0, 0, 0) : QColor(fgR, fgG, fgB).lightness() > 120
                                                       ? QColor(fgR, fgG, fgB)
                                                       : QColor(200, 200, 204);
    if (ap.color(QPalette::Active, QPalette::Text) != want) {
      ap.setColor(QPalette::Active, QPalette::Text, want);
      ap.setColor(QPalette::Inactive, QPalette::Text, want);
      QApplication::setPalette(ap);
    }
  }
  // Tooltips, which only a Mac shows (a pointer that stays on a button): Qt kept its light
  // yellow with the text colour of the system, white on yellow in dark mode and a bright
  // spot at night (OCI-98, TestFlight 9 Dec 2026).
  {
    const int look = ocpnios_UiLook();
    QPalette tp = QToolTip::palette();
    const QColor base = look == kUiLight  ? QColor(255, 255, 255)
                        : look == kUiDark ? QColor(44, 44, 46)
                                          : QColor(16, 6, 6);
    const QColor text = look == kUiLight   ? QColor(0, 0, 0)
                        : look == kUiDark  ? QColor(255, 255, 255)
                        : look == kUiNight ? QColor(144, 66, 66)
                                           : QColor(208, 96, 96);
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
      tp.setColor(group, QPalette::ToolTipBase, base);
      tp.setColor(group, QPalette::Window, base);
      tp.setColor(group, QPalette::ToolTipText, text);
      tp.setColor(group, QPalette::WindowText, text);
      tp.setColor(group, QPalette::Text, text);
    }
    QToolTip::setPalette(tp);
  }
  // Voor touch_ui.cpp: schuifvlakken alleen zelf laten vullen bij een donker
  // schema. Bestaande vlakken hier meteen bijwerken.
  QCoreApplication::instance()->setProperty("ocpnios_dark", dark);
  if (changed) {
    for (QWidget* top : QApplication::topLevelWidgets()) {
      for (QScrollArea* sa : top->findChildren<QScrollArea*>()) {
        sa->setAutoFillBackground(dark);
        if (sa->viewport()) sa->viewport()->setAutoFillBackground(dark);
        sa->update();
      }
    }
    // Open bladen (Stuurautomaat-paneel, Routebeheer) meteen in de nieuwe kleuren; ze
    // bleven licht tot ze opnieuw opengingen (iPad-simulator, 10 nov 2026).
    ocpnios_RefreshSheetLooks();
    ocpnios_GlassRestyleAll();  // the glass behind the controls on the chart
    ocpnios_NativeHeaderButtonsRestyle();
  }

  // iOS-statusbalk (klok, batterij): lichte tekst bij een donkere achtergrond. Via
  // de interface-stijl van de vensters van de app; de Qt-widgets houden hun eigen
  // lichte palet (window_fit.cpp zet Qt op Light).
  HideStatusBarAtNight();
  const UIUserInterfaceStyle style =
      dark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
  for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
    if (![scene isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)scene).windows) {
      w.overrideUserInterfaceStyle = style;
      [w.rootViewController setNeedsStatusBarAppearanceUpdate];
    }
  }
}
