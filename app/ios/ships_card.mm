// The card "Ships" and the popup at a ship (ships_ios.cpp, OCI-183 version E), in UIKit.
// Both float over the chart, which stays usable around them: views of their own, placed
// right above the chart window's view, so an OpenCPN window opened later (the target's
// info) comes over them. Day follows the system; dusk and night are red on black, as the
// other sheets (chart_info_sheet.mm).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <algorithm>

#include <QApplication>
#include <QWidget>
#include <QWindow>

#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_UiNight
#include "ships_ios.h"

QWidget* ocpnios_MainWindowWidget();  // below

namespace {

UIColor* NightRed(CGFloat alpha) {
  return [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:alpha];
}
bool Night() { return ocpnios_UiNight(); }
UIColor* Text() { return Night() ? NightRed(1) : UIColor.labelColor; }
UIColor* Secondary() { return Night() ? NightRed(0.7) : UIColor.secondaryLabelColor; }
UIColor* Background() { return Night() ? UIColor.blackColor : UIColor.systemBackgroundColor; }
UIColor* Fill() {
  return Night() ? [UIColor colorWithRed:0.47 green:0.23 blue:0.23 alpha:0.30]
                 : UIColor.tertiarySystemFillColor;
}
UIColor* Separator() { return Night() ? NightRed(0.25) : UIColor.separatorColor; }
UIColor* AlarmText() {
  return Night() ? [UIColor colorWithRed:1 green:0.42 blue:0.38 alpha:1] : UIColor.systemRedColor;
}
UIColor* AlarmFill() {
  return Night() ? [UIColor colorWithRed:0.45 green:0.08 blue:0.06 alpha:0.6]
                 : [UIColor colorWithRed:1 green:0.93 blue:0.92 alpha:1];
}
UIColor* Accent() {
  if (Night()) return NightRed(1);
  return ocpnios_UiLook() == kUiDark ? [UIColor colorWithRed:0.04 green:0.52 blue:1 alpha:1]
                                     : [UIColor colorWithRed:0 green:0.48 blue:1 alpha:1];
}
UIUserInterfaceStyle UiStyle() {
  return ocpnios_UiLook() == kUiLight ? UIUserInterfaceStyleLight : UIUserInterfaceStyleDark;
}

NSString* N(const QString& s) { return s.toNSString(); }

// The chart window's view and the view it lies in.
UIView* ChartView() {
  QWidget* w = ocpnios_MainWindowWidget();
  if (!w || !w->windowHandle()) return nil;
  return reinterpret_cast<UIView*>(w->windowHandle()->winId());
}

void PutAboveChart(UIView* v) {
  UIView* chart = ChartView();
  UIView* host = chart.superview;
  if (!host) return;
  if (v.superview != host) {
    [v removeFromSuperview];
    [host insertSubview:v aboveSubview:chart];
    return;
  }
  // Qt can bring the chart window to the front: stay right above it.
  NSArray* subs = host.subviews;
  const NSUInteger ci = [subs indexOfObject:chart], vi = [subs indexOfObject:v];
  if (ci != NSNotFound && vi != NSNotFound && vi < ci) [host insertSubview:v aboveSubview:chart];
}

UIButton* RoundButton(NSString* symbol, NSString* label) {
  UIButton* b = [UIButton buttonWithType:UIButtonTypeSystem];
  UIImageSymbolConfiguration* cfg =
      [UIImageSymbolConfiguration configurationWithPointSize:15 weight:UIImageSymbolWeightSemibold];
  [b setImage:[UIImage systemImageNamed:symbol withConfiguration:cfg] forState:UIControlStateNormal];
  b.accessibilityLabel = label;
  b.layer.cornerRadius = 18;
  return b;
}

UILabel* Label(CGFloat size, UIFontWeight weight) {
  UILabel* l = [[[UILabel alloc] init] autorelease];
  l.font = [UIFont systemFontOfSize:size weight:weight];
  l.adjustsFontSizeToFitWidth = YES;
  l.minimumScaleFactor = 0.75;
  return l;
}

}  // namespace

// ---------------------------------------------------------------------------------------
// A row of the card: the colour of the ship, its name with distance and speed, and on the
// right the CPA with its time.

@interface OcpnShipCell : UITableViewCell {
 @public
  CAShapeLayer* mark_;
  UILabel* name_;
  UILabel* detail_;
  UILabel* cpa_;
  UILabel* tcpa_;
  UIView* alarmBg_;  // at night red text alone does not stand out
}
@end

@implementation OcpnShipCell

- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString*)rid {
  self = [super initWithStyle:style reuseIdentifier:rid];
  if (!self) return nil;
  mark_ = [[CAShapeLayer alloc] init];
  UIBezierPath* p = [UIBezierPath bezierPath];
  [p moveToPoint:CGPointMake(9, 0)];
  [p addLineToPoint:CGPointMake(18, 20)];
  [p addLineToPoint:CGPointMake(0, 20)];
  [p closePath];
  mark_.path = p.CGPath;
  mark_.lineWidth = 1;
  [self.contentView.layer addSublayer:mark_];
  name_ = [Label(17, UIFontWeightSemibold) retain];
  detail_ = [Label(15, UIFontWeightRegular) retain];
  cpa_ = [Label(17, UIFontWeightRegular) retain];
  tcpa_ = [Label(15, UIFontWeightRegular) retain];
  cpa_.textAlignment = NSTextAlignmentRight;
  tcpa_.textAlignment = NSTextAlignmentRight;
  name_.adjustsFontSizeToFitWidth = NO;
  name_.lineBreakMode = NSLineBreakByTruncatingTail;
  alarmBg_ = [[UIView alloc] init];
  alarmBg_.layer.cornerRadius = 10;
  alarmBg_.hidden = YES;
  [self.contentView addSubview:alarmBg_];
  for (UILabel* l in @[ name_, detail_, cpa_, tcpa_ ]) [self.contentView addSubview:l];
  self.accessoryType = UITableViewCellAccessoryDisclosureIndicator;
  return self;
}

