// The arrow of an iPad popover (window_fit.cpp, PlacePopover): a small triangle beside the
// popover's window, pointing at the button it opened from. A view of its own next to the
// window's view: the window's layer clips to its rounded corners (ocpnios_RoundWindow).
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <QApplication>
#include <QColor>
#include <QMetaObject>
#include <QPushButton>
#include <QPoint>
#include <QWidget>
#include <QWindow>

#include <map>

namespace {

// Arrow views owned here (no ARC): released when they are taken away.
std::map<QWidget*, UIView*> g_arrows;

void Drop(QWidget* w) {
  auto it = g_arrows.find(w);
  if (it == g_arrows.end()) return;
  [it->second removeFromSuperview];
  [it->second release];
  g_arrows.erase(it);
}

UIView* ViewOf(QWidget* w) {
  if (!w || !w->windowHandle()) return nil;
  return reinterpret_cast<UIView*>(w->windowHandle()->winId());
}

// VoiceOver's escape (two-finger scrub) on a popover: closed as by a tap beside it, which
// a VoiceOver user cannot aim at (review of the popovers, K5). Qt's view of the window does
// not handle the escape itself; it gets this method once, and it acts only for a popover
// (window_fit.cpp: ocpnios_sheet 5) that has its Done button.
BOOL PopoverEscape(id self, SEL) {
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible() || top->property("ocpnios_sheet").toInt() != 5) continue;
    if (!top->windowHandle() || reinterpret_cast<UIView*>(top->windowHandle()->winId()) != self)
      continue;
    auto* done = top->findChild<QPushButton*>("ocpnios_sheet_done");
    if (!done) return NO;
    // Queued: the click closes the window that VoiceOver is asking.
    QMetaObject::invokeMethod(done, "click", Qt::QueuedConnection);
    return YES;
  }
  return NO;
}

void AddEscape(UIView* v) {
  static bool added = false;
  if (added || !v) return;
  added = class_addMethod([v class], @selector(accessibilityPerformEscape),
                          reinterpret_cast<IMP>(PopoverEscape), "B@:");
}

}  // namespace

void ocpnios_PopoverArrowHide(QWidget* w) { Drop(w); }

void ocpnios_PopoverArrow(QWidget* w, int side, const QPoint& tip, const QColor& fill,
                          bool edge) {
  UIView* v = ViewOf(w);
  AddEscape(v);
  if (!v || !v.superview) return;
  // From Qt's global coordinates to those of the superview: the window's view stands
  // where Qt put the window.
  const CGFloat ox = v.frame.origin.x - w->geometry().x();
  const CGFloat oy = v.frame.origin.y - w->geometry().y();
  const CGFloat depth = 13, half = 13;
  CGRect frame;
  UIBezierPath* path = [UIBezierPath bezierPath];
  UIBezierPath* line = [UIBezierPath bezierPath];
  // Each arrow runs 1 pt into the window, over its edge, so no seam shows.
  switch (side) {
    case 0:  // popover right of the button: arrow on its left edge, pointing left
      frame = CGRectMake(tip.x() + ox, tip.y() + oy - half, depth + 1, 2 * half);
      [path moveToPoint:CGPointMake(depth + 1, 0)];
      [path addLineToPoint:CGPointMake(0, half)];
      [path addLineToPoint:CGPointMake(depth + 1, 2 * half)];
      [line moveToPoint:CGPointMake(depth, 0)];
      [line addLineToPoint:CGPointMake(0, half)];
      [line addLineToPoint:CGPointMake(depth, 2 * half)];
      break;
    case 1:  // left of the button: arrow on its right edge, pointing right
      frame = CGRectMake(tip.x() + ox - depth - 1, tip.y() + oy - half, depth + 1, 2 * half);
      [path moveToPoint:CGPointMake(0, 0)];
      [path addLineToPoint:CGPointMake(depth + 1, half)];
      [path addLineToPoint:CGPointMake(0, 2 * half)];
      [line moveToPoint:CGPointMake(1, 0)];
      [line addLineToPoint:CGPointMake(depth + 1, half)];
      [line addLineToPoint:CGPointMake(1, 2 * half)];
      break;
    case 2:  // below the button: arrow on its top edge, pointing up
      frame = CGRectMake(tip.x() + ox - half, tip.y() + oy, 2 * half, depth + 1);
      [path moveToPoint:CGPointMake(0, depth + 1)];
      [path addLineToPoint:CGPointMake(half, 0)];
      [path addLineToPoint:CGPointMake(2 * half, depth + 1)];
      [line moveToPoint:CGPointMake(0, depth)];
      [line addLineToPoint:CGPointMake(half, 0)];
      [line addLineToPoint:CGPointMake(2 * half, depth)];
      break;
    default:  // above the button: arrow on its bottom edge, pointing down
      frame = CGRectMake(tip.x() + ox - half, tip.y() + oy - depth - 1, 2 * half, depth + 1);
      [path moveToPoint:CGPointMake(0, 0)];
      [path addLineToPoint:CGPointMake(half, depth + 1)];
      [path addLineToPoint:CGPointMake(2 * half, 0)];
      [line moveToPoint:CGPointMake(0, 1)];
      [line addLineToPoint:CGPointMake(half, depth + 1)];
      [line addLineToPoint:CGPointMake(2 * half, 1)];
      break;
  }
  [path closePath];
  UIView* a = nil;
  auto it = g_arrows.find(w);
  if (it != g_arrows.end()) {
    a = it->second;
  } else {
    a = [[UIView alloc] initWithFrame:frame];
    a.userInteractionEnabled = NO;
    a.backgroundColor = UIColor.clearColor;
    g_arrows[w] = a;
    // Forget it when the window goes; one connection per window, not one per arrow.
    if (!w->property("ocpnios_arrow_watch").toBool()) {
      w->setProperty("ocpnios_arrow_watch", true);
      QObject::connect(w, &QObject::destroyed, [w] { Drop(w); });
    }
  }
  a.frame = frame;
  a.layer.sublayers = nil;
  CAShapeLayer* shape = [CAShapeLayer layer];
  shape.path = path.CGPath;
  shape.fillColor = [UIColor colorWithRed:fill.redF() green:fill.greenF() blue:fill.blueF()
                                    alpha:1.0].CGColor;
  [a.layer addSublayer:shape];
  if (edge) {
    // The same thin grey edge as the window (ocpnios_RoundWindow).
    CAShapeLayer* border = [CAShapeLayer layer];
    border.path = line.CGPath;
    border.fillColor = nil;
    border.strokeColor = [UIColor colorWithWhite:0.5 alpha:0.5].CGColor;
    border.lineWidth = 0.5;
    [a.layer addSublayer:border];
  }
  // Just above the window's view: under windows raised later.
  if (a.superview != v.superview) [a removeFromSuperview];
  [v.superview insertSubview:a aboveSubview:v];
}

// Own tests only (test_screen_ios.cpp, "popover/escape"): VoiceOver's escape on the open
// popover's window, as VoiceOver sends it to the view that holds the focused element.
bool ocpnios_TestPopoverEscape() {
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top->isVisible() && top->property("ocpnios_sheet").toInt() == 5 && top->windowHandle())
      return [reinterpret_cast<UIView*>(top->windowHandle()->winId()) accessibilityPerformEscape];
  return false;
}
