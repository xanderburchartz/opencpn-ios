// Number fields: the iOS number pad by day, a red number pad at dusk and night (B-35).
//
// Qt gives a field with Qt::ImhFormattedNumbersOnly the "numbers and punctuation"
// keyboard, with letters a tap away, and at night the system keyboard stays grey with a
// blue key: it cannot be tinted. Xander (8 Dec 2026): every number field gets the iOS
// number pad (digits and comma) by day and a red number pad at night, all keys red on
// black.
//
// Qt's text responder (QIOSTextInputResponder) is the first responder while a field is
// edited. Two of its getters are extended here, as color_scheme.mm does for the status
// bar: keyboardType (decimal pad for a field that takes only numbers) and inputView (the
// red pad at dusk and night). A field counts as a number field by its own hints: digits
// only (QSpinBox) or formatted numbers only (QDoubleSpinBox, and the number fields the
// iOS layer makes, such as the polar cell and the variation).
//
// Neither pad has a return key, while the keyboard Qt gave before had one to close it.
// So a number field gets a bar above the pad with the keyboard-down symbol on the right (iPhone;
// the iPad keeps Qt's keyboard by day), at dusk and night red on black. It ends the edit as a tap
// beside the field does, without a return: a return means Done in a sheet (OCI-202). Not a button
// "Done": the window has that one, and two were confusing (OCI-198).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <QGuiApplication>
#include <QInputMethod>
#include <QWidget>

#include "color_scheme.h"

#include <wx/intl.h>
#include <wx/translation.h>

wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp

bool ocpnios_PositionCanStep(int by);  // position_field_ios.cpp
void ocpnios_PositionStep(int by);
void ocpnios_PositionPaste();
bool ocpnios_ClipboardHasText();  // app_version.mm

namespace {

// 0: not a number field, 1: digits only, 2: digits and a decimal separator.
int NumberField() {
  auto* w = qobject_cast<QWidget*>(QGuiApplication::focusObject());
  if (!w) return 0;
  const Qt::InputMethodHints h = w->inputMethodHints();
  if (h & Qt::ImhFormattedNumbersOnly) return 2;
  if (h & Qt::ImhDigitsOnly) return 1;
  return 0;
}

// A box of a position (position_field_ios.cpp): the bar also steps to the other boxes and
// pastes, and is there on an iPad by day too.
bool PositionBox() {
  auto* w = qobject_cast<QWidget*>(QGuiApplication::focusObject());
  return w && w->property("ocpnios_position_box").toBool();
}

// The edit ends and the pad goes away, nothing else.
void HidePad() {
  if (NumberField() == 0) return;
  static_cast<QWidget*>(QGuiApplication::focusObject())->clearFocus();
  if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
}

}  // namespace

// The red pad: 1-9, then the decimal separator, 0 and delete, as the iOS decimal pad.
// The responder that has the keyboard now. The pad and its bar keep their field as a
// plain pointer (not retained); a tap during the closing animation could come after Qt let
// that field go. Only the pointer is compared, the old field is never sent a message.
static UIResponder* s_firstResponder = nil;

@interface UIResponder (OcpnFirstResponder)
- (void)ocpnios_noteFirstResponder:(id)sender;
@end

@implementation UIResponder (OcpnFirstResponder)
- (void)ocpnios_noteFirstResponder:(id)sender {
  s_firstResponder = self;
}
@end

static bool IsFirstResponder(UIResponder* t) {
  if (!t) return false;
  s_firstResponder = nil;
  [UIApplication.sharedApplication sendAction:@selector(ocpnios_noteFirstResponder:)
                                           to:nil
                                         from:nil
                                     forEvent:nil];
  const bool same = s_firstResponder == t;
  s_firstResponder = nil;
  return same;
}

@interface OcpnRedNumberPad : UIInputView <UIInputViewAudioFeedback>
// Not retained (no ARC here): the responder that showed the pad; it is first responder
// while the pad is on screen.
@property(nonatomic, assign) UIResponder<UIKeyInput>* target;
- (void)setDecimal:(BOOL)decimal;
@end

@implementation OcpnRedNumberPad {
  NSMutableArray<UIButton*>* keys_;
  UIButton* separator_;
}

static const CGFloat kKeyHeight = 50, kGap = 7, kMargin = 8;