- (void)dealloc {
  [mark_ release];
  [name_ release];
  [detail_ release];
  [cpa_ release];
  [tcpa_ release];
  [alarmBg_ release];
  [super dealloc];
}

- (void)layoutSubviews {
  [super layoutSubviews];
  const CGRect b = self.contentView.bounds;
  const CGFloat right = 100;  // CPA and time
  mark_.frame = CGRectMake(16, (b.size.height - 20) / 2, 18, 20);
  const CGFloat x = 48, w = b.size.width - x - right - 8;
  name_.frame = CGRectMake(x, 10, w, 22);
  detail_.frame = CGRectMake(x, 34, w + right, 20);
  cpa_.frame = CGRectMake(b.size.width - right, 10, right - 4, 22);
  tcpa_.frame = CGRectMake(b.size.width - right, 34, right - 4, 20);
  alarmBg_.frame = CGRectMake(b.size.width - right - 8, 6, right + 6, b.size.height - 12);
  // The detail line may run under the CPA's time only where that is empty.
  if (tcpa_.text.length) detail_.frame = CGRectMake(x, 34, w, 20);
}

@end

// ---------------------------------------------------------------------------------------
// The card.

@interface OcpnShipsCard : UIView <UITableViewDataSource, UITableViewDelegate, UITextFieldDelegate> {
 @public
  UILabel* title_;
  UIButton* more_;
  UIButton* close_;
  UISearchTextField* search_;
  UITableView* table_;
  UILabel* empty_;
  UILabel* footer_;
  std::vector<OcpniosShipRow> rows_;
  OcpniosShipTexts texts_;
  NSString* signature_;
  CGFloat keyboard_;  // top of the keyboard in the host, 0 without
}
- (void)apply;
@end

// The glass behind the controls on the chart (glass_layer.mm), outside `skip`.
static void CollectGlass(UIView* v, UIView* skip, NSMutableArray<UIView*>* out, int depth) {
  for (UIView* c in v.subviews) {
    if (c == skip || c.hidden || c.alpha < 0.05) continue;
    if ([c isKindOfClass:[UIVisualEffectView class]])
      [out addObject:c];
    else if (depth < 4)
      CollectGlass(c, skip, out, depth + 1);
  }
}

@implementation OcpnShipsCard

- (instancetype)initWithFrame:(CGRect)f {
  self = [super initWithFrame:f];
  if (!self) return nil;
  self.layer.cornerRadius = 26;
  self.layer.shadowOpacity = 0.18;
  self.layer.shadowRadius = 18;
  self.layer.shadowOffset = CGSizeMake(0, 6);
  title_ = [Label(28, UIFontWeightBold) retain];
  title_.adjustsFontSizeToFitWidth = NO;
  more_ = [RoundButton(@"ellipsis", @"") retain];
  more_.showsMenuAsPrimaryAction = YES;
  // The order of the sketch, also when the menu opens upwards.
  more_.preferredMenuElementOrder = UIContextMenuConfigurationElementOrderFixed;
  close_ = [RoundButton(@"xmark", [UIButton buttonWithType:UIButtonTypeClose].accessibilityLabel)
      retain];
  [close_ addTarget:self action:@selector(closeTapped) forControlEvents:UIControlEventTouchUpInside];
  search_ = [[UISearchTextField alloc] init];
  search_.delegate = self;
  search_.returnKeyType = UIReturnKeyDone;
  search_.autocorrectionType = UITextAutocorrectionTypeNo;
  search_.autocapitalizationType = UITextAutocapitalizationTypeAllCharacters;
  [search_ addTarget:self action:@selector(searchChanged) forControlEvents:UIControlEventEditingChanged];
  table_ = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain];
  table_.dataSource = self;
  table_.delegate = self;
  table_.rowHeight = 64;
  table_.backgroundColor = UIColor.clearColor;
  table_.separatorInset = UIEdgeInsetsMake(0, 48, 0, 0);
  table_.tableFooterView = [[[UIView alloc] init] autorelease];
  empty_ = [Label(17, UIFontWeightRegular) retain];
  empty_.textAlignment = NSTextAlignmentCenter;
  footer_ = [Label(13, UIFontWeightRegular) retain];
  footer_.textAlignment = NSTextAlignmentCenter;
  for (UIView* v in @[ title_, more_, close_, search_, table_, empty_, footer_ ]) [self addSubview:v];
  [[NSNotificationCenter defaultCenter] addObserver:self
                                           selector:@selector(keyboard:)
                                               name:UIKeyboardWillChangeFrameNotification
                                             object:nil];
  return self;
}

