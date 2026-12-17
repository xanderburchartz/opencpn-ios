// Messages and questions as a native iOS alert (UIAlertController): the system font,
// rounded corners, iOS buttons (capsules on iOS 26), a destructive choice in red and
// Cancel where iOS puts it. OpenCPN, wxWidgets and the plugins show them as a dialog
// (OCPNMessageBox, wxMessageBox / QMessageBox, questions with Yes/No/Cancel); drawn by
// Qt they had a long rectangular OK button in a desktop style (Xander, 26 Nov 2026).
//
// One central place for all of them (window_fit.cpp calls this for every window that is
// a message): the Qt dialog stays open but out of sight, so ShowModal keeps waiting as
// OpenCPN expects; the alert shows its texts and buttons, and a choice clicks the
// dialog's own button. A window with anything else than text and buttons (a field, a
// switch, a list) is not a message and keeps its own look.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>

#include "color_scheme.h"  // ocpnios_UiNight
#include <QPlainTextEdit>
#include <QPointer>
#include <QRadioButton>
#include <QSlider>
#include <QTextEdit>
#include <QTimer>
#include <QWidget>

#include <wx/intl.h>
#include <wx/string.h>
#include <wx/translation.h>
#include <wx/window.h>

#if __has_feature(objc_arc)
#error "alert_ios.mm assumes manual reference counting (no ARC)"
#endif

namespace {

QString Tr(const char* msgid) {
  return QString::fromUtf8(wxGetTranslation(wxString::FromUTF8(msgid)).utf8_str().data());
}

NSString* NS(const QString& s) { return [NSString stringWithUTF8String:s.toUtf8().constData()]; }

QString Plain(QString t) {
  t.remove('&');
  t.replace(QChar(0x00a0), ' ');
  return t.trimmed();
}

// The controller to present the alert from: that of the key window, or, when the app
// has none (on a Mac when the app started in the background), the first visible app
// window with a controller.
UIViewController* TopController() {
  UIWindow* best = nil;
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)sc).windows) {
      if (!w.rootViewController || w.hidden) continue;
      if (w.isKeyWindow) {
        best = w;
        break;
      }
      if (!best && w.windowLevel == UIWindowLevelNormal) best = w;
    }
    if (best.isKeyWindow) break;
  }
  UIViewController* vc = best.rootViewController;
  while (vc.presentedViewController) vc = vc.presentedViewController;
  return vc;
}

// Only text and buttons: anything that takes input means it is not a message.
bool OnlyTextAndButtons(QWidget* dialog) {
  for (QWidget* w : dialog->findChildren<QWidget*>()) {
    if (!w->isVisibleTo(dialog)) continue;
    if (qobject_cast<QLineEdit*>(w) || qobject_cast<QCheckBox*>(w) ||
        qobject_cast<QRadioButton*>(w) || qobject_cast<QComboBox*>(w) ||
        qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QSlider*>(w) ||
        qobject_cast<QAbstractItemView*>(w))
      return false;
    if (auto* te = qobject_cast<QTextEdit*>(w))
      if (!te->isReadOnly()) return false;
    if (auto* pe = qobject_cast<QPlainTextEdit*>(w))
      if (!pe->isReadOnly()) return false;
    // A page of HTML text (wxHtmlWindow, a plain scroll area in Qt): content an alert
    // cannot show (Weather Routing's report).
    if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w))
      if (ww->GetClassInfo() && wxString(ww->GetClassInfo()->GetClassName()) == "wxHtmlWindow")
        return false;
  }
  return true;
}

struct Choice {
  QPointer<QAbstractButton> button;
  QString text;
  UIAlertActionStyle style = UIAlertActionStyleDefault;
  bool preferred = false;
};

}  // namespace

namespace {
// Closes the alert when the dialog goes away by itself (a message with a time-out).
class DialogGone : public QObject {
 public:
  DialogGone(QObject* parent, UIAlertController* alert) : QObject(parent), m_alert(alert) {
    [m_alert retain];
  }
  ~DialogGone() override { [m_alert release]; }
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Hide && !m_answered && m_alert.presentingViewController)
      [m_alert dismissViewControllerAnimated:YES completion:nil];
    return false;
  }
  bool m_answered = false;

 private:
  UIAlertController* m_alert;
};
}  // namespace

namespace {
// Presents the alert once nothing is on its way out: presented from an alert that is closing
// it never shows, and its dialog stays open out of sight (OCI-157: a question right after the
// answer to another one).
void Present(UIAlertController* alert, QPointer<DialogGone> gone, int tries) {
  if (!gone || gone->m_answered || !static_cast<QWidget*>(gone->parent())->isVisible()) return;
  if (alert.presentingViewController && !alert.isBeingDismissed) return;  // shown
  UIViewController* top = TopController();
  const bool closing = top.isBeingDismissed || top.isBeingPresented;
  if (top && !closing) [top presentViewController:alert animated:YES completion:nil];
  if (tries <= 0) return;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (closing ? 100 : 700) * NSEC_PER_MSEC),
                 dispatch_get_main_queue(), ^{
                   Present(alert, gone, tries - 1);
                 });
}
}  // namespace

