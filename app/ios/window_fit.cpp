// Vensters op iOS passend maken en naar voren halen.
//
// Op iOS is elk wx-topvenster (wxDialog, wxFrame) een eigen Qt-topvenster in hetzelfde
// scherm. OpenCPN maakt dialogen op desktopmaat (bv. Opties 793x757 pt op een scherm van
// 440 pt breed) en zet ze deels buiten beeld (x=-353). Bovendien komt een niet-modaal
// venster (Opties via Show()) niet boven het hoofdvenster: het is "exposed" maar
// onzichtbaar. Gemeten in lldb op de iPhone 17 Pro Max-simulator (8 nov 2026).
//
// Deze event-filter op QApplication grijpt in bij elk Show-event van een topvenster:
//  - breedte en hoogte niet groter dan het beschikbare schermdeel;
//  - positie zo dat het venster helemaal in beeld staat;
//  - daarna (na de huidige event-ronde) raise() en activateWindow().
// Menu's, tooltips en andere popups blijven ongemoeid.
// Uitzetten met env OCPNIOS_NO_WINDOW_FIT.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QFontMetrics>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>
#include <QApplication>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QGridLayout>
#include <QMenu>
#include <QVBoxLayout>
#include <QEvent>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QLineF>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPointer>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizeGrip>
#include <QStatusBar>
#include <QStyleHints>
#include <QTimer>
#include <QAbstractButton>
#include <QComboBox>
#include <QTabBar>
#include <QTabWidget>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QAbstractSlider>
#include <QSlider>
#include <QAbstractItemView>
#include <QTreeView>
#include <QInputMethod>
#include <QLabel>
#include <QPainter>
#include <functional>
#include <string>
#include <typeinfo>
#include "model/gui_vars.h"  // g_bopengl
#include <map>
#include <memory>
#include <QProgressBar>
#include <QFocusEvent>
#include <QAbstractSpinBox>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QWidget>
#include <QWindow>

#include <wx/app.h>
#include <wx/display.h>
#include <wx/aui/floatpane.h>
#include <wx/button.h>
#include <wx/bmpbuttn.h>
#include <wx/bookctrl.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/radiobut.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>
#include <wx/treectrl.h>
#include <wx/dialog.h>
#include <wx/frame.h>
#include <wx/progdlg.h>
#include <wx/wrapsizer.h>
#include <wx/intl.h>
#include <wx/log.h>
#include <wx/window.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "tooltip.h"  // OpenCPN-tooltips verbergen
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_Accent

#include <algorithm>
#include <vector>
#include <cstdlib>

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

void ocpnios_FitToWidth(wxWindow* root);  // fit_width.cpp
void ocpnios_FitWideGrids(wxWindow* root);  // fit_width.cpp
bool ocpnios_WgRestore(wxWindow* root);     // fit_width.cpp
void ocpnios_Cm93OffsetLayout(wxWindow* ww);  // dialogs_ios.cpp
void ocpnios_WeatherRoutingLook(wxWindow* root);  // wr_ios.cpp
void ocpnios_ClimatologyConfigLook(wxWindow* root);  // wr_ios.cpp
void ocpnios_NightFilterWindow(QWidget* top);  // night_filter.cpp
void ocpnios_RelayoutOverlays();  // frame_ios.cpp
void ocpnios_ListButtons(wxWindow* top);  // connections_ios.cpp
void ocpnios_RoundWindow(QWidget* w, double radius);  // action_sheet.mm
QRect ocpnios_ToolbarRect();  // toolbar_ios.cpp
void ocpnios_ShowMenuSheet(const QList<QAction*>& menus, QWidget* anchor,
                           const QString& cancel);  // action_sheet.mm
void ocpnios_AlertLook(QWidget* dialog);  // fit_width.cpp
void ocpnios_SecondaryClick(const QPointF& global);  // pinch_zoom.cpp
void ocpnios_AlertStyle(QWidget* dialog);  // fit_width.cpp
void ocpnios_HideStartupBusy();            // startup_busy.mm
QRect ocpnios_AppWindowRect();            // app_window.mm
bool ocpnios_AppIsWindowed();             // app_window.mm
bool ocpnios_AppIsOnMac();                // app_window.mm

QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm

void ocpnios_ShowBusyHud();  // startup_busy.mm
bool ocpnios_PresentNativeAlert(QWidget* dialog);  // alert_ios.mm
void ocpnios_HideBusyHud();  // startup_busy.mm
// Opening Options from the toolbar takes 1.5 to 2 s (measured in the simulator, 26 Nov
// 2026): the window is built, shown and laid out before it first paints. Nothing on screen
// showed that the tap was taken; it looked as if the first tap was lost. Now the
// "Working..." indicator (startup_busy.mm, visible after 0.5 s) runs from the tap until
// the new window has painted. A button that opens no window stops it at once.
static bool s_hudWaiting = false;
static bool s_hudWindowShown = false;
void ocpnios_HudUntilWindow() {
  s_hudWaiting = true;
  s_hudWindowShown = false;
  ocpnios_ShowBusyHud();
  QTimer::singleShot(6000, qApp, [] {  // never left running
    if (!s_hudWaiting) return;
    s_hudWaiting = false;
    ocpnios_HideBusyHud();
  });
}
// After the window is shown, the sheet is laid out in several queued steps before it is
// on screen. The indicator goes once the main thread is free again: a 100 ms timer that
// fires on time twice in a row.
static void HudWhenIdle() {
  auto* t = new QElapsedTimer;
  t->start();
  auto* ok = new int(0);
  std::shared_ptr<std::function<void()>> tick = std::make_shared<std::function<void()>>();
  *tick = [t, ok, tick]() {
    const qint64 late = t->elapsed();
    t->restart();
    *ok = late < 160 ? *ok + 1 : 0;
    if (*ok >= 2 || !s_hudWaiting) {
      if (s_hudWaiting) {
        s_hudWaiting = false;
        ocpnios_HideBusyHud();
      }
      delete t;
      delete ok;
      *tick = nullptr;  // breaks the cycle
      return;
    }
    QTimer::singleShot(100, qApp, *tick);
  };
  QTimer::singleShot(100, qApp, *tick);
}
void ocpnios_HudIfNoWindow() {
  if (s_hudWaiting && !s_hudWindowShown) {
    s_hudWaiting = false;
    ocpnios_HideBusyHud();
  }
}

wxString ocpnios_OrigLabel(wxWindow* c);  // fit_width.cpp

// The arrow of a popover (popover_ios.mm): side 0 = the popover is right of the anchor,
// 1 = left, 2 = below, 3 = above; tip in global coordinates.
void ocpnios_PopoverArrow(QWidget* w, int side, const QPoint& tip, const QColor& fill,
                          bool edge);
void ocpnios_PopoverArrowHide(QWidget* w);
QColor ocpnios_NightTint(const QColor& c);  // night_filter.cpp

namespace {

// Kopbalk van een venster (zie EnsureSheetHeader).
const char* const kHeaderName = "ocpnios_sheet_header";
const char* const kSheetProp = "ocpnios_sheet";  // 0 = none, 1 = sheet, 2 = full screen,
// 3 = panel at the bottom, 4 = floating panel, 5 = popover on the iPad

// A window opened from a button (a plugin's toolbar button, a button in a panel at the
// bottom) is anchored to it: on an iPad a small one is a popover next to that button
// (Xander 29 Nov 2026: "popover zo"). The tap's place is kept, not the button: the
// toolbar may slide away before the window shows.
QRect g_anchorRect;  // global
QPointer<QWidget> g_anchorButton;
QElapsedTimer g_anchorTime;
void SetAnchor(QWidget* b) {
  if (!b || !b->isVisible()) return;
  g_anchorRect = QRect(b->mapToGlobal(QPoint(0, 0)), b->size());
  g_anchorButton = b;
  g_anchorTime.start();
}
// The anchor of a window that opens now: a tap within the last 3 s, used once. The
// button comes with it, to place the popover again later (turning the iPad).
QRect TakeAnchor(QPointer<QWidget>* button = nullptr) {
  if (!g_anchorTime.isValid() || g_anchorTime.elapsed() > 3000) return QRect();
  g_anchorTime.invalidate();
  if (button) *button = g_anchorButton;
  return g_anchorRect;
}

// The button a popover points at, kept with the popover.
class AnchorRef : public QObject {
 public:
  using QObject::QObject;
  QPointer<QWidget> button;
  QVariant toolId;  // a toolbar button: the toolbar makes new buttons when the iPad turns
  bool more = false;
};
void RememberAnchor(QWidget* w, const QRect& rect, QWidget* button) {
  w->setProperty("ocpnios_anchor", rect);
  auto* ref = static_cast<AnchorRef*>(
      w->findChild<QObject*>("ocpnios_anchor_ref", Qt::FindDirectChildrenOnly));
  if (!ref) {
    ref = new AnchorRef(w);
    ref->setObjectName("ocpnios_anchor_ref");
  }
  ref->button = button;
  ref->toolId = button ? button->property("ocpnios_toolid") : QVariant();
  // "More" (the tool in its menu) by its own mark: it has no tool id (review 2, K2).
  ref->more = button && button->property("ocpnios_more").toBool();
}
// Where the button is now, if it is on the screen; else an empty rectangle.
QRect AnchorButtonNow(QWidget* w, const QRect& avail) {
  auto* ref = static_cast<AnchorRef*>(
      w->findChild<QObject*>("ocpnios_anchor_ref", Qt::FindDirectChildrenOnly));
  if (!ref) return QRect();
  QWidget* b = ref->button && ref->button->isVisible() ? ref->button.data() : nullptr;
  if (!b && (ref->toolId.isValid() || ref->more))
    for (QWidget* top : QApplication::topLevelWidgets())
      for (QToolButton* t : top->findChildren<QToolButton*>())
        if (t->isVisible() && (ref->more ? t->property("ocpnios_more").toBool()
                                         : t->property("ocpnios_toolid") == ref->toolId))
          b = t;
  if (!b) {
    wxLogMessage("opencpn-ios: popover button not found (ref %d, button %d, tool %s)",
                 ref->button ? 1 : 0, ref->button && ref->button->isVisible() ? 1 : 0,
                 ref->toolId.toString().toUtf8().constData());
    return QRect();
  }
  ref->button = b;
  const QRect r(b->mapToGlobal(QPoint(0, 0)), b->size());
  if (!avail.contains(r.center())) {
    wxLogMessage("opencpn-ios: popover button at %d,%d %dx%d outside %d,%d %dx%d", r.x(), r.y(),
                 r.width(), r.height(), avail.x(), avail.y(), avail.width(), avail.height());
    return QRect();
  }
  return r;
}
// Hoog genoeg voor tikvlakken van 44 pt plus ruimte onder de statusbalk (Xander, 10 nov
// 2026: knoppen te hoog en te klein, bijna de iPad-statusbalk geraakt).
constexpr int kHeaderHeight = 64;

bool IsManagedWindow(QWidget* w) {
  if (!w || !w->isWindow()) return false;
  switch (w->windowType()) {
    case Qt::Popup:
    case Qt::ToolTip:
    case Qt::SplashScreen:
    case Qt::SubWindow:
    case Qt::Desktop:
      return false;
    default:
      return true;
  }
}

// Bruikbaar schermdeel. availableGeometry() van het scherm loopt op iOS onder de
// statusbalk en het eiland door. Het hoofdvenster (QMainWindow van wxFrame) houdt daar
// wel rekening mee: van de bovenkant van de menubalk tot de onderkant van het
// centrale widget. Gebruik dat als het er is.
bool IsMainWindow(QWidget* w);

QRect UsableArea(QWidget* w) {
  QScreen* screen = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
  QRect avail = screen ? screen->availableGeometry() : QRect();
  // Venstermodus (iPadOS 26): alleen het eigen app-venster (app_window.mm).
  const QRect appWin = ocpnios_AppWindowRect();
  if (appWin.isValid() && avail.isValid() &&
      (appWin.width() < avail.width() || appWin.height() < avail.height()))
    avail = avail.intersected(appWin);
  bool haveMain = false;
  for (QWidget* top : QApplication::topLevelWidgets()) {
    auto* mw = qobject_cast<QMainWindow*>(top);
    if (!mw || mw == w || !mw->isVisible() || !mw->centralWidget()) continue;
    // Alleen het hoofdvenster van OpenCPN; een ander los wxFrame (bv. een
    // instrumentpaneel) gaf hier een gebied van 401 pt (Over half zo hoog, 10 nov 2026).
    if (!IsMainWindow(mw)) continue;
    // menuWidget(), niet menuBar(): menuBar() maakt een lege menubalk aan als er geen is.
    QWidget* mb = mw->menuWidget();
    QWidget* first = mb && mb->isVisible() ? mb : mw->centralWidget();
    int top_y = first->mapToGlobal(QPoint(0, 0)).y();
    QWidget* c = mw->centralWidget();
    int bottom_y = c->mapToGlobal(QPoint(0, c->height())).y();
    // Schermvullend blad (Instellingen): ook over de statusregel (SOG/COG) heen; die liep
    // als vreemde strook onder het blad door (Xander, 10 nov 2026).
    if (w->property(kSheetProp).toInt() == 2)
      bottom_y = mw->mapToGlobal(QPoint(0, mw->height() - mw->contentsMargins().bottom())).y();
    // The chart runs under the status bar and the home indicator (ApplySafeArea); windows
    // do not: below the status bar, and above the home indicator except a full sheet and a
    // panel at the bottom, which run to the bottom edge as iOS sheets do (a panel gets
    // the strip's height extra, FitToScreen).
    if (QWindow* qw = mw->windowHandle()) {
      const QMargins m = qw->safeAreaMargins();
      // At dusk and night the status bar is hidden (color_scheme.mm) and the top margin
      // shrinks (iPad: 24 to 0): sheets grew taller at each switch (Xander, build 13).
      // The margin with the bar, per orientation; 24 pt, the iPad bar, if not seen yet.
      static int barTop[2] = {-1, -1};
      const int o = mw->width() > mw->height() ? 1 : 0;
      int marginTop = m.top();
      if (!ocpnios_UiNight())
        barTop[o] = m.top();
      else if (barTop[o] >= 0)
        marginTop = std::max(marginTop, barTop[o]);
      else if (std::min(mw->width(), mw->height()) >= 700)  // iPad
        marginTop = std::max(marginTop, 24);
      top_y = std::max(top_y, mw->mapToGlobal(QPoint(0, marginTop)).y());
      const int sk = w->property(kSheetProp).toInt();
      if (sk != 2 && sk != 3)
        bottom_y = std::min(bottom_y, mw->mapToGlobal(QPoint(0, mw->height() - m.bottom())).y());
    }
    if (bottom_y - top_y > 100) {
      QRect r(avail.left(), top_y, avail.width(), bottom_y - top_y);
      avail = avail.isValid() ? avail.intersected(r) : r;
    }
    // Liggend: links of rechts zit het eiland. De kaart loopt daar onder door, een
    // venster niet (Dashboard-voorkeuren: eiland over tabblad en lijst, 10 nov 2026).
    if (QWindow* qw = mw->windowHandle()) {
      const QMargins m = qw->safeAreaMargins();
      if (m.left() > 0 || m.right() > 0)
        avail.adjust(m.left(), 0, -m.right(), 0);
    }
    haveMain = true;
    break;
  }
  // Zonder hoofdvenster (opstartvensters): statusbalk en thuisbalk zelf vrijhouden.
  // Op de iPad viel de kopbalk van "Safe Restart" anders onder de statusbalk
  // (10 nov 2026). Alleen dan: de veilige zone van een venster dat (nog) deels buiten
  // beeld staat is onbetrouwbaar en maakte bladen half zo hoog (zelfde dag).
  if (!haveMain && avail.isValid()) {
    if (QWindow* qw = w->windowHandle()) {
      const QMargins m = qw->safeAreaMargins();
      if (w->y() <= avail.top() && avail.top() < m.top())
        avail.adjust(0, m.top(), 0, -m.bottom());
    }
  }
  return avail;
}

// Melding van Qt zelf (wxMessageBox) met een lange tekst: Help in de
// Weerrouterings-instellingen was hoger dan het scherm, de OK-knop viel eronder en je
// kon niet meer terug (Xander, 11 nov 2026). De tekst gaat dan in een schuifvlak en de
// melding past op het scherm, in het midden.
void FitMessageBox(QMessageBox* mb) {
  // iOS-meldingen hebben geen pictogram; het desktop-uitroepteken en het rode kruis
  // (wxICON_WARNING/ERROR, bijv. de poortwaarschuwing in de verbindingseditor) vallen weg.
  if (mb->icon() != QMessageBox::NoIcon) mb->setIcon(QMessageBox::NoIcon);
  const QRect avail = UsableArea(mb);
  if (!avail.isValid()) return;
  const int maxH = avail.height() - 32;
  auto* label = mb->findChild<QLabel*>("qt_msgbox_label");
  auto* grid = qobject_cast<QGridLayout*>(mb->layout());
  // QMessageBox zet bij tonen zelf een vaste maat (updateSize); daarom op de werkelijke
  // hoogte letten, niet alleen op sizeHint.
  const int h = std::max(mb->height(), mb->sizeHint().height());
  if (label && grid && h > maxH &&
      !qobject_cast<QScrollArea*>(label->parentWidget() ? label->parentWidget()->parentWidget()
                                                        : nullptr)) {
    auto* sa = new QScrollArea(mb);
    sa->setFrameShape(QFrame::NoFrame);
    sa->setWidgetResizable(true);
    sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    label->setWordWrap(true);
    grid->replaceWidget(label, sa);
    sa->setWidget(label);
    // Ruimte voor knoppen en marges (~140 pt). Qt rekent de melding daarna zelf opnieuw
    // uit (LayoutRequest) met dit vaste schuifvlak.
    sa->setFixedHeight(std::max(120, maxH - 140));
    sa->setMinimumWidth(std::min(avail.width() - 120, 420));
    sa->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
  }
  // Midden op het scherm, binnen het bruikbare deel.
  QPointer<QMessageBox> g(mb);
  QTimer::singleShot(0, mb, [g]() {
    if (!g) return;
    const QRect a = UsableArea(g);
    if (!a.isValid()) return;
    // Niet breder dan het scherm met een rand ernaast; met kader zoals een melding.
    if (g->width() > a.width() - 32) g->setFixedWidth(a.width() - 32);
    if (!g->property("ocpnios_mbframe").toBool()) {
      g->setProperty("ocpnios_mbframe", true);
      g->setStyleSheet(g->styleSheet() + "QMessageBox { border: 1px solid #a0a0a8; }");
    }
    QRect r = g->geometry();
    r.moveCenter(a.center());
    if (r.top() < a.top()) r.moveTop(a.top());
    g->move(r.topLeft());
  });
}

// Instrumentpaneel (soort 4) als iOS-kaart met afgeronde hoeken. Via de laag van het
// UIView (action_sheet.mm): een QWidget-masker gaf op de iPhone kleine, hoekige trapjes
// (simulator 11 nov 2026).
void RoundPanel(QWidget* w) { ocpnios_RoundWindow(w, 10); }

// Groot scherm (iPad, iPad-app op de Mac): ook de korte kant minstens 700 pt.
bool LargeScreen(const QRect& avail) { return std::min(avail.width(), avail.height()) >= 700; }

// Weather Routing's panel while computing (ocpnios_SheetToHalfPanel): half the screen. On a
// phone in landscape half is a strip with only the progress: there almost all of it, at the
// left, the chart beside it.
int HalfPanelHeight(const QRect& avail) {
  return avail.width() > avail.height() && !LargeScreen(avail) ? avail.height() * 9 / 10
                                                                : avail.height() / 2;
}

// Breedte van een blad. iPad: als een iOS-blad in het midden, hooguit 720 pt, ook
// liggend; schermvullend oogde als een desktopvenster (Xander 26 nov 2026: "bij kantelen
// zijn de menuschermen op de iPad helemaal schermvullend"). iPhone: de volle breedte.
int SheetWidth(const QRect& avail, int sheet) {
  if (sheet == 3 || !LargeScreen(avail)) return avail.width();
  return std::min(avail.width() - 40, 720);
}

// Ruimte boven een groot blad, zodat de kaart erachter zichtbaar blijft zoals bij iOS.
int SheetTopGap(const QRect& avail) { return LargeScreen(avail) ? 24 : 8; }

// The home indicator strip at the bottom of the screen (0 on a Mac or with a home
// button). A panel at the bottom gets it extra: it runs to the edge, its content as
// high as before.
int HomeStrip(QWidget* w) {
  for (QWidget* top : QApplication::topLevelWidgets())
    if (auto* mw = qobject_cast<QMainWindow*>(top); mw && mw != w && IsMainWindow(mw))
      if (QWindow* qw = mw->windowHandle()) return std::max(0, qw->safeAreaMargins().bottom());
  return 0;
}

// iPad popover (kind 5): as wide as an iOS popover (375 pt, wider when the content
// needs it), as high as the content, next to the button it opened from with an arrow to
// it: right of a button on the left edge (the toolbar), else left, below or above it.
// Without an anchor (a window that asked for it itself) in the middle, without an arrow.
constexpr int kPopoverArrow = 13;  // depth of the arrow
void PlacePopover(QWidget* w, const QRect& avail) {
  wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w);
  if (w->maximumWidth() < avail.width() || w->maximumHeight() < avail.height()) {
    w->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    if (ww) ww->SetMaxSize(wxDefaultSize);
  }
  const wxSize need =
      ww && ww->GetSizer() ? ww->GetSizer()->GetMinSize() : wxSize(w->width(), w->height());
  const int width = std::min(std::clamp(need.x, 375, 480), avail.width() - 32);
  // What does not fit scrolls (UpdateSheetScroll). Exactly the sizer's minimum: a list
  // takes its present height as its minimum (Watchdog), so anything added here made the
  // popover 4 pt higher with every new fit, after each turn of the iPad.
  const int height = std::min(need.y, avail.height() * 85 / 100);
  if (w->minimumWidth() > width || w->minimumHeight() > height) {
    w->setMinimumSize(std::min(w->minimumWidth(), width), std::min(w->minimumHeight(), height));
    if (ww) ww->SetMinSize(wxSize(-1, -1));
  }
  // After turning the iPad or a change of the app's window (multitasking): where the
  // button is now. The kept rectangle only while the screen stays the same: the toolbar
  // can slide away before the popover shows.
  QRect a = w->property("ocpnios_anchor").toRect();
  if (a.isValid() && w->property("ocpnios_anchor_area").toRect() != avail) {
    a = AnchorButtonNow(w, avail);
    w->setProperty("ocpnios_anchor", a);
  }
  w->setProperty("ocpnios_anchor_area", avail);
  const int margin = 8, gap = kPopoverArrow + 2;
  int x = avail.left() + (avail.width() - width) / 2;
  int y = avail.top() + (avail.height() - height) / 2;
  int side = -1;
  QPoint tip;
  auto clampY = [&](int want) {
    return std::clamp(want, avail.top() + margin, avail.bottom() - height - margin);
  };
  auto clampX = [&](int want) {
    return std::clamp(want, avail.left() + margin, avail.right() - width - margin);
  };
  if (a.isValid()) {
    if (a.right() + gap + width + margin <= avail.right()) {
      side = 0;
      x = a.right() + 1 + gap;
      y = clampY(a.center().y() - 44);
      tip = QPoint(a.right() + 3, a.center().y());
    } else if (a.left() - gap - width - margin >= avail.left()) {
      side = 1;
      x = a.left() - gap - width;
      y = clampY(a.center().y() - 44);
      tip = QPoint(a.left() - 3, a.center().y());
    } else if (a.bottom() + gap + height + margin <= avail.bottom()) {
      side = 2;
      x = clampX(a.center().x() - width / 2);
      y = a.bottom() + 1 + gap;
      tip = QPoint(a.center().x(), a.bottom() + 3);
    } else {
      side = 3;
      x = clampX(a.center().x() - width / 2);
      y = std::max(avail.top() + margin, a.top() - gap - height);
      tip = QPoint(a.center().x(), a.top() - 3);
    }
  }
  const QRect g(x, y, width, height);
  if (w->geometry() != g) w->setGeometry(g);
  w->setProperty("ocpnios_popover_h", height);  // for a panel that becomes a popover again
  ocpnios_RoundWindow(w, 13);
  if (side < 0) {
    ocpnios_PopoverArrowHide(w);
    w->setProperty("ocpnios_arrow_rect", QRect());
    return;
  }
  // Not in a rounded corner (13 pt) of the popover: the arrow (26 pt wide) along the
  // straight part of the edge, even if it then points a little beside the button's middle.
  constexpr int kCorner = 13 + 13;
  if (side <= 1) {
    if (height > 2 * kCorner) tip.setY(std::clamp(tip.y(), y + kCorner, y + height - kCorner));
  } else if (width > 2 * kCorner) {
    tip.setX(std::clamp(tip.x(), x + kCorner, x + width - kCorner));
  }
  // The arrow's own rectangle: a tap there is a tap on the popover (WindowFitFilter).
  const QRect arrow = side == 0   ? QRect(tip.x(), tip.y() - 13, kPopoverArrow + 1, 26)
                      : side == 1 ? QRect(tip.x() - kPopoverArrow - 1, tip.y() - 13,
                                          kPopoverArrow + 1, 26)
                      : side == 2 ? QRect(tip.x() - 13, tip.y(), 26, kPopoverArrow + 1)
                                  : QRect(tip.x() - 13, tip.y() - kPopoverArrow - 1, 26,
                                          kPopoverArrow + 1);
  w->setProperty("ocpnios_arrow_rect", arrow);
  // The arrow in the colour of the header it joins (the sheet colour). At dusk and night
  // the window is dimmed red by its own filter, which does not reach this native view:
  // the same red here, without the grey edge (night_filter.cpp).
  QColor fill = w->palette().color(QPalette::Window);
  if (ocpnios_UiLook() >= kUiDusk) fill = ocpnios_NightTint(fill);
  ocpnios_PopoverArrow(w, side, tip, fill, ocpnios_UiLook() < kUiDusk);
}