- (void)dealloc {
  [[NSNotificationCenter defaultCenter] removeObserver:self];
  [title_ release];
  [more_ release];
  [close_ release];
  [search_ release];
  [table_ release];
  [empty_ release];
  [footer_ release];
  [signature_ release];
  [super dealloc];
}

- (void)keyboard:(NSNotification*)n {
  if (!self.superview) return;
  CGRect kb = [n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue];
  kb = [self.superview convertRect:kb fromView:nil];
  keyboard_ = (kb.origin.y < self.superview.bounds.size.height - 1) ? kb.origin.y : 0;
  [self place];
}

- (void)closeTapped {
  [search_ resignFirstResponder];
  search_.text = @"";
  [self removeFromSuperview];
  ocpnios_ShipsCardClosed();
}

- (void)searchChanged {
  ocpnios_ShipsSearch(QString::fromNSString(search_.text ?: @""));
}

- (BOOL)textFieldShouldReturn:(UITextField*)tf {
  [tf resignFirstResponder];
  return YES;
}

// Where the card goes: bottom left on the iPad, along the bottom on an iPhone, on the right
// of an iPhone on its side; as high as its rows need.
- (void)place {
  UIView* host = self.superview;
  if (!host) return;
  const CGRect b = host.bounds;
  const UIEdgeInsets s = host.safeAreaInsets;
  const CGFloat m = 12;
  // An iPad (also in a split view of some width); an iPhone on its side is wide but low.
  const BOOL wide = b.size.width >= 700 && b.size.height >= 600;
  const BOOL landscape = !wide && b.size.width > b.size.height;
  const CGFloat w = wide ? 380 : landscape ? MIN(420, b.size.width - s.left - s.right - 2 * m)
                                           : b.size.width - s.left - s.right - 2 * m;
  const CGFloat head = 132, foot = 34;
  const CGFloat want = head + MAX((CGFloat)rows_.size(), (CGFloat)2) * table_.rowHeight + foot;
  CGFloat bottom = b.size.height - MAX(s.bottom, m) - (wide ? 12 : 0);
  if (keyboard_ > 0) bottom = MIN(bottom, keyboard_ - m);
  // On its side the card stands right, under the North and GPS buttons.
  const CGFloat top = landscape ? MAX(s.top, m) + 56 : MAX(s.top, m);
  const CGFloat maxh = wide ? MIN(600, (bottom - top) * 0.75) : landscape ? bottom - top
                                                                         : (bottom - top) * 0.55;
  const CGFloat h = MIN(want, MAX(keyboard_ > 0 ? 180 : 240, maxh));
  CGFloat x = landscape ? b.size.width - s.right - m - w : s.left + m + (wide ? 4 : 0);
  CGRect f = CGRectMake(x, MAX(top, bottom - h), w, MIN(h, bottom - top));
  // The card covers no control on the chart (the toolbar of an iPad on its side, the
  // SOG/COG box of an iPhone): it goes below such a control, beside it or above it, as
  // long as enough rows still fit; otherwise it stays where it is.
  NSMutableArray<UIView*>* glass = [NSMutableArray array];
  CollectGlass(host, self, glass, 0);
  const CGFloat least = head + 2 * table_.rowHeight + foot;
  const CGFloat right = b.size.width - s.right - m;
  for (int pass = 0; pass < 2; ++pass) {
    for (UIView* v in glass) {
      const CGRect c = [v convertRect:v.bounds toView:host];
      if (!CGRectIntersectsRect(CGRectInset(f, 1, 1), c)) continue;
      const CGFloat beside = right - CGRectGetMaxX(c) - m;
      if (CGRectGetMaxY(f) - CGRectGetMaxY(c) - m >= least) {
        f.size.height = CGRectGetMaxY(f) - CGRectGetMaxY(c) - m;
        f.origin.y = CGRectGetMaxY(c) + m;
      } else if (beside >= MIN(f.size.width, 300)) {
        // Beside it, narrower if need be (an iPhone: beside the toolbar).
        f.origin.x = CGRectGetMaxX(c) + m;
        f.size.width = MIN(f.size.width, beside);
      } else if (CGRectGetMinY(c) - m - top >= least) {
        const CGFloat low = CGRectGetMinY(c) - m;
        f.size.height = MIN(f.size.height, low - top);
        f.origin.y = low - f.size.height;
      }
    }
  }
  self.frame = f;
  [self setNeedsLayout];
}

- (void)layoutSubviews {
  [super layoutSubviews];
  const CGRect b = self.bounds;
  const CGFloat p = 20;
  close_.frame = CGRectMake(b.size.width - p - 36, 18, 36, 36);
  more_.frame = CGRectMake(b.size.width - p - 36 - 10 - 36, 18, 36, 36);
  title_.frame = CGRectMake(p, 18, more_.frame.origin.x - p - 8, 36);
  search_.frame = CGRectMake(p, 66, b.size.width - 2 * p, 40);
  const CGFloat ty = 118;
  footer_.frame = CGRectMake(p, b.size.height - 30, b.size.width - 2 * p, 20);
  table_.frame = CGRectMake(0, ty, b.size.width, b.size.height - ty - 34);
  empty_.frame = table_.frame;
  self.layer.shadowPath = [UIBezierPath bezierPathWithRoundedRect:b cornerRadius:26].CGPath;
}