// The colours of an iOS alert (also crash_report.mm).
void ocpnios_StyleAlert(UIAlertController* alert) {
  // Buttons in the label colour, not the blue tint (Xander, 28 Nov 2026: no blue
  // buttons); a destructive action stays red. At dusk and night the dimmed red.
  alert.view.tintColor = ocpnios_UiNight()
                             ? [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0
                                                blue:0x60 / 255.0 alpha:1]
                             : UIColor.labelColor;

  // Dusk and night: title and message in the red too (they are white in the dark
  // alert; design review 28 Nov 2026). UIAlertController takes attributed texts by key.
  if (ocpnios_UiNight()) {
    UIColor* red = [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1];
    if (alert.title.length) {
      NSAttributedString* t = [[NSAttributedString alloc]
          initWithString:alert.title
              attributes:@{NSForegroundColorAttributeName : red,
                           NSFontAttributeName : [UIFont preferredFontForTextStyle:UIFontTextStyleHeadline]}];
      [alert setValue:t forKey:@"attributedTitle"];
    }
    if (alert.message.length) {
      NSAttributedString* m = [[NSAttributedString alloc]
          initWithString:alert.message
              attributes:@{NSForegroundColorAttributeName : red,
                           NSFontAttributeName : [UIFont preferredFontForTextStyle:UIFontTextStyleFootnote]}];
      [alert setValue:m forKey:@"attributedMessage"];
    }
    // The buttons do not always follow the view's tint (a single OK stayed white on
    // iOS 26/27, OCI-73): each action gets the red itself; a destructive one stays as
    // it is.
    for (UIAlertAction* a in alert.actions)
      if (a.style != UIAlertActionStyleDestructive) [a setValue:red forKey:@"titleTextColor"];
  }
}

