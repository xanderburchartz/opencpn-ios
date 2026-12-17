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
#include <QApplication>
#include "color_scheme.h"  // ocpnios_UiNight
void ocpnios_NoteTap();    // window_fit.cpp: the times in the log start at this choice
#include <QMenu>
#include <QPointer>
#include <QRegularExpression>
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

void Present(UIAlertController* ac, QWidget* anchor, int tries = 0) {
  UIViewController* vc = TopController();
  if (!vc) return;
  // The one before it is still on its way out: UIKit drops what is shown over that.
  if (vc.isBeingDismissed && tries < 20) {
    QPointer<QWidget> at(anchor);
    [ac retain];
    QTimer::singleShot(100, qApp, [ac, at, tries] {
      Present(ac, at, tries + 1);
      [ac release];
    });
    return;
  }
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

// A choice sheet is open or its choice has not run yet: UIKit calls a choice only once
// the sheet is gone, and a tap on Done in that time came before it (B-05: the folder
// was not removed). Done waits for it (ocpnios_AfterChoiceSheet).
namespace {
bool s_choiceBusy = false;
std::vector<std::function<void()>>& ChoiceAfter() {
  static std::vector<std::function<void()>> v;
  return v;
}
void ChoiceFinished() {
  s_choiceBusy = false;
  std::vector<std::function<void()>> v;
  v.swap(ChoiceAfter());
  for (auto& f : v) f();
}
}  // namespace

bool ocpnios_ChoiceSheetBusy() { return s_choiceBusy; }

void ocpnios_AfterChoiceSheet(std::function<void()> f) {
  if (!ocpnios_ChoiceSheetBusy()) {
    f();
    return;
  }
  ChoiceAfter().push_back(std::move(f));
  // Never longer than a few seconds after Done, whatever UIKit does.
  QTimer::singleShot(5000, [] {
    if (s_choiceBusy) ChoiceFinished();
  });
}

// Own tests only (wr_progress_ios.cpp, "choose:"): a choice of the open sheet by its text;
// an empty text closes whatever UIKit has open (a share sheet).
static std::pair<std::vector<QString>, std::shared_ptr<std::function<void(int)>>> s_testChoices;
bool ocpnios_TestChooseSheet(const QString& text) {
  UIViewController* top = TopController();
  if (!top.presentingViewController) return false;
  const auto [texts, run] = s_testChoices;
  int at = -1;
  for (size_t i = 0; i < texts.size(); i++)
    if (texts[i] == text) at = int(i);
  if (at < 0 && !text.isEmpty()) return false;
  [top.presentingViewController dismissViewControllerAnimated:YES completion:nil];
  if (at < 0) return true;
  // Longer than after a tap: this dismissal starts now, that of a tap has begun by then.
  QTimer::singleShot(700, [run, at] {
    if (run && *run) (*run)(at);
    ChoiceFinished();
  });
  return true;
}

// An action sheet with a title, a message and its own choices (e.g. a chart folder in
// Charts and Tides). `done` gets the index of the choice, after the sheet has closed
// (350 ms, as above: a choice that opens a picker needs the sheet gone first).
// destructive[i] draws choice i in red. at_once[i]: choice i opens nothing, so it runs
// at once and its result shows while the sheet slides away.
void ocpnios_ShowChoiceSheet(const QString& title, const QString& message,
                             const std::vector<QString>& choices,
                             const std::vector<bool>& destructive, QWidget* anchor,
                             const QString& cancel, std::function<void(int)> done,
                             const std::vector<bool>& at_once) {
  UIAlertController* ac =
      [UIAlertController alertControllerWithTitle:title.isEmpty() ? nil : title.toNSString()
                                          message:message.isEmpty() ? nil : message.toNSString()
                                   preferredStyle:UIAlertControllerStyleActionSheet];
  auto shared = std::make_shared<std::function<void(int)>>(std::move(done));
  s_testChoices = {choices, shared};
  for (size_t i = 0; i < choices.size(); i++) {
    const int index = static_cast<int>(i);
    const bool red = i < destructive.size() && destructive[i];
    const int delay = i < at_once.size() && at_once[i] ? 0 : 350;
    [ac addAction:[UIAlertAction actionWithTitle:choices[i].toNSString()
                                           style:red ? UIAlertActionStyleDestructive
                                                     : UIAlertActionStyleDefault
                                         handler:^(UIAlertAction*) {
                                           ocpnios_NoteTap();
                                           QTimer::singleShot(delay, [shared, index] {
                                             if (*shared) (*shared)(index);
                                             ChoiceFinished();
                                           });
                                         }]];
  }
  [ac addAction:[UIAlertAction actionWithTitle:cancel.toNSString()
                                         style:UIAlertActionStyleCancel
                                       handler:^(UIAlertAction*) {
                                         QTimer::singleShot(0, [] { ChoiceFinished(); });
                                       }]];
  s_choiceBusy = true;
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

// A picture of an instrument panel in its place while its corner is pulled (OCI-199): laying out
// the instruments at every step took 13 to 28 ms, scaling a picture takes none. The panel itself
// stays there, unseen, and keeps the touch. The picture is made when the finger touches the corner
// (ocpnios_PanelPicture) and shown at the first move (OCI-203). An empty size: the panel again.
static UIView* s_panelImage = nil;  // one reference
static QPointer<QWidget> s_panelOf;
static UIView* PanelView(QWidget* w) {
  return w && w->windowHandle() ? reinterpret_cast<UIView*>(w->windowHandle()->winId()) : nil;
}
void ocpnios_PanelImage(QWidget* w, const QSizeF& size);
void ocpnios_PanelPicture(QWidget* w) {
  ocpnios_PanelImage(nullptr, QSizeF());
  UIView* v = PanelView(w);
  if (!v) return;
  // What is on the screen now, kept by the system: drawing the panel once more took longer.
  s_panelImage = [[v snapshotViewAfterScreenUpdates:NO] retain];
  if (!s_panelImage) return;
  s_panelImage.userInteractionEnabled = NO;
  s_panelImage.layer.cornerRadius = v.layer.cornerRadius;
  s_panelImage.layer.masksToBounds = YES;
  s_panelImage.layer.borderWidth = v.layer.borderWidth;
  s_panelImage.layer.borderColor = v.layer.borderColor;
  s_panelOf = w;
}
void ocpnios_PanelImage(QWidget* w, const QSizeF& size) {
  if (size.isEmpty()) {
    if (UIView* old = PanelView(s_panelOf)) old.alpha = 1;
    [s_panelImage removeFromSuperview];
    [s_panelImage release];
    s_panelImage = nil;
    s_panelOf = nullptr;
    return;
  }
  UIView* v = PanelView(w);
  if (!v || !v.superview || !s_panelImage || s_panelOf != w) return;
  if (!s_panelImage.superview) {
    [v.superview insertSubview:s_panelImage aboveSubview:v];
    v.alpha = 0;
  }
  s_panelImage.frame = CGRectMake(v.frame.origin.x, v.frame.origin.y, size.width(), size.height());
}

// The screen as it was, shown for a moment over everything. The quick screen of the
// instrument panels (dashboard_prefs_ios.cpp) takes it as it closes and shows it while the
// plugin rebuilds the panels after Done: that work showed the chart half black for over
// a second under the half panel (B-20; the full-screen settings hide it).
// This file is built without ARC: s_snap and s_cover each hold one reference.
static UIView* s_snap = nil;
static UIWindow* s_cover = nil;
static UIWindowScene* ActiveScene() {
  for (UIScene* s in UIApplication.sharedApplication.connectedScenes)
    if ([s isKindOfClass:UIWindowScene.class] &&
        s.activationState == UISceneActivationStateForegroundActive)
      return (UIWindowScene*)s;
  return nil;
}
static void DropSnap() {
  [s_snap release];
  s_snap = nil;
}
// The screen without the view of `except` (the panel that is closing).
void ocpnios_SnapScreen(QWidget* except) {
  DropSnap();
  UIWindowScene* scene = ActiveScene();
  if (!scene) return;
  UIView* skip = except && except->windowHandle() ? (__bridge UIView*)(void*)except->winId() : nil;
  const CGRect bounds = scene.coordinateSpace.bounds;
  @autoreleasepool {
    UIGraphicsImageRenderer* r = [[UIGraphicsImageRenderer alloc] initWithBounds:bounds];
    UIImage* img = [r imageWithActions:^(UIGraphicsImageRendererContext*) {
      for (UIWindow* w in scene.windows) {
        if (w.hidden) continue;
        UIView* root = w.rootViewController.view ?: w;
        if (!skip) {
          [w drawViewHierarchyInRect:w.frame afterScreenUpdates:NO];
          continue;
        }
        for (UIView* v in root.subviews) {
          if (v.hidden || v == skip || [skip isDescendantOfView:v]) continue;
          [v drawViewHierarchyInRect:[v convertRect:v.bounds toView:nil] afterScreenUpdates:NO];
        }
      }
    }];
    [r release];
    s_snap = [[UIImageView alloc] initWithImage:img];
  }
}
UIViewController* ocpnios_CreateOverlayViewController();  // color_scheme.mm (OCI-82)
void ocpnios_CoverScreen() {
  UIWindowScene* scene = ActiveScene();
  if (s_cover || !s_snap || !scene) return;
  s_cover = [[UIWindow alloc] initWithWindowScene:scene];
  s_cover.windowLevel = UIWindowLevelAlert + 100;
  s_cover.userInteractionEnabled = NO;
  UIViewController* vc = ocpnios_CreateOverlayViewController();
  s_snap.frame = vc.view.bounds;
  s_snap.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
  [vc.view addSubview:s_snap];
  s_cover.rootViewController = vc;
  [vc release];
  s_cover.hidden = NO;
  DropSnap();
}
void ocpnios_UncoverScreen() {
  DropSnap();
  if (!s_cover) return;
  UIWindow* w = s_cover;  // this reference goes in the completion
  s_cover = nil;
  [UIView animateWithDuration:0.25
      animations:^{ w.alpha = 0; }
      completion:^(BOOL) {
        w.hidden = YES;
        [w release];  // the scene keeps no hidden window: this was the last reference
      }];
}

// A question with one text field, as an iOS alert; `done` gets the text after OK. A number gets
// the keypad with the decimal sign of the iOS region. `unit` stands behind the number, which then
// has at most two digits and two decimals; `clear` adds a red choice that gives an empty text.
static UIAlertController* s_testAsk = nil;  // own tests only
static std::function<void(QString)> s_testAskDone;
void ocpnios_AskText(const QString& title, const QString& message, const QString& value, bool number,
                     const QString& ok, const QString& cancel, std::function<void(QString)> done,
                     const QString& unit, const QString& clear) {
  UIAlertController* ac = [UIAlertController alertControllerWithTitle:title.toNSString()
                                                              message:message.isEmpty() ? nil : message.toNSString()
                                                       preferredStyle:UIAlertControllerStyleAlert];
  const QString start = value;
  [ac addTextFieldWithConfigurationHandler:^(UITextField* f) {
    f.text = start.toNSString();
    f.clearButtonMode = UITextFieldViewModeAlways;
    // On an iPad the number pad floats beside the field, over the title, and bright at night:
    // there the number side of the whole keyboard.
    const bool pad = UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad;
    f.keyboardType = !number ? UIKeyboardTypeDefault : pad ? UIKeyboardTypeNumbersAndPunctuation : UIKeyboardTypeDecimalPad;
    // A number is selected whole: the first digit replaces it (OCI-190).
    if (number && !start.isEmpty())
      [f addAction:[UIAction actionWithHandler:^(UIAction* a) {
           UITextField* tf = (UITextField*)a.sender;
           dispatch_async(dispatch_get_main_queue(), ^{
             tf.selectedTextRange = [tf textRangeFromPosition:tf.beginningOfDocument toPosition:tf.endOfDocument];
           });
         }]
          forControlEvents:UIControlEventEditingDidBegin];
    if (!unit.isEmpty()) {
      // The field of an alert does not grow with the largest text sizes: no larger than it holds.
      f.adjustsFontForContentSizeCategory = NO;
      f.font = [UIFont systemFontOfSize:std::min<CGFloat>(24, [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize)];
      UILabel* l = [[[UILabel alloc] init] autorelease];
      l.text = [@" " stringByAppendingString:unit.toNSString()];
      l.font = f.font;
      l.textColor = ocpnios_UiNight() ? [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1]
                                      : UIColor.secondaryLabelColor;
      f.rightView = l;
      f.rightViewMode = UITextFieldViewModeAlways;
    }
    if (!number) f.autocapitalizationType = UITextAutocapitalizationTypeSentences;
    if (ocpnios_UiLook() != kUiLight) f.keyboardAppearance = UIKeyboardAppearanceDark;
    if (ocpnios_UiNight())
      f.textColor = [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1];
  }];
  __block UIAlertController* self_ac = ac;  // not retained: the action lives as long as it
  UIAlertAction* yes = [UIAlertAction actionWithTitle:ok.toNSString()
                                                style:UIAlertActionStyleDefault
                                              handler:^(UIAlertAction*) {
                                                const QString t = QString::fromNSString(self_ac.textFields.firstObject.text);
                                                s_testAsk = nil;
                                                QTimer::singleShot(0, qApp, [done, t] { done(t); });
                                              }];
  [ac addAction:[UIAlertAction actionWithTitle:cancel.toNSString()
                                         style:UIAlertActionStyleCancel
                                       handler:^(UIAlertAction*) { s_testAsk = nil; }]];
  [ac addAction:yes];
  ac.preferredAction = yes;
  if (!clear.isEmpty())
    [ac addAction:[UIAlertAction actionWithTitle:clear.toNSString()
                                           style:UIAlertActionStyleDestructive
                                         handler:^(UIAlertAction*) {
                                           s_testAsk = nil;
                                           QTimer::singleShot(0, qApp, [done] { done(QString()); });
                                         }]];
  // No OK while the number has another form (two decimal signs, pasted text).
  if (!unit.isEmpty())
    [ac.textFields.firstObject addAction:[UIAction actionWithHandler:^(UIAction* a) {
                                 static const QRegularExpression form("^([0-9]{1,2}([.,][0-9]{0,2})?)?$");
                                 yes.enabled = form.match(QString::fromNSString(((UITextField*)a.sender).text)).hasMatch();
                               }]
                        forControlEvents:UIControlEventEditingChanged];
  s_testAsk = ac;
  s_testAskDone = done;
  Present(ac, nullptr);
}

// Own tests only (wr_progress_ios.cpp, "answer:"): types `text` in the open question and
// presses OK.
bool ocpnios_TestAnswer(const QString& text) {
  if (!s_testAsk) return false;
  // "=<text>": typed in the field, which stays open; the log says whether OK can be pressed.
  if (text.startsWith("=")) {
    UITextField* f = s_testAsk.textFields.firstObject;
    [f selectAll:nil];
    [f insertText:text.mid(1).toNSString()];
    NSLog(@"ocpnios test answer: '%@' OK %d", f.text, int(s_testAsk.actions[1].enabled));
    return true;
  }
  s_testAsk = nil;
  auto f = s_testAskDone;
  [TopController().presentingViewController dismissViewControllerAnimated:YES completion:nil];
  QTimer::singleShot(350, qApp, [f, text] { f(text); });
  return true;
}