- (UIMenu*)menu {
  const OcpniosShipTexts& t = texts_;
  NSMutableArray* sorts = [NSMutableArray array];
  QString current;
  for (size_t i = 0; i < t.sort_keys.size(); i++) {
    const int key = t.sort_keys[i];
    UIAction* a = [UIAction actionWithTitle:N(t.sort_fields[(int)i])
                                      image:nil
                                 identifier:nil
                                    handler:^(UIAction*) { ocpnios_ShipsSort(key); }];
    if (key == t.sort_key) {
      a.state = UIMenuElementStateOn;
      current = t.sort_fields[(int)i];
    }
    if (Night()) a.attributes |= UIMenuElementAttributesDestructive;
    [sorts addObject:a];
  }
  const int cur = t.sort_key;
  UIAction* rev = [UIAction actionWithTitle:N(t.reverse)
                                      image:[UIImage systemImageNamed:@"arrow.up.arrow.down"]
                                 identifier:nil
                                    handler:^(UIAction*) { ocpnios_ShipsSort(cur); }];
  rev.state = t.sort_reverse ? UIMenuElementStateOn : UIMenuElementStateOff;
  if (Night()) rev.attributes |= UIMenuElementAttributesDestructive;
  UIMenu* sortMenu = [UIMenu menuWithTitle:N(t.sort_by)
                                     image:[UIImage systemImageNamed:@"arrow.up.arrow.down"]
                                identifier:nil
                                   options:0
                                  children:@[
                                    [UIMenu menuWithTitle:@""
                                                    image:nil
                                               identifier:nil
                                                  options:UIMenuOptionsDisplayInline
                                                 children:sorts],
                                    rev
                                  ]];
  sortMenu.subtitle = N(current);

  const bool autoOn = t.auto_sort_on;
  UIAction* autoSort = [UIAction actionWithTitle:N(t.auto_sort)
                                           image:nil
                                      identifier:nil
                                         handler:^(UIAction*) { ocpnios_ShipsAutoSort(!autoOn); }];
  autoSort.state = autoOn ? UIMenuElementStateOn : UIMenuElementStateOff;

  NSMutableArray* ranges = [NSMutableArray array];
  std::vector<int> rs = t.ranges;
  if (std::find(rs.begin(), rs.end(), t.range) == rs.end()) {
    rs.push_back(t.range);
    std::sort(rs.begin(), rs.end());
  }
  NSString* unit = N(t.range_unit);
  NSString* currentRange = nil;
  for (int r : rs) {
    NSString* title = [NSString stringWithFormat:@"%d %@", r, unit];
    UIAction* a = [UIAction actionWithTitle:title
                                      image:nil
                                 identifier:nil
                                    handler:^(UIAction*) { ocpnios_ShipsRange(r); }];
    if (r == t.range) {
      a.state = UIMenuElementStateOn;
      currentRange = title;
    }
    if (Night()) a.attributes |= UIMenuElementAttributesDestructive;
    [ranges addObject:a];
  }
  UIMenu* rangeMenu = [UIMenu menuWithTitle:N(t.limit_range)
                                      image:[UIImage systemImageNamed:@"scope"]
                                 identifier:nil
                                    options:0
                                   children:ranges];
  rangeMenu.subtitle = currentRange;

  UIAction* show = [UIAction actionWithTitle:N(t.show_tracks)
                                       image:[UIImage systemImageNamed:@"point.topleft.down.to.point.bottomright.curvepath"]
                                  identifier:nil
                                     handler:^(UIAction*) { ocpnios_ShipsAllTracks(true); }];
  UIAction* hide = [UIAction actionWithTitle:N(t.hide_tracks)
                                       image:[UIImage systemImageNamed:@"eye.slash"]
                                  identifier:nil
                                     handler:^(UIAction*) { ocpnios_ShipsAllTracks(false); }];
  for (UIMenuElement* e in @[ autoSort, show, hide ])
    if (Night()) ((UIAction*)e).attributes |= UIMenuElementAttributesDestructive;
  return [UIMenu menuWithTitle:@""
                      children:@[
                        [UIMenu menuWithTitle:@""
                                        image:nil
                                   identifier:nil
                                      options:UIMenuOptionsDisplayInline
                                     children:@[ sortMenu, autoSort, rangeMenu ]],
                        [UIMenu menuWithTitle:@""
                                        image:nil
                                   identifier:nil
                                      options:UIMenuOptionsDisplayInline
                                     children:@[ show, hide ]]
                      ]];
}

- (void)apply {
  self.overrideUserInterfaceStyle = UiStyle();
  self.backgroundColor = Background();
  self.layer.borderWidth = Night() ? 1 : 0;
  self.layer.borderColor = NightRed(0.35).CGColor;
  self.layer.shadowOpacity = Night() ? 0 : 0.18;
  title_.text = N(texts_.title);
  title_.textColor = Text();
  search_.placeholder = N(texts_.search);
  search_.textColor = Text();
  search_.tintColor = Accent();
  search_.backgroundColor = Fill();
  if (Night())
    search_.attributedPlaceholder = [[[NSAttributedString alloc]
        initWithString:N(texts_.search)
            attributes:@{NSForegroundColorAttributeName : NightRed(0.6)}] autorelease];
  search_.leftView.tintColor = Secondary();
  for (UIButton* b in @[ more_, close_ ]) {
    b.backgroundColor = Fill();
    b.tintColor = Night() ? NightRed(1) : UIColor.secondaryLabelColor;
  }
  more_.accessibilityLabel = N(texts_.sort_by);
  more_.menu = [self menu];
  table_.separatorColor = Separator();
  empty_.text = N(texts_.empty);
  empty_.textColor = Secondary();
  footer_.textColor = Secondary();
}

