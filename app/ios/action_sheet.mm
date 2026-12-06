// iOS-actieblad (UIAlertController) voor menu's van plugins.
//
// WeatherRouting heeft een desktop-menubalk (Bestand, Positie, Routings, Weergave,
// Help). window_fit.cpp vervangt die door een knop "⋯" in de kopbalk; die opent hier
// een actieblad met de menu's, en daarna een tweede met de items van het gekozen menu
// (Xander, 11 nov 2026: "nogal desktop-achtig"). Een Qt-uitklapmenu reageerde op iOS niet
// op een tik op een item (simulator, 11 nov 2026). De keuze start de QAction van wx.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <functional>
#include <memory>
#include <vector>

#include <QAction>
#include "color_scheme.h"  // ocpnios_UiNight
#include <QMenu>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>

namespace {

UIViewController* TopController() {
  UIWindow* key = nil;
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)sc).windows)
      if (w.isKeyWindow) key = w;
    if (!key && ((UIWindowScene*)sc).windows.count) key = ((UIWindowScene*)sc).windows.firstObject;
  }
  UIViewController* vc = key.rootViewController;
  while (vc.presentedViewController) vc = vc.presentedViewController;
  return vc;
}

NSString* Plain(const QString& t) {
  QString s = t;
  s.remove('&');
  const int tab = s.indexOf('\t');  // sneltoets weg
  if (tab >= 0) s = s.left(tab);
  return s.trimmed().toNSString();
}

void Present(UIAlertController* ac, QWidget* anchor) {
  UIViewController* vc = TopController();
  if (!vc) return;
  // iPad: een actieblad hoort bij een plek op het scherm.
  if (ac.popoverPresentationController && anchor) {
    const QPoint g = anchor->mapToGlobal(QPoint(0, 0));
    ac.popoverPresentationController.sourceView = vc.view;
    ac.popoverPresentationController.sourceRect =
        CGRectMake(g.x(), g.y(), anchor->width(), anchor->height());
  }
  // Dusk and night: the lines in the dimmed red, not white or blue (design review 28 Nov).
  if (ocpnios_UiNight()) {
    UIColor* red = [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0
                                   alpha:1];
    ac.view.tintColor = red;
    // The title and the message too: UIKit draws them white, too bright at night. There is
    // no public property for their colour; the attributed versions are set by key, as is
    // common, and left alone if this UIKit does not have them.
    @try {
      if (ac.title.length)
        [ac setValue:[[[NSAttributedString alloc]
                         initWithString:ac.title
                             attributes:@{
                               NSForegroundColorAttributeName : red,
                               NSFontAttributeName : [UIFont systemFontOfSize:17 weight:UIFontWeightSemibold]
                             }] autorelease]
              forKey:@"attributedTitle"];
      if (ac.message.length)
        [ac setValue:[[[NSAttributedString alloc]
                         initWithString:ac.message
                             attributes:@{
                               NSForegroundColorAttributeName :
                                   [red colorWithAlphaComponent:0.7],
                               NSFontAttributeName : [UIFont systemFontOfSize:15]
                             }] autorelease]
              forKey:@"attributedMessage"];
      // The choices: iOS 26 draws the plain ones white whatever the tint.
      for (UIAlertAction* act in ac.actions)
        if (act.style == UIAlertActionStyleDefault) [act setValue:red forKey:@"titleTextColor"];
    } @catch (NSException*) {
    }
  }
  [vc presentViewController:ac animated:YES completion:nil];
}

void ShowMenu(QMenu* menu, QWidget* anchor, NSString* cancel) {
  emit menu->aboutToShow();  // wx werkt hier de staat van de items bij
  UIAlertController* ac = [UIAlertController alertControllerWithTitle:Plain(menu->title())
                                                              message:nil
                                                       preferredStyle:UIAlertControllerStyleActionSheet];
  for (QAction* a : menu->actions()) {
    if (!a->isVisible() || a->isSeparator()) continue;
    QPointer<QAction> pa(a);
    QPointer<QWidget> pw(anchor);
    if (QMenu* sub = a->menu()) {
      QPointer<QMenu> ps(sub);
      [ac addAction:[UIAlertAction actionWithTitle:[Plain(a->text()) stringByAppendingString:@" ›"]
                                             style:UIAlertActionStyleDefault
                                           handler:^(UIAlertAction*) {
                                             if (ps) ShowMenu(ps, pw, cancel);
                                           }]];
      continue;
    }
    NSString* title = Plain(a->text());
    if (a->isCheckable() && a->isChecked()) title = [@"✓ " stringByAppendingString:title];
    UIAlertAction* act = [UIAlertAction actionWithTitle:title
                                                  style:UIAlertActionStyleDefault
                                                handler:^(UIAlertAction*) {
                                                  // Pas na het sluiten van het blad starten,
                                                  // via een Qt-timer en niet in dit blok: een
                                                  // actie met een eigen venster (bijv. de
                                                  // bestandskiezer bij WR Openen) wacht in een
                                                  // eigen lus, en zolang dit blok van de
                                                  // hoofdwachtrij loopt kan iOS die kiezer
                                                  // niet tonen (12 nov 2026).
                                                  QTimer::singleShot(350, [pa] {
                                                    if (pa && pa->isEnabled()) pa->trigger();
                                                  });
                                                }];
    act.enabled = a->isEnabled();
    [ac addAction:act];
  }
  [ac addAction:[UIAlertAction actionWithTitle:cancel style:UIAlertActionStyleCancel handler:nil]];
  Present(ac, anchor);
}

}  // namespace

