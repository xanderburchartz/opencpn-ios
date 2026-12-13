// The sheet of chart_info_ios.cpp: a UIKit popover next to the chart bar key on the iPad,
// which UIKit shows as a half-height sheet on the iPhone (design kaartbalk-info-14: one
// iOS presentation that adapts). Information only: a list of label and value rows,
// closed with × or by swiping down (iPhone) or a tap beside it (iPad).
//
// Dusk and night: red on black like the panels, no white or grey area and no dimming
// that would lighten the chart.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <QRect>
#include <QString>
#include <QStringList>

#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_UiNight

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

UIColor* NightRed(CGFloat alpha) {
  return [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:alpha];
}

}  // namespace

// iPad: a touch on the chart beside the popover closes it and still reaches the chart.
// UIKit's own tap-beside swallows that touch and every touch during the close
// animation, so a long press on another chart bar key right after it was lost (B-39).
// The chart view is a passthrough view of the popover; this recognizer sees the touch
// begin, closes the popover and never recognizes, so Qt gets the touch as usual.
@interface OcpnCloseOnTouch : UIGestureRecognizer <UIGestureRecognizerDelegate> {
 @public
  UIViewController* vc_;  // not retained: the controller removes this recognizer
}
@end

@implementation OcpnCloseOnTouch

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
  UIViewController* vc = vc_;
  if (vc && vc.presentingViewController && !vc.isBeingDismissed)
    [vc dismissViewControllerAnimated:YES completion:nil];
  self.state = UIGestureRecognizerStateFailed;
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g
    shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer*)other {
  return YES;
}

@end

// Rows: label, value, label, value, ... A row with an empty label continues the one above
// (more files).
@interface OcpnChartInfoController : UITableViewController {
 @public
  NSArray* rows_;
  NSString* title_;
  NSString* subtitle_;
  NSString* footer_;
  BOOL night_;
  OcpnCloseOnTouch* closer_;  // iPad popover only, see OcpnCloseOnTouch
}
@end

@implementation OcpnChartInfoController

- (void)dealloc {
  [self removeCloser];
  [rows_ release];
  [title_ release];
  [subtitle_ release];
  [footer_ release];
  [super dealloc];
}

- (UIColor*)textColor {
  return night_ ? NightRed(1) : UIColor.labelColor;
}
- (UIColor*)secondaryColor {
  return night_ ? NightRed(0.7) : UIColor.secondaryLabelColor;
}

- (void)close {
  [self dismissViewControllerAnimated:YES completion:nil];
}

- (void)removeCloser {
  if (!closer_) return;
  closer_->vc_ = nil;
  [closer_.view removeGestureRecognizer:closer_];
  [closer_ release];
  closer_ = nil;
}

- (void)viewDidDisappear:(BOOL)animated {
  [super viewDidDisappear:animated];
  [self removeCloser];
}