- (void)setRows:(const std::vector<OcpniosShipRow>&)rows texts:(const OcpniosShipTexts&)texts {
  QString sig = texts.count;
  for (const auto& r : rows)
    sig += QString("|%1%2%3%4%5%6").arg(r.mmsi).arg(r.name, r.detail, r.cpa, r.tcpa).arg(r.alarm) +
           r.colour.name();
  sig += QString::number(ocpnios_UiLook());
  footer_.text = N(texts.count);
  const BOOL changed = ![signature_ isEqualToString:N(sig)];
  if (!changed) return;
  [signature_ release];
  signature_ = [N(sig) copy];
  const size_t before = rows_.size();
  rows_ = rows;
  empty_.hidden = !rows_.empty();
  [table_ reloadData];
  if (before != rows_.size()) [self place];
}

- (NSInteger)tableView:(UITableView*)tv numberOfRowsInSection:(NSInteger)s {
  return (NSInteger)rows_.size();
}

- (UITableViewCell*)tableView:(UITableView*)tv cellForRowAtIndexPath:(NSIndexPath*)ip {
  OcpnShipCell* c = (OcpnShipCell*)[tv dequeueReusableCellWithIdentifier:@"ship"];
  if (!c) c = [[[OcpnShipCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"ship"] autorelease];
  if ((size_t)ip.row >= rows_.size()) return c;
  const OcpniosShipRow& r = rows_[ip.row];
  c.backgroundColor = UIColor.clearColor;
  c.tintColor = Secondary();
  UIView* sel = [[[UIView alloc] init] autorelease];
  sel.backgroundColor = Fill();
  c.selectedBackgroundView = sel;
  c->name_.text = N(r.name);
  c->name_.textColor = Text();
  c->detail_.text = N(r.detail);
  c->detail_.textColor = Secondary();
  c->cpa_.text = N(r.cpa);
  c->tcpa_.text = N(r.tcpa);
  c->cpa_.font = [UIFont systemFontOfSize:17 weight:r.alarm ? UIFontWeightSemibold : UIFontWeightRegular];
  c->cpa_.textColor = r.alarm ? AlarmText() : (r.cpa == QString::fromUtf8("–") ? Secondary() : Text());
  c->tcpa_.textColor = r.alarm ? AlarmText() : Secondary();
  c->alarmBg_.hidden = !(r.alarm && Night());
  c->alarmBg_.backgroundColor = AlarmFill();
  c->mark_.fillColor = [UIColor colorWithRed:r.colour.redF() green:r.colour.greenF() blue:r.colour.blueF() alpha:1].CGColor;
  c->mark_.strokeColor = (Night() ? NightRed(0.6) : UIColor.labelColor).CGColor;
  c.accessibilityLabel = [NSString stringWithFormat:@"%@, %@, CPA %@ %@", N(r.name), N(r.detail), N(r.cpa), N(r.tcpa)];
  [c setNeedsLayout];
  return c;
}

- (void)tableView:(UITableView*)tv didSelectRowAtIndexPath:(NSIndexPath*)ip {
  [tv deselectRowAtIndexPath:ip animated:YES];
  if ((size_t)ip.row >= rows_.size()) return;
  [search_ resignFirstResponder];
  ocpnios_ShipsPick(rows_[ip.row].mmsi);
}

@end

// ---------------------------------------------------------------------------------------
// The popup at a ship.

@interface OcpnShipPopup : UIView {
 @public
  int mmsi_;
  UILabel* name_;
  UILabel* sub_;
  UIButton* close_;
  UIView* cpaBox_;
  UILabel* cpa_;
  UILabel* cpaLabel_;
  UILabel* val_[3];
  UILabel* lab_[3];
  UIButton* tiles_[4];
  UIView* line_;
  UILabel* mmsiLabel_;
  UILabel* mmsi_text_;
  UIButton* copy_;
  UIView* arrow_;    // in the host, under the popup
  CAShapeLayer* arrowShape_;
  UIView* ring_;     // around the ship
  NSString* copied_;
  BOOL track_;
}
@end

@implementation OcpnShipPopup

static const CGFloat kW = 340, kH = 352, kP = 20;

- (instancetype)initWithFrame:(CGRect)f {
  self = [super initWithFrame:CGRectMake(0, 0, kW, kH)];
  if (!self) return nil;
  self.layer.cornerRadius = 26;
  self.layer.shadowOpacity = 0.2;
  self.layer.shadowRadius = 18;
  self.layer.shadowOffset = CGSizeMake(0, 6);
  name_ = [Label(22, UIFontWeightBold) retain];
  name_.adjustsFontSizeToFitWidth = NO;
  name_.lineBreakMode = NSLineBreakByTruncatingTail;
  sub_ = [Label(15, UIFontWeightRegular) retain];
  close_ = [RoundButton(@"xmark", [UIButton buttonWithType:UIButtonTypeClose].accessibilityLabel)
      retain];
  [close_ addTarget:self action:@selector(closeTapped) forControlEvents:UIControlEventTouchUpInside];
  cpaBox_ = [[UIView alloc] init];
  cpaBox_.layer.cornerRadius = 14;
  cpa_ = [Label(22, UIFontWeightBold) retain];
  cpaLabel_ = [Label(15, UIFontWeightRegular) retain];
  [cpaBox_ addSubview:cpa_];
  [cpaBox_ addSubview:cpaLabel_];
  for (int i = 0; i < 3; i++) {
    val_[i] = [Label(20, UIFontWeightSemibold) retain];
    lab_[i] = [Label(14, UIFontWeightRegular) retain];
    [self addSubview:val_[i]];
    [self addSubview:lab_[i]];
  }
  NSArray* sym = @[ @"scope", @"mappin.and.ellipse",
                    @"point.topleft.down.to.point.bottomright.curvepath", @"info.circle" ];
  for (int i = 0; i < 4; i++) {
    UIButtonConfiguration* c = [UIButtonConfiguration plainButtonConfiguration];
    c.image = [UIImage systemImageNamed:sym[i]];
    c.imagePlacement = NSDirectionalRectEdgeTop;
    c.imagePadding = 4;
    c.contentInsets = NSDirectionalEdgeInsetsMake(8, 2, 8, 2);
    c.preferredSymbolConfigurationForImage =
        [UIImageSymbolConfiguration configurationWithPointSize:18 weight:UIImageSymbolWeightMedium];
    tiles_[i] = [[UIButton buttonWithConfiguration:c primaryAction:nil] retain];
    tiles_[i].tag = i;
    tiles_[i].layer.cornerRadius = 14;
    tiles_[i].clipsToBounds = YES;
    [tiles_[i] addTarget:self action:@selector(tileTapped:) forControlEvents:UIControlEventTouchUpInside];
    [self addSubview:tiles_[i]];
  }
  line_ = [[UIView alloc] init];
  mmsiLabel_ = [Label(17, UIFontWeightRegular) retain];
  mmsiLabel_.text = @"MMSI";
  mmsi_text_ = [Label(17, UIFontWeightRegular) retain];
  mmsi_text_.textAlignment = NSTextAlignmentRight;
  copy_ = [[UIButton buttonWithType:UIButtonTypeSystem] retain];
  [copy_ setImage:[UIImage systemImageNamed:@"doc.on.doc"] forState:UIControlStateNormal];
  [copy_ addTarget:self action:@selector(copyTapped) forControlEvents:UIControlEventTouchUpInside];
  for (UIView* v in @[ name_, sub_, close_, cpaBox_, line_, mmsiLabel_, mmsi_text_, copy_ ])
    [self addSubview:v];

  arrow_ = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 28, 14)];
  arrow_.userInteractionEnabled = NO;
  arrowShape_ = [[CAShapeLayer alloc] init];
  [arrow_.layer addSublayer:arrowShape_];
  ring_ = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 48, 48)];
  ring_.userInteractionEnabled = NO;
  ring_.layer.cornerRadius = 24;
  ring_.layer.borderWidth = 3;
  ring_.backgroundColor = UIColor.clearColor;
  return self;
}