void EnsureGrabber(QWidget* dialog, QWidget* header);  // below

// Done and Cancel back in a popover's header: it is modal (taps beside it do not reach
// the app) or it becomes a panel. Only the buttons the popover hid.
// The windows that become a popover from their button (review 2 of the popovers, B1):
// Watchdog's alarm list and the radar's status window. By class name (plugins may not
// share the app's type info for dynamic_cast).
bool IsPopoverWindow(wxWindow* ww) {
  if (!ww) return false;
  const std::string n = typeid(*ww).name();
  for (const char* c : {"WatchdogDialog", "RadarPlugin10MessageBox"})
    if (n.find(c) != std::string::npos) return true;
  return false;
}

// A popover that is modal (ShowModal after Show, or shown modal again): Done and Cancel
// back, at 0 and 250 ms (Qt makes it modal after showing it).
void ShowPopoverButtons(QWidget* w);
void CheckPopoverModal(QWidget* w) {
  QPointer<QWidget> guard(w);
  for (int ms : {0, 250})
    QTimer::singleShot(ms, w, [guard]() {
      if (guard && guard->isVisible() && guard->property(kSheetProp).toInt() == 5 &&
          (guard->isModal() || QApplication::activeModalWidget() == guard))
        ShowPopoverButtons(guard);
    });
}

void ShowPopoverButtons(QWidget* w) {
  QWidget* header = w->findChild<QWidget*>(kHeaderName);
  if (!header) return;
  for (const char* n : {"ocpnios_sheet_done", "ocpnios_sheet_cancel"})
    if (auto* hb = header->findChild<QPushButton*>(n))
      if (hb->property("ocpnios_popover_hid").toBool()) {
        hb->setProperty("ocpnios_popover_hid", false);
        hb->show();
      }
  // The header as that of any sheet again: no blocks that kept the title in the middle.
  for (const char* n : {"ocpnios_title_balance", "ocpnios_title_balance_r"})
    if (QWidget* b = header->findChild<QWidget*>(n)) b->setFixedWidth(0);
}

void PopoverToPanel(QWidget* w) {
  w->setProperty("ocpnios_was_popover", true);
  ocpnios_PopoverArrowHide(w);
  w->setProperty("ocpnios_arrow_rect", QRect());
  w->setProperty("ocpnios_anchor", QRect());
  w->setProperty(kSheetProp, 3);
  ShowPopoverButtons(w);
  if (QWidget* header = w->findChild<QWidget*>(kHeaderName)) EnsureGrabber(w, header);
}

void FitToScreen(QWidget* w) {
  // Shown as an iOS alert (alert_ios.mm): the dialog itself stays out of sight.
  if (w->property("ocpnios_nativealert").toBool()) return;
  const QRect avail = UsableArea(w);
  if (!avail.isValid()) return;
  QRect g = w->geometry();
  // iOS-blad (zie EnsureSheetHeader): volle breedte, groot venster ook volle hoogte.
  const int sheet = w->property(kSheetProp).toInt();
  if (sheet == 5) {
    // A popover whose button is gone after turning the iPad, or an app window too narrow
    // for a popover (Split View, Slide Over): a panel at the bottom with Done, as on an
    // iPhone (review of the popovers, point 3).
    const bool lost = w->property("ocpnios_anchor").toRect().isValid() &&
                      w->property("ocpnios_anchor_area").toRect() != avail &&
                      !AnchorButtonNow(w, avail).isValid();
    // Right after turning, the toolbar may still stand where it was: look again a moment
    // later before giving up the popover.
    if (lost && LargeScreen(avail) && !w->property("ocpnios_anchor_retry").toBool()) {
      w->setProperty("ocpnios_anchor_retry", true);
      QPointer<QWidget> guard(w);
      QTimer::singleShot(500, w, [guard]() {
        if (!guard) return;
        if (guard->isVisible()) FitToScreen(guard);  // a second miss: a panel
        guard->setProperty("ocpnios_anchor_retry", false);
      });
      return;
    }
    if (!LargeScreen(avail) || lost) {
      wxLogMessage("opencpn-ios: popover to panel (area %dx%d, button %s)", avail.width(),
                   avail.height(), lost ? "gone" : "there");
      PopoverToPanel(w);
      FitToScreen(w);
      return;
    }
    PlacePopover(w, avail);
    return;
  }
  if (sheet >= 1 && sheet <= 3) {
    // wx/Qt geven het venster bij openen een maximale maat gelijk aan het scherm van
    // dat moment (staand 440 breed); liggend bleef het blad daardoor 440 breed (gemeten
    // 10 nov 2026). Grens opheffen.
    if (w->maximumWidth() < avail.width() || w->maximumHeight() < avail.height()) {
      w->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
      if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w)) ww->SetMaxSize(wxDefaultSize);
    }
    g.setWidth(SheetWidth(avail, sheet));
    // wx zet bij Fit() een minimum gelijk aan de desktopmaat (Tactics: 450 pt op 440).
    // Not wider than the sheet either: on an iPad a sheet is at most 720 pt, and Navico's
    // settings (minimum 1034 pt) ran off the right edge with Done (29 Nov 2026).
    if (w->minimumWidth() > g.width() || w->minimumHeight() > avail.height()) {
      // Ook de hoogte: VDR viel anders over de statusregel; wat niet past schuift
      // (UpdateSheetScroll).
      const int mw = std::min(w->minimumWidth(), g.width());
      const int mh = std::min(w->minimumHeight(), avail.height());
      w->setMinimumSize(mw, mh);
      if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w)) ww->SetMinSize(wxSize(mw, mh));
    }
  }
  if (sheet == 2) g.setHeight(avail.height() - SheetTopGap(avail));
  // A sheet that says how high its content is (Settings, options_ios.cpp), on an iPad (and
  // the iPad app on a Mac): in the middle, no higher than that, at most 85% of the screen
  // (Xander, ronde 9: "niet groter dan nodig"). On an iPhone the large iOS sheet, which
  // keeps its height from page to page.
  const int wantH =
      sheet == 2 && LargeScreen(avail) ? w->property("ocpnios_want_h").toInt() : 0;
  if (wantH > 0) {
    const int maxH = avail.height() * 85 / 100;
    g.setHeight(std::min(std::max(wantH, 240), maxH));
    if (w->minimumHeight() > g.height()) {
      w->setMinimumHeight(0);
      if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w))
        ww->SetMinSize(wxSize(ww->GetMinSize().x, -1));
    }
  }
  if (sheet == 3) {
    // Paneel onderin: zo hoog als de inhoud (de kopbalk zit als lege regel in de
    // sizer), hooguit de helft van het scherm (liggend 70%); wat niet past schuift.
    // Liggend niet schermbreed maar hooguit 520 pt, zodat de kaart zichtbaar blijft
    // (GRIB liggend dekte de kaart bijna helemaal af, 10 nov 2026).
    const bool landscape = avail.width() > avail.height();
    if (landscape) g.setWidth(std::min(avail.width(), 520));
    // Een zwevend AUI-paneel staat staand hooguit op 60%: de Navico-stuurautomaat
    // (koersboog, twee rijen standen, koersknoppen, melding) heeft op de iPhone ruim de
    // helft nodig (13 nov 2026).
    // A small window from a button (popover on the iPad, "ocpnios_popsheet"): up to 60 %.
    const int maxPct = landscape ? 70 : w->property("ocpnios_popsheet").toBool() ? 60 : 50;
    // A floating pane (QMainWindow) as a panel: the strip under its content, above the
    // home indicator, in the sheet colour. Unpainted it was black under the AIS target
    // list (visual review build 13, I6).
    if (auto* mwin = qobject_cast<QMainWindow*>(w)) {
      auto* fill = mwin->findChild<QWidget*>("ocpnios_homefill", Qt::FindDirectChildrenOnly);
      if (!fill) {
        fill = new QWidget(mwin);
        fill->setObjectName("ocpnios_homefill");
        fill->setAttribute(Qt::WA_TransparentForMouseEvents);
        fill->setAttribute(Qt::WA_StyledBackground);
      }
      // Under the central widget, to the bottom of the window (again after each fit).
      QWidget* c = mwin->centralWidget();
      const int top = c ? c->geometry().bottom() + 1 : g.height();
      fill->setGeometry(0, top, g.width(), std::max(0, g.height() - top));
      // The colour of the sheet's ground (fit_width.cpp, ocpnios_SheetStyle, %8).
      fill->setStyleSheet(QString("background-color: %1;")
                              .arg(ocpnios_UiLook() == kUiLight ? "#f2f2f7" : "#000000"));
      fill->lower();
      fill->show();
    }
    if (w->property("ocpnios_tall").toBool()) {
      // A table: the largest panel height, whatever its sizer asks.
      g.setHeight(avail.height() * maxPct / 100 + HomeStrip(w));
      if (w->minimumHeight() > g.height()) w->setMinimumHeight(0);
    } else if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w))
      if (ww->GetSizer()) {
        // Bij een wxFrame (QMainWindow, zoals het zwevende AUI-venster) zit de kopbalk
        // niet in de sizer maar is hij de menuWidget: erbij tellen. Zonder kreeg de
        // Navico-stuurautomaat 66 pt te weinig en werd de koersboog platgedrukt.
        const bool aui = dynamic_cast<wxAuiFloatingFrame*>(ww) != nullptr;
        const int extra = qobject_cast<QMainWindow*>(w) ? kHeaderHeight : 0;
        const int want = std::min(ww->GetSizer()->GetMinSize().y + extra + 4,
                                  avail.height() * (aui && !landscape ? 60 : maxPct) / 100);        if (w->minimumHeight() > want) {
          w->setMinimumHeight(0);
          ww->SetMinSize(wxSize(ww->GetMinSize().x, -1));
        }
        g.setHeight(want + HomeStrip(w));
      } else if (dynamic_cast<wxAuiFloatingFrame*>(ww)) {
        // Zwevend AUI-paneel: geen eigen sizer; de hoogte van het paneel erin plus de
        // kopbalk (bij een QMainWindow de menuWidget).
        int inner = 0;
        for (wxWindow* c : ww->GetChildren())
          if (!c->IsTopLevel() && c->IsShown()) inner = std::max(inner, c->GetBestSize().y);
        if (inner > 0) {
          const int extra = qobject_cast<QMainWindow*>(w) ? kHeaderHeight : 0;
          g.setHeight(std::min(inner + extra + 4,
                               avail.height() * (landscape ? 70 : 60) / 100));
          if (w->minimumHeight() > g.height()) w->setMinimumHeight(0);
        }
      }
  }
  // A panel the user dragged to another height (grabber, PanelGrabber below) keeps it.
  if (sheet == 3) {
    // Weather Routing's half panel, not dragged since: its height for the screen as it is now.
    if (w->property("ocpnios_halfauto").toBool())
      w->setProperty("ocpnios_userh", HalfPanelHeight(avail));
    const int uh = w->property("ocpnios_userh").toInt();
    if (uh > 0) {
      g.setHeight(std::min(uh, avail.height() * 92 / 100));
      if (w->minimumHeight() > g.height()) w->setMinimumHeight(0);
    }
  }
  int width = std::min(g.width(), avail.width());
  const int height = std::min(g.height(), avail.height());
  const int x = std::clamp(g.x(), avail.left(), avail.left() + avail.width() - width);
  int y = std::clamp(g.y(), avail.top(), avail.top() + avail.height() - height);
  int xx = x;
  if (sheet == 3) {
    // Paneel onderin. Meer panelen tegelijk (Stuurautomaat en pypilot) lagen precies
    // over elkaar (iPad, 10 nov 2026). Nu een stapel: het eerst geopende onderaan, een
    // later geopend paneel erboven; liggend eerst naast elkaar zolang dat past.
    const bool landscape = avail.width() > avail.height();
    const qint64 mine = w->property("ocpnios_shownseq").toLongLong();
    std::vector<QWidget*> earlier;
    for (QWidget* o : QApplication::topLevelWidgets()) {
      if (o == w || !o->isVisible() || o->property(kSheetProp).toInt() != 3) continue;
      const qint64 seq = o->property("ocpnios_shownseq").toLongLong();
      if (mine > 0 && seq > mine) continue;
      earlier.push_back(o);
    }
    std::sort(earlier.begin(), earlier.end(), [](QWidget* a, QWidget* b) {
      return a->property("ocpnios_shownseq").toLongLong() <
             b->property("ocpnios_shownseq").toLongLong();
    });
    int beside = 0, below = 0;
    for (QWidget* o : earlier) {
      if (landscape && beside + o->width() + width <= avail.width())
        beside += o->width();
      else
        below = std::max(below, avail.top() + avail.height() - o->y());
    }
    y = std::max(avail.top(), avail.top() + avail.height() - height - below);
    if (landscape) xx = avail.left() + (below > 0 ? 0 : beside);
  }
  // Blad: in het midden; een groot blad (soort 2) met een kier bovenaan, zodat het als
  // blad over de kaart ligt en niet als schermvullend venster.
  if (sheet == 1 || sheet == 2) xx = avail.left() + (avail.width() - width) / 2;
  if (sheet == 2) y = avail.top() + SheetTopGap(avail);
  if (wantH > 0) y = avail.top() + (avail.height() - height) / 2;
  // Zwevend paneel dat vrij moet staan (Navico-stuurautomaat): de eerste keer onderin,
  // rechts van de werkbalk; past het daar niet, dan onder de werkbalk. Daarna houdt het
  // de plek waar de gebruiker het heen sleept.
  if (sheet == 4 && w->property("ocpnios_place_clear").toBool() &&
      !w->property("ocpnios_placed").toBool()) {
    w->setProperty("ocpnios_placed", true);
    const QRect tb = ocpnios_ToolbarRect();
    xx = avail.left() + 8;
    y = avail.top() + avail.height() - height - 8;
    if (tb.isValid()) {
      // Rechts van de werkbalk; op een smal scherm (iPhone staand) zo smal als de ruimte
      // daar, zodat de werkbalk met MOB bereikbaar blijft.
      const int room = avail.left() + avail.width() - 8 - (tb.right() + 8);
      xx = tb.right() + 8;
      if (width > room && room >= 260) {
        width = room;
        if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w)) ww->SetMinSize(wxSize(-1, -1));
        if (w->minimumWidth() > width) w->setMinimumWidth(width);
      }
    }
  }
  // An instrument panel (Dashboard) never over the toolbar: after rotating to
  // landscape the Dashboard kept its x and covered part of the toolbar buttons.
  if (sheet == 4) {
    const QRect tb = ocpnios_ToolbarRect();
    if (tb.isValid() && QRect(xx, y, width, height).intersects(tb) &&
        tb.right() + 8 + width <= avail.left() + avail.width())
      xx = tb.right() + 8;
  }
  // Melding (ocpnios_alert): in het midden, ook na verschalen van het app-venster.
  if (sheet == 0 && w->property("ocpnios_alert").toBool()) {
    xx = avail.left() + (avail.width() - width) / 2;
    y = avail.top() + (avail.height() - height) / 2;
  }
  const QRect fitted(xx, y, width, height);
  if (fitted != w->geometry()) w->setGeometry(fitted);
  // Afgeronde hoeken voor bladen en panelen onderin, zoals iOS-bladen (Xander 26 nov
  // 2026: "dan zouden het wel afgeronde hoeken moeten zijn", "van elk veld dat zweeft
  // afgeronde hoeken"). Via de laag van het venster, zoals RoundPanel.
  if (sheet >= 1 && sheet <= 3 && !w->property("ocpnios_rounded").toBool()) {
    w->setProperty("ocpnios_rounded", true);
    QPointer<QWidget> guard(w);
    QTimer::singleShot(0, w, [guard]() { if (guard) ocpnios_RoundWindow(guard, 12); });
  }
}

// Kolomkoppen van lijsten (wxListCtrl): OpenCPN geeft kolommen een breedte in tekens
// van de desktopletter; met de grotere iOS-letter werden koppen afgekapt ("/olgmodu",
// "cheepsnaa" in MMSI Eigenschappen, iPad, 10 nov 2026). Elke kolom minstens zo breed
// als zijn kop; breder mag (de gebruiker of OpenCPN), smaller niet.
void WidenHeaderSections(QHeaderView* h) {
  if (!h || h->orientation() != Qt::Horizontal || !h->model()) return;
  const QFontMetrics fm(h->font());
  for (int i = 0; i < h->count(); ++i) {
    if (h->isSectionHidden(i) || h->sectionSize(i) == 0) continue;
    const QString text = h->model()->headerData(i, Qt::Horizontal).toString();
    if (text.isEmpty()) continue;
    const int need = fm.horizontalAdvance(text) + 24;
    if (h->sectionSize(i) < need) h->resizeSection(i, need);
  }
}

// Voortgangsvenster: binnen beeld en in het midden. wx maakt het breder als de melding
// langer wordt (Fit() in wxGenericProgressDialog::UpdateMessage) en laat de linkerkant
// staan; liggend op de iPad viel het zo rechts buiten beeld (Xander, 10 nov 2026).
void CenterProgress(QWidget* w) {
  const QRect avail = UsableArea(w);
  if (!avail.isValid()) return;
  const int width = std::min(w->width(), avail.width() - 16);
  const int height = std::min(w->height(), avail.height());
  if (w->minimumWidth() > width) w->setMinimumWidth(width);
  const int x = avail.left() + (avail.width() - width) / 2;
  const int y = avail.top() + (avail.height() - height) / 2;
  const QRect want(x, y, width, height);
  if (want != w->geometry()) w->setGeometry(want);
}

