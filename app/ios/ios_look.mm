// iOS-symbolen (SF Symbols) als QImage, wit, voor de gekleurde vierkantjes in lijsten
// (nav_list.cpp). De symbolen zitten in iOS zelf; niets te downloaden.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <QApplication>
#include <QCoreApplication>
#include <QFont>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <algorithm>
#include <cmath>

QImage ocpnios_SymbolImage(const char* name, int pointSize) {
  @autoreleasepool {
    UIImageSymbolConfiguration* cfg =
        [UIImageSymbolConfiguration configurationWithPointSize:pointSize
                                                        weight:UIImageSymbolWeightMedium];
    UIImage* sym = [UIImage systemImageNamed:[NSString stringWithUTF8String:name]
                           withConfiguration:cfg];
    if (!sym) return QImage();
    sym = [sym imageWithTintColor:[UIColor whiteColor]
                    renderingMode:UIImageRenderingModeAlwaysOriginal];
    const CGFloat scale = [UIScreen mainScreen].scale;
    UIGraphicsImageRendererFormat* fmt = [UIGraphicsImageRendererFormat defaultFormat];
    fmt.scale = scale;
    fmt.opaque = NO;
    UIGraphicsImageRenderer* r =
        [[[UIGraphicsImageRenderer alloc] initWithSize:sym.size format:fmt] autorelease];
    NSData* png = [r PNGDataWithActions:^(UIGraphicsImageRendererContext*) {
      [sym drawAtPoint:CGPointZero];
    }];
    QImage img;
    img.loadFromData(static_cast<const uchar*>(png.bytes), (int)png.length, "PNG");
    img.setDevicePixelRatio(scale);
    return img;
  }
}

// Dynamic Type (review point 15): the size the user chose in Settings > Display & Text
// Size, as a factor on the default body size (17 pt at "Large"). Qt takes the system
// font from the Body style at start, so OpenCPN's own text already follows it; this
// factor is for the iOS layer's own row and hint sizes.
// Up to the largest size outside Accessibility (Extra Extra Extra Large, body 23 pt):
// at the Accessibility sizes words broke in the middle, values ran over their labels and
// switches fell off the screen (visual review build 13, B3/B4). Full support for those
// sizes is planned for build 14.
constexpr CGFloat kMaxBodyPt = 23;
static CGFloat ocpnios_BodyPt() {
  @autoreleasepool {
    const CGFloat body = [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize;
    return body > 0 ? std::min(body, kMaxBodyPt) : 17.0;
  }
}
double ocpnios_TextScale() { return ocpnios_BodyPt() / 17.0; }
int ocpnios_TextPx(int px) { return (int)std::lround(px * ocpnios_TextScale()); }

// A change of the text size while the app runs: the app font follows, and the windows
// are laid out again (fit_width.cpp).
void ocpnios_TextSizeChanged(double bodyPt);  // fit_width.cpp
void ocpnios_TextSizeRelayout();             // fit_width.cpp
static double s_startBody = 0;
double ocpnios_StartBodySize() { return s_startBody; }
static void CapFonts();  // below

void ocpnios_WatchTextSize() {
  static bool once = false;
  if (once) return;
  once = true;
  s_startBody = ocpnios_BodyPt();
  [[NSNotificationCenter defaultCenter]
      addObserverForName:UIContentSizeCategoryDidChangeNotification
                  object:nil
                   queue:[NSOperationQueue mainQueue]
              usingBlock:^(NSNotification*) {
                // Capped before the windows are laid out again, and once more after Qt,
                // which sets its fonts from the new size on the same notification
                // (review of block 3, point 4a).
                CapFonts();
                ocpnios_TextSizeChanged(ocpnios_BodyPt());
                // If Qt's own handler ran after ours, the layout was made with its new
                // (uncapped) fonts: cap them and lay out again.
                dispatch_async(dispatch_get_main_queue(), ^{
                  CapFonts();
                  ocpnios_TextSizeRelayout();
                });
              }];
}

// The fonts Qt takes from the text styles of iOS, capped in the same way. Qt sets the app
// font and a font per widget class (labels, buttons, lists, ...) from them when it starts
// and again when the text size changes; all scaled down by one factor, so the smaller
// styles stay smaller.
static void CapFonts() {
  CGFloat real = 0;
  @autoreleasepool {
    real = [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize;
  }
  if (real <= kMaxBodyPt || !qApp) return;
  const double ratio = kMaxBodyPt / real;
  QFont f = QGuiApplication::font();
  if (f.pointSizeF() > kMaxBodyPt + 0.5) {
    f.setPointSizeF(kMaxBodyPt);
    QGuiApplication::setFont(f);
  }
  if (!qobject_cast<QApplication*>(qApp)) return;
  static const char* const kClasses[] = {
      "QLabel", "QPushButton", "QCheckBox", "QRadioButton", "QToolButton",
      "QAbstractItemView", "QListView", "QTreeView", "QTableView", "QHeaderView",
      "QComboBox", "QComboMenuItem", "QComboLineEdit", "QLineEdit", "QTextEdit",
      "QPlainTextEdit", "QAbstractSpinBox", "QGroupBox", "QTabBar", "QMenu", "QMenuBar",
      "QMessageBox", "QTipLabel", "QStatusBar", "QMdiSubWindowTitleBar",
      "QDockWidgetTitle", "QSmallFont", "QMiniFont", "QWorkspaceTitleBar"};
  // The size set here per class: a font that still has it is capped already and is left
  // as it is, however often this runs (review of block 3, point 4b). A size from iOS's
  // own text style (Qt set it again) is scaled.
  static QHash<QString, double> s_set;
  for (const char* c : kClasses) {
    QFont cf = QApplication::font(c);
    const auto it = s_set.constFind(c);
    if (it != s_set.constEnd() && std::abs(*it - cf.pointSizeF()) < 0.01) continue;
    // Only a size above the cap: a class without a font of its own gives the app font,
    // which is capped already.
    if (cf.pointSizeF() <= kMaxBodyPt + 0.5) continue;
    cf.setPointSizeF(cf.pointSizeF() * ratio);
    QApplication::setFont(cf, c);
    s_set.insert(c, cf.pointSizeF());
  }
}

// The app font Qt takes from the Body style at start, capped in the same way, before wx
// makes its fonts from it.
// At start (the app font, before wx makes its fonts from it) and once QApplication has
// set its fonts per widget class (after its constructor).
static void CapAppFont() {
  CapFonts();
  QMetaObject::invokeMethod(qApp, []() { CapFonts(); }, Qt::QueuedConnection);
}
Q_COREAPP_STARTUP_FUNCTION(CapAppFont)