- (void)viewDidLoad {
  [super viewDidLoad];
  if (night_) {
    self.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    self.view.backgroundColor = UIColor.blackColor;
    self.tableView.backgroundColor = UIColor.blackColor;
    self.tableView.separatorColor = NightRed(0.25);
    self.view.tintColor = NightRed(1);
  }
  self.tableView.allowsSelection = NO;

  // Header: the name as title, type and scale beneath, × at the right.
  UIView* head = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, 320, 88)] autorelease];
  UILabel* t = [[[UILabel alloc] init] autorelease];
  t.text = title_;
  t.font = [UIFont systemFontOfSize:20 weight:UIFontWeightSemibold];
  t.textColor = [self textColor];
  t.numberOfLines = 2;
  t.lineBreakMode = NSLineBreakByTruncatingMiddle;
  t.adjustsFontForContentSizeCategory = YES;
  UILabel* s = [[[UILabel alloc] init] autorelease];
  s.text = subtitle_;
  s.font = [UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline];
  s.textColor = [self secondaryColor];
  // Night: UIKit's close button stays white, so a red xmark of the same size.
  UIButton* x;
  if (night_) {
    x = [UIButton buttonWithType:UIButtonTypeSystem];
    UIImageSymbolConfiguration* cfg =
        [UIImageSymbolConfiguration configurationWithPointSize:15 weight:UIImageSymbolWeightBold];
    [x setImage:[UIImage systemImageNamed:@"xmark" withConfiguration:cfg]
        forState:UIControlStateNormal];
    x.tintColor = NightRed(1);
    x.accessibilityLabel = [UIButton buttonWithType:UIButtonTypeClose].accessibilityLabel;
    [x.widthAnchor constraintEqualToConstant:30].active = YES;
    [x.heightAnchor constraintEqualToConstant:30].active = YES;
  } else {
    x = [UIButton buttonWithType:UIButtonTypeClose];
  }
  [x addTarget:self action:@selector(close) forControlEvents:UIControlEventTouchUpInside];
  for (UIView* v in @[ t, s, x ]) {
    v.translatesAutoresizingMaskIntoConstraints = NO;
    [head addSubview:v];
  }
  [NSLayoutConstraint activateConstraints:@[
    [x.topAnchor constraintEqualToAnchor:head.topAnchor constant:16],
    [x.trailingAnchor constraintEqualToAnchor:head.layoutMarginsGuide.trailingAnchor],
    [t.topAnchor constraintEqualToAnchor:head.topAnchor constant:18],
    [t.leadingAnchor constraintEqualToAnchor:head.layoutMarginsGuide.leadingAnchor],
    [t.trailingAnchor constraintLessThanOrEqualToAnchor:x.leadingAnchor constant:-8],
    [s.topAnchor constraintEqualToAnchor:t.bottomAnchor constant:2],
    [s.leadingAnchor constraintEqualToAnchor:t.leadingAnchor],
    [s.trailingAnchor constraintLessThanOrEqualToAnchor:head.layoutMarginsGuide.trailingAnchor],
  ]];
  self.tableView.tableHeaderView = head;
}

- (void)viewDidLayoutSubviews {
  [super viewDidLayoutSubviews];
  // The header's height from its labels (a two-line name).
  UIView* head = self.tableView.tableHeaderView;
  if (head) {
    CGRect f = head.frame;
    f.size.width = self.tableView.bounds.size.width;
    head.frame = f;
    [head layoutIfNeeded];
    CGFloat h = 0;
    for (UIView* v in head.subviews) h = MAX(h, CGRectGetMaxY(v.frame));
    h += 12;
    if (fabs(f.size.height - h) > 0.5) {
      f.size.height = h;
      head.frame = f;
      self.tableView.tableHeaderView = head;
    }
  }
  // iPad popover: as high as the rows need.
  const CGSize want = CGSizeMake(380, self.tableView.contentSize.height);
  if (!CGSizeEqualToSize(self.preferredContentSize, want) && want.height > 0)
    self.preferredContentSize = want;
}

- (NSInteger)tableView:(UITableView*)tv numberOfRowsInSection:(NSInteger)section {
  return (NSInteger)(rows_.count / 2);
}

- (NSString*)tableView:(UITableView*)tv titleForFooterInSection:(NSInteger)section {
  return footer_.length ? footer_ : nil;
}

- (void)tableView:(UITableView*)tv willDisplayFooterView:(UIView*)view forSection:(NSInteger)s {
  if (night_ && [view isKindOfClass:[UITableViewHeaderFooterView class]])
    ((UITableViewHeaderFooterView*)view).textLabel.textColor = [self secondaryColor];
}