// Voortgangsmelding: OpenCPN zet hier het volledige pad van de kaart of map in
// ("/Users/.../Documents/Kaarten"). Een iOS-voortgangsmelding noemt alleen wat er
// gebeurt; de bestandsnaam is genoeg. De tekst wordt bij elke Update() opnieuw gezet,
// dus bij het tekenen inkorten tot het laatste deel van het pad.
class ProgressPathFilter : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject* o, QEvent* e) override {
    if (e->type() == QEvent::Paint) {
      if (auto* l = qobject_cast<QLabel*>(o)) {
        QString t = l->text();
        // OpenCPN pads the first message with dots to make the dialog wide ("OpenCPN
        // Chart Update....."); wrapped, only "...rking......" showed. No dots.
        static const QRegularExpression dots("\\.{4,}\\s*$");
        if (t.contains(dots)) {
          t.remove(dots);
          l->setText(t.trimmed());
        }
        // ENC Prepare (ParseAllENC, after Done in Download Charts) says how far each chart
        // lies from the boat, then "ENC Completed."; on an iPhone two lines in a box of one,
        // over the title (5 Dec 2026). The count says how far along it is.
        QString dist = QString::fromUtf8(
            wxGetTranslation("Distance from Ownship:  %4.0f NMi").utf8_str().data());
        dist = dist.left(dist.indexOf('%')).trimmed();
        const QString done = QString::fromUtf8(wxGetTranslation("ENC Completed.").utf8_str().data());
        if ((!dist.isEmpty() && t.startsWith(dist)) || t == done) {
          if (QProgressBar* bar = l->window()->findChild<QProgressBar*>()) {
            const int total = std::max(1, bar->maximum() - 1);  // ParseAllENC: count + 1
            const int n = std::clamp(bar->value(), 1, total);
            l->setText(QString::fromUtf8(
                wxString::Format(ocpnios_Tr("%d of %d", "%d van %d"), n, total).utf8_str().data()));
          }
          return false;
        }
        const int slash = t.lastIndexOf('/');
        if (slash >= 0 && slash < t.size() - 1) l->setText(t.mid(slash + 1));
      }
    }
    return false;
  }
};

// Voortgangsvenster in de vorm van een iOS-melding (Xander, 26 nov 2026: "vlak daarvoor
// kwam nog een andere OpenCPN melding ... en dat was niet in deze stijl", het bijwerken
// van de kaartdatabase op de Mac). Zelfde opmaak als ocpnios_AlertStyle: afgerond,
// lichtgrijs, geen kader. De venstertitel staat vet in het midden (iOS tekent geen
// titelbalk), de melding eronder in het midden, een dun blauw balkje, en zonder de
// regels met verstreken, geschatte en resterende tijd. Geldt voor alle
// wxGenericProgressDialog's (kaartdatabase, SENC, downloads, GPX-import).
void ProgressLook(QWidget* dialog, wxGenericProgressDialog* pd) {
  if (dialog->property("ocpnios_progresslook").toBool()) return;
  dialog->setProperty("ocpnios_progresslook", true);
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  ocpnios_AlertStyle(dialog);
  dialog->setAttribute(Qt::WA_StyledBackground, true);
  dialog->setStyleSheet(
      dialog->styleSheet() +
      QString(" QDialog#ocpnios_alert_dialog QProgressBar { border: none; background: %1;"
              "   border-radius: 2px; min-height: 4px; max-height: 4px; }"
              " QDialog#ocpnios_alert_dialog QProgressBar::chunk { background: %2;"
              "   border-radius: 2px; }")
          .arg(dark ? "#48484a" : "#d1d1d6", ocpnios_Accent()));
  for (QProgressBar* bar : dialog->findChildren<QProgressBar*>()) bar->setTextVisible(false);

  wxSizer* top = pd->GetSizer();
  if (!top) return;
  // Tijdregels weg: dat is het enige rooster (wxFlexGridSizer) in het venster.
  for (wxSizerItem* item : top->GetChildren()) {
    if (item->IsSizer() && dynamic_cast<wxFlexGridSizer*>(item->GetSizer()))
      item->Show(false);
  }
  // Melding over de hele breedte, tekst in het midden; paden worden bestandsnamen.
  for (wxSizerItem* item : top->GetChildren()) {
    auto* st = item->IsWindow() ? dynamic_cast<wxStaticText*>(item->GetWindow()) : nullptr;
    if (!st) continue;
    item->SetFlag(item->GetFlag() | wxEXPAND);
    if (auto* ql = qobject_cast<QLabel*>(st->GetHandle())) {
      ql->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
      ql->setWordWrap(true);
      ql->installEventFilter(new ProgressPathFilter(ql));
    }
  }
  // The button row (Cancel, Skip) over the full width, a button as wide as its share: as
  // the buttons of an iOS alert. wx right-aligns the row; on an iPad Cancel stood on the
  // right under a separator half as wide (Climatology's loading window, 28 Nov 2026).
  for (wxSizerItem* item : top->GetChildren()) {
    wxSizer* row = item->IsSizer() ? item->GetSizer() : nullptr;
    if (!row || dynamic_cast<wxFlexGridSizer*>(row)) continue;
    bool buttons = false;
    for (wxSizerItem* c : row->GetChildren())
      if (c->IsWindow() && dynamic_cast<wxButton*>(c->GetWindow())) buttons = true;
    if (!buttons) continue;
    item->SetFlag((item->GetFlag() | wxEXPAND) & ~(wxALIGN_RIGHT | wxALIGN_CENTER_HORIZONTAL));
    for (wxSizerItem* c : row->GetChildren()) {
      if (c->IsSpacer()) c->SetProportion(0);
      if (c->IsWindow() && dynamic_cast<wxButton*>(c->GetWindow())) {
        c->SetProportion(1);
        c->SetFlag(c->GetFlag() | wxEXPAND);
      }
    }
  }
  // Titel bovenaan, vet, zoals de kop van een iOS-melding. Without "OpenCPN " in front
  // ("OpenCPN Chart Update", "OpenCPN ENC Prepare"): short, as on a chart plotter.
  wxString title = pd->GetTitle();
  if (title.StartsWith("OpenCPN ")) title = title.Mid(8);
  if (!title.empty()) {
    auto* head = new wxStaticText(pd, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
                                  wxALIGN_CENTRE_HORIZONTAL);
    wxFont f = head->GetFont();
    f.SetWeight(wxFONTWEIGHT_SEMIBOLD);
    head->SetFont(f);
    if (auto* ql = qobject_cast<QLabel*>(head->GetHandle()))
      ql->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    top->Insert(0, head, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);
  }
  // Smal zoals een iOS-melding (270 pt). wx maakt het venster bij een langere melding
  // breder (Fit() in UpdateMessage, het label groeit mee met het volledige pad); een
  // maximale breedte op het Qt-venster houdt het smal, de sizer legt het label dan
  // binnen die breedte neer (wxEXPAND).
  const QRect avail = UsableArea(dialog);
  const int maxw = avail.isValid() ? std::min(300, avail.width() - 32) : 300;
  for (wxSizerItem* item : top->GetChildren()) {
    if (auto* st = item->IsWindow() ? dynamic_cast<wxStaticText*>(item->GetWindow()) : nullptr)
      st->SetMinSize(wxSize(1, -1));
  }
  dialog->setMaximumWidth(maxw);
  dialog->setMinimumWidth(std::min(270, maxw));
  pd->Fit();
  pd->Layout();
}

// Kopbalk (10 nov 2026, op verzoek van Xander, vervangt het ronde sluitkruisje): iOS
// tekent geen titelbalk. Elk venster krijgt bovenin een balk zoals een iOS-blad:
// links "Annuleren", in het midden de titel, rechts "Gereed" (vet). Die knoppen
// drukken de eigen OK/Sluiten- en Annuleren-knoppen van het wx-venster in; de originelen
// worden verborgen. Zonder eigen knop sluit "Gereed" het venster (QWidget::close(), wat
// wxQt een wxCloseEvent maakt). Zie EnsureSheetHeader.

void ElideTitle(QWidget* header);

// Panel at the bottom (GRIB, autopilot, AIS list) as an iOS sheet with detents (review
// point 10): a grabber at the top of its header; drag the header to a third, half or
// almost all of the screen, drag it down to close. The panel keeps the chosen height
// (FitToScreen). Taps on the header's buttons are theirs.
class PanelGrabber : public QObject {
 public:
  explicit PanelGrabber(QWidget* header) : QObject(header) {
    m_pill = new QWidget(header);
    m_pill->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_pill->setFixedSize(36, 5);
    m_pill->setStyleSheet("background: rgba(128,128,128,0.55); border-radius: 2px;");
    header->installEventFilter(this);
  }
  void Place(QWidget* header) {
    // Only a panel at the bottom; a panel that became a popover again has none.
    QWidget* dlg = header->window();
    if (dlg && dlg->property(kSheetProp).toInt() != 3) {
      m_pill->hide();
      return;
    }
    m_pill->move((header->width() - m_pill->width()) / 2, 5);
    m_pill->raise();
    m_pill->show();
  }

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    auto* header = qobject_cast<QWidget*>(obj);
    QWidget* dlg = header ? header->window() : nullptr;
    if (!dlg) return false;
    if (dlg->property(kSheetProp).toInt() != 3 && ev->type() != QEvent::Show &&
        ev->type() != QEvent::Resize)
      return false;
    switch (ev->type()) {
      case QEvent::Resize:
      case QEvent::Show:
        Place(header);
        return false;
      case QEvent::MouseButtonPress: {
        auto* me = static_cast<QMouseEvent*>(ev);
        m_startY = me->globalPosition().y();
        m_startH = dlg->height();
        m_bottom = dlg->geometry().bottom();
        m_drag = false;
        m_down = true;
        // Accept it: otherwise the press went on to the window and the moves with it
        // (the header's buttons take their own presses before this).
        ev->accept();
        return true;
      }
      case QEvent::MouseMove: {
        if (!m_down) return false;
        const qreal dy = static_cast<QMouseEvent*>(ev)->globalPosition().y() - m_startY;
        if (!m_drag && std::abs(dy) < 8) return false;
        m_drag = true;
        dlg->setProperty("ocpnios_halfauto", QVariant());  // the user's height from now on
        const QRect avail = UsableArea(dlg);
        const int h = std::clamp(int(m_startH - dy), 80, avail.height() * 92 / 100);
        dlg->setGeometry(dlg->x(), m_bottom - h + 1, dlg->width(), h);
        return true;
      }
      case QEvent::MouseButtonRelease: {
        if (!m_down) return false;
        m_down = false;
        if (!m_drag) return false;
        m_drag = false;
        const QRect avail = UsableArea(dlg);
        const int h = dlg->height();
        const int third = avail.height() / 3;
        if (h < m_startH && h < third - 40) {  // dragged down: close
          dlg->setProperty("ocpnios_userh", QVariant());
          dlg->setProperty("ocpnios_halfauto", QVariant());
          if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(dlg))
            ww->CallAfter([ww] { ww->Close(); });
          return true;
        }
        int best = third;
        for (int d : {third, avail.height() / 2, avail.height() * 9 / 10})
          if (std::abs(d - h) < std::abs(best - h)) best = d;
        dlg->setProperty("ocpnios_userh", best);
        dlg->setProperty("ocpnios_halfauto", QVariant());
        FitToScreen(dlg);
        return true;
      }
      default:
        return false;
    }
  }

 private:
  QWidget* m_pill;
  qreal m_startY = 0;
  int m_startH = 0, m_bottom = 0;
  bool m_down = false, m_drag = false;
};

void EnsureGrabber(QWidget* dialog, QWidget* header) {
  if (!header || dialog->property(kSheetProp).toInt() != 3) return;
  auto* g = static_cast<PanelGrabber*>(header->property("ocpnios_grabber").value<QObject*>());
  if (!g) {
    g = new PanelGrabber(header);
    header->setProperty("ocpnios_grabber", QVariant::fromValue<QObject*>(g));
  }
  g->Place(header);
}

void PlaceHeader(QWidget* dialog, QWidget* header) {
  header->setGeometry(0, 0, dialog->width(), kHeaderHeight);
  // Venstermodus: links de vensterknopjes (●●●) vrijhouden ("Annuleren" lag eronder).
  if (QLayout* l = header->layout()) {
    const QMargins m = l->contentsMargins();
    // Only a window at the top: a panel at the bottom is far from those buttons.
    const int left = (dialog->x() < 40 && dialog->y() < 60 && ocpnios_AppIsWindowed()) ? 76 : 6;
    if (m.left() != left) l->setContentsMargins(left, m.top(), m.right(), m.bottom());
  }
  header->raise();
  EnsureGrabber(dialog, header);
  ElideTitle(header);
}

// Short title for the header (review point 11: "Markeringspunt Eigensc…", "Beheer routes,
// tracks en mark…", "Bestand: ecmwf_test.grb2 (Fr…"). As iOS: a short title, and what
// tells this window apart (file name, layer) small on a second line. Known windows by
// their msgid; other titles keep their text and are only cut when they do not fit.
QString Tr(const char* msgid) {
  return QString::fromUtf8(wxGetTranslation(wxString::FromUTF8(msgid), "opencpn").utf8_str().data());
}
QString TrG(const char* msgid) {  // grib_pi's own catalogue
  return QString::fromUtf8(
      wxGetTranslation(wxString::FromUTF8(msgid), "opencpn-grib_pi").utf8_str().data());
}
bool IsDutch() {
  const wxLocale* l = wxGetLocale();
  return l && l->GetCanonicalName().StartsWith("nl");
}
void ShortTitle(const QString& full, QString* main, QString* sub) {
  *main = full;
  sub->clear();
  struct Short { const char* msgid; const char* en; const char* nl; };
  static const Short kShort[] = {
      {"Mark Properties", "Mark", "Markering"},
      {"Waypoint Properties", "Waypoint", "Routepunt"},
      {"Route & Mark Manager", "Routes", "Routes"},
      {"Route Properties", "Route", "Route"},
      {"Track properties", "Track", "Track"},
  };
  // A file path as title (Weather Routing's boat editor: the boat file's full path, with
  // the user's folders): the file's name without folder and extension.
  if (full.startsWith('/') && full.lastIndexOf('.') > full.lastIndexOf('/')) {
    QString f = full.mid(full.lastIndexOf('/') + 1);
    if (const int dot = f.lastIndexOf('.'); dot > 0) f = f.left(dot);
    if (!f.isEmpty()) {
      *main = f;
      return;
    }
  }
  QString head = full, rest;
  // "Title, Layer: name" (a mark or track in a layer).
  const QString layer = QString(", ") + Tr("Layer") + ":";
  if (const int k = full.indexOf(layer); k > 0) {
    head = full.left(k);
    rest = full.mid(k + 2);
  }
  for (const Short& s : kShort) {
    if (head == Tr(s.msgid) || head == QString::fromUtf8(s.msgid)) {
      *main = QString::fromUtf8(ocpnios_Tr(s.en, s.nl).utf8_str().data());
      *sub = rest;
      return;
    }
  }
  // GRIB: "File: name (date)" -> "GRIB" over "name (date)".
  const QString file = TrG("File: ");
  if (!file.isEmpty() && full.startsWith(file)) {
    *main = "GRIB";
    *sub = full.mid(file.size()).trimmed();
    return;
  }
  if (!rest.isEmpty()) {
    *main = head;
    *sub = rest;
    return;
  }
  // "Name - Plugin" (Weather Routing: "Weerroutering - WeatherRouting"): the name is the
  // title; what follows goes under it, unless it is only the plugin's own name again.
  if (const int k = full.indexOf(" - "); k > 0) {
    *main = full.left(k).trimmed();
    const QString after = full.mid(k + 3).trimmed();
    if (after.contains(' ')) *sub = after;
  }
}

void ElideTitle(QWidget* header) {
  // Lange titel rechts afkappen met "…" ("Beheer routes, tracks en markeringspunten"
  // werd aan beide kanten afgesneden, 10 nov 2026).
  if (header->layout()) header->layout()->activate();  // titelbreedte bijwerken
  if (auto* title = header->findChild<QLabel*>("ocpnios_sheet_title")) {
    // Measure in the font of its style sheet (17 px), not the app font: with large text
    // the title was elided too little and cut off at both ends.
    title->ensurePolished();
    const QString full = title->property("ocpnios_full").toString();
    const int room = std::max(40, title->width() - 4);
    QString main, sub;
    ShortTitle(full, &main, &sub);
    main = title->fontMetrics().elidedText(main, Qt::ElideRight, room);
    if (sub.isEmpty()) {
      title->setTextFormat(Qt::PlainText);
      title->setText(main);
    } else {
      QFont sf = title->font();
      sf.setPixelSize(12);
      sf.setWeight(QFont::Normal);
      sub = QFontMetrics(sf).elidedText(sub, Qt::ElideMiddle, room);
      title->setTextFormat(Qt::RichText);
      title->setText(QString("<div style='font-size:17px; font-weight:600'>%1</div>"
                             "<div style='font-size:12px; font-weight:400; color:#8e8e93'>%2</div>")
                         .arg(main.toHtmlEscaped(), sub.toHtmlEscaped()));
    }
  }
}

class TitleResize : public QObject {
 public:
  explicit TitleResize(QWidget* header) : QObject(header), m_header(header) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize && m_header && !m_busy) {
      m_busy = true;
      ElideTitle(m_header);
      m_busy = false;
    }
    return false;
  }

 private:
  QPointer<QWidget> m_header;
  bool m_busy = false;
};

// De titel in de kopbalk volgt de titel van het venster. De GRIB-balk zet zijn titel
// pas na het openen van een bestand; de kopbalk bleef "Geen geldig GRIB-bestand" tonen
// (iPhone-simulator, 11 nov 2026).
class TitleFollower : public QObject {
 public:
  TitleFollower(QWidget* dialog, QWidget* header) : QObject(dialog), m_header(header) {}
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() == QEvent::WindowTitleChange && m_header) {
      auto* w = static_cast<QWidget*>(obj);
      if (auto* title = m_header->findChild<QLabel*>("ocpnios_sheet_title")) {
        title->setProperty("ocpnios_full", w->windowTitle());
        ElideTitle(m_header);
      }
    }
    return false;
  }

 private:
  QPointer<QWidget> m_header;
};

// Het hoofdvenster van OpenCPN (wx-topvenster) krijgt geen sluitknop en telt niet als
// zwevend venster. Niet op maat herkennen: tijdens draaien is het even kleiner dan het
// scherm, en kreeg het zo een sluitknop die de app afsluit (simulator, 8 nov 2026).
bool IsMainWindow(QWidget* w) {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  if (top && top->GetHandle()) return top->GetHandle()->window() == w;
  QScreen* screen = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
  if (!screen) return false;
  const QRect s = screen->geometry();
  return w->width() >= s.width() - 2 && w->height() >= s.height() * 9 / 10;
}

// Veilige zones (eiland, statusbalk, thuisbalk, afgeronde hoeken) voor het hoofdvenster:
// boven en onder houdt het venster ruimte vrij (anders valt de menubalk staand onder de
// statusbalk, en verdween de tekst van de statusregel: OpenCPN geeft die een vaste
// hoogte). Links en rechts loopt de kaart door tot de rand, wat liggend ~125 pt breedte
// oplevert; menubalk en statusregel krijgen daar zelf binnenmarges zodat hun tekst
// binnen de veilige zone blijft.
// Overlays on the chart (toolbar, compass, zoom bar, chart bar, scale bar) are placed by
// OpenCPN, which asks ocpnios_OverlayInsetLeft/Right below how far to stay from the edge.
// s_safeArea/s_orient: last values seen, to re-lay out after a change.
QMargins s_safeArea;
int s_orient = -1;

void ApplySafeArea(QWidget* w) {
  QWindow* qw = w->windowHandle();
  auto* mw = qobject_cast<QMainWindow*>(w);
  if (!qw || !mw) return;
  const QMargins s = qw->safeAreaMargins();
  // Liggend zit het eiland links bij InvertedLandscape (toestel linksom gedraaid) en
  // rechts bij Landscape (gemeten in de simulator, 8 nov 2026).
  const Qt::ScreenOrientation o =
      qw->screen() ? qw->screen()->orientation() : Qt::PrimaryOrientation;
  // The chart runs to the screen edge on both sides, also under the island; overlays
  // keep clear of it themselves (see OverlayInset).
  const int left = 0;
  // Venstermodus (iPadOS 26) zonder menubalk: linksboven liggen de vensterknopjes (●●●)
  // over de werkbalk; bovenin een strook vrijhouden.
  // Gemeten (iPad-simulator, 10 nov 2026): de knopjes reiken tot ~64 pt onder de bovenrand.
  const int top = (ocpnios_AppIsWindowed() && !ocpnios_AppIsOnMac() && !mw->menuWidget())
                      ? std::max(s.top(), 66)
                      : 0;
  // Edge to edge: the chart runs under the status bar and the home indicator; controls
  // keep the safe area themselves (ocpnios_OverlayArea, ocpnios_ChartBarInsetBottom).
  w->setContentsMargins(left, top, 0, 0);
  if (s != s_safeArea || int(o) != s_orient) {
    s_safeArea = s;
    s_orient = int(o);
    // After rotating, the new safe area can arrive after OpenCPN has placed the bars
    // (zoom bar in the middle in portrait, build 5). Place them again now, and once more
    // after the rotation animation, when orientation and safe area have settled.
    QTimer::singleShot(0, []() { ocpnios_RelayoutOverlays(); });
    QTimer::singleShot(500, []() { ocpnios_RelayoutOverlays(); });
  }
  // Menubalk en statusregel: tekst buiten de afgeronde hoeken houden. contentsMargins
  // wordt door QMenuBar genegeerd, daarom een stylesheet-padding.
  if (QWidget* mb = mw->menuWidget()) {
    // Venstermodus (iPadOS 26): linksboven staan de vensterknopjes (●●●) over de
    // menubalk; "Navigeren" lag eronder (simulator, 10 nov 2026). Ruimte vrijhouden.
    const int ctl = ocpnios_AppIsWindowed() ? 76 : 0;
    mb->setStyleSheet(QString("QMenuBar { padding-left: %1px; padding-right: %2px; }")
                          .arg(std::max(ctl, s.left() - left))
                          .arg(s.right()));
  }
  if (QWidget* sb = mw->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly))
    sb->setContentsMargins(std::max(0, s.left() - left), 0, s.right(), 0);
}