- (void)dealloc {
  for (UIView* v in @[ name_, sub_, close_, cpaBox_, cpa_, cpaLabel_, line_, mmsiLabel_, mmsi_text_, copy_ ])
    [v release];
  for (int i = 0; i < 3; i++) {
    [val_[i] release];
    [lab_[i] release];
  }
  for (int i = 0; i < 4; i++) [tiles_[i] release];
  [arrow_ removeFromSuperview];
  [ring_ removeFromSuperview];
  [arrow_ release];
  [arrowShape_ release];
  [ring_ release];
  [copied_ release];
  [super dealloc];
}

- (void)closeTapped {
  [arrow_ removeFromSuperview];
  [ring_ removeFromSuperview];
  [self removeFromSuperview];
  ocpnios_ShipPopupClosed();
}

- (void)tileTapped:(UIButton*)b {
  static const int actions[4] = {kShipCentre, kShipWaypoint, kShipTrack, kShipInfo};
  [[[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight] autorelease]
      impactOccurred];
  ocpnios_ShipsAction(mmsi_, actions[b.tag]);
}

- (void)copyTapped {
  UIPasteboard.generalPasteboard.string = mmsi_text_.text;
  [copy_ setImage:[UIImage systemImageNamed:@"checkmark"] forState:UIControlStateNormal];
  copy_.accessibilityLabel = copied_;
  UIButton* c = [copy_ retain];
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1500 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
    [c setImage:[UIImage systemImageNamed:@"doc.on.doc"] forState:UIControlStateNormal];
    [c release];
  });
}

- (void)layoutSubviews {
  [super layoutSubviews];
  const CGFloat w = self.bounds.size.width, iw = w - 2 * kP;
  close_.frame = CGRectMake(w - kP - 36 + 6, 16, 36, 36);
  name_.frame = CGRectMake(kP, 18, iw - 40, 28);
  sub_.frame = CGRectMake(kP, 48, iw - 8, 20);
  cpaBox_.frame = CGRectMake(kP, 80, iw, 68);
  cpa_.frame = CGRectMake(16, 10, iw - 32, 28);
  cpaLabel_.frame = CGRectMake(16, 38, iw - 32, 20);
  const CGFloat cw = iw / 3;
  for (int i = 0; i < 3; i++) {
    val_[i].frame = CGRectMake(kP + i * cw, 160, cw - 6, 26);
    lab_[i].frame = CGRectMake(kP + i * cw, 186, cw - 6, 18);
  }
  const CGFloat gap = 8, tw = (iw - 3 * gap) / 4;
  for (int i = 0; i < 4; i++) tiles_[i].frame = CGRectMake(kP + i * (tw + gap), 218, tw, 66);
  line_.frame = CGRectMake(kP, 298, iw, 1 / UIScreen.mainScreen.scale);
  mmsiLabel_.frame = CGRectMake(kP, 308, 80, 32);
  copy_.frame = CGRectMake(w - kP - 32, 308, 32, 32);
  mmsi_text_.frame = CGRectMake(kP + 80, 308, iw - 80 - 40, 32);
  self.layer.shadowPath =
      [UIBezierPath bezierPathWithRoundedRect:self.bounds cornerRadius:26].CGPath;
}