- (instancetype)init {
  const CGFloat h = 4 * kKeyHeight + 3 * kGap + 2 * kMargin;
  self = [super initWithFrame:CGRectMake(0, 0, 320, h)
               inputViewStyle:UIInputViewStyleDefault];
  if (!self) return nil;
  self.allowsSelfSizing = YES;
  self.backgroundColor = UIColor.blackColor;
  keys_ = [[NSMutableArray alloc] init];
  NSString* sep = NSLocale.currentLocale.decimalSeparator ?: @",";
  NSArray* titles = @[ @"1", @"2", @"3", @"4", @"5", @"6", @"7", @"8", @"9", sep, @"0", @"" ];
  UIStackView* rows = [[UIStackView alloc] init];
  rows.axis = UILayoutConstraintAxisVertical;
  rows.spacing = kGap;
  rows.distribution = UIStackViewDistributionFillEqually;
  rows.translatesAutoresizingMaskIntoConstraints = NO;
  for (int r = 0; r < 4; r++) {
    UIStackView* row = [[UIStackView alloc] init];
    row.axis = UILayoutConstraintAxisHorizontal;
    row.spacing = kGap;
    row.distribution = UIStackViewDistributionFillEqually;
    for (int c = 0; c < 3; c++) {
      const int i = r * 3 + c;
      UIButton* b = [UIButton buttonWithType:UIButtonTypeCustom];
      b.tag = i;
      b.layer.cornerRadius = 8;
      b.titleLabel.font = [UIFont systemFontOfSize:26 weight:UIFontWeightRegular];
      if (i == 11) {
        UIImageSymbolConfiguration* cfg =
            [UIImageSymbolConfiguration configurationWithPointSize:22];
        [b setImage:[UIImage systemImageNamed:@"delete.left" withConfiguration:cfg]
           forState:UIControlStateNormal];
        b.accessibilityLabel = NSLocalizedString(@"Delete", nil);
      } else {
        [b setTitle:titles[i] forState:UIControlStateNormal];
      }
      if (i == 9) separator_ = b;
      [b addTarget:self action:@selector(press:) forControlEvents:UIControlEventTouchDown];
      [b addTarget:self action:@selector(key:) forControlEvents:UIControlEventTouchUpInside];
      [b addTarget:self
                    action:@selector(release:)
          forControlEvents:UIControlEventTouchUpOutside | UIControlEventTouchCancel];
      [keys_ addObject:b];
      [row addArrangedSubview:b];
    }
    [rows addArrangedSubview:row];
    [row release];
  }
  [self addSubview:rows];
  [rows release];
  UILayoutGuide* safe = self.safeAreaLayoutGuide;
  [NSLayoutConstraint activateConstraints:@[
    [rows.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:kMargin],
    [rows.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-kMargin],
    [rows.topAnchor constraintEqualToAnchor:self.topAnchor constant:kMargin],
    [rows.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor constant:-kMargin],
    [rows.heightAnchor constraintEqualToConstant:4 * kKeyHeight + 3 * kGap],
  ]];
  [self restyle];
  return self;
}

// Dusk and night use the red of the interface (night_filter.cpp): a step darker at night.
- (void)restyle {
  const bool night = ocpnios_UiLook() == kUiNight;
  UIColor* text = night ? [UIColor colorWithRed:0xb0 / 255.0 green:0x48 / 255.0 blue:0x48 / 255.0 alpha:1]
                        : [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1];
  UIColor* fill = night ? [UIColor colorWithRed:0.16 green:0.04 blue:0.04 alpha:1]
                        : [UIColor colorWithRed:0.20 green:0.05 blue:0.05 alpha:1];
  for (UIButton* b in keys_) {
    b.backgroundColor = fill;
    [b setTitleColor:text forState:UIControlStateNormal];
    b.tintColor = text;
  }
}

- (void)setDecimal:(BOOL)decimal {
  separator_.hidden = !decimal;
  [self restyle];
}

- (BOOL)enableInputClicksWhenVisible {
  return YES;
}

- (void)press:(UIButton*)b {
  b.alpha = 0.6;
}

- (void)release:(UIButton*)b {
  b.alpha = 1;
}

- (void)key:(UIButton*)b {
  b.alpha = 1;
  [UIDevice.currentDevice playInputClick];
  UIResponder<UIKeyInput>* t = self.target;
  if (!IsFirstResponder(t)) return;
  if (b.tag == 11)
    [t deleteBackward];
  else
    [t insertText:[b titleForState:UIControlStateNormal]];
}

@end

// The bar above a number pad: the symbol that puts the pad away on the right. The field loses the
// focus, so it keeps what was typed, and the window stays (OCI-202).
@interface OcpnPadBar : UIInputView
@property(nonatomic, assign) UIResponder<UIKeyInput>* target;  // not retained, as the pad
- (instancetype)initNight:(BOOL)night;
- (void)restyle;
@end

@implementation OcpnPadBar {
  BOOL night_;
  UIButton* hide_;
  UIStackView* steps_;  // a position: the box before, the box after, Paste
  NSMutableArray<UIButton*>* step_;
}