// Maat die een venster vroeg toen het getoond werd (vóór inkorten).
const char* const kWantedSizeProp = "ocpnios_wanted_size";

// Een zwevend venster boven de kaart: een dialoog, of een los venster met titel (bv.
// AIS Target Query, Data Monitor, Tide). Het hoofdvenster en titelloze hulpvensters
// tellen niet mee.
bool IsFloatingWindow(QWidget* w) {
  if (!IsManagedWindow(w) || !w->isVisible()) return false;
  const Qt::WindowType type = w->windowType();
  if (type == Qt::Dialog) return true;
  if (type != Qt::Window && type != Qt::Tool) return false;
  return !IsMainWindow(w) && !w->windowTitle().isEmpty();
}

// Qt op iOS stapelt topvensters op niveau (QIOSWindow::windowLevel): gewone vensters
// (Qt::Window) delen het niveau met het hoofdvenster, Qt::Tool ligt erboven, menu's
// (Qt::Popup) daar weer boven. Een los wx-venster (wxFrame, bv. AIS Target Query, Data
// Monitor) is een Qt::Window en raakte bij draaien achter het hoofdvenster, ook na
// raise(); de AIS-doelenlijst (Qt::Tool) niet (simulator, 8 nov 2026). Daarom krijgt het
// platformvenster (QWindow) van zo'n los venster het type Qt::Tool. Het widget zelf
// blijft ongewijzigd, zodat wx er niets van merkt.
// Ook niet-modale dialogen (Qt::Dialog, laag 0 op iOS): de route-eigenschappen vanuit de
// Route & Mark Manager (Tool, laag 10) openden er anders onder (8 nov 2026). Modale
// vensters liggen op iOS al hoger (40), menu's op 30.
void RaiseWindowLevel(QWidget* w) {
  const Qt::WindowType type = w->windowType();
  if (type == Qt::Dialog) {
    if (w->isModal()) return;
  } else if (type != Qt::Window || IsMainWindow(w) || w->windowTitle().isEmpty()) {
    return;
  }
  QWindow* qw = w->windowHandle();
  if (!qw || qw->type() == Qt::Tool) return;
  qw->setFlags((qw->flags() & ~Qt::WindowType_Mask) | Qt::Tool);
}

// Een dialoog die liggend werd geopend, heeft van wx een minimumbreedte gekregen
// (tekst op één regel). Na rechtop draaien kon Qt hem daardoor niet smaller maken en
// viel de OK-knop buiten beeld (simulator, 9 nov 2026). Minimum verlagen, lange
// teksten opnieuw afbreken op de nieuwe breedte en wx opnieuw laten indelen.
void ShrinkToArea(QWidget* top) {
  const QRect avail = UsableArea(top);
  if (!avail.isValid()) return;
  if (top->minimumWidth() <= avail.width() && top->minimumHeight() <= avail.height() &&
      top->width() <= avail.width())
    return;
  wxWindow* ww = wxWindow::QtRetrieveWindowPointer(top);
  const int maxText = avail.width() - 120;  // ruimte voor pictogram en marges
  if (ww && top->windowType() == Qt::Dialog && maxText > 100) {
    for (wxWindow* c : ww->GetChildren()) {
      auto* st = dynamic_cast<wxStaticText*>(c);
      if (!st || st->GetSize().x <= maxText) continue;
      st->SetLabel(ocpnios_OrigLabel(st));  // from the text before any wrapping
      st->Wrap(maxText);
    }
  }
  const int minW = std::min(top->minimumWidth(), avail.width());
  const int minH = std::min(top->minimumHeight(), avail.height());
  if (ww) ww->SetMinSize(wxSize(minW, minH));
  top->setMinimumSize(minW, minH);
  if (top->width() > avail.width()) top->resize(avail.width(), top->height());
  if (ww) {
    if (ww->GetSizer()) ww->GetSizer()->Layout();
    ww->Layout();
  }
}

// Blad hoger dan het scherm (Autopilot Route: onderste keuzelijst viel weg; een
// wx-dialoog kan zelf niet scrollen). De wx-kinderen gaan op Qt-niveau in een
// scrollvlak onder de kopbalk. wx merkt daar niets van: het scrollvlak begint op (0,0)
// van het venster, dus posities binnen de inhoud blijven gelijk aan die in het venster.
// touch_ui.cpp vindt het scrollvlak zelf (dichtstbijzijnde QScrollArea): vinger 1:1.
const char* const kSheetScrollName = "ocpnios_sheet_scroll";

void UpdateSheetScroll(QWidget* dialog) {
  if (qobject_cast<QMainWindow*>(dialog)) return;
  if (dialog->property(kSheetProp).toInt() < 1) return;
  wxWindow* ww = wxWindow::QtRetrieveWindowPointer(dialog);
  if (!ww || !ww->GetSizer()) return;
  const int needH = ww->GetSizer()->GetMinSize().y;
  auto* sa = dialog->findChild<QScrollArea*>(kSheetScrollName, Qt::FindDirectChildrenOnly);
  if (!sa) {
    if (needH <= dialog->height() + 2) return;  // past: niets doen
    sa = new QScrollArea(dialog);
    sa->setObjectName(kSheetScrollName);
    sa->setFrameShape(QFrame::NoFrame);
    sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sa->setWidgetResizable(false);
    // Only this scroll area: a selector for every QScrollArea also made the scrolling
    // pages inside the sheet transparent, and there was nothing behind them (Track
    // properties > Basic black behind its first card, the name black on black).
    sa->setStyleSheet(QString("QScrollArea#%1 { background: transparent; }").arg(kSheetScrollName));
    sa->viewport()->setAutoFillBackground(false);
    auto* content = new QWidget;
    content->setObjectName("ocpnios_sheet_content");
    sa->setWidget(content);
    QWidget* header = dialog->findChild<QWidget*>(kHeaderName, Qt::FindDirectChildrenOnly);
    // Kopie van de lijst: setParent haalt het kind eruit, en anders werd elk tweede
    // element overgeslagen (NMEA en Options van Autopilot Route bleven onzichtbaar).
    const QObjectList kids = dialog->children();
    for (QObject* o : kids) {
      auto* c = qobject_cast<QWidget*>(o);
      if (!c || c == sa || c == header || c->isWindow() || qobject_cast<QSizeGrip*>(c)) continue;
      const QRect g = c->geometry();
      const bool vis = c->isVisibleTo(dialog);
      c->setParent(content);
      c->setGeometry(g);
      if (vis) c->show();
    }
    sa->show();
  }
  QWidget* content = sa->widget();
  sa->setGeometry(0, 0, dialog->width(), dialog->height());
  const int contentH = std::max(dialog->height(), needH);
  content->resize(dialog->width(), contentH);
  // wx deelt in op de vensterhoogte en knijpt dan blokken samen (Autopilot Route:
  // "Active Route Windows" 0 pt hoog, keuzelijst buiten het blok Options). Op de volle
  // inhoudshoogte indelen; ook na wx' eigen indeling bij een maatwijziging (daarom na
  // deze event-ronde).
  ww->GetSizer()->SetDimension(0, 0, dialog->width(), contentH);
  QPointer<QWidget> guard(dialog);
  QTimer::singleShot(0, dialog, [guard, ww, contentH]() {
    if (!guard || !ww->GetSizer()) return;
    ww->GetSizer()->SetDimension(0, 0, guard->width(), contentH);
  });
  if (QWidget* header = dialog->findChild<QWidget*>(kHeaderName, Qt::FindDirectChildrenOnly))
    header->raise();
}

// Tabbladen die niet naast elkaar passen kregen kleine schuifpijltjes (Xander: "totaal
// niet zoals apps op een iPhone werken"). Dan in plaats van de tabbalk één keuzeknop
// over de volle breedte, zoals een iOS-uitklapknop. Past het weer (liggend), dan terug.
class TabPickerMenu : public QObject {
 public:
  TabPickerMenu(QComboBox* combo, QTabWidget* tw) : QObject(combo), m_combo(combo), m_tw(tw) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() != QEvent::MouseButtonPress && ev->type() != QEvent::MouseButtonDblClick)
      return false;
    if (ev->type() == QEvent::MouseButtonDblClick) return true;
    QMenu menu;
    for (int i = 0; i < m_combo->count(); i++) {
      QAction* a = menu.addAction(m_combo->itemText(i));
      a->setCheckable(true);
      a->setChecked(i == m_combo->currentIndex());
      QPointer<QTabWidget> tw(m_tw);
      QObject::connect(a, &QAction::triggered, [tw, i] { if (tw) tw->setCurrentIndex(i); });
    }
    menu.exec(m_combo->mapToGlobal(QPoint(0, m_combo->height())));
    return true;
  }

 private:
  QComboBox* m_combo;
  QPointer<QTabWidget> m_tw;
};

const char* const kTabPickerName = "ocpnios_tab_picker";

// The layer under a tab picker in the sheet colour of `top` now.
void TintPickerUnder(QWidget* under, QWidget* top) {
  under->setStyleSheet(QString("QWidget#ocpnios_tab_picker_under { background: %1; }")
                           .arg(top->palette().color(QPalette::Window).name()));
}

void UpdateTabPickers(QWidget* top) {
  for (QTabWidget* tw : top->findChildren<QTabWidget*>()) {
    QTabBar* bar = tw->tabBar();
    if (!bar || tw->count() < 2) continue;
    // A notebook whose pages are chosen with a segmented control of its own (wr_ios.cpp,
    // Climatology's Config).
    if (tw->property("ocpnios_segmented").toBool()) continue;
    // De keuzeknop ligt als kind van de tabbalk over de hele balk heen. Een hoekwidget
    // van QTabWidget toont Qt niet als de tabbalk verborgen is (gemeten 10 nov 2026).
    auto* combo = bar->findChild<QComboBox*>(kTabPickerName, Qt::FindDirectChildrenOnly);
    int need = 0;
    for (int i = 0; i < tw->count(); i++) need += bar->tabRect(i).width();
    // An opaque layer in the sheet colour between the bar and the choice: the choice is
    // transparent in the bar's segment look, and the tab titles showed through it
    // (Route Manager on a 375 pt iPhone: "Routes" twice).
    auto* under = bar->findChild<QWidget*>("ocpnios_tab_picker_under", Qt::FindDirectChildrenOnly);
    if (need <= tw->width() - 4) {
      if (combo) combo->hide();
      if (under) under->hide();
      continue;
    }
    if (!under) {
      under = new QWidget(bar);
      under->setObjectName("ocpnios_tab_picker_under");
      under->setAttribute(Qt::WA_StyledBackground, true);
    }
    TintPickerUnder(under, top);
    under->setGeometry(0, 0, std::max(100, tw->width()), bar->height());
    under->raise();
    under->show();
    if (!combo) {
      combo = new QComboBox(bar);
      combo->setObjectName(kTabPickerName);
      // Opens as an iOS menu with a check mark (context_menu_ios.mm shows a QMenu that
      // way), not as Qt's desktop drop-down list.
      combo->installEventFilter(new TabPickerMenu(combo, tw));
      for (int i = 0; i < tw->count(); i++) combo->addItem(tw->tabText(i).remove('&'));
      combo->setCurrentIndex(tw->currentIndex());
      QObject::connect(combo, &QComboBox::activated, tw,
                       [tw](int i) { tw->setCurrentIndex(i); });
      QObject::connect(tw, &QTabWidget::currentChanged, combo, [combo](int i) {
        if (combo->currentIndex() != i) combo->setCurrentIndex(i);
      });
    }
    combo->setGeometry(0, 0, std::max(100, tw->width()), bar->height());
    combo->raise();
    combo->show();
  }
}

// The layer under a tab picker in the sheet colour of the look now (fit_width.cpp, after
// a switch): it kept the light grey it was made in, under a dark sheet (GRIB's "World"
// picker on the iPhone, review 13.1, B2).
void RetintTabPickers(QWidget* top) {
  for (QWidget* under : top->findChildren<QWidget*>("ocpnios_tab_picker_under"))
    TintPickerUnder(under, top);
}

// Inhoud van een blad passend maken voor de huidige breedte (en na draaien opnieuw).
const char* const kFittedWidthProp = "ocpnios_fitted_width";
void FitSheetContent(QWidget* top, bool force = false) {
  const int sheetKind = top->property(kSheetProp).toInt();
  if (sheetKind < 1 || sheetKind == 4) return;
  // Instellingen past zijn pagina's zelf aan (IosFitPage in options.cpp).
  if (top->property("ocpnios_noclose").toBool()) return;
  // Na draaien altijd opnieuw (force): wx deelt na de eerste ronde nog een keer in,
  // en een keuzelijst stond dan op de plek van de oude, smallere maat (10 nov 2026).
  if (!force && top->property(kFittedWidthProp).toInt() == top->width()) return;
  wxWindow* ww = wxWindow::QtRetrieveWindowPointer(top);
  if (!ww) return;
  top->setProperty(kFittedWidthProp, top->width());
  // Plugin windows rebuilt as iOS rows before they are fitted (wr_ios.cpp: Climatology's
  // Config); once per window.
  ocpnios_ClimatologyConfigLook(ww);
  // From the sheet's own sizes: what fitted the former width undone first.
  ocpnios_WgRestore(ww);
  ocpnios_FitToWidth(ww);
  // Text buttons as iOS list rows (Data Monitor, priorities).
  ocpnios_ListButtons(ww);
  UpdateTabPickers(top);
  UpdateSheetScroll(top);
  // Grids that still run off the right now that the sheet has its width; once more when
  // wx has laid the sheet out again after this (a notebook page chosen, its scroll range).
  ocpnios_FitWideGrids(ww);
  QPointer<QWidget> g(top);
  QTimer::singleShot(300, top, [g]() {
    // Properties windows are hidden on Done, not destroyed.
    if (!g || !g->isVisible()) return;
    if (wxWindow* w = wxWindow::QtRetrieveWindowPointer(g)) ocpnios_FitWideGrids(w);
  });
}

// Bladen en meldingen boven instrumentpanelen houden. Een paneel (radarvenster, Dashboard)
// dat na een blad opent, kwam er anders overheen te liggen (radar_pi: PPI over zijn
// eigen instellingenvenster, 10 nov 2026).
// Volgorde waarin vensters zijn geopend: het laatst geopende blad hoort bovenop. Twee
// schermvullende bladen tegelijk (radarmelding en stuurautomaat) werden in willekeurige
// volgorde naar voren gehaald; je zag het ene en tikte in het andere (simulator, 10 nov
// 2026). Raise in deze volgorde, en daarna opnieuw tekenen.
static qint64 g_showSeq = 0;
qint64 ShownSeq(QWidget* w) { return w->property("ocpnios_shownseq").toLongLong(); }

void RaiseSheetsAbovePanels() {
  std::vector<QWidget*> sheets;
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible() || !IsManagedWindow(top)) continue;
    const int k = top->property(kSheetProp).toInt();
    if ((k >= 1 && k <= 3) || k == 5 || (top->windowType() == Qt::Dialog && top->isModal()))
      sheets.push_back(top);
  }
  std::stable_sort(sheets.begin(), sheets.end(),
                   [](QWidget* a, QWidget* b) { return ShownSeq(a) < ShownSeq(b); });
  for (QWidget* top : sheets) {
    top->raise();
    top->update();
  }
}

void RaiseFloatingWindows(bool refit) {
  QWidget* last = nullptr;
  // Eerst panelen, dan bladen: zo liggen bladen bovenop.
  std::vector<QWidget*> order;
  for (QWidget* top : QApplication::topLevelWidgets())
    if (IsFloatingWindow(top) && top->property(kSheetProp).toInt() == 4) order.push_back(top);
  {
    std::vector<QWidget*> rest;
    for (QWidget* top : QApplication::topLevelWidgets())
      if (IsFloatingWindow(top) && top->property(kSheetProp).toInt() != 4) rest.push_back(top);
    std::stable_sort(rest.begin(), rest.end(),
                     [](QWidget* a, QWidget* b) { return ShownSeq(a) < ShownSeq(b); });
    order.insert(order.end(), rest.begin(), rest.end());
  }
  for (QWidget* top : order) {
    if (refit) {
      // Eerst terug naar de maat die het venster bij het openen vroeg: anders blijft
      // een venster dat liggend werd ingekort, na terugdraaien te klein (knoppen
      // buiten beeld; gezien bij het veilige-modus-venster, 8 nov 2026).
      // Een venster dat zijn plugin zelf indeelt (ocpnios_floating, mayara_pi) niet
      // terugzetten: de plugin deelt het na draaien opnieuw in.
      if (!top->property("ocpnios_floating").toBool()) {
        const QSize wanted = top->property(kWantedSizeProp).toSize();
        if (wanted.isValid()) top->resize(wanted);
        ShrinkToArea(top);
      }
      FitToScreen(top);
      FitSheetContent(top, true);
    }
    top->raise();
    // The arrow (a native view beside the window) back above the window just raised.
    if (top->property(kSheetProp).toInt() == 5 && top->isVisible()) FitToScreen(top);
    last = top;
  }
  // Let op (simulator, 8 nov 2026): na draaien blijft een open wxFrame (bv. Data
  // Monitor) toch achter de kaart, ook met activateWindow(). Nog niet opgelost. Het
  // QWindow verbergen en weer tonen hielp ook niet en sloot modale opstartvensters.
  if (refit && last) last->activateWindow();
}

// Tekst van een wx-knop zonder sneltoetsteken, voor vergelijken.
wxString PlainLabel(wxWindow* w) {
  wxString l = w->GetLabel();
  l.Replace("&", "");
  l.Replace("...", "");
  return l.Strip(wxString::both);
}

void CollectButtons(wxWindow* w, std::vector<wxButton*>& out) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (auto* b = dynamic_cast<wxButton*>(c)) out.push_back(b);
    CollectButtons(c, out);
  }
}

bool LabelIs(wxButton* b, std::initializer_list<const char*> names) {
  const wxString l = PlainLabel(b);
  for (const char* n : names)
    if (l.IsSameAs(n, false) || l.IsSameAs(wxGetTranslation(n), false)) return true;
  return false;
}

// Heeft het venster invoervelden? Dan is het een instellingenvenster (blad), geen
// melding (Polar-voorkeuren: klein, maar met een schakelaar).
bool HasInputs(wxWindow* w) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (dynamic_cast<wxCheckBox*>(c) || dynamic_cast<wxRadioButton*>(c) ||
        dynamic_cast<wxTextCtrl*>(c) || dynamic_cast<wxChoice*>(c) ||
        dynamic_cast<wxComboBox*>(c) || dynamic_cast<wxSpinCtrl*>(c) ||
        dynamic_cast<wxSpinCtrlDouble*>(c) || dynamic_cast<wxListBox*>(c) ||
        dynamic_cast<wxSlider*>(c) || dynamic_cast<wxListCtrl*>(c) ||
        dynamic_cast<wxTreeCtrl*>(c))  // Prioriteiten (Verbindingen), 10 nov 2026
      return true;
    if (HasInputs(c)) return true;
  }
  return false;
}

// Tekstveld met een getal of een positie: toetsenbord met cijfers en leestekens, zonder
// woordsuggesties en hoofdletter. Herkend aan de inhoud, want OpenCPN gebruikt voor
// getallen en posities gewone tekstvelden.
void SetNumericKeyboard(QLineEdit* le) {
  static const QRegularExpression kNumber(
      QString::fromUtf8("^[-+]?[0-9][0-9 .,°'\"′″]*[NSEWOnsewo]?$"));
  const bool numeric = kNumber.match(le->text().trimmed()).hasMatch();
  const Qt::InputMethodHints mine =
      Qt::ImhPreferNumbers | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase;
  Qt::InputMethodHints h = le->inputMethodHints();
  if (numeric) {
    h |= mine;
    le->setProperty("ocpnios_numkbd", true);
  } else if (le->property("ocpnios_numkbd").toBool()) {
    h &= ~mine;  // veld is van inhoud veranderd: weer het gewone toetsenbord
    le->setProperty("ocpnios_numkbd", false);
  }
  if (h != le->inputMethodHints()) le->setInputMethodHints(h);
}

// Veld in een schuifvlak tot boven de bovenste 45% van het scherm schuiven (het
// toetsenbord met zijn balk beslaat op een iPhone staand ~40% onderaan). Via
// triggerAction: wx schuift een wxScrolledWindow alleen mee op actionTriggered.
void ScrollFieldAboveKeyboard(QWidget* field) {
  QScreen* sc = field->screen();
  if (!sc) return;
  const QRect sg = sc->geometry();
  const int limit = sg.height() * 45 / 100;
  for (QWidget* p = field->parentWidget(); p; p = p->parentWidget()) {
    auto* sa = qobject_cast<QAbstractScrollArea*>(p);
    if (!sa) continue;
    QScrollBar* vb = sa->verticalScrollBar();
    if (!vb || vb->maximum() <= 0) continue;
    const int bottom = field->mapToGlobal(QPoint(0, field->height())).y() - sg.top();
    const int delta = bottom - limit;
    if (delta <= 0) return;
    const int target = std::min(vb->maximum(), vb->value() + delta);
    if (target == vb->value()) return;
    vb->setSliderPosition(target);
    vb->triggerAction(QAbstractSlider::SliderMove);
    return;
  }
}

// Een wx-knop indrukken zoals een tik: Qt's click() geeft via wxQt een wxEVT_BUTTON.
void PressWxButton(wxButton* b) {
  if (auto* qb = qobject_cast<QAbstractButton*>(b->GetHandle())) qb->click();
}