- (UITableViewCell*)tableView:(UITableView*)tv cellForRowAtIndexPath:(NSIndexPath*)ip {
  NSString* label = rows_[ip.row * 2];
  NSString* value = rows_[ip.row * 2 + 1];
  // A file path is long: the value on its own line under the label, cut in the middle.
  // (An edition "12 / 0" is not a path.)
  const BOOL path = [value containsString:@" › "] ||
                    ([value containsString:@"/"] && ![value containsString:@" / "]);
  UITableViewCell* c = [[[UITableViewCell alloc]
        initWithStyle:path ? UITableViewCellStyleSubtitle : UITableViewCellStyleValue1
      reuseIdentifier:nil] autorelease];
  if (path && label.length == 0) {
    c.textLabel.text = value;
    c.textLabel.font = [UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
    c.textLabel.textColor = [self secondaryColor];
    c.textLabel.lineBreakMode = NSLineBreakByTruncatingMiddle;
  } else {
    c.textLabel.text = label.length ? label : value;
    c.textLabel.textColor = label.length ? [self textColor] : [self secondaryColor];
    if (label.length) {
      c.detailTextLabel.text = value;
      c.detailTextLabel.textColor = [self secondaryColor];
      c.detailTextLabel.lineBreakMode = NSLineBreakByTruncatingMiddle;
      if (path) c.detailTextLabel.font = [UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
    }
  }
  if (night_) c.backgroundColor = [UIColor colorWithRed:0.09 green:0.03 blue:0.03 alpha:1];
  return c;
}

@end

void ocpnios_ShowChartInfoSheet(const QString& title, const QString& subtitle,
                                const QStringList& rows, const QString& footer,
                                const QRect& anchor) {
  UIViewController* top = TopController();
  if (!top) return;
  // A long press while the previous popover is still closing (OcpnCloseOnTouch closed it
  // at the touch): UIKit drops a presentation during that animation (B-39). Show it once
  // the close is done.
  if (top.isBeingDismissed) {
    const QString t = title, st = subtitle, f = footer;
    const QStringList rw = rows;
    const QRect a = anchor;
    auto again = ^{ ocpnios_ShowChartInfoSheet(t, st, rw, f, a); };
    id<UIViewControllerTransitionCoordinator> tc = top.transitionCoordinator;
    if (tc)
      [tc animateAlongsideTransition:nil
                          completion:^(id<UIViewControllerTransitionCoordinatorContext>) {
                            dispatch_async(dispatch_get_main_queue(), again);
                          }];
    else
      dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC),
                     dispatch_get_main_queue(), again);
    return;
  }
  // A second long press while one is open: replace it.
  if ([top isKindOfClass:[OcpnChartInfoController class]]) {
    UIViewController* under = top.presentingViewController;
    [top dismissViewControllerAnimated:NO completion:nil];
    top = under;
    if (!top) return;
  }
  NSMutableArray* r = [NSMutableArray arrayWithCapacity:rows.size()];
  for (const QString& s : rows) [r addObject:s.toNSString()];

  OcpnChartInfoController* vc =
      [[[OcpnChartInfoController alloc] initWithStyle:UITableViewStyleInsetGrouped] autorelease];
  vc->rows_ = [r copy];
  vc->title_ = [title.toNSString() copy];
  vc->subtitle_ = [subtitle.toNSString() copy];
  vc->footer_ = [footer.toNSString() copy];
  vc->night_ = ocpnios_UiNight();
  if (!vc->night_)
    vc.overrideUserInterfaceStyle =
        ocpnios_UiLook() == kUiDark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;

  vc.modalPresentationStyle = UIModalPresentationPopover;
  UIPopoverPresentationController* pop = vc.popoverPresentationController;
  pop.sourceView = top.view;
  pop.sourceRect = CGRectMake(anchor.x(), anchor.y(), anchor.width(), anchor.height());
  pop.permittedArrowDirections = UIPopoverArrowDirectionDown | UIPopoverArrowDirectionUp;
  if (vc->night_) pop.backgroundColor = UIColor.blackColor;
  // iPhone: the popover becomes a sheet, half high, that can be pulled up.
  UISheetPresentationController* sheet = pop.adaptiveSheetPresentationController;
  sheet.detents = @[ UISheetPresentationControllerDetent.mediumDetent,
                     UISheetPresentationControllerDetent.largeDetent ];
  sheet.prefersGrabberVisible = YES;
  sheet.largestUndimmedDetentIdentifier = UISheetPresentationControllerDetentIdentifierMedium;

  if (top.traitCollection.horizontalSizeClass == UIUserInterfaceSizeClassRegular) {
    pop.passthroughViews = @[ top.view ];
    OcpnCloseOnTouch* c = [[OcpnCloseOnTouch alloc] initWithTarget:nil action:nil];
    c->vc_ = vc;
    c.cancelsTouchesInView = NO;
    c.delaysTouchesBegan = NO;
    c.delaysTouchesEnded = NO;
    c.delegate = c;
    [top.view addGestureRecognizer:c];
    vc->closer_ = c;
  }

  [[[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium] autorelease]
      impactOccurred];
  [top presentViewController:vc animated:YES completion:nil];
}