- (UIButton*)button:(NSString*)symbol label:(const wxString&)label {
  UIButton* b = [UIButton buttonWithType:UIButtonTypeSystem];
  UIImageSymbolConfiguration* cfg = [UIImageSymbolConfiguration configurationWithPointSize:18];
  [b setImage:[UIImage systemImageNamed:symbol withConfiguration:cfg] forState:UIControlStateNormal];
  b.accessibilityLabel = [NSString stringWithUTF8String:label.utf8_str().data()];
  [b.widthAnchor constraintEqualToConstant:48].active = YES;
  return b;
}

// At the left of the bar, above a position's number pad only.
- (void)addSteps {
  step_ = [[NSMutableArray alloc] init];
  steps_ = [[UIStackView alloc] init];
  steps_.axis = UILayoutConstraintAxisHorizontal;
  steps_.spacing = 4;
  steps_.translatesAutoresizingMaskIntoConstraints = NO;
  NSArray* symbols = @[ @"chevron.up", @"chevron.down", @"doc.on.clipboard" ];
  const wxString names[3] = {ocpnios_TrC("position", "Previous Box", "Vorig vak"),
                             ocpnios_TrC("position", "Next Box", "Volgend vak"), wxGetTranslation("Paste", "opencpn")};
  for (int i = 0; i < 3; i++) {
    UIButton* b = [self button:symbols[i] label:names[i]];
    b.tag = i;
    [b addTarget:self action:@selector(step:) forControlEvents:UIControlEventTouchUpInside];
    [step_ addObject:b];
    [steps_ addArrangedSubview:b];
  }
  [self addSubview:steps_];
  UILayoutGuide* safe = self.safeAreaLayoutGuide;
  [NSLayoutConstraint activateConstraints:@[
    [steps_.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:8],
    [steps_.topAnchor constraintEqualToAnchor:self.topAnchor],
    [steps_.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
  ]];
}

- (void)step:(UIButton*)b {
  if (!IsFirstResponder(self.target)) return;
  const NSInteger tag = b.tag;
  // After the touch: the next box gets another responder, and this bar with it.
  dispatch_async(dispatch_get_main_queue(), ^{
    if (tag == 2) ocpnios_PositionPaste();
    else ocpnios_PositionStep(tag == 0 ? -1 : 1);
  });
}

- (instancetype)initNight:(BOOL)night {
  self = [super initWithFrame:CGRectMake(0, 0, 320, 44)
               inputViewStyle:UIInputViewStyleDefault];
  if (!self) return nil;
  night_ = night;
  self.allowsSelfSizing = YES;
  self.autoresizingMask = UIViewAutoresizingFlexibleWidth;
  // By day the colour of the settings sheet, so the bar does not show the window behind it.
  self.backgroundColor = night ? UIColor.blackColor : UIColor.systemGroupedBackgroundColor;
  hide_ = [self button:@"keyboard.chevron.compact.down" label:ocpnios_TrC("keyboard", "Hide Keyboard", "Verberg toetsenbord")];
  hide_.translatesAutoresizingMaskIntoConstraints = NO;
  [hide_ addTarget:self action:@selector(done) forControlEvents:UIControlEventTouchUpInside];
  [self addSubview:hide_];
  UILayoutGuide* safe = self.safeAreaLayoutGuide;
  [NSLayoutConstraint activateConstraints:@[
    [hide_.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-8],
    [hide_.topAnchor constraintEqualToAnchor:self.topAnchor],
    [hide_.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
  ]];
  [self restyle];
  return self;
}

- (void)restyle {
  const bool position = PositionBox();
  if (position && !steps_) [self addSteps];
  steps_.hidden = !position;
  UIColor* c = !night_ ? UIColor.labelColor
                       : ocpnios_UiLook() == kUiNight ? [UIColor colorWithRed:0xb0 / 255.0 green:0x48 / 255.0 blue:0x48 / 255.0 alpha:1]
                                                      : [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1];
  hide_.tintColor = c;
  if (!position) return;
  for (UIButton* b in step_) b.tintColor = c;
  step_[0].enabled = ocpnios_PositionCanStep(-1);
  step_[1].enabled = ocpnios_PositionCanStep(1);
  step_[2].enabled = ocpnios_ClipboardHasText();
}

- (void)done {
  if (!IsFirstResponder(self.target)) return;
  // After the touch: this bar goes away with the field's responder.
  dispatch_async(dispatch_get_main_queue(), ^{
    HidePad();
  });
}

@end

void ocpnios_InstallNumberPad() {
  static bool done = false;
  if (done) return;
  Class cls = NSClassFromString(@"QIOSTextInputResponder");
  if (!cls) return;
  Method type = class_getInstanceMethod(cls, @selector(keyboardType));
  Method view = class_getInstanceMethod(cls, @selector(inputView));
  if (!type || !view) return;
  done = true;

  // By day on the iPhone: the decimal pad for a field with a decimal separator. A
  // digits-only field already gets the number pad from Qt. Not on the iPad: there the
  // decimal pad is a popover at the field, and a tap beside it turns it into the full
  // keyboard instead of closing it. The iPad keeps Qt's keyboard (numbers, return key and
  // the key that hides the keyboard).
  using TypeFn = UIKeyboardType (*)(id, SEL);
  static TypeFn typeOriginal = (TypeFn)method_getImplementation(type);
  static const bool phone = UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPhone;
  method_setImplementation(type, imp_implementationWithBlock(^UIKeyboardType(id self_) {
                             if (phone && !ocpnios_UiNight() && NumberField() == 2)
                               return UIKeyboardTypeDecimalPad;
                             // Digits only: Qt's number pad is that popover, over the boxes
                             // beside it and bright over the red pad at night.
                             if (!phone && NumberField() != 0) return UIKeyboardTypeNumbersAndPunctuation;
                             return typeOriginal(self_, @selector(keyboardType));
                           }));

  // Dusk and night: the red pad for every number field. One pad, handed to the responder
  // that asks for it.
  using ViewFn = UIView* (*)(id, SEL);
  static ViewFn viewOriginal = (ViewFn)method_getImplementation(view);
  method_setImplementation(view, imp_implementationWithBlock(^UIView*(id self_) {
                             const int kind = NumberField();
                             if (!ocpnios_UiNight() || kind == 0)
                               return viewOriginal(self_, @selector(inputView));
                             static OcpnRedNumberPad* pad = nil;
                             if (!pad) pad = [[OcpnRedNumberPad alloc] init];
                             pad.target = (UIResponder<UIKeyInput>*)self_;
                             // iPad: no grey shortcuts bar (undo, redo, paste) above
                             // the red pad. Qt makes a new responder for each field,
                             // so a field by day keeps its bar.
                             UITextInputAssistantItem* bar =
                                 ((UIResponder*)self_).inputAssistantItem;
                             bar.leadingBarButtonGroups = @[];
                             bar.trailingBarButtonGroups = @[];
                             [pad setDecimal:kind == 2];
                             return pad;
                           }));

  // Every number field, day and night: the bar. Qt's responder may not have
  // its own inputAccessoryView; then one is added to that class only, never to
  // UIResponder, and the inherited one is asked for other fields.
  using AccFn = UIView* (*)(id, SEL);
  static AccFn accOriginal = nullptr;
  bool own = false;
  unsigned n = 0;
  Method* list = class_copyMethodList(cls, &n);
  for (unsigned i = 0; i < n; i++)
    if (method_getName(list[i]) == @selector(inputAccessoryView)) {
      accOriginal = (AccFn)method_getImplementation(list[i]);
      own = true;
    }
  free(list);
  if (!own)
    accOriginal = (AccFn)class_getMethodImplementation(class_getSuperclass(cls),
                                                      @selector(inputAccessoryView));
  IMP acc = imp_implementationWithBlock(^UIView*(id self_) {
    // iPad by day: Qt's keyboard, which has its own return key (see keyboardType above).
    const bool night = ocpnios_UiNight();
    if (NumberField() == 0 ||
        (!night && !PositionBox() && UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad))
      return accOriginal(self_, @selector(inputAccessoryView));
    static OcpnPadBar* day = nil;
    static OcpnPadBar* dark = nil;
    OcpnPadBar* bar;
    if (night) {
      if (!dark) dark = [[OcpnPadBar alloc] initNight:YES];
      bar = dark;
    } else {
      if (!day) day = [[OcpnPadBar alloc] initNight:NO];
      bar = day;
    }
    bar.target = (UIResponder<UIKeyInput>*)self_;
    [bar restyle];
    return bar;
  });
  if (own)
    method_setImplementation(class_getInstanceMethod(cls, @selector(inputAccessoryView)), acc);
  else
    class_addMethod(cls, @selector(inputAccessoryView), acc, "@@:");
}

// Own tests (test_screen_ios.cpp): the button that puts the pad away.
void ocpnios_TestHidePad() { HidePad(); }

// Own tests (test_screen_ios.cpp): keys of the pad, through Qt's text responder as a tap
// on them gives; "<" is the delete key.
void ocpnios_TestKeys(const char* keys) {
  s_firstResponder = nil;
  [UIApplication.sharedApplication sendAction:@selector(ocpnios_noteFirstResponder:) to:nil from:nil forEvent:nil];
  UIResponder<UIKeyInput>* r = (UIResponder<UIKeyInput>*)s_firstResponder;
  s_firstResponder = nil;
  if (![r respondsToSelector:@selector(insertText:)]) return;
  if (*keys == '<') [r deleteBackward];
  else [r insertText:[NSString stringWithFormat:@"%c", *keys]];
  if (keys[1]) {
    NSString* rest = [NSString stringWithUTF8String:keys + 1];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
      ocpnios_TestKeys(rest.UTF8String);
    });
  }
}