QPushButton* MakeHeaderButton(QWidget* parent, const QString& text, bool bold) {
  auto* b = new QPushButton(text, parent);
  b->setFlat(true);
  b->setMinimumSize(64, 44);  // iOS-tikvlak
  // iOS 26: glass header button (glass_nav.cpp); the bold one (Done) heavier, not filled.
  b->setProperty("ocpnios_nav", true);
  if (bold) b->setProperty("ocpnios_prominent", true);
  b->setCursor(Qt::PointingHandCursor);
  const bool dark = qApp->property("ocpnios_dark").toBool();
  b->setStyleSheet(QString("QPushButton { border: none; background: transparent;"
                           " padding: 12px 16px; font-size: 18px; color: %1; %2 }")
                       .arg(ocpnios_ButtonText())
                       .arg(bold ? "font-weight: 600;" : ""));
  // Breedte naar de tekst in de stijl van hierboven (18 pt): de maat werd anders met de
  // gewone letter berekend en "Annuleren" viel op de iPhone rechts weg (10 nov 2026).
  {
    QFont f = b->font();
    f.setPixelSize(18);
    if (bold) f.setWeight(QFont::DemiBold);
    const int w = QFontMetrics(f).horizontalAdvance(text) + 2 * 16 + 6;
    b->setMinimumWidth(std::max(64, w));
  }
  return b;
}

// Whether `w` holds the instrument window of Dashboard or Tactics (DashboardWindow,
// TacticsWindow): its children by class name, and below them except below another
// top-level window. By class name:
// plugins may not share the app's type info. Also for night_filter.cpp (at the end).
bool HoldsInstruments(wxWindow* w) {
  if (!w) return false;
  for (wxWindow* c : w->GetChildren()) {
    const std::string n = typeid(*c).name();
    if (n.find("DashboardWindow") != std::string::npos ||
        n.find("TacticsWindow") != std::string::npos)
      return true;
    if (!c->IsTopLevel() && HoldsInstruments(c)) return true;
  }
  return false;
}

// A window with an HTML text page (wxHtmlWindow) anywhere in it, not only among its own
// children: Weather Routing's report has its two pages inside its boxes, and on an iPad it
// was small enough to become an iOS alert with only its buttons (30 Nov 2026). By class
// name, so this file needs no wx html library. `shownOnly`: only pages shown now, for the
// choice of a short message (a hidden page is no text it shows). Otherwise hidden pages
// count too: About OpenCPN keeps its authors, licence and help pages hidden until a link
// shows them, and without them it was passed over as a small window and stayed a bare box
// with only its links (build 13.1 test, 30 Nov 2026). A page of a book that is not the
// chosen one is hidden too, and can be chosen: it always counts.
bool HasHtmlText(wxWindow* ww, bool shownOnly = false) {
  if (!ww) return false;
  const bool book = dynamic_cast<wxBookCtrlBase*>(ww) != nullptr;
  for (wxWindow* c : ww->GetChildren()) {
    if (c->IsTopLevel()) continue;
    if (shownOnly && !book && !c->IsShown()) continue;
    if (c->GetClassInfo() && wxString(c->GetClassInfo()->GetClassName()) == "wxHtmlWindow")
      return true;
    if (HasHtmlText(c, shownOnly)) return true;
  }
  return false;
}

// The title in the middle of the header again after buttons were hidden (a popover has no
// Done): an empty block on the side with fewer buttons.
void BalanceTitle(QWidget* header) {
  auto* row = qobject_cast<QHBoxLayout*>(header->layout());
  if (!row) return;
  auto block = [&](const char* name, bool first) {
    QWidget* b = header->findChild<QWidget*>(name);
    if (!b) {
      b = new QWidget(header);
      b->setObjectName(name);
      b->setAttribute(Qt::WA_TransparentForMouseEvents);
      if (first) row->insertWidget(0, b, 0);
      else row->addWidget(b, 0);
    }
    return b;
  };
  QWidget* bl = block("ocpnios_title_balance", true);
  QWidget* br = block("ocpnios_title_balance_r", false);
  int left = 0, right = 0;
  bool after = false;
  for (int i = 0; i < row->count(); i++) {
    QWidget* x = row->itemAt(i)->widget();
    if (!x) continue;
    if (x->objectName() == "ocpnios_sheet_title") {
      after = true;
      continue;
    }
    if (x == bl || x == br || x->isHidden()) continue;
    (after ? right : left) += x->sizeHint().width() + row->spacing();
  }
  bl->setFixedWidth(std::max(0, right - left));
  br->setFixedWidth(std::max(0, left - right));
}