- (void)apply:(const OcpniosShipInfo&)i texts:(const OcpniosShipTexts&)t {
  mmsi_ = i.mmsi;
  self.overrideUserInterfaceStyle = UiStyle();
  self.backgroundColor = Background();
  self.layer.borderWidth = Night() ? 1 : 0;
  self.layer.borderColor = NightRed(0.35).CGColor;
  self.layer.shadowOpacity = Night() ? 0 : 0.2;
  name_.text = N(i.name);
  name_.textColor = Text();
  sub_.text = N(i.subtitle);
  sub_.textColor = Secondary();
  close_.backgroundColor = Fill();
  close_.tintColor = Night() ? NightRed(1) : UIColor.secondaryLabelColor;
  cpaBox_.backgroundColor = i.alarm ? AlarmFill() : Fill();
  cpa_.text = N(i.cpa);
  cpa_.textColor = i.alarm ? AlarmText() : Text();
  cpaLabel_.text = N(i.cpa_label);
  cpaLabel_.textColor = i.alarm ? AlarmText() : Secondary();
  const QString v[3] = {i.dist, i.brg, i.sog}, l[3] = {i.dist_label, i.brg_label, i.sog_label};
  for (int k = 0; k < 3; k++) {
    val_[k].text = N(v[k]);
    val_[k].textColor = Text();
    lab_[k].text = N(l[k]);
    lab_[k].textColor = Secondary();
  }
  const QString names[4] = {t.centre, t.waypoint, t.track, t.info};
  for (int k = 0; k < 4; k++) {
    UIButtonConfiguration* c = [[tiles_[k].configuration copy] autorelease];
    const BOOL on = (k == 2 && i.track);
    // The longest name must fit the tile: smaller type rather than cut off.
    CGFloat size = 13;
    const CGFloat room = tiles_[k].bounds.size.width > 0 ? tiles_[k].bounds.size.width - 6 : 64;
    while (size > 10 && [N(names[k]) sizeWithAttributes:@{NSFontAttributeName : [UIFont systemFontOfSize:size weight:UIFontWeightMedium]}].width > room) size -= 0.5;
    NSDictionary* attr = @{NSFontAttributeName : [UIFont systemFontOfSize:size weight:UIFontWeightMedium]};
    c.attributedTitle = [[[NSAttributedString alloc] initWithString:N(names[k]) attributes:attr] autorelease];
    c.baseForegroundColor = on ? (Night() ? UIColor.blackColor : UIColor.whiteColor) : Accent();
    c.titleLineBreakMode = NSLineBreakByClipping;
    tiles_[k].configuration = c;
    tiles_[k].backgroundColor = on ? Accent() : Fill();
    tiles_[k].accessibilityLabel = N(names[k]);
    if (k == 2) tiles_[k].selected = on;
  }
  line_.backgroundColor = Separator();
  mmsiLabel_.textColor = Text();
  mmsi_text_.text = N(i.mmsi_text);
  mmsi_text_.textColor = Secondary();
  copy_.tintColor = Accent();
  [copied_ release];
  copied_ = [N(t.copied) copy];
  copy_.accessibilityLabel = @"MMSI";
  ring_.layer.borderColor = Accent().CGColor;
  arrowShape_.fillColor = Background().CGColor;
  arrowShape_.strokeColor = (Night() ? NightRed(0.35) : UIColor.clearColor).CGColor;
  [self placeAt:i];
}