// window_fit.cpp: true when the dialog is now shown as an iOS alert.
bool ocpnios_PresentNativeAlert(QWidget* dialog) {
  if (!dialog || dialog->property("ocpnios_nativealert").toBool()) return false;
  if (!OnlyTextAndButtons(dialog)) return false;

  // Buttons, in their order on screen.
  std::vector<QAbstractButton*> buttons;
  for (QAbstractButton* b : dialog->findChildren<QAbstractButton*>())
    if (b->isVisibleTo(dialog) && !Plain(b->text()).isEmpty()) buttons.push_back(b);
  if (buttons.empty() || buttons.size() > 4) return false;
  std::sort(buttons.begin(), buttons.end(), [dialog](QAbstractButton* a, QAbstractButton* b) {
    const QPoint pa = a->mapTo(dialog, QPoint(0, 0)), pb = b->mapTo(dialog, QPoint(0, 0));
    return pa.y() != pb.y() ? pa.y() < pb.y() : pa.x() < pb.x();
  });

  // Texts: the title (the window title, or the first bold line) and the message.
  QString title = Plain(dialog->windowTitle());
  QStringList lines;
  QString message;
  if (auto* mb = qobject_cast<QMessageBox*>(dialog)) {
    message = mb->text();
    if (!mb->informativeText().isEmpty()) message += "\n\n" + mb->informativeText();
  } else {
    std::vector<QLabel*> labels;
    for (QLabel* l : dialog->findChildren<QLabel*>())
      if (l->isVisibleTo(dialog) && !l->text().trimmed().isEmpty()) labels.push_back(l);
    std::sort(labels.begin(), labels.end(), [dialog](QLabel* a, QLabel* b) {
      return a->mapTo(dialog, QPoint(0, 0)).y() < b->mapTo(dialog, QPoint(0, 0)).y();
    });
    // Labels side by side in pairs ("Status | Stopped", Weather Routing's statistics):
    // a table of values, not a message. It keeps its own sheet with form rows.
    // Empty value labels count too (Weather Routing's cursor position: the values are
    // filled in later, as the cursor moves; as an alert they never showed).
    {
      std::vector<QLabel*> all;
      for (QLabel* l : dialog->findChildren<QLabel*>())
        if (l->isVisibleTo(dialog)) all.push_back(l);
      int pairs = 0;
      for (size_t a = 0; a < all.size(); a++)
        for (size_t b = a + 1; b < all.size(); b++)
          if (std::abs(all[a]->mapTo(dialog, QPoint(0, 0)).y() -
                       all[b]->mapTo(dialog, QPoint(0, 0)).y()) < 6)
            pairs++;
      if (pairs >= 3) return false;
    }
    for (QLabel* l : labels) {
      QString t = l->text();
      if (l->textFormat() == Qt::RichText || Qt::mightBeRichText(t)) {
        QTextEdit conv;
        conv.setHtml(t);
        t = conv.toPlainText();
      }
      t = t.trimmed();
      if (t.isEmpty() || Plain(t) == title) continue;
      lines << t;
    }
    // wx breaks the message at its desktop width into one label per line ("wilt" /
    // "verwijderen?"). A line that ends mid-sentence and is followed by one starting in
    // lower case belongs to the same sentence: join them; iOS breaks the text itself.
    QStringList parts;
    for (const QString& l : lines.join("\n").split('\n')) {
      if (!parts.isEmpty() && !l.isEmpty() && l.at(0).isLower() && !parts.last().isEmpty()) {
        const QChar end = parts.last().at(parts.last().size() - 1);
        if (QString(".:?!").indexOf(end) < 0) {
          parts.last() += ' ' + l;
          continue;
        }
      }
      parts << l;
    }
    message = parts.join("\n");
  }
  // Runs of spaces from a text continued over source lines (Weather Routing report
  // "Information": "possible to   easily"): single spaces, no indent per line.
  {
    QStringList ls = message.split('\n');
    for (QString& l : ls) l = l.simplified();
    message = ls.join('\n');
  }
  if (message.isEmpty() && title.isEmpty()) return false;
  if (message.isEmpty()) {
    message = title;
    title.clear();
  }

  // Roles: Cancel (or No without a Cancel) as iOS's cancel action; the action of a
  // question about deleting in red; OK/Yes as the preferred (bold) action.
  const QString lowMsg = message.toLower();
  const bool aboutDelete =
      lowMsg.contains(Tr("Delete").toLower()) || lowMsg.contains("delete") ||
      lowMsg.contains(Tr("Remove").toLower()) || lowMsg.contains("verwijder");
  auto is = [](const QString& t, std::initializer_list<const char*> ids) {
    for (const char* id : ids)
      if (t.compare(Tr(id), Qt::CaseInsensitive) == 0 ||
          t.compare(QString::fromUtf8(id), Qt::CaseInsensitive) == 0)
        return true;
    return false;
  };
  bool hasCancel = false;
  for (QAbstractButton* b : buttons) hasCancel |= is(Plain(b->text()), {"Cancel"});
  std::vector<Choice> choices;
  for (QAbstractButton* b : buttons) {
    Choice c;
    c.button = b;
    c.text = Plain(b->text());
    if (is(c.text, {"Cancel"}) || (!hasCancel && buttons.size() > 1 && is(c.text, {"No"})))
      c.style = UIAlertActionStyleCancel;
    else if (aboutDelete && is(c.text, {"Yes", "OK", "Delete", "Remove"}))
      c.style = UIAlertActionStyleDestructive;
    if (c.style != UIAlertActionStyleCancel && is(c.text, {"Yes", "OK", "Ok"})) c.preferred = true;
    choices.push_back(c);
  }
  int cancels = 0;
  for (const Choice& c : choices) cancels += c.style == UIAlertActionStyleCancel;
  if (cancels > 1)  // iOS allows one cancel action
    for (Choice& c : choices)
      if (c.style == UIAlertActionStyleCancel && cancels-- > 1) c.style = UIAlertActionStyleDefault;

  if (!TopController()) return false;

  UIAlertController* alert =
      [UIAlertController alertControllerWithTitle:(title.isEmpty() ? nil : NS(title))
                                          message:NS(message)
                                   preferredStyle:UIAlertControllerStyleAlert];
  auto* gone = new DialogGone(dialog, alert);
  dialog->installEventFilter(gone);
  QPointer<DialogGone> gGuard(gone);
  UIAlertAction* preferred = nil;
  for (const Choice& c : choices) {
    QPointer<QAbstractButton> btn = c.button;
    UIAlertAction* a = [UIAlertAction
        actionWithTitle:NS(c.text)
                  style:c.style
                handler:^(UIAlertAction*) {
                  if (gGuard) gGuard->m_answered = true;
                  // After the alert is gone; the click may close the dialog and end the
                  // modal loop.
                  QTimer::singleShot(0, qApp, [btn]() {
                    if (btn) btn->click();
                  });
                }];
    [alert addAction:a];
    if (c.preferred && !preferred) preferred = a;
  }
  if (preferred && choices.size() > 1) alert.preferredAction = preferred;
  ocpnios_StyleAlert(alert);

  // The dialog out of sight, still open and modal.
  dialog->setProperty("ocpnios_nativealert", true);
  dialog->setWindowOpacity(0.0);
  dialog->move(-20000, -20000);

  Present(alert, gGuard, 20);
  return true;
}