void EnsureSheetHeader(QWidget* dialog) {
  // Dialogen en losse vensters (wxFrame, bv. Data Monitor: Qt::Window of Qt::Tool).
  // Gemeten 8 nov 2026: de Data Monitor had geen knop om te sluiten en bleef over de
  // kaart staan; het menu-item opende hem alleen opnieuw.
  const Qt::WindowType type = dialog->windowType();
  if (type != Qt::Dialog && type != Qt::Window && type != Qt::Tool) return;
  // Losse vensters alleen met een titel: interne hulpvensters van OpenCPN zonder titel
  // kregen anders ook een knop (gezien boven de menubalk, 8 nov 2026).
  if (type != Qt::Dialog && (IsMainWindow(dialog) || dialog->windowTitle().isEmpty()))
    return;
  // Vensters zonder rand (bv. de werkbalktips van OpenCPN, wxNO_BORDER): niets.
  if (dialog->windowFlags() & Qt::FramelessWindowHint) return;
  // Vensters met een eigen kopregel (Instellingen).
  if (dialog->property("ocpnios_noclose").toBool()) return;
  // Klein venster: niets, behalve een venster met een HTML-tekstvak. Dat krijgt zijn maat
  // van de inhoud en is leeg bijna 0x0 (o-charts "Toon kaartinformatie" zonder kaarten:
  // ~60x50 pt met afgebroken tekst, 11 nov 2026); als blad wordt het schermvullend.
  if (dialog->width() < 120 || dialog->height() < 80) {
    if (!HasHtmlText(wxWindow::QtRetrieveWindowPointer(dialog))) return;
  }
  // Ook dieper zoeken: bij een venster met eigen menubalk zit de balk in een houder.
  if (dialog->findChild<QWidget*>(kHeaderName)) return;
  if (dialog->property(kSheetProp).isValid()) return;  // al bekeken, bewust zonder balk
  // Een plugin die zijn venster zelf indeelt (mayara_pi: radar naast de werkbalk, staand
  // boven, liggend rechts) markeert het met "ocpnios_floating": geen blad, eigen plek.
  if (dialog->property("ocpnios_floating").toBool()) {
    dialog->setProperty(kSheetProp, 4);
    return;
  }

  wxWindow* ww = wxWindow::QtRetrieveWindowPointer(dialog);
  ocpnios_Cm93OffsetLayout(ww);  // dialogs_ios.cpp: before the sheet measures it
  // A QMessageBox, also with a wx window around it (wxMessageDialog in wxQt, Weather
  // Routing report "Information"): an iOS alert. With the wx window it went on as a
  // dialog without sizer and stayed a grey desktop box.
  if (!ww || qobject_cast<QMessageBox*>(dialog)) {
    dialog->setProperty(kSheetProp, 0);  // Qt-eigen venster (bv. QMessageBox)
    if (auto* mb = qobject_cast<QMessageBox*>(dialog)) {
      if (ocpnios_PresentNativeAlert(dialog)) return;  // as an iOS alert (alert_ios.mm)
      FitMessageBox(mb);
    }
    return;
  }
  // Voortgangsvenster (kaarten bijwerken bij het opstarten): geen sluitknop, zoals een
  // iOS-voortgangsmelding. Een eigen Annuleren-knop (wxPD_CAN_ABORT) blijft staan.
  if (auto* pd = dynamic_cast<wxGenericProgressDialog*>(ww)) {
    dialog->setProperty(kSheetProp, 0);
    dialog->setProperty("ocpnios_progress", true);
    // Eigen achtergrond zoals een melding: zonder stond de tekst los over de pagina
    // eronder ("Bronnen zoeken", iPhone 11 nov 2026). Sinds 26 nov in iOS-vorm.
    ProgressLook(dialog, pd);
    CenterProgress(dialog);
    ocpnios_NightFilterWindow(dialog);
    return;
  }
  // Melding in iOS-stijl (OCPNMessageDialog, gui_lib.cpp): geen kopbalk, wel een
  // kader; zonder kader viel de melding weg tegen het venster eronder.
  if (dialog->property("ocpnios_alert").toBool()) {
    dialog->setProperty(kSheetProp, 0);
    if (ocpnios_PresentNativeAlert(dialog)) return;  // as an iOS alert (alert_ios.mm)
    ocpnios_AlertStyle(dialog);
    return;
  }

  std::vector<wxButton*> buttons;
  CollectButtons(ww, buttons);
  // Help in een blad: een tekstknop, geen grote blauwe balk over de volle breedte
  // (Weerrouterings-instellingen, 11 nov 2026). Help is geen hoofdactie.
  for (wxButton* b : buttons) {
    if (b->GetId() != wxID_HELP) continue;
    if (QWidget* q = b->GetHandle()) {
      q->setProperty("ocpnios_nav", true);
      if (wxSizer* bs = b->GetContainingSizer())
        if (wxSizerItem* it = bs->GetItem(b)) it->SetFlag(it->GetFlag() & ~wxEXPAND);
    }
  }
  wxButton* done = nullptr;
  wxButton* cancel = nullptr;
  wxButton* apply = nullptr;  // Toepassen: bestaat op iOS niet
  bool decision = false;  // Ja/Nee: een vraag, geen blad
  for (wxButton* b : buttons) {
    const int id = b->GetId();
    // Alleen knoppen van het venster zelf: een Ja-knop op een tabbladpagina (GRIB
    // "Verwachting ophalen", tabblad e-mail) maakte het hele venster een vraag, zonder
    // kopbalk en met Annuleren/OK onderin (iPhone, 13 nov 2026).
    bool onPage = false;
    for (wxWindow* p = b->GetParent(); p && p != ww; p = p->GetParent())
      if (dynamic_cast<wxBookCtrlBase*>(p)) onPage = true;
    if (!onPage && (id == wxID_YES || id == wxID_NO || LabelIs(b, {"Yes", "No"})))
      decision = true;
    if (!done && (id == wxID_OK || id == wxID_CLOSE ||
                  LabelIs(b, {"OK", "Close", "Done", "Ok"})))
      done = b;
    else if (!cancel && (id == wxID_CANCEL || LabelIs(b, {"Cancel"})))
      cancel = b;
    else if (!apply && !onPage && (id == wxID_APPLY || LabelIs(b, {"Apply"})))
      apply = b;
  }
  // A single other button in the row of Close (Weather Routing report: "Information"):
  // Close goes to the header, the other one stays as a text button like Help, not a
  // filled desktop button alone in the corner.
  if (done) {
    wxSizer* ds = done->GetContainingSizer();
    std::vector<wxButton*> others;
    for (wxButton* b : buttons)
      if (b != done && b != cancel && b != apply && b->GetId() != wxID_HELP &&
          b->GetContainingSizer() == ds && b->GetParent() == ww)
        others.push_back(b);
    if (ds && others.size() == 1)
      if (QWidget* q = others[0]->GetHandle()) q->setProperty("ocpnios_nav", true);
  }
  // Een venster met knoppen per regel (meldingenlijst: "OK" per melding) is een blad met
  // Gereed; die knoppen zijn niet van het venster zelf (map_controls_ios.cpp).
  const bool listSheet = dialog->property("ocpnios_listsheet").toBool();
  if (listSheet) done = cancel = apply = nullptr, decision = false;
  // Een korte melding met eigen knoppen (OCPNMessageBox, vragen) blijft zoals een
  // iOS-melding: klein, knoppen onderin.
  const QRect avail = UsableArea(dialog);
  // Een HTML-tekst (o-charts kaartinformatie) is geen korte melding: als melding bleef
  // het tekstvak 0 pt hoog en was alleen OK te zien (11 nov 2026).
  const bool small = avail.isValid() && dialog->height() < avail.height() * 45 / 100 &&
                     !HasInputs(ww) && !HasHtmlText(ww, true);
  if (!listSheet && (decision || (small && (done || cancel) && type == Qt::Dialog))) {
    dialog->setProperty(kSheetProp, 0);
    // Kader zoals bij een melding: zonder lag het venster doorzichtig over wat eronder
    // stond ("Over" van Watchdog op de pluginlijst, iPad 10 nov 2026).
    if (ocpnios_PresentNativeAlert(dialog)) return;  // as an iOS alert (alert_ios.mm)
    if (dialog->styleSheet().isEmpty())
      dialog->setStyleSheet("QDialog { border: 1px solid #a0a0a8; }");
    // Zelfde iOS-opmaak als de bladen (knoppen, tekstvak), zonder de indeling te
    // veranderen (veilige-modusvraag had desktopknoppen, iPhone 10 nov 2026).
    ocpnios_AlertLook(dialog);
    return;
  }

  // Ruimte maken: bij een wxDialog een lege regel bovenaan de sizer, bij een wxFrame
  // (QMainWindow) de balk als menuWidget, zodat wx het clientgebied kleiner ziet.
  auto* mw = qobject_cast<QMainWindow*>(dialog);
  wxSizer* sizer = ww->GetSizer();
  if (!mw && !sizer) {
    dialog->setProperty(kSheetProp, 0);
    return;
  }

  // A window that only shows something (a floating instrument panel: Dashboard, Tactics,
  // also with their export button or Average Wind's slider): no header, its own size and
  // place. Full screen it covered the chart (10 Nov 2026, with real instrument data); its
  // toolbar button shows and hides it. A plugin with buttons it draws itself (Navico's
  // autopilot: ApButton, no wxButton) marks its panel with "ocpnios_panel"; it became a
  // floating instrument panel half over the toolbar otherwise (iPhone, 13 Nov 2026).
  bool marked = dialog->property("ocpnios_panel").toBool();
  if (!marked)
    for (QWidget* c : dialog->findChildren<QWidget*>())
      if (c->property("ocpnios_panel").toBool()) {
        marked = true;
        dialog->setProperty("ocpnios_panel", true);
        break;
      }
  // Zwevend AUI-paneel met eigen knoppen (Navico-stuurautomaat): weer zwevend en
  // versleepbaar, zonder kopbalk (Xander 26 nov 2026: "De Navico plugin is geen zwevend
  // veld meer"). Eerst naast de werkbalk gezet (FitToScreen), niet eroverheen zoals op
  // 13 nov.
  if (marked && dynamic_cast<wxAuiFloatingFrame*>(ww)) {
    dialog->setProperty(kSheetProp, 4);
    dialog->setProperty("ocpnios_place_clear", true);
    return;
  }
  // An instrument panel of Dashboard or Tactics is one whatever it holds: Tactics' Average
  // Wind has a slider and the history instruments an export button, and a panel with one
  // became a sheet at the bottom with Done, which the instrument colours at dark, dusk and
  // night do not reach (night_filter.cpp; Xander 30 Nov 2026, build 13.1). It does not
  // scroll: a panel higher than the screen is cut off at the bottom, as the sheet was.
  const bool instruments = !marked && type != Qt::Dialog && HoldsInstruments(ww);
  const bool displayOnly =
      !marked && type != Qt::Dialog && (instruments || (buttons.empty() && !HasInputs(ww)));
  if (displayOnly) {
    dialog->setProperty(kSheetProp, 4);
    return;
  }

  auto* header = new QWidget(dialog);
  header->setObjectName(kHeaderName);
  header->setAutoFillBackground(true);
  header->setFixedHeight(kHeaderHeight);
  auto* row = new QHBoxLayout(header);
  row->setContentsMargins(6, 10, 6, 4);  // iets onder de statusbalk
  QPointer<QWidget> guard(dialog);
  if (cancel) {
    // Vertaling uit het domein van OpenCPN zelf: zonder domein won de vertaling van een
    // later geladen plugin (Weather Routing: "Done" = "Klaar", iPad 10 nov 2026).
    auto* b = MakeHeaderButton(header, QString::fromUtf8(wxGetTranslation("Cancel", "opencpn").utf8_string().c_str()), false);
    b->setObjectName("ocpnios_sheet_cancel");
    wxWindowID id = cancel->GetId();
    QObject::connect(b, &QPushButton::clicked, dialog, [guard, ww, id]() {
      if (!guard) return;
      if (auto* c = dynamic_cast<wxButton*>(ww->FindWindow(id))) PressWxButton(c);
    });
    row->addWidget(b, 0);
  } else {
    // Keep the title in the middle: as wide as the buttons on the right (set below).
    auto* balance = new QWidget(header);
    balance->setObjectName("ocpnios_title_balance");
    balance->setFixedWidth(80);
    balance->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(balance, 0);
  }
  // A title in quotes ("'WatchDog'"): without them.
  QString titleText = dialog->windowTitle();
  if (titleText.size() > 2 && titleText.startsWith('\'') && titleText.endsWith('\''))
    titleText = titleText.mid(1, titleText.size() - 2);
  auto* title = new QLabel(titleText, header);
  title->setObjectName("ocpnios_sheet_title");
  dialog->installEventFilter(new TitleFollower(dialog, header));
  // Shortened again when its room changes: a "..." added to the header later (wr_ios.cpp,
  // polar_ios.cpp) left the title cut off at both ends.
  title->installEventFilter(new TitleResize(header));
  title->setProperty("ocpnios_full", titleText);
  title->setAlignment(Qt::AlignCenter);
  title->setStyleSheet("QLabel { font-size: 17px; font-weight: 600; background: transparent; }");
  title->setMinimumWidth(10);
  title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  row->addWidget(title, 1);
  {
    // Een bevestigknop met een eigen opdracht ("Akkoord" in het welkomstvenster) houdt
    // zijn tekst; met "Gereed" was niet te zien dat je ermee akkoord ging (Xander, 11 nov
    // 2026: "op Agree klikken, alleen bestaat die knop niet"). OK/Sluiten wordt "Gereed".
    QString doneText =
        QString::fromUtf8(wxGetTranslation("Done", "opencpn").utf8_string().c_str());
    if (done && !LabelIs(done, {"OK", "Ok", "Close", "Done", "Apply"}) &&
        !PlainLabel(done).empty())
      doneText = QString::fromUtf8(PlainLabel(done).utf8_string().c_str());
    // A lone symbol button of the window itself, next to OK/Cancel (the gear "Save some
    // defaults" in Markeringspunt-eigenschappen stood loose at the bottom left, review
    // point 7): in the header, left of Done, in the colour of the header buttons.
    // Only one such button, in a window with OK or Cancel: a control bar full of
    // symbol buttons (GRIB) keeps them where they are.
    std::vector<wxButton*> lone;
    for (wxButton* x : buttons) {
      auto* bb = dynamic_cast<wxBitmapButton*>(x);
      if (!bb || x == done || x == cancel || x == apply || x->GetParent() != ww ||
          !PlainLabel(x).empty() || !x->IsShown())
        continue;
      lone.push_back(x);
    }
    if (lone.size() != 1 || (!done && !cancel)) lone.clear();
    for (wxButton* x : lone) {
      auto* bb = static_cast<wxBitmapButton*>(x);
      const wxBitmap bmp = bb->GetBitmapLabel();
      if (!bmp.IsOk() || !bmp.GetHandle()) continue;
      const bool dk = qApp->property("ocpnios_dark").toBool();
      QImage img = bmp.GetHandle()->toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
      {
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(img.rect(), QColor(QString(ocpnios_ButtonText())));
      }
      auto* ib = MakeHeaderButton(header, QString(), false);
      ib->setIcon(QIcon(QPixmap::fromImage(img)));
      ib->setIconSize(QSize(24, 24));
      ib->setMinimumWidth(44);
      ib->setAccessibleName(QString::fromUtf8(x->GetToolTipText().utf8_str().data()));
      const wxWindowID xid = x->GetId();
      QObject::connect(ib, &QPushButton::clicked, dialog, [guard, ww, xid]() {
        if (!guard) return;
        if (auto* c = dynamic_cast<wxButton*>(ww->FindWindow(xid))) PressWxButton(c);
      });
      row->addWidget(ib, 0);
      x->Hide();
    }
    // A window that is only a list whose actions are in its long-press menu (Watchdog:
    // New, Edit, Configuration): on iOS that menu is not to be guessed from an empty
    // list. A "..." in the header opens the same menu; an empty list says so.
    {
      wxListCtrl* only = nullptr;
      int others = 0;
      for (wxWindow* c : ww->GetChildren()) {
        if (c->IsTopLevel() || !c->IsShown()) continue;
        if (auto* lc = dynamic_cast<wxListCtrl*>(c)) only = lc;
        else others++;
      }
      if (only && others == 0 && buttons.empty() && only->GetHandle()) {
        const bool dk = qApp->property("ocpnios_dark").toBool();
        QImage img = ocpnios_SymbolImage("ellipsis.circle", 22)
                         .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        {
          QPainter p(&img);
          p.setCompositionMode(QPainter::CompositionMode_SourceIn);
          p.fillRect(img.rect(), QColor(QString(ocpnios_ButtonText())));
        }
        (void)dk;
        auto* mb = MakeHeaderButton(header, QString(), false);
        mb->setIcon(QIcon(QPixmap::fromImage(img)));
        mb->setIconSize(QSize(24, 24));
        mb->setMinimumWidth(44);
        mb->setAccessibleName(QString::fromUtf8(wxGetTranslation("More").utf8_str().data()));
        QPointer<QWidget> list(only->GetHandle());
        QObject::connect(mb, &QPushButton::clicked, dialog, [list]() {
          if (!list) return;
          // As a long press in the list: the plugin's own menu (as an iOS menu).
          QWidget* target = list;
          if (auto* sa = qobject_cast<QAbstractScrollArea*>(list.data())) target = sa->viewport();
          ocpnios_SecondaryClick(target->mapToGlobal(QPointF(target->width() / 2.0, 12)));
        });
        if (row->count() > 0 && row->itemAt(0)->spacerItem()) delete row->takeAt(0);
        row->insertWidget(0, mb, 0);
        // Empty: a short grey text in the middle.
        if (auto* view = qobject_cast<QAbstractItemView*>(only->GetHandle())) {
          auto* hint = new QLabel(view->viewport());
          hint->setText(QString::fromUtf8(ocpnios_Tr("No alarms", "Geen alarmen").utf8_str().data()));
          hint->setAlignment(Qt::AlignCenter);
          hint->setAttribute(Qt::WA_TransparentForMouseEvents);
          hint->setStyleSheet("QLabel { color: #8e8e93; background: transparent; font-size: 17px; }");
          QPointer<QAbstractItemView> v(view);
          QPointer<QLabel> h(hint);
          // Watchdog puts a row "right click to add alarms" in an empty list: on iOS
          // that row goes, the hint and the "..." take its place.
          const QString rightClick = QString::fromUtf8(
              wxGetTranslation("right click to add alarms", "opencpn-watchdog_pi").utf8_str().data());
          auto upd = [v, h, rightClick]() {
            if (!v || !h || !v->model()) return;
            bool empty = v->model()->rowCount() == 0;
            if (v->model()->rowCount() == 1) {
              bool hintRow = false;
              for (int c = 0; c < v->model()->columnCount(); c++) {
                const QString t = v->model()->index(0, c).data().toString();
                if (!t.isEmpty() && (t == rightClick || t == "right click to add alarms"))
                  hintRow = true;
              }
              if (auto* tv = qobject_cast<QTreeView*>(v.data()))
                if (tv->isRowHidden(0, QModelIndex()) != hintRow) tv->setRowHidden(0, QModelIndex(), hintRow);
              empty = hintRow;
            }
            h->setGeometry(v->viewport()->rect());
            h->setVisible(empty);
          };
          auto* t = new QTimer(hint);
          QObject::connect(t, &QTimer::timeout, hint, upd);
          t->start(1000);
          upd();
          // Room for the text: at least a few rows high.
          if (only->GetMinSize().y < 120) only->SetMinSize(wxSize(only->GetMinSize().x, 120));
        }
      }
    }
    // A row of action buttons at the bottom that is wider than the screen (Track
    // properties: Print, Split, Extend Track, To Route, Export ran off the right edge):
    // as on iOS, behind a "..." in the header; each item presses OpenCPN's button.
    {
      std::map<wxSizer*, std::vector<wxButton*>> rows;
      for (wxButton* x : buttons) {
        if (x == done || x == cancel || x == apply || x->GetId() == wxID_HELP ||
            x->GetParent() != ww || !x->IsShown() || PlainLabel(x).empty())
          continue;
        wxSizer* cs = x->GetContainingSizer();
        auto* hs = dynamic_cast<wxBoxSizer*>(cs);
        // A horizontal box, or a grid used as one row (Track properties): a grid of
        // buttons only. A form grid of "label | button" (Dashboard's instrument Edit:
        // its font buttons) is not a row; its buttons went into the menu and its rows
        // were left with a label and no value.
        bool buttonGrid = dynamic_cast<wxGridSizer*>(cs) != nullptr;
        if (buttonGrid)
          for (wxSizerItem* it : cs->GetChildren())
            if (it->IsWindow() && it->IsShown() && !dynamic_cast<wxAnyButton*>(it->GetWindow()))
              buttonGrid = false;
        if ((hs && hs->GetOrientation() == wxHORIZONTAL) || buttonGrid)
          rows[cs].push_back(x);
      }
      const QRect avail = UsableArea(dialog);
      for (auto& [hs, bar] : rows) {
        if (bar.size() < 3 || !avail.isValid()) continue;
        int need = 0;
        for (wxButton* x : bar) need += x->GetBestSize().x + 16;
        if (need <= std::min(avail.width(), SheetWidth(avail, 2)) - 32) continue;
        const bool dk = qApp->property("ocpnios_dark").toBool();
        QImage img = ocpnios_SymbolImage("ellipsis", 22)  // iOS 26: in a glass circle
                         .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        {
          QPainter p(&img);
          p.setCompositionMode(QPainter::CompositionMode_SourceIn);
          p.fillRect(img.rect(), QColor(QString(ocpnios_ButtonText())));
        }
        auto* mb = MakeHeaderButton(header, QString(), false);
        mb->setIcon(QIcon(QPixmap::fromImage(img)));
        mb->setIconSize(QSize(24, 24));
        mb->setMinimumWidth(44);
        mb->setAccessibleName(QString::fromUtf8(wxGetTranslation("More").utf8_str().data()));
        std::vector<wxWindowID> ids;
        for (wxButton* x : bar) {
          ids.push_back(x->GetId());
          x->Hide();
        }
        QObject::connect(mb, &QPushButton::clicked, dialog, [guard, ww, ids, mb]() {
          // Not inside the tap that UIKit is still delivering: the menu waits in exec(),
          // and a Load button waits for the document picker (see polar_ios.cpp).
          QTimer::singleShot(0, mb, [guard, ww, ids, mb]() {
            if (!guard) return;
            QMenu menu;
            for (wxWindowID id : ids) {
              auto* c = dynamic_cast<wxButton*>(ww->FindWindow(id));
              if (!c) continue;
              // The window's own close button ("X", pypilot): Done does that.
              if (PlainLabel(c) == "X" || PlainLabel(c) == "x") continue;
              QAction* a = menu.addAction(
                  QString::fromUtf8(PlainLabel(c).utf8_str().data()).remove(QRegularExpression("[.\\u2026]+$")));
              a->setEnabled(c->IsEnabled());
              QObject::connect(a, &QAction::triggered, [guard, ww, id] {
                if (!guard) return;
                if (auto* cc = dynamic_cast<wxButton*>(ww->FindWindow(id))) PressWxButton(cc);
              });
            }
            menu.exec(mb->mapToGlobal(QPoint(0, mb->height())));
          });
        });
        if (!cancel) {
          // On the left, in the room kept free for Cancel, as in Watchdog: on the right
          // next to Done it left the title so little room that it was cut ("Stuurautom...",
          // "Niet verbon..." in Raymarine and pypilot, 28 Nov 2026).
          row->insertWidget(0, mb, 0);  // the title stays centred (balance below)
        } else {
          row->addWidget(mb, 0);
        }
        ww->Layout();
      }
    }
    auto* b = MakeHeaderButton(header, doneText, true);
    b->setObjectName("ocpnios_sheet_done");  // the test hook closes a sheet with it
    wxWindowID id = done ? done->GetId() : wxID_NONE;
    // Toepassen staat niet in de balk (iOS kent het niet, Xander 26 nov 2026). Is
    // Gereed een OK, dan past dat zelf toe; is het Sluiten (of er is geen knop), dan
    // eerst Toepassen indrukken, zodat er niets verloren gaat.
    const wxWindowID applyId =
        apply && !(done && done->GetId() == wxID_OK) ? apply->GetId() : wxID_NONE;
    QObject::connect(b, &QPushButton::clicked, dialog, [guard, ww, id, applyId]() {
      if (!guard) return;
      if (applyId != wxID_NONE)
        if (auto* a = dynamic_cast<wxButton*>(ww->FindWindow(applyId))) PressWxButton(a);
      if (!guard) return;
      wxButton* d = id != wxID_NONE ? dynamic_cast<wxButton*>(ww->FindWindow(id)) : nullptr;
      if (d)
        PressWxButton(d);
      else
        guard->close();
    });
    row->addWidget(b, 0);
    if (auto* balance = header->findChild<QWidget*>("ocpnios_title_balance")) {
      // Width of everything right of the title; the title then sits in the middle of
      // the bar, as on iOS ("Weerrouterings-instellingen" was cut off off-centre).
      // Less what already stands left of it (a "..." for the window's menu).
      int right = 0, seen = 0, left = 0;
      bool after = false;
      for (int i = 0; i < row->count(); i++) {
        QWidget* x = row->itemAt(i)->widget();
        if (x && x->objectName() == "ocpnios_sheet_title") {
          after = true;
          continue;
        }
        if (after && x) {
          right += x->sizeHint().width();
          seen++;
        } else if (x && x != balance) {
          left += x->sizeHint().width() + row->spacing();
        }
      }
      if (seen > 0) balance->setFixedWidth(std::max(0, right + (seen - 1) * row->spacing() - left));
    }
  }
  // Dunne lijn onder de balk.
  header->setAttribute(Qt::WA_StyledBackground, true);
  // Eigen achtergrond: bij scrollen schoof de inhoud er anders zichtbaar onder door.
  header->setStyleSheet(QString("QWidget#%1 { border-bottom: 1px solid #c8c8cc;"
                                " background-color: %2; }")
                            .arg(kHeaderName)
                            .arg(dialog->palette().color(QPalette::Window).name()));

  // Originele OK/Annuleren verbergen; de balk neemt ze over. Toepassen ook: Gereed doet
  // dat nu.
  if (done) done->Hide();
  if (cancel) cancel->Hide();
  if (apply) apply->Hide();

  if (mw) {
    // Een eigen menubalk van het venster (wxFrame::SetMenuBar, bv. WeatherRouting) niet
    // vervangen: QMainWindow::setMenuWidget gooit de oude met deleteLater weg, terwijl wx
    // (wxMenuBar) en de plugin (menu-items) hem nog gebruiken. Gevolg was een crash in
    // QAction::setEnabled bij het tekenen van de kaart (WeatherRouting, iPhone 10 nov 2026).
    // Daarom: kopregel en bestaande menubalk samen in één houder. wx blijft eigenaar van
    // de menubalk (wxFrame ruimt hem op vóór de Qt-vensters).
    QWidget* oldMenu = mw->menuWidget();
    if (oldMenu && oldMenu != header) {
      if (QLayout* ml = mw->layout()) ml->setMenuBar(nullptr);  // zonder deleteLater los
      auto* holder = new QWidget;
      auto* v = new QVBoxLayout(holder);
      v->setContentsMargins(0, 0, 0, 0);
      v->setSpacing(0);
      v->addWidget(header);
      v->addWidget(oldMenu);
      mw->setMenuWidget(holder);
      // Desktop-menubalk ("Bestand Positie Routings ...", WeatherRouting) als iOS-knop
      // "⋯" links in de kopbalk met dezelfde menu's als uitklapmenu (Xander, 11 nov 2026:
      // "nogal desktop-achtig"). De menubalk zelf blijft bestaan (verborgen): wx en de
      // plugin houden hun acties en menu's.
      if (auto* mbar = qobject_cast<QMenuBar*>(oldMenu); mbar && !mbar->actions().isEmpty()) {
        if (auto* row = qobject_cast<QHBoxLayout*>(header->layout())) {
          if (row->count() > 0 && row->itemAt(0)->spacerItem()) delete row->takeAt(0);
          // The window's menus behind a round glass button with "...", as the other
          // header actions (iOS 26, glass_nav.cpp); not a filled button like Done.
          auto* more = MakeHeaderButton(header, QString(), false);
          more->setObjectName("ocpnios_menu_button");
          {
            QImage img = ocpnios_SymbolImage("ellipsis", 22)
                             .convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QPainter p(&img);
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(img.rect(), QColor(ocpnios_ButtonText()));
            p.end();
            more->setIcon(QIcon(QPixmap::fromImage(img)));
            more->setIconSize(QSize(24, 24));
            more->setMinimumWidth(44);
            more->setAccessibleName(
                QString::fromUtf8(wxGetTranslation("More").utf8_str().data()));
          }
          QPointer<QMenuBar> mb(mbar);
          QObject::connect(more, &QPushButton::clicked, more, [mb, more]() {
            if (!mb) return;
            // Actions of the window itself added to this button (wr_ios.cpp), enabled as
            // the button they stand for.
            QList<QAction*> all;
            for (QAction* a : more->actions()) {
              if (auto* src = qobject_cast<QWidget*>(a->property("ocpnios_forbutton").value<QObject*>()))
                a->setEnabled(src->isEnabled());
              all << a;
            }
            all << mb->actions();
            // Als iOS-actieblad: eerst de menu's, dan de items (action_sheet.mm). Een
            // Qt-uitklapmenu reageerde niet op een tik op een item (simulator).
            ocpnios_ShowMenuSheet(all, more,
                                  QString::fromUtf8(wxGetTranslation("Cancel", "opencpn")
                                                        .utf8_string().c_str()));
          });
          row->insertWidget(0, more, 0);
          // The room kept left to centre the title gets smaller by this button.
          if (QWidget* balance = header->findChild<QWidget*>("ocpnios_title_balance"))
            balance->setFixedWidth(
                std::max(0, balance->width() - more->sizeHint().width() - row->spacing()));
          // Weather Routing: its action buttons into this menu (wr_ios.cpp).
          wxWeakRef<wxWindow> wwr(ww);
          QTimer::singleShot(0, more, [wwr]() {
            if (wwr) ocpnios_WeatherRoutingLook(wwr.get());
          });
        }
        oldMenu->hide();
      }
    } else {
      mw->setMenuWidget(header);
    }
    QPointer<QWidget> hg(header);
    QTimer::singleShot(0, header, [hg]() { if (hg) ElideTitle(hg); });
  } else {
    // Ruimte voor de balk. In een gewone kolom een lege regel bovenaan; anders
    // (raster: GRIB, Autopilot Route) de oude sizer in een nieuwe kolom zetten. In een
    // raster werd de lege regel een cel: 113 pt hoog of een verschoven kolom.
    // A group right at the top without a border (Weather Routing report: "Current
    // Configuration"): its title stood against the header line. A little room.
    int extra = 0;
    if (sizer->GetItemCount() > 0) {
      wxSizerItem* first = sizer->GetItem((size_t)0);
      if (first && first->IsSizer() && dynamic_cast<wxStaticBoxSizer*>(first->GetSizer()) &&
          !((first->GetFlag() & wxTOP) && first->GetBorder() > 0))
        extra = 8;
    }
    auto* box = dynamic_cast<wxBoxSizer*>(sizer);
    if (box && box->GetOrientation() == wxVERTICAL &&
        !dynamic_cast<wxStaticBoxSizer*>(sizer) && !dynamic_cast<wxWrapSizer*>(sizer)) {
      sizer->Prepend(0, kHeaderHeight + extra);
    } else {
      auto* outer = new wxBoxSizer(wxVERTICAL);
      ww->SetSizer(outer, false);
      outer->AddSpacer(kHeaderHeight + extra);
      outer->Add(sizer, 1, wxEXPAND);
      sizer = outer;
    }
    ww->Layout();
    dialog->resize(dialog->width(), dialog->height() + kHeaderHeight + extra);
    PlaceHeader(dialog, header);
  }
  header->show();
  // Schermvullend, zoals een instellingenpagina op iOS (ook een klein venster als dat
  // van Polar; als los vlak bovenin oogde dat niet als iOS).
  // Uitzondering: een klein, niet-modaal bedieningspaneel zonder OK/Annuleren (GRIB:
  // tijd vooruit/achteruit met de kaart in beeld) wordt een paneel onderin; schermvullend
  // dekte het de kaart af (10 nov 2026).
  // Alleen een echte wxDialog: "Over OpenCPN" (wxFrame, ook Qt::Dialog) werd anders een
  // strook onderin (10 nov 2026).
  // Zwevend AUI-paneel van een plugin (Navico-stuurautomaat): ook een paneel onderin. Als
  // schermvullend blad stond de inhoud bovenin en was de rest zwart (iPhone, 10 nov 2026).
  const bool auiFloat = dynamic_cast<wxAuiFloatingFrame*>(ww) != nullptr;
  // Een plugin kan een venster zelf als paneel onderin aanmerken (GRIB-balk: met veel
  // parameters hoger dan 40% van de iPhone, werd schermvullend en dekte de overlay af,
  // 13 nov 2026). De hoogte begrenst FitToScreen; wat niet past schuift.
  // A window with a table (wxGrid, Weather Routing Table: a floating AUI pane) needs
  // room: as a panel as high as its sizer's minimum it was a 60 pt strip with only the
  // tab bar on the iPad (28 Nov 2026). A dialog becomes a sheet, a pane a panel at its
  // largest height (FitToScreen).
  // Also a window with tabs (Weather Routing's boat editor: polar plot, cross-over chart,
  // statistics): as a panel half the phone.
  bool hasGrid = false, hasTabs = false;
  if (ww) {
    std::function<void(wxWindow*)> look = [&](wxWindow* w) {
      for (wxWindow* c : w->GetChildren()) {
        if (hasGrid || c->IsTopLevel()) continue;
        // By class name: a plugin's wxGrid need not share the app's type info.
        for (const wxClassInfo* ci = c->GetClassInfo(); ci && !hasGrid; ci = ci->GetBaseClass1()) {
          const wxString n = ci->GetClassName();
          if (n == "wxGrid") hasGrid = true;
          if (n == "wxNotebook") hasTabs = true;
        }
        if (!hasGrid)
          look(c);
      }
    };
    look(ww);
  }
  dialog->setProperty("ocpnios_tall", hasGrid);
  hasGrid = hasGrid || hasTabs;
  const bool panel = auiFloat || dialog->property("ocpnios_panel").toBool() ||
                     (type == Qt::Dialog && dynamic_cast<wxDialog*>(ww) && !hasGrid &&
                      !dialog->isModal() && !done && !cancel &&
                      avail.isValid() &&
                      dialog->height() < std::max(avail.width(), avail.height()) * 40 / 100);
  dialog->setProperty(kSheetProp, listSheet ? 2 : panel ? 3 : 2);
  // A small window opened from a button on the chart (a plugin's toolbar button, a button
  // in a panel): on an iPad a popover at that button, without Done (a tap beside it
  // closes it, as Done); on an iPhone a sheet at the bottom as high as its content, with
  // Done (Xander 29 Nov 2026: "popover zo"). Small: under 60 % of the screen height.
  // Large windows (Weather Routing, GRIB, Dashboard preferences) stay sheets. A window
  // can say it itself with "ocpnios_popover" (ocpnios_SetPopover).
  {
    // The button this window opened from, if any: taken only by a window that can be a
    // popover (on the list, or asking for it itself). The radar's picture (PPI) and its
    // controls open on the same tap before its status window and took it, and the status
    // window became a sheet (review 2 of the popovers, B3). The anchor is used once and
    // only within 3 s of the tap (TakeAnchor).
    const QVariant forced = dialog->property("ocpnios_popover");
    QPointer<QWidget> anchorButton;
    const QRect anchor = (forced.isValid() ? forced.toBool() : IsPopoverWindow(ww))
                             ? TakeAnchor(&anchorButton)
                             : QRect();
    bool popover = false;
    if (forced.isValid())
      popover = forced.toBool();
    // Only windows known to be small information windows (opt-in, review 2 of the
    // popovers, B1): control panels (autopilots, the radar's controls) stay panels, used
    // while looking at the chart and two at a time; a popover closes on every chart tap.
    else if (anchor.isValid() && !mw && !auiFloat && !marked &&
             !hasGrid && !listSheet && type == Qt::Dialog && avail.isValid() && sizer)
      // And narrow enough: a wide desktop form (Navico's settings, 736 pt) stays a sheet.
      popover = sizer->GetMinSize().y < avail.height() * 60 / 100 &&
                sizer->GetMinSize().x <= 480;
    if (popover && !mw) {
      dialog->setProperty("ocpnios_popsheet", true);
      if (LargeScreen(avail)) {
        dialog->setProperty(kSheetProp, 5);
        if (anchor.isValid()) {
          RememberAnchor(dialog, anchor, anchorButton);
          dialog->setProperty("ocpnios_anchor_area", avail);
        }
        for (const char* n : {"ocpnios_sheet_done", "ocpnios_sheet_cancel"})
          if (auto* hb = header->findChild<QPushButton*>(n))
            if (!hb->isHidden()) {
              hb->setProperty("ocpnios_popover_hid", true);
              hb->hide();
            }
        BalanceTitle(header);
        // A dialog shown with ShowModal is not modal yet when it shows: once it is, taps
        // beside it no longer reach the app, so Done and Cancel come back (review of the
        // popovers, point 1).
        CheckPopoverModal(dialog);
      } else {
        dialog->setProperty(kSheetProp, 3);
        // A narrow iPad window: a popover once the window is wide again.
        dialog->setProperty("ocpnios_was_popover", true);
      }
    }
  }
  // A window with its header as menu widget (floating AUI pane) is not placed by
  // PlaceHeader: the grabber here.
  EnsureGrabber(dialog, header);
  // Meldingsregel met vaste maat (wxST_NO_AUTORESIZE) in een paneel onderin: de plugin
  // breekt af op zijn eigen breedte, die op de iPhone breder is dan het scherm; de melding
  // van de Navico-stuurautomaat viel rechts weg (13 nov 2026). Qt breekt af op de echte
  // breedte.
  if (panel)
    for (auto* l : dialog->findChildren<QLabel*>())
      if (auto* st = dynamic_cast<wxStaticText*>(wxWindow::QtRetrieveWindowPointer(l)))
        if (st->HasFlag(wxST_NO_AUTORESIZE)) l->setWordWrap(true);
  const QSize wanted = dialog->property(kWantedSizeProp).toSize();
  if (wanted.isValid())
    dialog->setProperty(kWantedSizeProp, QSize(wanted.width(), wanted.height() + kHeaderHeight));
}