// Below the ship if it fits, else above, else beside it; never over the ship. A ship off
// the chart: at the bottom, without arrow.
- (void)placeAt:(const OcpniosShipInfo&)i {
  UIView* host = self.superview;
  if (!host) return;
  const CGRect b = host.bounds;
  const UIEdgeInsets s = host.safeAreaInsets;
  const CGFloat m = 8;
  const CGFloat L = MAX(s.left, m), R = b.size.width - MAX(s.right, m);
  const CGFloat T = MAX(s.top, m), B = b.size.height - MAX(s.bottom, m);
  const CGFloat w = MIN(kW, R - L), h = MIN(kH, B - T);
  if (!i.on_screen) {
    self.frame = CGRectMake((L + R - w) / 2, B - h, w, h);
    arrow_.hidden = YES;
    ring_.hidden = YES;
    return;
  }
  const CGPoint p = CGPointMake(i.at.x(), i.at.y());
  const CGFloat r = 24, gap = r + 14;
  ring_.hidden = NO;
  ring_.center = p;
  if (ring_.superview != host) [host insertSubview:ring_ belowSubview:self];
  if (arrow_.superview != host) [host insertSubview:arrow_ belowSubview:self];
  arrow_.hidden = NO;
  const CGFloat room[4] = {B - (p.y + gap), (p.y - gap) - T, R - (p.x + gap), (p.x - gap) - L};
  int side = -1;
  for (int k = 0; k < 4; k++)
    if (room[k] >= (k < 2 ? h : w)) {
      side = k;
      break;
    }
  if (side < 0) {
    side = 0;
    for (int k = 1; k < 4; k++)
      if (room[k] - (k < 2 ? h : w) > room[side] - (side < 2 ? h : w)) side = k;
  }
  CGRect f;
  const CGFloat aw = 28, ah = 14;
  UIBezierPath* tri = [UIBezierPath bezierPath];
  if (side < 2) {
    const CGFloat x = MIN(MAX(p.x - w / 2, L), R - w);
    const CGFloat y = side == 0 ? p.y + gap : p.y - gap - h;
    f = CGRectMake(x, MAX(T, MIN(y, B - h)), w, h);
    const CGFloat ax = MIN(MAX(p.x, x + 30), x + w - 30);
    arrow_.frame = side == 0 ? CGRectMake(ax - aw / 2, f.origin.y - ah + 1, aw, ah)
                             : CGRectMake(ax - aw / 2, CGRectGetMaxY(f) - 1, aw, ah);
    if (side == 0) {
      [tri moveToPoint:CGPointMake(0, ah)];
      [tri addLineToPoint:CGPointMake(aw / 2, 0)];
      [tri addLineToPoint:CGPointMake(aw, ah)];
    } else {
      [tri moveToPoint:CGPointMake(0, 0)];
      [tri addLineToPoint:CGPointMake(aw / 2, ah)];
      [tri addLineToPoint:CGPointMake(aw, 0)];
    }
  } else {
    const CGFloat y = MIN(MAX(p.y - h / 2, T), B - h);
    const CGFloat x = side == 2 ? p.x + gap : p.x - gap - w;
    f = CGRectMake(MAX(L, MIN(x, R - w)), y, w, h);
    const CGFloat ay = MIN(MAX(p.y, y + 30), y + h - 30);
    arrow_.frame = side == 2 ? CGRectMake(f.origin.x - ah + 1, ay - aw / 2, ah, aw)
                             : CGRectMake(CGRectGetMaxX(f) - 1, ay - aw / 2, ah, aw);
    if (side == 2) {
      [tri moveToPoint:CGPointMake(ah, 0)];
      [tri addLineToPoint:CGPointMake(0, aw / 2)];
      [tri addLineToPoint:CGPointMake(ah, aw)];
    } else {
      [tri moveToPoint:CGPointMake(0, 0)];
      [tri addLineToPoint:CGPointMake(ah, aw / 2)];
      [tri addLineToPoint:CGPointMake(0, aw)];
    }
  }
  arrowShape_.path = tri.CGPath;
  self.frame = f;
}

@end

// ---------------------------------------------------------------------------------------

namespace {
OcpnShipsCard* g_card = nil;
OcpnShipPopup* g_popup = nil;
}  // namespace

void ocpnios_ShipsCardShow(const OcpniosShipTexts& texts) {
  if (!g_card) g_card = [[OcpnShipsCard alloc] initWithFrame:CGRectMake(0, 0, 360, 400)];
  g_card->texts_ = texts;
  const BOOL fresh = !g_card.superview;
  PutAboveChart(g_card);
  [g_card apply];
  if (fresh) {
    [g_card->signature_ release];
    g_card->signature_ = nil;
    g_card->keyboard_ = 0;
    [g_card place];
  }
}

void ocpnios_ShipsCardRows(const std::vector<OcpniosShipRow>& rows, const OcpniosShipTexts& texts) {
  if (!g_card || !g_card.superview) return;
  PutAboveChart(g_card);
  if (texts.count != g_card->texts_.count || ocpnios_UiLook() != g_card.tag) {
    g_card->texts_.count = texts.count;
    g_card.tag = ocpnios_UiLook();
    [g_card apply];
  }
  [g_card setRows:rows texts:texts];
  [g_card place];
}

void ocpnios_ShipsCardHide() {
  if (!g_card) return;
  [g_card->search_ resignFirstResponder];
  [g_card removeFromSuperview];  // keeps its rows, search and scroll for the way back
}

bool ocpnios_ShipsCardShown() { return g_card && g_card.superview; }

void ocpnios_ShipPopupShow(const OcpniosShipInfo& info, const OcpniosShipTexts& texts) {
  if (!g_popup) g_popup = [[OcpnShipPopup alloc] initWithFrame:CGRectZero];
  PutAboveChart(g_popup);
  [g_popup apply:info texts:texts];
}

void ocpnios_ShipPopupClose() {
  if (!g_popup) return;
  [g_popup->arrow_ removeFromSuperview];
  [g_popup->ring_ removeFromSuperview];
  [g_popup removeFromSuperview];
}

bool ocpnios_ShipPopupShown() { return g_popup && g_popup.superview; }

void ocpnios_ShipsCovered(bool covered) {
  if (g_card) g_card.hidden = covered;
  if (g_popup) {
    g_popup.hidden = covered;
    g_popup->arrow_.alpha = covered ? 0 : 1;
    g_popup->ring_.alpha = covered ? 0 : 1;
  }
}
