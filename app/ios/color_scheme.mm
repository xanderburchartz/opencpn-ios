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
    return ocpnios_UiNight() || original(self_, sel);
  });
  method_setImplementation(m, mine);
}

void OcpnIosApplyUiColors(QWidget* mainWindow, int bgR, int bgG, int bgB, int fgR,
                          int fgG, int fgB, bool dark) {
  if (!mainWindow) return;
  const QString bg = QString("rgb(%1,%2,%3)").arg(bgR).arg(bgG).arg(bgB);
  const QString fg = QString("rgb(%1,%2,%3)").arg(fgR).arg(fgG).arg(fgB);
  // Op het hoofdvenster; Qt laat de regels doorwerken naar menubalk, statusregel en
  // de uitklapmenu's. De eigen stylesheet van de menubalk (padding voor de veilige
  // zone, window_fit.cpp) blijft daarnaast gelden.
  mainWindow->setStyleSheet(
      QString("QMainWindow { background-color: %1; }"
              " QMenuBar { background-color: %1; color: %2; }"
              " QMenuBar::item { background: transparent; color: %2; }"
              " QMenu { background-color: %1; color: %2; }"
              " QStatusBar { background-color: %1; }"
              " QStatusBar QLabel { color: %2; }")
          .arg(bg, fg));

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
  // Voor touch_ui.cpp: schuifvlakken alleen zelf laten vullen bij een donker
  // schema. Bestaande vlakken hier meteen bijwerken.
  QCoreApplication::instance()->setProperty("ocpnios_dark", dark);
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