// Instrumentpaneel (Dashboard, Tactics: zwevend venster zonder knoppen, blad 4) met de
// vinger verslepen over de kaart. Er is op iOS geen titelbalk om aan te trekken
// (Xander, 11 nov 2026: "een zwevend venster dat je kunt verplaatsen in de kaart zelf").
// Een tik zonder schuiven gaat gewoon naar het paneel (lang indrukken: menu van het
// paneel). Het paneel blijft binnen het bruikbare deel van het scherm; wx ziet de nieuwe
// plaats (move-event) en bewaart hem met de rest van de indeling.
class PanelDrag {
 public:
  bool Handle(QObject* obj, QEvent* ev) {
    const auto t = ev->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::MouseMove &&
        t != QEvent::MouseButtonRelease)
      return false;
    if (!obj->isWidgetType()) return false;
    auto* me = static_cast<QMouseEvent*>(ev);
    if (t == QEvent::MouseButtonPress) {
      QWidget* top = static_cast<QWidget*>(obj)->window();
      if (!top || top->property(kSheetProp).toInt() != 4 || me->button() != Qt::LeftButton)
        return false;
      // A slider in the panel (Tactics' Average Wind) keeps its own drag (review of
      // 4148d17, 1): the panel moved and the slider got a release far away.
      for (QWidget* w = static_cast<QWidget*>(obj); w && w != top; w = w->parentWidget())
        if (qobject_cast<QAbstractSlider*>(w)) return false;
      m_win = top;
      m_start = me->globalPosition().toPoint();
      m_origin = top->pos();
      m_dragging = false;
      return false;  // de druk gaat door naar het paneel
    }
    if (!m_win) return false;
    if (t == QEvent::MouseMove) {
      const QPoint d = me->globalPosition().toPoint() - m_start;
      if (!m_dragging && (std::abs(d.x()) > 10 || std::abs(d.y()) > 10)) {
        m_dragging = true;
        // Druk bij het paneel annuleren: loslaten ver buiten, geen klik.
        QPointF far(-100000, -100000);
        QMouseEvent rel(QEvent::MouseButtonRelease, far, far, Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
        m_synthetic = true;
        QCoreApplication::sendEvent(obj, &rel);
        m_synthetic = false;
      }
      if (!m_dragging || !m_win) return m_dragging;
      const QRect avail = UsableArea(m_win);
      QPoint p = m_origin + d;
      if (avail.isValid()) {
        p.setX(std::clamp(p.x(), avail.left(), std::max(avail.left(), avail.right() - m_win->width() + 1)));
        p.setY(std::clamp(p.y(), avail.top(), std::max(avail.top(), avail.bottom() - m_win->height() + 1)));
      }
      m_win->move(p);
      return true;
    }
    // Loslaten.
    if (m_synthetic) return false;
    const bool was = m_dragging;
    if (was && m_win) {
      if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(m_win)) {
        const QPoint p = m_win->pos();
        ww->Move(p.x(), p.y());  // wx (AUI) de nieuwe plaats laten weten
      }
    }
    m_win = nullptr;
    m_dragging = false;
    return was;
  }

 private:
  QPointer<QWidget> m_win;
  QPoint m_start, m_origin;
  bool m_dragging = false;
  bool m_synthetic = false;
};

class WindowFitFilter : public QObject {
  QElapsedTimer m_swallowUntil;  // zie eventFilter: doortikken na sluiten
  QPointF m_lastPress;           // plaats (scherm) van de laatste druk of aanraking
  QElapsedTimer m_pressTime;     // since that press
  quint64 m_raisedPress = 0;     // timestamp of the press that raised a panel
  QPointer<QWidget> m_pressWindow;  // the window that got that press
  QPointF m_swallowAt;           // plaats van de tik die het blad sloot
  bool m_swallowGesture = false;  // the touch that closed a popover is still going on
  bool m_raisePending = false;    // RaiseSheetsAbovePanels queued after a panel was raised
  QTimer* m_refit = nullptr;     // opnieuw passend maken na verschalen app-venster
  PanelDrag m_drag;

 public:
  using QObject::QObject;

 protected:
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (m_drag.Handle(obj, ev)) return true;
    // The button a window may open from (popover anchor): a button in a panel at the
    // bottom or a floating panel. Not the chart's own buttons (zoom, centre): a window
    // that happened to open within 3 s became a popover there (review of the popovers,
    // point 5). The toolbar sets its own anchor (toolbar_ios.cpp, AnchorTool).
    if (ev->type() == QEvent::MouseButtonRelease && obj->isWidgetType())
      if (auto* b = qobject_cast<QAbstractButton*>(static_cast<QWidget*>(obj))) {
        QWidget* top = b->window();
        const int k = top ? top->property(kSheetProp).toInt() : 0;
        if (top && (k == 3 || k == 4)) SetAnchor(b);
      }
    // The rest of the touch that closed a popover (a swipe beside it) goes nowhere: it
    // panned the chart (review of the popovers, point 2). Until the next touch.
    if (m_swallowGesture && obj->isWidgetType()) {
      switch (ev->type()) {
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel: {
          QWidget* top = static_cast<QWidget*>(obj)->window();
          const int k = top ? top->property(kSheetProp).toInt() : 0;
          if (top && (IsMainWindow(top) || k == 3 || k == 4)) return true;
          break;
        }
        case QEvent::MouseButtonPress:
        case QEvent::TouchBegin:
          // A new touch; not the mouse press Qt makes of the closing touch itself.
          if (!m_swallowUntil.isValid() || m_swallowUntil.elapsed() > 150)
            m_swallowGesture = false;
          break;
        default:
          break;
      }
    }
    // A tap beside a popover closes it, as Done would, and goes no further (iOS). Only a
    // tap on the chart or a panel: a window the popover opened itself (its menu, an edit
    // sheet) leaves it open.
    if ((ev->type() == QEvent::MouseButtonPress || ev->type() == QEvent::TouchBegin) &&
        obj->isWidgetType()) {
      QWidget* top = static_cast<QWidget*>(obj)->window();
      const int k = top ? top->property(kSheetProp).toInt() : 0;
      if (top && (IsMainWindow(top) || k == 3 || k == 4)) {
        QPointF at;
        if (ev->type() == QEvent::MouseButtonPress)
          at = static_cast<QMouseEvent*>(ev)->globalPosition();
        else if (!static_cast<QTouchEvent*>(ev)->points().isEmpty())
          at = static_cast<QTouchEvent*>(ev)->points().first().globalPosition();
        // Guarded: a click can close or delete other windows.
        std::vector<QPointer<QWidget>> popovers;
        for (QWidget* p : QApplication::topLevelWidgets())
          if (p != top && p->isVisible() && p->property(kSheetProp).toInt() == 5)
            popovers.emplace_back(p);
        bool closed = false;
        for (const QPointer<QWidget>& p : popovers) {
          if (!p || !p->isVisible()) continue;
          // On the popover or its arrow: not beside it.
          if (p->geometry().contains(at.toPoint()) ||
              p->property("ocpnios_arrow_rect").toRect().contains(at.toPoint()))
            continue;
          if (auto* d = p->findChild<QPushButton*>("ocpnios_sheet_done")) {
            d->click();
            closed = true;
          }
        }
        if (closed) {
          m_swallowUntil.start();
          m_swallowAt = at;
          m_swallowGesture = true;
          return true;
        }
      }
    }
    // Instrumentpaneel (Dashboard, Tactics) als iOS-kaart: afgeronde hoeken
    // (Xander, 11 nov 2026: "lijkt nog niet echt op iOS"). Bij elke maatwijziging.
    if ((ev->type() == QEvent::Resize || ev->type() == QEvent::Show) && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      if (w->isWindow() && w->property(kSheetProp).toInt() == 4) RoundPanel(w);
    }
    // Feedback while a window opens from the toolbar (ocpnios_HudUntilWindow): the
    // window counts as open once it has painted itself.
    if (s_hudWaiting && obj->isWidgetType() && ev->type() == QEvent::Show) {
      auto* w = static_cast<QWidget*>(obj);
      if (w->isWindow() && !IsMainWindow(w) && IsManagedWindow(w) && !s_hudWindowShown) {
        s_hudWindowShown = true;
        HudWhenIdle();
      }
    }
    // Een tik die een blad sluit (Gereed/Annuleren, ook knoppen in het venster zelf)
    // viel na het sluiten door naar wat eronder lag: op de iPad zit het kompas van de
    // kaart precies onder "Gereed", en de kaart sprong op koers-boven (Xander, gemeten in
    // de simulator 10 nov 2026). Na het verdwijnen van een blad of dialoog daarom
    // 500 ms geen tik/klik naar het hoofdvenster op de plaats van die tik. Een nieuwe tik
    // ergens anders (de werkbalk direct na Gereed) gaat wel door; die viel eerder weg
    // (HIG-review 26 nov 2026, punt 1).
    if (ev->type() == QEvent::MouseButtonPress || ev->type() == QEvent::TouchBegin) {
      if (ev->type() == QEvent::MouseButtonPress)
        m_lastPress = static_cast<QMouseEvent*>(ev)->globalPosition();
      else if (!static_cast<QTouchEvent*>(ev)->points().isEmpty())
        m_lastPress = static_cast<QTouchEvent*>(ev)->points().first().globalPosition();
      m_pressTime.start();
      // A panel the user touches comes to the front, also above an open sheet (an
      // autopilot, Dashboard, Tactics): iOS does not raise a window on a tap. Once per
      // press; the event passes every widget up to the window.
      const quint64 stamp = static_cast<QInputEvent*>(ev)->timestamp();
      if (obj->isWidgetType()) m_pressWindow = static_cast<QWidget*>(obj)->window();
      if (obj->isWidgetType() && stamp != m_raisedPress) {
        QWidget* top = static_cast<QWidget*>(obj)->window();
        if (top && top->isVisible() && top->property(kSheetProp).toInt() == 4) {
          m_raisedPress = stamp;
          top->raise();
        }
      }
    }
    // A popover shown again (a plugin hides its window and shows it on the next tap): at
    // the button tapped now, not where it was (review of the popovers, point 3).
    if (ev->type() == QEvent::Show && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      const int k = w->isWindow() ? w->property(kSheetProp).toInt() : 0;
      // Also a popover that became a panel (a narrow app window), shown again from its
      // button on a screen wide enough: a popover again.
      const bool back = k == 3 && w->property("ocpnios_was_popover").toBool() &&
                        LargeScreen(UsableArea(w)) && !w->isModal();
      if (k == 5 || back) {
        QPointer<QWidget> button;
        const QRect a = TakeAnchor(&button);
        if (a.isValid()) {
          RememberAnchor(w, a, button);
          w->setProperty("ocpnios_anchor_area", UsableArea(w));
          if (back) {
            w->setProperty(kSheetProp, 5);
            // The height it had as a popover: a list takes its present height as its
            // minimum, and the panel was higher.
            // Never one (a narrow window from the start): as low as it goes, then the
            // content's own minimum.
            const int h = w->property("ocpnios_popover_h").toInt();
            w->setMinimumHeight(0);  // the panel's minimum would keep it high
            if (wxWindow* ww = wxWindow::QtRetrieveWindowPointer(w)) {
              ww->SetMinSize(wxSize(-1, -1));
              ww->SetSize(w->width(), h > 0 ? h : 1);
              ww->Layout();
            } else {
              w->resize(w->width(), h > 0 ? h : 1);
            }
            if (QWidget* header = w->findChild<QWidget*>(kHeaderName)) {
              if (auto* g = header->property("ocpnios_grabber").value<QObject*>())
                static_cast<PanelGrabber*>(g)->Place(header);  // hides it

              for (const char* n : {"ocpnios_sheet_done", "ocpnios_sheet_cancel"})
                if (auto* hb = header->findChild<QPushButton*>(n))
                  if (!hb->isHidden()) {
                    hb->setProperty("ocpnios_popover_hid", true);
                    hb->hide();
                  }
              BalanceTitle(header);
            }
          }
        }
        // Shown modal this time (Show, later ShowModal), or back from a panel: Done and
        // Cancel again once it is modal (review 2 of the popovers, B2).
        if (w->property(kSheetProp).toInt() == 5) CheckPopoverModal(w);
      }
    }
    if (ev->type() == QEvent::Hide && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      if (w->isWindow() && w->property(kSheetProp).toInt() == 5) ocpnios_PopoverArrowHide(w);
      if (w->isWindow() && !IsMainWindow(w) && IsManagedWindow(w) &&
          w->property(kSheetProp).toInt() != 4) {
        m_swallowUntil.start();
        m_swallowAt = m_lastPress;
      }
      // Een paneel onderin dicht: de andere panelen zakken weer naar beneden.
      if (w->isWindow() && w->property(kSheetProp).toInt() == 3) {
        QTimer::singleShot(0, qApp, []() {
          std::vector<QWidget*> panels;
          for (QWidget* o : QApplication::topLevelWidgets())
            if (o->isVisible() && o->property(kSheetProp).toInt() == 3) panels.push_back(o);
          std::sort(panels.begin(), panels.end(), [](QWidget* a, QWidget* b) {
            return a->property("ocpnios_shownseq").toLongLong() <
                   b->property("ocpnios_shownseq").toLongLong();
          });
          for (QWidget* o : panels) FitToScreen(o);
        });
      }
    }
    switch (ev->type()) {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonRelease:
      case QEvent::MouseButtonDblClick:
      case QEvent::TouchBegin:
      case QEvent::TouchEnd:
        if (m_swallowUntil.isValid() && m_swallowUntil.elapsed() < 500 &&
            obj->isWidgetType() && IsMainWindow(static_cast<QWidget*>(obj)->window())) {
          QPointF at = m_swallowAt;
          if (ev->type() == QEvent::TouchBegin || ev->type() == QEvent::TouchEnd) {
            const auto& pts = static_cast<QTouchEvent*>(ev)->points();
            if (!pts.isEmpty()) at = pts.first().globalPosition();
          } else {
            at = static_cast<QMouseEvent*>(ev)->globalPosition();
          }
          // Binnen een vingerbreedte (44 pt) van de sluitende tik: inslikken.
          if (QLineF(at, m_swallowAt).length() < 44) return true;
        }
        break;
      default:
        break;
    }
    // Wordt een ander topvenster actief (bv. het hoofdvenster na een tik op de werkbalk,
    // dat OpenCPN daarna de focus geeft), haal open dialogen dan weer naar voren. Alleen
    // raise(), geen activateWindow(), om geen lus van activaties te krijgen.
    // Ook losse vensters met titel (wxFrame): een AIS-venster dat via een dubbele tik
    // opende, verdween anders achter de kaart zodra de vinger losliet (Xander, 8 nov 2026).
    if (ev->type() == QEvent::WindowActivate && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      if (w->isWindow() && !IsFloatingWindow(w)) {
        QTimer::singleShot(0, this, []() { RaiseFloatingWindows(false); });
      }
    }
    // A panel that comes to the front without being touched (radar_pi activates its
    // picture, the PPI, after a radar type was chosen) lay over the open sheets and
    // popovers: the sheets above it again, once per event round. Also when it becomes
    // the active window: on iOS that brings its view to the front without a z-order
    // event. A panel the user taps (an autopilot, Dashboard, Tactics) may come above an
    // open sheet: its controls stay within reach.
    if ((ev->type() == QEvent::ZOrderChange || ev->type() == QEvent::WindowActivate) &&
        obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      // Touched: the press went to this window itself. Not by place: the PPI often
      // covers the place of Done or of the radar button that made it come forward.
      const bool touched =
          m_pressTime.isValid() && m_pressTime.elapsed() < 1000 && m_pressWindow == w;
      if (w->isWindow() && w->isVisible() && w->property(kSheetProp).toInt() == 4 &&
          !touched && !m_raisePending) {
        m_raisePending = true;
        QTimer::singleShot(0, this, [this]() {
          RaiseSheetsAbovePanels();
          // Raising the sheets changes the order again: let that pass first.
          QTimer::singleShot(0, this, [this]() { m_raisePending = false; });
        });
      }
    }
    // Moved without a new size (a panel to the bottom, a popover to its button): the
    // header again, its margin for the window buttons depends on the place (review 2 of
    // the popovers, K1).
    if (ev->type() == QEvent::Move && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      if (w->isWindow() && !qobject_cast<QMainWindow*>(w))
        if (auto* h = w->findChild<QWidget*>(kHeaderName, Qt::FindDirectChildrenOnly))
          PlaceHeader(w, h);
    }
    if (ev->type() == QEvent::Resize && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      // Venstermodus: het app-venster is verschaald; open vensters opnieuw passend maken
      // (zoals na draaien). Pas als het slepen even stilstaat.
      if (w->isWindow() && IsMainWindow(w)) {
        if (!m_refit) {
          m_refit = new QTimer(this);
          m_refit->setSingleShot(true);
          m_refit->setInterval(250);
          QObject::connect(m_refit, &QTimer::timeout, this,
                           []() { RaiseFloatingWindows(true); });
        }
        m_refit->start();
      }
      // Een blad dat zichzelf kleiner maakt (Fit() bij een nieuwe melding, radar_pi
      // MessageBox: smal blok linksboven over de werkbalk, iPad 10 nov 2026) weer op
      // schermbreedte. FitToScreen zet alleen een andere maat als het nodig is.
      if (w->isWindow() && w->isVisible()) {
        const int k = w->property(kSheetProp).toInt();
        // Ook een paneel onderin (3): de GRIB-balk maakt zich na het openen van een
        // bestand smaller (Fit/SetSize) en de zoomknoppen staken er half onder uit
        // (iPhone, 11 nov 2026). Alleen breedte en plaats; de hoogte bepaalt FitToScreen
        // zoals bij het openen.
        if (k == 1 || k == 2 || k == 3 || k == 5) {
          QPointer<QWidget> guard(w);
          QTimer::singleShot(0, w, [guard]() { if (guard && guard->isVisible()) FitToScreen(guard); });
        }
      }
      if (w->isWindow() && w->property("ocpnios_progress").toBool()) {
        QPointer<QWidget> guard(w);
        QTimer::singleShot(0, w, [guard]() { if (guard) CenterProgress(guard); });
      }
      if (w->isWindow()) {
        if (auto* h = w->findChild<QWidget*>(kHeaderName)) {
          if (qobject_cast<QMainWindow*>(w)) {
            QPointer<QWidget> hg(h);
            QTimer::singleShot(0, h, [hg]() { if (hg) ElideTitle(hg); });
          } else if (h->parentWidget() == w) {
            PlaceHeader(w, h);
          }
        }
        if (w->findChild<QScrollArea*>(kSheetScrollName, Qt::FindDirectChildrenOnly))
          UpdateSheetScroll(w);
      }
    }
    // Keuzelijst in een blad die rechts buiten haar ouder valt (wx zette haar na draaien
    // op de plek van de oude, smallere maat; fit_width.cpp legt de breedte vast): naar
    // links schuiven tot ze past.
    if ((ev->type() == QEvent::Move || ev->type() == QEvent::Resize) && obj->isWidgetType()) {
      if (auto* cb = qobject_cast<QComboBox*>(static_cast<QWidget*>(obj))) {
        QWidget* par = cb->parentWidget();
        QWidget* top = cb->window();
        if (par && top && top->property(kSheetProp).toInt() >= 1 &&
            cb->geometry().right() > par->width() - 4 && cb->x() > 0) {
          const int nx = std::max(0, par->width() - 4 - cb->width());
          if (nx != cb->x()) cb->move(nx, cb->y());
        }
      }
    }
    // Een wx-kind dat later in een blad met scrollvlak wordt gemaakt, ook in de inhoud.
    if (ev->type() == QEvent::ChildAdded && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      auto* child = qobject_cast<QWidget*>(static_cast<QChildEvent*>(ev)->child());
      if (w->isWindow() && child && !child->isWindow() &&
          child->objectName() != kSheetScrollName && child->objectName() != kHeaderName) {
        if (auto* sa = w->findChild<QScrollArea*>(kSheetScrollName,
                                                  Qt::FindDirectChildrenOnly)) {
          QPointer<QWidget> c(child);
          QPointer<QScrollArea> area(sa);
          QTimer::singleShot(0, w, [c, area]() {
            if (!c || !area || c->parentWidget() == area->widget()) return;
            if (qobject_cast<QSizeGrip*>(c)) return;
            const QRect g = c->geometry();
            const bool vis = !c->isHidden();
            c->setParent(area->widget());
            c->setGeometry(g);
            if (vis) c->show();
          });
        }
      }
    }
    // Lijsten en bomen (QAbstractItemView) vragen in Qt standaard tekstinvoer aan (zoeken
    // door te typen); op iOS sprong daardoor het toetsenbord open bij een tik in een lijst
    // (Prioriteiten navigatiegegevens, iPad, 10 nov 2026). Bewerken van een regel gebruikt
    // een eigen invoerveld en houdt het toetsenbord.
    // Al bij het tonen, niet pas bij de focus: Qt kan het toetsenbord al opvragen voordat
    // dit filter de focus ziet. Op Xanders iPhone schoof Nieuwe kaartbron na een tik in de
    // boom het hele blad omhoog (Qt scrollToCursor voor het opkomende toetsenbord), met
    // Gereed buiten beeld en onderaan een zwart vlak (12 nov 2026).
    // The attribute above came back on (the tree of Nieuwe kaartbron on iPad, 28 nov 2026:
    // the keyboard came up on a tap on "Europa"): lists and trees answer Qt's question
    // whether they take text input with no, whatever the attribute says.
    if (ev->type() == QEvent::InputMethodQuery && obj->isWidgetType() &&
        qobject_cast<QAbstractItemView*>(static_cast<QWidget*>(obj))) {
      auto* qe = static_cast<QInputMethodQueryEvent*>(ev);
      if (qe->queries() & Qt::ImEnabled) {
        qe->setValue(Qt::ImEnabled, false);
        qe->accept();
        return true;
      }
    }
    if ((ev->type() == QEvent::Show || ev->type() == QEvent::Polish) && obj->isWidgetType()) {
      if (auto* iv = qobject_cast<QAbstractItemView*>(static_cast<QWidget*>(obj)))
        if (iv->testAttribute(Qt::WA_InputMethodEnabled))
          iv->setAttribute(Qt::WA_InputMethodEnabled, false);
    }
    // Tekstveld dat de focus krijgt zonder tik (wx SetFocus, eerste veld van een nieuw
    // venster): geen toetsenbord. Anders kwam het onverwacht op en schoof Qt het blad
    // omhoog (zie hierboven). Na een tik op het veld werkt het gewoon.
    if (ev->type() == QEvent::FocusIn && obj->isWidgetType()) {
      auto* fw = static_cast<QWidget*>(obj);
      auto* fe = static_cast<QFocusEvent*>(ev);
      const bool textInput = qobject_cast<QLineEdit*>(fw) || qobject_cast<QTextEdit*>(fw) ||
                             qobject_cast<QPlainTextEdit*>(fw) ||
                             qobject_cast<QAbstractSpinBox*>(fw);
      if (textInput && fe->reason() != Qt::MouseFocusReason && !IsMainWindow(fw->window())) {
        QPointer<QWidget> g(fw);
        QTimer::singleShot(0, fw, [g]() {
          if (!g || !g->hasFocus()) return;
          wxLogMessage("opencpn-ios: focus zonder tik op %s, geen toetsenbord",
                       g->metaObject()->className());
          g->clearFocus();
          if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
        });
      }
      // Na een tik op een veld laag in een blad: het blad zelf zo verschuiven dat het veld
      // in de bovenste helft staat, vóór het toetsenbord opkomt. Anders schoof Qt het hele
      // venster omhoog: kop buiten beeld en een zwart vlak boven het toetsenbord (HIG-review
      // ronde 1, punt 8; Opties > Gebruikersinterface, veld "seconden").
      if (textInput && fe->reason() == Qt::MouseFocusReason && !IsMainWindow(fw->window()))
        ScrollFieldAboveKeyboard(fw);
    }
    // Een blad wordt weer actief na een iOS-venster erboven (lettertypekiezer,
    // deelvenster): iOS gaf het veld met de focus het toetsenbord terug, zonder dat er
    // op een veld getikt was; het veld lag onder het toetsenbord (Opties >
    // Gebruikersinterface, HIG-review 26 nov 2026, punt 8). Dan de focus weghalen.
    if (ev->type() == QEvent::WindowActivate && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      if (w->isWindow() && !IsMainWindow(w) && IsManagedWindow(w)) {
        QPointer<QWidget> win(w);
        const QPointF press = m_lastPress;
        QTimer::singleShot(0, w, [win, press]() {
          if (!win) return;
          QWidget* f = win->focusWidget();
          if (!f || !f->testAttribute(Qt::WA_InputMethodEnabled)) return;
          const QRect r(f->mapToGlobal(QPoint(0, 0)), f->size());
          if (r.adjusted(-8, -8, 8, 8).contains(press.toPoint())) return;  // erop getikt
          f->clearFocus();
          if (QInputMethod* im = QGuiApplication::inputMethod()) im->hide();
        });
      }
    }
    // Toetsenbord dat bij de invoer past: een veld met een getal of een positie
    // ("51° 49.5964' N") kreeg het lettertoetsenbord met woordsuggesties en
    // autocorrectie (HIG-review 26 nov 2026, punt 8). Nu cijfers en leestekens, zonder
    // suggesties. Een leeg veld of gewone tekst houdt het gewone toetsenbord.
    if (ev->type() == QEvent::FocusIn && obj->isWidgetType())
      if (auto* le = qobject_cast<QLineEdit*>(static_cast<QWidget*>(obj)))
        SetNumericKeyboard(le);
    if (ev->type() == QEvent::FocusIn && obj->isWidgetType()) {
      if (auto* iv = qobject_cast<QAbstractItemView*>(static_cast<QWidget*>(obj))) {
        if (iv->testAttribute(Qt::WA_InputMethodEnabled)) {
          iv->setAttribute(Qt::WA_InputMethodEnabled, false);
          if (QInputMethod* im = QGuiApplication::inputMethod()) {
            im->update(Qt::ImEnabled);
            im->hide();
          }
        }
      }
    }
    if (ev->type() == QEvent::Show && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      // OpenCPN's eigen tooltips (gui/src/tooltip.cpp, een wxFrame): op een aanraakscherm
      // blijven ze staan na een tik, zonder weg te gaan ("Koers-Boven / GNSS (0
      // satellieten)", "kan het niet wegklikken en het lijkt totaal niet op iOS", Xander
      // 26 nov 2026). iOS kent geen tooltips; de knoppen op de kaart tonen hun stand zelf.
      if (w->isWindow()) {
        if (dynamic_cast<Tooltip*>(wxWindow::QtRetrieveWindowPointer(w))) {
          w->setWindowOpacity(0.0);
          QPointer<QWidget> g(w);
          QTimer::singleShot(0, w, [g]() { if (g) g->hide(); });
          return false;
        }
      }
      // Qt-melding (wxMessageBox): te lange tekst schuifbaar, melding op het scherm.
      if (auto* mb = qobject_cast<QMessageBox*>(w)) {
        QPointer<QMessageBox> g(mb);
        FitMessageBox(mb);
        QTimer::singleShot(0, mb, [g]() { if (g) FitMessageBox(g); });
      }
      // Schuifregelaars: streepjes (wxSL_AUTOTICKS) tekende Qt los onder de regelaar
      // (Weergaveopties > Uitgebreid, iPad 10 nov 2026); iOS-regelaars hebben ze niet.
      if (auto* sl = qobject_cast<QSlider*>(w)) {
        if (sl->tickPosition() != QSlider::NoTicks) sl->setTickPosition(QSlider::NoTicks);
      }
      if (auto* hv = qobject_cast<QHeaderView*>(w)) {
        QPointer<QHeaderView> guard(hv);
        QTimer::singleShot(0, hv, [guard]() { WidenHeaderSections(guard); });
      }
      // Hoofdvenster: de kaart mag tot de schermranden. Standaard houdt Qt de veilige
      // zones van iOS vrij; liggend bleef zo links ~62 pt (eiland), rechts ~62 pt en
      // onder ~20 pt (thuisbalk) onbenut (simulator iPhone 17 Pro Max, 8 nov 2026).
      // Uitzetten met env OCPNIOS_SAFE_AREA.
      if (w->isWindow() && IsMainWindow(w) && !std::getenv("OCPNIOS_SAFE_AREA") &&
          w->testAttribute(Qt::WA_ContentsMarginsRespectsSafeArea)) {
        w->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
        ApplySafeArea(w);
        if (QWindow* qw = w->windowHandle()) {
          QPointer<QWidget> guard(w);
          QObject::connect(qw, &QWindow::safeAreaMarginsChanged, w, [guard]() {
            if (guard) ApplySafeArea(guard);
          });
        }
      }
      if (IsManagedWindow(w)) {
        w->setProperty("ocpnios_shownseq", ++g_showSeq);
        // Een venster tijdens het opstarten (vraag, voortgang) mag niet onder de
        // bezig-melding verdwijnen: die dan weghalen (app/ios/startup_busy.mm). Een
        // verborgen OK-melding hield de start eindeloos op (iPad, 10 nov 2026).
        if (!IsMainWindow(w)) ocpnios_HideStartupBusy();
        w->setProperty(kWantedSizeProp, w->size());
        // Sleepgreepje (wxRESIZE_BORDER) verbergen: op iOS verschuif je geen vensters;
        // het stond als stippeltjes naast "Annuleren" in de kopbalk.
        for (QSizeGrip* grip : w->findChildren<QSizeGrip*>()) grip->hide();
        EnsureSheetHeader(w);
        FitToScreen(w);
        RaiseWindowLevel(w);
        // Twee keer: direct na deze event-ronde, en nog eens na 250 ms. Een venster dat
        // vanuit een tik op de werkbalk opent, raakt anders achter het hoofdvenster
        // zodra de tik wordt afgehandeld (losgelaten).
        QPointer<QWidget> guard(w);
        for (int delay : {0, 250}) {
          QTimer::singleShot(delay, w, [guard]() {
            if (!guard || !guard->isVisible()) return;
            FitToScreen(guard);
            FitSheetContent(guard);
            guard->raise();
            if (guard->property(kSheetProp).toInt() == 4) {
              RoundPanel(guard);  // soort 4 is pas hier bekend (iPhone, 11 nov 2026)
              RaiseSheetsAbovePanels();  // paneel niet over een open blad
            } else {
              guard->activateWindow();
            }
          });
        }
      }
    }
    return QObject::eventFilter(obj, ev);
  }
};