// Actieblad met de items van één menu (de knop "Meer" van de werkbalk, toolbar_ios.cpp).
void ocpnios_ShowActionSheet(QMenu* menu, QWidget* anchor, const QString& cancel) {
  if (menu) ShowMenu(menu, anchor, cancel.toNSString());
}

// Actieblad met de menu's van `menus` (de acties van een menubalk), daarna de items.
void ocpnios_ShowMenuSheet(const QList<QAction*>& menus, QWidget* anchor, const QString& cancel) {
  UIAlertController* ac =
      [UIAlertController alertControllerWithTitle:nil
                                          message:nil
                                   preferredStyle:UIAlertControllerStyleActionSheet];
  NSString* cancelText = cancel.toNSString();
  // Plain actions first (a window's own actions that moved into this menu, e.g. Weather
  // Routing's Compute and Export, wr_ios.cpp), then the menus.
  for (QAction* a : menus) {
    if (!a->isVisible() || a->menu() || a->isSeparator()) continue;
    QPointer<QAction> pa(a);
    UIAlertAction* act = [UIAlertAction actionWithTitle:Plain(a->text())
                                                  style:UIAlertActionStyleDefault
                                                handler:^(UIAlertAction*) {
                                                  QTimer::singleShot(350, [pa] {
                                                    if (pa && pa->isEnabled()) pa->trigger();
                                                  });
                                                }];
    act.enabled = a->isEnabled();
    [ac addAction:act];
  }
  for (QAction* top : menus) {
    if (!top->isVisible() || !top->menu()) continue;
    QPointer<QMenu> pm(top->menu());
    QPointer<QWidget> pw(anchor);
    [ac addAction:[UIAlertAction actionWithTitle:Plain(top->text())
                                           style:UIAlertActionStyleDefault
                                         handler:^(UIAlertAction*) {
                                           if (pm) ShowMenu(pm, pw, cancelText);
                                         }]];
  }
  [ac addAction:[UIAlertAction actionWithTitle:cancelText style:UIAlertActionStyleCancel handler:nil]];
  Present(ac, anchor);
}

// An action sheet with a title, a message and its own choices (e.g. a chart folder in
// Charts and Tides). `done` gets the index of the choice, after the sheet has closed
// (350 ms, as above: a choice that opens a picker needs the sheet gone first).
// destructive[i] draws choice i in red.
void ocpnios_ShowChoiceSheet(const QString& title, const QString& message,
                             const std::vector<QString>& choices,
                             const std::vector<bool>& destructive, QWidget* anchor,
                             const QString& cancel, std::function<void(int)> done) {
  UIAlertController* ac =
      [UIAlertController alertControllerWithTitle:title.isEmpty() ? nil : title.toNSString()
                                          message:message.isEmpty() ? nil : message.toNSString()
                                   preferredStyle:UIAlertControllerStyleActionSheet];
  auto shared = std::make_shared<std::function<void(int)>>(std::move(done));
  for (size_t i = 0; i < choices.size(); i++) {
    const int index = static_cast<int>(i);
    const bool red = i < destructive.size() && destructive[i];
    [ac addAction:[UIAlertAction actionWithTitle:choices[i].toNSString()
                                           style:red ? UIAlertActionStyleDestructive
                                                     : UIAlertActionStyleDefault
                                         handler:^(UIAlertAction*) {
                                           QTimer::singleShot(350, [shared, index] {
                                             if (*shared) (*shared)(index);
                                           });
                                         }]];
  }
  [ac addAction:[UIAlertAction actionWithTitle:cancel.toNSString()
                                         style:UIAlertActionStyleCancel
                                       handler:nil]];
  Present(ac, anchor);
}

// Afgeronde hoeken voor een los Qt-venster (instrumentpaneel), op de laag van het UIView
// zodat iOS de rand vloeiend tekent, met een dunne rand zoals bij iOS-kaarten.
void ocpnios_RoundWindow(QWidget* w, double radius) {
  if (!w || !w->windowHandle()) return;
  UIView* v = reinterpret_cast<UIView*>(w->windowHandle()->winId());
  if (!v) return;
  v.layer.cornerRadius = radius;
  v.layer.masksToBounds = YES;
  v.layer.borderWidth = 0.5;
  v.layer.borderColor = [UIColor colorWithWhite:0.5 alpha:0.5].CGColor;
}
