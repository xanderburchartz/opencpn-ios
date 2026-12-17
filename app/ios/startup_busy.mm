// Bezig-melding tijdens het opstarten.
//
// Na het eerste venster duurt het opstarten op de iPad ~6,5 s (kaartdatabase, plugins,
// OnInitTimer; gemeten 10 nov 2026, iPad Pro 12,9" 4e gen.). Zonder teken van leven leek de
// app te hangen (Xander). Een eigen UIWindow boven de Qt-vensters met een draaiend
// wieltje en "OpenCPN wordt gestart…"; het wieltje is een Core Animation-animatie en
// draait dus ook als de hoofdthread bezig is. Weg zodra OnInitTimer klaar is.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#include <QApplication>
#include <QList>
#include <QPointer>
#include <QWidget>

#include "color_scheme.h"

// The night red of the glass buttons (glass_layer.mm, #d06060).
static UIColor* NightRedUI() {
  return [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1];
}

#if __has_feature(objc_arc)
#error "startup_busy.mm gaat uit van handmatig geheugenbeheer (geen ARC)"
#endif

UIViewController* ocpnios_CreateOverlayViewController();  // color_scheme.mm (OCI-82)

static UIWindow* s_busyWindow = nil;

void ocpnios_ShowStartupBusy() {
  if (s_busyWindow) return;
  UIWindowScene* scene = nil;
  for (UIScene* sc in [UIApplication sharedApplication].connectedScenes)
    if ([sc isKindOfClass:[UIWindowScene class]]) {
      scene = (UIWindowScene*)sc;
      break;
    }
  if (!scene) return;

  UIWindow* w = [[UIWindow alloc] initWithWindowScene:scene];
  w.windowLevel = UIWindowLevelAlert + 1;
  UIViewController* vc = [ocpnios_CreateOverlayViewController() autorelease];
  UIView* root = vc.view;
  root.backgroundColor = [UIColor systemGroupedBackgroundColor];

  UIActivityIndicatorView* spin = [[[UIActivityIndicatorView alloc]
      initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleLarge] autorelease];
  spin.translatesAutoresizingMaskIntoConstraints = NO;
  [spin startAnimating];
  [root addSubview:spin];

  NSString* lang = [NSLocale preferredLanguages].firstObject ?: @"en";
  UILabel* label = [[[UILabel alloc] init] autorelease];
  label.text = [lang hasPrefix:@"nl"] ? @"OpenCPN wordt gestart…" : @"Starting OpenCPN…";
  label.textColor = [UIColor secondaryLabelColor];
  label.font = [UIFont preferredFontForTextStyle:UIFontTextStyleBody];
  // Bij de grootste tekst op een kleine iPhone paste de regel niet en viel hij links en
  // rechts weg (B-50): binnen de marges blijven, zo nodig op twee regels.
  label.numberOfLines = 0;
  label.textAlignment = NSTextAlignmentCenter;
  label.translatesAutoresizingMaskIntoConstraints = NO;
  [root addSubview:label];

  [NSLayoutConstraint activateConstraints:@[
    [spin.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
    [spin.centerYAnchor constraintEqualToAnchor:root.centerYAnchor constant:-16],
    [label.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
    [label.topAnchor constraintEqualToAnchor:spin.bottomAnchor constant:16],
    [label.leadingAnchor constraintGreaterThanOrEqualToAnchor:root.layoutMarginsGuide.leadingAnchor],
    [label.trailingAnchor constraintLessThanOrEqualToAnchor:root.layoutMarginsGuide.trailingAnchor],
  ]];

  w.rootViewController = vc;
  w.hidden = NO;
  s_busyWindow = w;  // +1 van alloc
  // Meteen tonen: de hoofdthread gaat hierna een tijd door zonder de runloop.
  [CATransaction flush];
}

void ocpnios_HideStartupBusy() {
  if (!s_busyWindow) return;
  s_busyWindow.hidden = YES;
  [s_busyWindow release];
  s_busyWindow = nil;
}

// Bezig-melding tijdens werk op de hoofdthread (AbstractPlatform::ShowBusySpinner, o.a. het
// voorbereiden van een nieuwe ENC-kaart, 13 nov 2026). Klein, in het midden, over de app.
// Pas zichtbaar na 0,5 s: korte klussen (bijv. kaartcellen bij het scrollen) gaven anders
// steeds een flits "Bezig…" (Xander, 13 nov 2026). De hoofdthread is tijdens het werk
// bezet, dus geen timer: Core Animation laat het venster zelf na 0,5 s invagen; is het werk
// eerder klaar, dan gaat het weg voor het zichtbaar werd.
static UIWindow* s_hudWindow = nil;
static const double kHudDelay = 0.5;
static const double kHudFade = 0.2;
// Over a progress window: later. ENC Prepare shows and hides the spinner for each chart (about
// 0.7 s), so it flickered under the window the whole time (OCI-139); now only a chart that
// keeps the bar still for long brings it up.
static const double kHudDelayProgress = 3;
// Over a progress window the box is small, without text, under the window (see
// ocpnios_ShowBusyHud); these change it.
static UILabel* s_hudLabel = nil;
static UIActivityIndicatorView* s_hudSpin = nil;
static QPointer<QWidget> s_hudUnder;  // the box goes under it, not over the rows above
static NSString* s_hudDefault = nil;  // "Working..."
static NSString* s_hudText = nil;     // another text for this time (ocpnios_ShowBusyHudText)
static NSLayoutConstraint* s_hudW = nil;
static NSLayoutConstraint* s_hudH = nil;
static NSLayoutConstraint* s_hudY = nil;

static UIWindow* MakeHudWindow() {
  UIWindowScene* scene = nil;
  for (UIScene* sc in [UIApplication sharedApplication].connectedScenes)
    if ([sc isKindOfClass:[UIWindowScene class]]) {
      scene = (UIWindowScene*)sc;
      break;
    }
  if (!scene) return nil;

  UIWindow* w = [[UIWindow alloc] initWithWindowScene:scene];
  w.windowLevel = UIWindowLevelAlert + 1;
  w.backgroundColor = [UIColor clearColor];
  w.userInteractionEnabled = NO;
  UIViewController* vc = [ocpnios_CreateOverlayViewController() autorelease];
  UIView* root = vc.view;
  root.backgroundColor = [UIColor clearColor];

  UIVisualEffectView* box = [[[UIVisualEffectView alloc]
      initWithEffect:[UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemMaterial]] autorelease];
  box.layer.cornerRadius = 14;
  box.layer.masksToBounds = YES;
  box.translatesAutoresizingMaskIntoConstraints = NO;
  [root addSubview:box];

  UIActivityIndicatorView* spin = [[[UIActivityIndicatorView alloc]
      initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleLarge] autorelease];
  spin.translatesAutoresizingMaskIntoConstraints = NO;
  [spin startAnimating];
  [box.contentView addSubview:spin];

  NSString* lang = [NSLocale preferredLanguages].firstObject ?: @"en";
  UILabel* label = [[[UILabel alloc] init] autorelease];
  label.text = [lang hasPrefix:@"nl"] ? @"Bezig…" : @"Working…";
  label.textColor = [UIColor secondaryLabelColor];
  label.font = [UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline];
  label.translatesAutoresizingMaskIntoConstraints = NO;
  [box.contentView addSubview:label];

  [NSLayoutConstraint activateConstraints:@[
    [box.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
    s_hudY = [box.centerYAnchor constraintEqualToAnchor:root.centerYAnchor],
    s_hudW = [box.widthAnchor constraintEqualToConstant:140],
    s_hudH = [box.heightAnchor constraintEqualToConstant:120],
    [spin.centerXAnchor constraintEqualToAnchor:box.centerXAnchor],
    [spin.topAnchor constraintEqualToAnchor:box.topAnchor constant:28],
    [label.centerXAnchor constraintEqualToAnchor:box.centerXAnchor],
    [label.topAnchor constraintEqualToAnchor:spin.bottomAnchor constant:14],
  ]];
  s_hudSpin = spin;
  s_hudLabel = label;  // kept by its superview, as the constraints by their views
  s_hudDefault = [label.text copy];
  w.rootViewController = vc;
  return w;
}

void ocpnios_ShowBusyHud() {
  if (s_busyWindow) return;
  if (!s_hudWindow) s_hudWindow = MakeHudWindow();  // eenmalig, daarna hergebruikt
  if (!s_hudWindow) return;
  if (!s_hudWindow.hidden) return;
  // Over a progress window (ENC Prepare makes each chart's SENC with the busy spinner): a
  // small box without text under it, not over its text (5 Dec 2026). The spinner stays: when
  // the main thread hangs it is the one thing that still moves, the bar does not.
  QWidget* progress = nullptr;
  for (QWidget* w : QApplication::topLevelWidgets())
    if (w->isVisible() && w->property("ocpnios_progress").toBool()) progress = w;
  const CGFloat height = s_hudWindow.bounds.size.height;
  if (progress) {
    const QRect g = progress->frameGeometry();
    const CGFloat side = 64, gap = 12;
    CGFloat y = g.bottom() + gap + side / 2;
    if (y + side / 2 > height) y = g.top() - gap - side / 2;  // no room under it
    s_hudY.constant = y - height / 2;
    s_hudW.constant = side;
    s_hudH.constant = side;
    s_hudLabel.hidden = YES;
  } else {
    s_hudY.constant = 0;
    if (s_hudUnder && s_hudUnder->isVisible()) {
      // Under that widget: on an iPad the sheet is short and the middle of the screen was
      // on its rows (OCI-220). In the middle if there is no room under it.
      const CGFloat half = 60, gap = 16;
      const CGFloat y = s_hudUnder->mapToGlobal(QPoint(0, s_hudUnder->height())).y() + gap + half;
      if (y + half <= height) s_hudY.constant = y - height / 2;
    }
    s_hudLabel.text = s_hudText ?: s_hudDefault;
    // Wider for a longer text than "Working...".
    s_hudW.constant = MAX(140, ceil([s_hudLabel intrinsicContentSize].width) + 48);
    s_hudH.constant = 120;
    s_hudLabel.hidden = NO;
  }

  // Niet de laag van het UIWindow zelf (de wortel van zijn context): een animatie daarop
  // werd niet getoond. De inhoud van het venster laten invagen.
  CALayer* layer = s_hudWindow.rootViewController.view.layer;
  layer.opacity = 0;  // eindwaarde zonder animatie: onzichtbaar
  CABasicAnimation* fade = [CABasicAnimation animationWithKeyPath:@"opacity"];
  fade.fromValue = @0.0;
  fade.toValue = @1.0;
  fade.beginTime = CACurrentMediaTime() + (progress ? kHudDelayProgress : kHudDelay);
  fade.duration = kHudFade;
  fade.fillMode = kCAFillModeForwards;  // na het invagen zichtbaar blijven
  fade.removedOnCompletion = NO;
  [layer addAnimation:fade forKey:@"ocpnios_hud"];
  // The app's own look, not the system's (it was a light box at night): dark from Dark
  // on, and the night red at dusk and night, as the glass buttons (glass_layer.mm).
  const int look = ocpnios_UiLook();
  s_hudWindow.overrideUserInterfaceStyle =
      look == kUiLight ? UIUserInterfaceStyleLight : UIUserInterfaceStyleDark;
  s_hudSpin.color = ocpnios_UiNight() ? NightRedUI() : nil;
  s_hudLabel.textColor = ocpnios_UiNight() ? NightRedUI() : [UIColor secondaryLabelColor];
  s_hudWindow.hidden = NO;
  // Opmaak nu doen: de hoofdthread rekent hierna door en komt niet aan de normale
  // layoutronde toe; zonder dit had het vak nog geen maat en bleef het onzichtbaar.
  [s_hudWindow layoutIfNeeded];
  // The flush also displays Qt's own layers, and Qt then paints its windows right here,
  // in the middle of the caller's work. OpenCPN calls the busy spinner halfway through
  // changes: WayPointmanGui::ProcessIcons shows it after deleting the mark icons and
  // before the marks are told to reload them, so a route on the chart was drawn with
  // deleted icons (crash in RoutePointGui::DrawGL after Options > Done, 27 Nov 2026).
  // Only the indicator goes on screen now; Qt paints again once the work is done.
  QList<QWidget*> paused;
  for (QWidget* w : QApplication::topLevelWidgets())
    if (w->isVisible() && w->updatesEnabled()) {
      w->setUpdatesEnabled(false);
      paused.append(w);
    }
  [CATransaction flush];
  for (QWidget* w : paused) w->setUpdatesEnabled(true);
}

void ocpnios_HideBusyHud() {
  if (!s_hudWindow || s_hudWindow.hidden) return;
  [s_hudWindow.rootViewController.view.layer removeAnimationForKey:@"ocpnios_hud"];
  s_hudWindow.hidden = YES;
}

// The same box with another text, for work of which the user knows what it is (the chart
// catalogue being read, OCI-220), under `under` if given.
void ocpnios_ShowBusyHudText(const QString& text, QWidget* under) {
  s_hudText = text.toNSString();
  s_hudUnder = under;
  if (s_hudWindow && !s_hudWindow.hidden) {
    s_hudLabel.text = s_hudText;
    [CATransaction flush];
  } else {
    ocpnios_ShowBusyHud();
  }
  s_hudText = nil;
  s_hudUnder = nullptr;
}