void InstallWindowFit() {
  // Licht kleurenschema, ook als iOS in de donkere modus staat. Qt neemt anders donkere
  // achtergronden over, terwijl OpenCPN veel tekst zelf zwart tekent: in Instellingen
  // waren de labels op de iPhone onzichtbaar (schermopname Xander, 8 nov 2026).
  // OpenCPN's eigen nachtstand (kleurenschema's) staat hier los van.
  if (!std::getenv("OCPNIOS_SYSTEM_COLOR_SCHEME"))
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);

  if (std::getenv("OCPNIOS_NO_WINDOW_FIT")) return;
  // wx' eigen "layout adaptation" zet een te hoge dialoog in een wxScrolledWindow
  // (radar-voorkeuren). Die schoof op iOS niet met de vinger mee (schuifbalk bewoog,
  // inhoud niet; 10 nov 2026). Uit: de bladen krijgen hun eigen scrollvlak
  // (UpdateSheetScroll).
  wxDialog::EnableLayoutAdaptation(false);
  QCoreApplication* app = QCoreApplication::instance();
  if (!app) return;
  auto* filter = new WindowFitFilter(app);
  app->installEventFilter(filter);

  // Venstermodus (iPadOS 26): verschaalt de gebruiker het app-venster, dan merkt Qt dat
  // niet als schermwijziging. Elke halve seconde de maat vergelijken en bij verandering
  // alle open vensters opnieuw passend maken ("Safe Restart" bleef anders te hoog in
  // een kleiner venster, simulator 10 nov 2026).
  auto* watch = new QTimer(filter);
  watch->setInterval(500);
  QObject::connect(watch, &QTimer::timeout, filter, []() {
    static QRect last;
    const QRect now = ocpnios_AppWindowRect();
    if (!now.isValid() || now == last) return;
    const bool first = !last.isValid();
    last = now;
    if (first) return;
    for (QWidget* top : QApplication::topLevelWidgets())
      if (top->isVisible() && IsMainWindow(top)) ApplySafeArea(top);
    for (QWidget* top : QApplication::topLevelWidgets())
      if (top->isVisible() && IsManagedWindow(top) && !IsMainWindow(top)) {
        FitToScreen(top);
        FitSheetContent(top, true);
      }
    RaiseFloatingWindows(true);
  });
  // Pas starten als de eventlus draait (direct starten crashte in CFRunLoopAddTimer,
  // 10 nov 2026).
  QMetaObject::invokeMethod(watch, [watch]() { watch->start(); }, Qt::QueuedConnection);

  // Scherm gedraaid: open vensters opnieuw passend maken (terug naar hun gevraagde maat,
  // dan inkorten) en naar voren halen. Twee keer, want het hoofdvenster krijgt zijn
  // nieuwe maat pas na een paar event-rondes. Dialogen blijven zo in beeld; een open
  // wxFrame (Data Monitor) raakt na draaien nog achter de kaart (niet opgelost).
  if (QScreen* screen = QGuiApplication::primaryScreen()) {
    QObject::connect(screen, &QScreen::geometryChanged, filter, [filter]() {
      for (int delay : {100, 400, 1000}) {
        QTimer::singleShot(delay, filter, []() { RaiseFloatingWindows(true); });
      }
    });
  }
}

}  // namespace

// Draait zodra QApplication is aangemaakt (wxApp maakt hem in wxEntry).
Q_COREAPP_STARTUP_FUNCTION(InstallWindowFit)

namespace {
// Room (points) an overlay at the left or right edge of a chart canvas keeps free, for the
// span top..bottom (canvas client points). Only what overlaps the island vertically keeps
// clear of it; everything else goes to the edge and only avoids the rounded corners
// (Xander after TestFlight build 5: the zoom bar stayed 62 pt from the right edge in
// landscape, while the island is only in the middle of the screen height).
//
// Assumptions, measured in the iPhone 17 Pro simulator with a masked screenshot
// (24 nov 2026): the island spans 139..263 of 402 pt, so the middle half of the height
// (101..302) is taken as its band; this also covers the wider notch of older iPhones.
// The corner follows a circle with a radius equal to the landscape side inset (62 pt);
// on notch iPhones those two values are also close. In portrait no side has an island
// and the chart starts and ends far enough from the corners, so the result is 0.
int OverlayInset(wxWindow* canvas, int top, int bottom, bool right) {
  if (!canvas) return 0;
  QWidget* cw = canvas->GetHandle();
  QWindow* qw = cw && cw->window() ? cw->window()->windowHandle() : nullptr;
  QScreen* screen = qw && qw->screen() ? qw->screen() : QGuiApplication::primaryScreen();
  if (!qw || !screen) return 0;
  const QRect sg = screen->geometry();
  const QMargins s = qw->safeAreaMargins();
  const Qt::ScreenOrientation o = screen->orientation();
  const QPoint p0 = cw->mapToGlobal(QPoint(0, top));
  const QPoint p1 = cw->mapToGlobal(QPoint(cw->width(), bottom));
  const int h = sg.height();
  // The canvas lies inside the window's top and bottom margins (ApplySafeArea). Clamp to
  // them: at startup the toolbar asks before the canvas is laid out (canvas still at
  // y = 4 instead of 63 in portrait, simulator 24 nov 2026), which indented it 45 pt.
  const int y0 = std::max(p0.y() - sg.top(), s.top());
  const int y1 = std::min(p1.y() - sg.top(), h - s.bottom());
  // How far the canvas edge on this side already is from the screen edge.
  const int gap = right ? sg.right() - p1.x() : p0.x() - sg.left();

  int need = 0;
  const bool islandSide = right ? (o == Qt::LandscapeOrientation)
                                : (o == Qt::InvertedLandscapeOrientation);
  const int side = right ? s.right() : s.left();
  if (islandSide && side > 0 && y1 > h / 4 && y0 < h * 3 / 4) need = side;

  const double r = std::max({s.left(), s.right(), s.top()});
  // Horizontal intrusion of the corner at distance d from the top or bottom edge, plus
  // 4 pt so a box's sharp corner does not touch the curve (it had 2 pt without). Below
  // 1 pt (the zoom bar, 55 pt above the bottom edge) the corner does not count.
  auto corner = [r](double d) {
    if (d >= r) return 0.0;
    const double a = r - std::max(0.0, d);
    const double x = r - std::sqrt(r * r - a * a);
    return x < 1 ? 0.0 : x + 4;
  };
  need = std::max(need, int(std::ceil(std::max(corner(y0), corner(h - y1)))));
  return std::max(0, need - std::max(0, gap));
}
}  // namespace

// The chart runs edge to edge, under the status bar and the home indicator (design
// review 28 Nov 2026, HIG Layout "extend content to fill the screen"). Controls on the chart
// keep the safe area: the area for them, in coordinates of the main window.
QRect ocpnios_OverlayArea(QWidget* mw, const QRect& area) {
  QWindow* qw = mw ? mw->windowHandle() : nullptr;
  if (!qw) return area;
  const QMargins s = qw->safeAreaMargins();
  // Only the part of the margin the area still overlaps (in a window on iPad the area
  // already starts below the window buttons).
  const int top = std::max(0, s.top() - area.top());
  const int bottom = std::max(0, area.bottom() + 1 - (mw->height() - s.bottom()));
  return area.adjusted(0, top, 0, -bottom);
}

// For night_filter.cpp.
bool ocpnios_IsMainWindowWidget(QWidget* w) { return IsMainWindow(w); }

// For the chart bar (piano.cpp): the part of the home indicator strip the canvas covers,
// in canvas pixels (physical with OpenGL, as the chart bar's height).
int ocpnios_ChartBarInsetBottom(wxWindow* canvas) {
  QWidget* cw = canvas ? canvas->GetHandle() : nullptr;
  QWindow* qw = cw && cw->window() ? cw->window()->windowHandle() : nullptr;
  if (!qw) return 0;
  const int s = qw->safeAreaMargins().bottom();
  if (s <= 0) return 0;
  const int canvasBottom = cw->mapTo(cw->window(), QPoint(0, cw->height())).y();
  const int over = canvasBottom - (cw->window()->height() - s);
  if (over <= 0) return 0;
  const double sf = g_bopengl ? canvas->GetContentScaleFactor() : 1.0;
  return int(std::lround(over * sf));
}

// Voor OpenCPN (chcanv, toolbar, MUIBar, piano).
int ocpnios_OverlayInsetLeft(wxWindow* canvas, int top, int bottom) {
  return OverlayInset(canvas, top, bottom, false);
}
int ocpnios_OverlayInsetRight(wxWindow* canvas, int top, int bottom) {
  return OverlayInset(canvas, top, bottom, true);
}

// libs/gui/src/dialog_base.cpp (BaseDialog::AddHtmlContent): the html height is
// measured while the window is still narrow and came out taller than the
// screen; the buttons (e.g. Agree/Cancel of the welcome dialog) then fell off.
// Limit it to 60% of the app window (not the whole screen in windowed mode on
// iPadOS); longer text scrolls.
void ocpnios_FitDialogHtml(wxWindow* dlg, int& width, int& height) {
  wxRect area = wxDisplay(dlg).GetClientArea();
  const QRect app = ocpnios_AppWindowRect();
  if (app.isValid()) area = wxRect(app.x(), app.y(), app.width(), app.height());
  height = std::min(height, std::max(120, area.height * 6 / 10));
  width = std::min(width, area.width - 40);
}

// The button a window opens from (toolbar_ios.cpp, also without a tap: the test hook).
void ocpnios_SetPopoverAnchor(QWidget* button) { SetAnchor(button); }

// A window that says itself whether it is a popover on the iPad (a sheet as high as its
// content on the iPhone): before it is shown. Plugins with an iOS layer (radar_pi).
void ocpnios_SetPopover(wxWindow* dlg, bool on) {
  if (dlg && dlg->GetHandle()) dlg->GetHandle()->setProperty("ocpnios_popover", on);
}

// A sheet whose wanted height changed (Settings, options_ios.cpp): place it again.
void ocpnios_RefitSheet(QWidget* w) {
  if (w && w->isVisible()) FitToScreen(w);
}

// A phone in landscape (not an iPad): little height.
bool ocpnios_PhoneLandscape(QWidget* w) {
  const QRect avail = UsableArea(w);
  return avail.isValid() && avail.width() > avail.height() && !LargeScreen(avail);
}

int ocpnios_UsableHeight(QWidget* w) { return UsableArea(w).height(); }

// Weather Routing while it computes (opencpn-ios #8, wr_progress_ios.cpp): the sheet as a
// panel at the bottom at half the screen, with the grabber and its detents (a third, half,
// almost all), so the route is seen growing on the chart and the chart stays usable
// above it. ocpnios_PanelToSheet makes it the sheet it was again.
void ocpnios_SheetToHalfPanel(QWidget* w) {
  if (!w || w->property(kSheetProp).toInt() == 3) return;
  w->setProperty("ocpnios_prev_sheet", w->property(kSheetProp).toInt());
  w->setProperty(kSheetProp, 3);
  const QRect avail = UsableArea(w);
  const int h = HalfPanelHeight(avail);
  if (avail.isValid()) w->setProperty("ocpnios_userh", h);
  // Its height follows a turn of the device until the user drags the grabber.
  w->setProperty("ocpnios_halfauto", true);
  if (w->minimumHeight() > h) w->setMinimumHeight(0);
  if (QWidget* header = w->findChild<QWidget*>(kHeaderName)) EnsureGrabber(w, header);
  FitToScreen(w);
}
// Own tests only (wr_progress_ios.cpp): the panel at a detent as after a drag on the
// grabber; pct of the usable height.
void ocpnios_SetPanelDetent(QWidget* w, int pct) {
  if (!w || w->property(kSheetProp).toInt() != 3) return;
  w->setProperty("ocpnios_userh", UsableArea(w).height() * pct / 100);
  w->setProperty("ocpnios_halfauto", QVariant());
  FitToScreen(w);
}
bool ocpnios_IsHalfPanel(QWidget* w) {
  return w && w->property("ocpnios_prev_sheet").isValid() && w->property(kSheetProp).toInt() == 3;
}
void ocpnios_PanelToSheet(QWidget* w) {
  if (!ocpnios_IsHalfPanel(w)) return;
  w->setProperty(kSheetProp, w->property("ocpnios_prev_sheet").toInt());
  w->setProperty("ocpnios_prev_sheet", QVariant());
  w->setProperty("ocpnios_userh", QVariant());
  w->setProperty("ocpnios_halfauto", QVariant());
  if (QWidget* header = w->findChild<QWidget*>(kHeaderName))
    if (auto* g = header->property("ocpnios_grabber").value<QObject*>())
      static_cast<PanelGrabber*>(g)->Place(header);  // hides it
  // The strip under a panel's content (FitToScreen) belongs to the panel only.
  if (QWidget* fill = w->findChild<QWidget*>("ocpnios_homefill", Qt::FindDirectChildrenOnly))
    fill->hide();
  FitToScreen(w);
}

// For other iOS files (dashboard_prefs_ios.cpp): the sheet's scroll area again after
// its content changed height without a change of width (a page shown in its place).
void ocpnios_UpdateSheetScroll(QWidget* w) {
  if (w && w->isVisible()) UpdateSheetScroll(w);
}

// For other iOS files (polar_ios.cpp): a button for a sheet's header, as the header's own.
QPushButton* ocpnios_MakeHeaderButton(QWidget* parent, const QString& text, bool bold) {
  return MakeHeaderButton(parent, text, bold);
}

// For night_filter.cpp: the instrument window of Dashboard or Tactics in `w` (see above).
bool ocpnios_HoldsInstruments(wxWindow* w) { return HoldsInstruments(w); }

// After a switch of look (fit_width.cpp, ocpnios_RefreshSheetLooks).
void ocpnios_RetintTabPickers(QWidget* top) { RetintTabPickers(top); }
