// A position is entered the same way everywhere (OCI-148, Xander 12 and 13 Dec 2026): boxes
// for degrees and minutes with the signs fixed between them, N | S and E | W as a switch,
// the iOS number pad (red at dusk and night), and a bar above the pad with the box before,
// the box after and Paste (number_pad.mm). It replaced two free text fields: an empty one
// gave letters, and a wrong value only a beep.
//
// - The boxes follow Settings > Units: degrees and minutes, decimal degrees, or degrees,
//   minutes and seconds. Minutes show three decimals; a fourth that is typed stays.
// - A tap on a box: the first digit replaces what it has. Full degrees go on to the minutes.
// - Out of range: the reason under the boxes at once, and OK or Done keeps the sheet open.
// - A position nobody changes stays exactly as it was: the boxes round, the value does not.
//
// Used in Center view (go_to_position_dlg.cpp), the properties of a waypoint (mark_info.cpp),
// Watchdog's anchor alarm and Weather Routing (wr_sheet_ios.cpp). In the first three the
// dialog's own text fields stay, hidden, and get the value in decimal degrees, which
// OpenCPN's fromDMM and the plugin read; so their code is as it was.
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gl_headers.h"  // Must come before anything using GL stuff

#include "position_field_ios.h"

#include <algorithm>
#include <cmath>

#include <wx/button.h>
#include <wx/bookctrl.h>
#include <wx/dialog.h>
#include <wx/log.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/weakref.h>

#include <QApplication>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpressionValidator>
#include <QScreen>
#include <QTimer>

#include "chcanv.h"
#include "go_to_position_dlg.h"
#include "mark_info.h"
#include "model/navutil_base.h"     // fromDMM
#include "model/position_parser.h"
#include "ocpn_frame.h"
#include "top_frame.h"
#include "wr_form_view.h"  // PaintSegments, Look

wxString ocpnios_Tr(const char* en, const char* nl);                    // ios_tr.cpp
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_ClipboardText();                                       // app_version.mm
void ocpnios_RefitSheet(QWidget* w);                                    // window_fit.cpp
extern int g_iSDMMFormat;

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

constexpr int kSideW = 84;  // N | S

QFont Px(const QWidget* w, int px) {
  QFont f = w->font();
  f.setPixelSize(ocpnios_TextPx(px));
  return f;
}

// Digits and at most that many decimals behind a point or a comma.
QRegularExpression Number(int digits, int decimals) {
  return QRegularExpression(decimals ? QString("^[0-9]{0,%1}([.,][0-9]{0,%2})?$").arg(digits).arg(decimals)
                                     : QString("^[0-9]{0,%1}$").arg(digits));
}

double Num(QString s) { return s.replace(',', '.').toDouble(); }

}  // namespace

ocpnios_PositionBlock::ocpnios_PositionBlock(QWidget* parent) : QWidget(parent) {
  setObjectName("ocpnios_position");
  setAttribute(Qt::WA_TranslucentBackground);
  m_a[0].label = m_a[1].label = QRect();
  Build();
}

// The boxes of the format that is set now.
void ocpnios_PositionBlock::Build() {
  m_format = std::clamp(g_iSDMMFormat, 0, 2);
  for (int a = 0; a < 2; a++) {
    for (QLineEdit* le : m_a[a].box) le->deleteLater();
    m_a[a].box.clear();
    m_a[a].sign.clear();
    const int deg = a ? 3 : 2;
    QVector<QPair<int, int>> parts;  // digits, decimals
    if (m_format == 1) {
      parts = {{deg, 8}};
      m_a[a].sign = {QString::fromUtf8("°")};
    } else if (m_format == 2) {
      parts = {{deg, 0}, {2, 0}, {2, 3}};
      m_a[a].sign = {QString::fromUtf8("°"), "'", "\""};
    } else {
      parts = {{deg, 0}, {2, 4}};
      m_a[a].sign = {QString::fromUtf8("°"), "'"};
    }
    for (int i = 0; i < parts.size(); i++) {
      auto* le = new QLineEdit(this);
      le->setObjectName(QString("ocpnios_pos%1%2").arg(a).arg(i));
      le->setValidator(new QRegularExpressionValidator(Number(parts[i].first, parts[i].second), le));
      le->setInputMethodHints((parts[i].second ? Qt::ImhFormattedNumbersOnly : Qt::ImhDigitsOnly) |
                              Qt::ImhNoPredictiveText);
      le->setAlignment(Qt::AlignCenter);
      le->setFrame(false);
      le->setContextMenuPolicy(Qt::NoContextMenu);
      // The bar above the pad (number_pad.mm), and the keyboard also without a tap, when
      // the box before it is full (window_fit.cpp).
      le->setProperty("ocpnios_position_box", true);
      le->setProperty("ocpnios_keyboard_now", true);
      le->installEventFilter(this);
      connect(le, &QLineEdit::textEdited, this, [this, a, i] { Typed(a, i); });
      le->show();
      m_a[a].box.push_back(le);
    }
  }
  m_look = -1;
}

void ocpnios_PositionBlock::Set(double lat, double lon) {
  SetAxis(0, lat);
  SetAxis(1, lon);
}

void ocpnios_PositionBlock::SetAxis(int axis, double v) {
  Axis& a = m_a[axis];
  if (!std::isfinite(v)) v = 0;
  if (axis == 1) v = std::remainder(v, 360.);
  a.set = v;
  a.neg = v < 0;
  a.edited = a.boxes = false;
  a.reason.clear();
  if (m_format != std::clamp(g_iSDMMFormat, 0, 2)) {
    Build();
    Fill(1 - axis);
  }
  Fill(axis);
  Height();
  update();
}

// The boxes from the value: rounded first, so never 60 minutes.
void ocpnios_PositionBlock::Fill(int axis) {
  Axis& a = m_a[axis];
  const double v = std::fabs(a.set);
  QStringList t;
  const QChar z('0');
  if (m_format == 1) {
    t << QString::number(v, 'f', 5);
  } else if (m_format == 2) {
    const qint64 n = std::llround(v * 3600. * 100.);  // hundredths of a second
    t << QString("%1").arg(n / 360000, axis ? 3 : 2, 10, z) << QString("%1").arg(n / 6000 % 60, 2, 10, z)
      << QString("%1.%2").arg(n / 100 % 60, 2, 10, z).arg(n % 100, 2, 10, z);
  } else {
    const qint64 n = std::llround(v * 60. * 1000.);  // thousandths of a minute
    t << QString("%1").arg(n / 60000, axis ? 3 : 2, 10, z)
      << QString("%1.%2").arg(n / 1000 % 60, 2, 10, z).arg(n % 1000, 3, 10, z);
  }
  for (int i = 0; i < a.box.size() && i < t.size(); i++)
    if (a.box[i]->text() != t[i]) a.box[i]->setText(t[i]);
}

double ocpnios_PositionBlock::FromBoxes(int axis) const {
  double v = 0, unit = 1;
  for (QLineEdit* le : m_a[axis].box) {
    v += Num(le->text()) / unit;
    unit *= 60;
  }
  return v;
}

double ocpnios_PositionBlock::Value(int axis) const {
  const Axis& a = m_a[axis];
  if (!a.edited) return a.set;
  const double v = a.boxes ? FromBoxes(axis) : std::fabs(a.set);
  return a.neg ? -v : v;
}

bool ocpnios_PositionBlock::Valid() const {
  for (int x = 0; x < 2; x++) {
    const Axis& a = m_a[x];
    if (!a.boxes) {
      if (std::fabs(a.set) > (x ? 180 : m_maxLat)) return false;
      continue;
    }
    for (int i = 1; i < a.box.size(); i++)
      if (Num(a.box[i]->text()) >= 60) return false;
    if (FromBoxes(x) > (x ? 180 : m_maxLat)) return false;
  }
  return true;
}

// The reason under the boxes of this axis.
void ocpnios_PositionBlock::Check(int axis) {
  Axis& a = m_a[axis];
  QString r;
  for (int i = 1; i < a.box.size() && r.isEmpty(); i++)
    if (Num(a.box[i]->text()) >= 60)
      r = i == 1 ? Q(ocpnios_TrC("position", "Minutes below 60", "Minuten onder 60"))
                 : Q(ocpnios_TrC("position", "Seconds below 60", "Seconden onder 60"));
  const int top = axis ? 180 : m_maxLat;
  if (r.isEmpty() && (a.boxes ? FromBoxes(axis) : std::fabs(a.set)) > top)
    r = Q(axis ? ocpnios_TrC("position", "Longitude up to %d°", "Lengte tot en met %d°")
               : ocpnios_TrC("position", "Latitude up to %d°", "Breedte tot en met %d°"))
            .replace("%d", QString::number(top));
  if (r == a.reason) return;
  a.reason = r;
  Height();
  update();
}

bool ocpnios_PositionBlock::Find(QObject* o, int* axis, int* i) const {
  for (int a = 0; a < 2; a++)
    for (int k = 0; k < m_a[a].box.size(); k++)
      if (m_a[a].box[k] == o) {
        *axis = a;
        *i = k;
        return true;
      }
  return false;
}

void ocpnios_PositionBlock::Focus(QLineEdit* le) {
  if (!le || m_readOnly) return;
  le->setFocus(Qt::OtherFocusReason);  // not Tab: that selects, with handles
  m_fresh = true;
  update();
  if (QInputMethod* im = QGuiApplication::inputMethod()) im->show();
}

void ocpnios_PositionBlock::FocusFirst() { Focus(m_a[0].box.value(0)); }

// Not on an iPad: there the keyboard covers half the chart, and a sheet opens without it.
void ocpnios_PositionBlock::StartTyping() {
  const QSize s = QGuiApplication::primaryScreen()->size();
  if (std::min(s.width(), s.height()) >= 700) return;
  QTimer::singleShot(400, this, [this] {
    if (isVisible() && !m_readOnly) FocusFirst();
  });
}

void ocpnios_PositionBlock::FocusFault() {
  for (int a = 0; a < 2; a++) {
    Check(a);
    if (m_a[a].reason.isEmpty()) continue;
    int i = 0;
    for (int k = 1; k < m_a[a].box.size(); k++)
      if (Num(m_a[a].box[k]->text()) >= 60) i = k;
    return Focus(m_a[a].box.value(i));
  }
}

bool ocpnios_PositionBlock::CanStep(int by) const {
  int a = 0, i = 0;
  if (!Find(QApplication::focusWidget(), &a, &i)) return false;
  return by < 0 ? a > 0 || i > 0 : a == 0 || i + 1 < m_a[a].box.size();
}

void ocpnios_PositionBlock::Step(int by) {
  int a = 0, i = 0;
  if (!CanStep(by) || !Find(QApplication::focusWidget(), &a, &i)) return;
  i += by;
  if (i < 0) i = m_a[--a].box.size() - 1;
  else if (i >= m_a[a].box.size()) a++, i = 0;
  Focus(m_a[a].box[i]);
}

void ocpnios_PositionBlock::Typed(int axis, int i) {
  Axis& a = m_a[axis];
  QLineEdit* le = a.box[i];
  // A point, as in every position in the app; the pad has the region's separator.
  if (le->text().contains(',')) {
    const int at = le->cursorPosition();
    le->setText(QString(le->text()).replace(',', '.'));
    le->setCursorPosition(at);
  }
  if (!a.boxes) {
    a.boxes = a.edited = true;
  }
  Check(axis);
  if (changed) changed(axis);
  // Full degrees (or minutes, with seconds after them): no other digit can follow.
  if (i + 1 < a.box.size() && a.reason.isEmpty() && !le->text().contains('.')) {
    const int n = le->text().toInt(), len = le->text().size();
    const bool full = i > 0 || axis == 0 ? len == 2 : len == 3 || (len == 2 && n > 18);
    if (full) QTimer::singleShot(0, a.box[i + 1], [this, b = a.box[i + 1]] { Focus(b); });
  }
}

void ocpnios_PositionBlock::Paste() {
  int axis = 0, i = 0;
  Find(QApplication::focusWidget(), &axis, &i);
  const wxString t = ocpnios_ClipboardText().Trim().Trim(false);
  PositionParser p(t);
  if (!t.empty() && p.IsOk()) {
    const double v[2] = {p.GetLatitude(), p.GetLongitude()};
    for (int x = 0; x < 2; x++) {
      SetAxis(x, v[x]);
      m_a[x].edited = true;
      Check(x);
      if (changed) changed(x);
    }
    m_fresh = true;
    return;
  }
  m_a[axis].reason = Q(ocpnios_TrC("position", "No position on the clipboard", "Geen positie op het klembord"));
  Height();
  update();
}

void ocpnios_PositionBlock::SetReadOnly(bool on) {
  if (on == m_readOnly) return;
  m_readOnly = on;
  for (Axis& a : m_a)
    for (QLineEdit* le : a.box) le->setEnabled(!on);
  m_look = -1;
  update();
}

bool ocpnios_PositionBlock::eventFilter(QObject* o, QEvent* e) {
  auto* le = qobject_cast<QLineEdit*>(o);
  int axis = 0, i = 0;
  if (!le || !Find(o, &axis, &i)) return false;
  switch (e->type()) {
    case QEvent::FocusIn:
      m_fresh = true;
      QTimer::singleShot(0, this, [this] { update(); });
      break;
    case QEvent::FocusOut: {
      m_fresh = false;
      // An empty box is a zero, and shows it.
      Axis& a = m_a[axis];
      if (a.boxes) {
        const bool last = i + 1 == a.box.size();
        QString t = le->text().isEmpty() ? QString("0") : le->text();
        const int digits = i ? 2 : axis ? 3 : 2, want = !last ? 0 : m_format == 2 ? 2 : m_format == 1 ? 5 : 3;
        QString whole = t.section('.', 0, 0), part = t.section('.', 1);
        if (m_format != 1) whole = whole.rightJustified(digits, '0');
        else if (whole.isEmpty()) whole = "0";
        t = want ? whole + "." + part.leftJustified(std::max(want, int(part.size())), '0') : whole;
        if (t != le->text()) le->setText(t);
      }
      update();
      break;
    }
    // The first digit after a tap replaces what the box has, the delete key empties it.
    case QEvent::InputMethod:
      if (m_fresh && !static_cast<QInputMethodEvent*>(e)->commitString().isEmpty()) {
        m_fresh = false;
        QSignalBlocker b(le);
        le->clear();
        update();
      }
      break;
    case QEvent::KeyPress: {
      auto* k = static_cast<QKeyEvent*>(e);
      // Done and the return key: the pad goes away, the sheet stays.
      if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
        le->clearFocus();
        return true;
      }
      if (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) {
        Step(k->key() == Qt::Key_Tab ? 1 : -1);
        return true;
      }
      if (m_fresh && (k->key() == Qt::Key_Backspace || (!k->text().isEmpty() && k->text()[0].isPrint()))) {
        m_fresh = false;
        if (k->key() != Qt::Key_Backspace) {
          QSignalBlocker b(le);
          le->clear();
        } else {
          le->selectAll();
        }
        update();
      }
      break;
    }
    case QEvent::MouseButtonRelease:
      m_fresh = true;
      QTimer::singleShot(0, this, [this] { update(); });
      break;
    case QEvent::MouseButtonDblClick: return true;  // no selection with handles
    default: break;
  }
  return false;
}

void ocpnios_PositionBlock::Restyle() {
  const int look = ocpnios_UiLook(), px = ocpnios_TextPx(17);
  if (look == m_look && px == m_text) return;
  m_look = look;
  m_text = px;
  const wrform::Look k;
  for (Axis& a : m_a)
    for (QLineEdit* le : a.box)
      // Painted by paintEvent (the box, and its edge while it has the keyboard).
      le->setStyleSheet(QString("QLineEdit { background: transparent; border: none; padding: 0px; margin: 0px;"
                                " color: %1; font-size: %2px; selection-background-color: transparent;"
                                " selection-color: %1; }")
                            .arg((m_readOnly ? k.grey : k.fg).name()).arg(px));
}

// The rows for a width; the height they need. The label goes above its boxes when both do
// not fit beside each other (large text).
int ocpnios_PositionBlock::Arrange(int w, bool place) {
  const QFontMetrics fm(Px(this, 17)), small(Px(this, 13));
  const int boxH = std::max(36, fm.height() + 14), rowH = boxH + 16, gap = 2;
  const QString names[2] = {Q(wxGetTranslation("Latitude", "opencpn")), Q(wxGetTranslation("Longitude", "opencpn"))};
  const QString widest[3][3] = {{"000", "00.0000", ""}, {"000.00000", "", ""}, {"000", "00", "00.000"}};
  int need = kSideW + 10, label = 0;
  QVector<int> bw;
  for (int i = 0; i < m_a[1].box.size(); i++) {
    bw.push_back(fm.horizontalAdvance(widest[m_format][i]) + 14);
    need += bw[i] + fm.horizontalAdvance(m_a[1].sign[i]) + 2 * gap;
  }
  for (const QString& n : names) label = std::max(label, fm.horizontalAdvance(n));
  const bool below = m_pad * 2 + label + 12 + need > w;
  int y = 0;
  for (int x = 0; x < 2; x++) {
    Axis& a = m_a[x];
    const int lh = below ? fm.height() + 8 : 0;
    if (place) a.label = below ? QRect(m_pad, y + 8, w - 2 * m_pad, fm.height()) : QRect(m_pad, y, label + 4, rowH);
    y += lh;
    if (place) {
      int at = w - m_pad - kSideW;
      a.side = QRect(at, y + 8, kSideW, boxH);
      at -= 10;
      a.signAt.resize(a.box.size());
      for (int i = int(a.box.size()) - 1; i >= 0; i--) {
        const int sw = fm.horizontalAdvance(a.sign[i]);
        a.signAt[i] = QRect(at - sw - gap, y + 8, sw + gap, boxH);
        at -= sw + 2 * gap;
        a.box[i]->setGeometry(at - bw[i], y + 8, bw[i], boxH);
        at -= bw[i];
      }
    }
    y += rowH;
    if (!a.reason.isEmpty()) {
      const int h = small.boundingRect(QRect(0, 0, w - 2 * m_pad, 1000), Qt::TextWordWrap, a.reason).height();
      if (place) a.fault = QRect(m_pad, y - 4, w - 2 * m_pad, h + 2);
      y += h + 6;
    }
  }
  return y;
}

int ocpnios_PositionBlock::HeightFor(int w) const { return const_cast<ocpnios_PositionBlock*>(this)->Arrange(w, false); }

void ocpnios_PositionBlock::Height() {
  const int h = Arrange(std::max(width(), 200), true);
  if (h == m_h) return;
  m_h = h;
  if (resized) resized(h);
}

void ocpnios_PositionBlock::resizeEvent(QResizeEvent*) { Height(); Arrange(std::max(width(), 200), true); }

void ocpnios_PositionBlock::showEvent(QShowEvent*) {
  Restyle();
  Height();
}

void ocpnios_PositionBlock::paintEvent(QPaintEvent*) {
  if (ocpnios_UiLook() != m_look || ocpnios_TextPx(17) != m_text)
    QTimer::singleShot(0, this, [this] { Restyle(); Height(); update(); });
  const wrform::Look k;
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QWidget* focus = QApplication::focusWidget();
  for (int x = 0; x < 2; x++) {
    const Axis& a = m_a[x];
    p.setFont(Px(this, 17));
    p.setPen(k.fg);
    p.drawText(a.label, Qt::AlignLeft | Qt::AlignVCenter,
               Q(x ? wxGetTranslation("Longitude", "opencpn") : wxGetTranslation("Latitude", "opencpn")));
    for (int i = 0; i < a.box.size(); i++) {
      const QRectF r = a.box[i]->geometry();
      const bool on = a.box[i] == focus, bad = !a.reason.isEmpty() && i > 0 && Num(a.box[i]->text()) >= 60;
      p.setPen(Qt::NoPen);
      p.setBrush(k.fill);
      p.drawRoundedRect(r, 8, 8);
      if (on && m_fresh) {  // the next digit replaces it
        QColor c = k.accent;
        c.setAlpha(50);
        p.setBrush(c);
        p.drawRoundedRect(r, 8, 8);
      }
      if (on || bad) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(bad ? k.red : k.accent, 1.5));
        p.drawRoundedRect(r.adjusted(0.75, 0.75, -0.75, -0.75), 8, 8);
      }
      p.setFont(Px(this, 17));
      p.setPen(m_readOnly ? k.grey : k.fg);
      p.drawText(a.signAt[i], Qt::AlignLeft | Qt::AlignVCenter, a.sign[i]);
    }
    const QStringList sides = x ? QStringList{Q(ocpnios_TrC("position", "E", "O")), Q(ocpnios_TrC("position", "W", "W"))}
                                : QStringList{Q(ocpnios_TrC("position", "N", "N")), Q(ocpnios_TrC("position", "S", "Z"))};
    p.save();
    if (m_readOnly) p.setOpacity(0.5);
    wrform::PaintSegments(p, a.side, sides, a.neg ? 1 : 0, font());
    p.restore();
    if (!a.reason.isEmpty()) {
      p.setFont(Px(this, 13));
      p.setPen(k.night ? k.fg : k.red);  // the night filter makes red too dim to read
      p.drawText(a.fault, Qt::AlignRight | Qt::AlignTop | Qt::TextWordWrap, a.reason);
    }
  }
}

void ocpnios_PositionBlock::mousePressEvent(QMouseEvent* e) {
  m_press = e->position().toPoint();
  e->accept();
}

void ocpnios_PositionBlock::mouseReleaseEvent(QMouseEvent* e) {
  const QPoint at = e->position().toPoint();
  if (m_readOnly || (at - m_press).manhattanLength() > 12) return;
  for (int x = 0; x < 2; x++) {
    Axis& a = m_a[x];
    if (!a.side.adjusted(-4, -8, 8, 8).contains(at)) continue;
    const bool neg = at.x() > a.side.center().x();
    if (neg == a.neg) return;
    a.neg = neg;
    a.edited = true;
    update();
    if (changed) changed(x);
    return;
  }
}

bool ocpnios_ChartMiddle(double* lat, double* lon) {
  ChartCanvas* cc = gFrame ? gFrame->GetFocusCanvas() : nullptr;
  if (!cc) return false;
  *lat = cc->GetVP().clat;
  *lon = cc->GetVP().clon;
  return true;
}

// ---- the bar above the pad: the block of the box with the keyboard.

static ocpnios_PositionBlock* BlockOf(QWidget* w) {
  return w && w->property("ocpnios_position_box").toBool() ? static_cast<ocpnios_PositionBlock*>(w->parentWidget())
                                                           : nullptr;
}
bool ocpnios_PositionCanStep(int by) {
  auto* b = BlockOf(QApplication::focusWidget());
  return b && b->CanStep(by);
}
void ocpnios_PositionStep(int by) {
  if (auto* b = BlockOf(QApplication::focusWidget())) b->Step(by);
}
void ocpnios_PositionPaste() {
  if (auto* b = BlockOf(QApplication::focusWidget())) b->Paste();
}

// ---- in OpenCPN's own dialogs: a panel with the block in place of the two text fields.

namespace {

class BlockPanel : public wxPanel {
 public:
  BlockPanel(wxWindow* parent, wxTextCtrl* lat, wxTextCtrl* lon) : m_tc{lat, lon} {
    // On a card or on the page: the panel itself shows neither.
    SetBackgroundStyle(wxBG_STYLE_TRANSPARENT);
    Create(parent, wxID_ANY);
    SetName("ocpnios_position");
    QWidget* host = GetHandle();
    host->setObjectName("ocpnios_position_panel");
    host->setStyleSheet("QWidget#ocpnios_position_panel { background: transparent; }");
    block = new ocpnios_PositionBlock(host);
    block->changed = [this](int axis) { Write(axis); };
    block->resized = [this](int h) { Height(h); };
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
      e.Skip();
      if (block && GetHandle()) block->setGeometry(0, 0, GetHandle()->width(), std::max(GetHandle()->height(), 1));
    });
    for (int a = 0; a < 2; a++) m_tc[a]->Bind(wxEVT_TEXT, [this, a](wxCommandEvent& e) {
      e.Skip();
      Read(a);
    });
    Read(0);
    Read(1);
    SetMinSize(wxSize(200, block->HeightFor(340)));
    block->show();
  }
  // The text field got another value from its dialog.
  void Read(int a) {
    if (m_writing || !m_tc[a] || !block) return;
    const wxString t = m_tc[a]->GetValue();
    if (!t.empty()) block->SetAxis(a, fromDMM(t));
    // The dialog sets a waypoint of a layer to read-only after its values.
    wxWeakRef<BlockPanel> me(this);
    CallAfter([me] {
      if (me && me->m_tc[0] && me->block) {
        auto* le = qobject_cast<QLineEdit*>(me->m_tc[0]->GetHandle());
        me->block->SetReadOnly(le && le->isReadOnly());
      }
    });
  }
  void Write(int a) {
    if (!m_tc[a]) return;
    m_writing = true;
    // Not while it is no position: OK then keeps the sheet open (Guard).
    if (block->Valid())
      for (int x = 0; x < 2; x++)
        if (block->Edited(x)) m_tc[x]->SetValue(wxString::FromCDouble(block->Value(x), 8));
    m_writing = false;
  }
  void Height(int h) {
    if (GetMinSize().y == h) return;
    SetMinSize(wxSize(200, h));
    wxWeakRef<BlockPanel> me(this);
    CallAfter([me] {
      for (wxWindow* p = me ? me->GetParent() : nullptr; p; p = p->GetParent()) {
        p->InvalidateBestSize();
        p->Layout();
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(p)) {
          sw->FitInside();
          break;
        }
        if (p->IsTopLevel()) {
          // A sheet as high as its content: the reason needs a line more.
          if (p->GetSizer() && p->GetSize().y < p->GetSizer()->GetMinSize().y) p->Fit();
          if (p->GetHandle()) ocpnios_RefitSheet(p->GetHandle()->window());
          break;
        }
      }
    });
  }
  // This button closes the sheet only with a position.
  void Guard(wxWindow* button) {
    if (!button) return;
    button->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) {
      if (block && !block->Valid()) {
        // The page with the boxes, when another one is shown.
        for (wxWindow *w = this, *p = GetParent(); p; w = p, p = p->GetParent())
          if (auto* nb = dynamic_cast<wxBookCtrlBase*>(p))
            for (size_t i = 0; i < nb->GetPageCount(); i++)
              if (nb->GetPage(i) == w) nb->SetSelection(i);
        block->FocusFault();
        return;
      }
      e.Skip();
    });
  }
  QPointer<ocpnios_PositionBlock> block;

 private:
  wxWeakRef<wxTextCtrl> m_tc[2];
  bool m_writing = false;
};

// The item of a window in a sizer, or of the panel that holds only that window (TextField).
bool TakeOut(wxSizer* s, wxWindow* w) {
  if (!s || !w) return false;
  wxWindow* before = nullptr;
  for (wxSizerItem* it : s->GetChildren()) {
    wxWindow* x = it->GetWindow();
    if (x && (x == w || x == w->GetParent())) {
      if (auto* label = dynamic_cast<wxStaticText*>(before)) {
        s->Detach(label);
        label->Hide();
      }
      s->Detach(x);
      x->Hide();
      return true;
    }
    if (x) before = x;
  }
  return false;
}

bool Done(wxWindow* w) {
  if (!w || !w->GetHandle() || w->GetHandle()->property("ocpnios_position_done").toBool()) return true;
  w->GetHandle()->setProperty("ocpnios_position_done", true);
  return false;
}

// The text field behind this label in the same row. By the sizers: TextField makes its
// panel before the label, so the order of the windows says nothing.
wxTextCtrl* After(wxWindow* root, const wxString& label) {
  wxTextCtrl* found = nullptr;
  std::function<void(wxSizer*)> row = [&](wxSizer* s) {
    bool here = false;
    for (wxSizerItem* it : s->GetChildren()) {
      if (found) return;
      if (it->IsSizer()) {
        row(it->GetSizer());
        continue;
      }
      wxWindow* w = it->GetWindow();
      if (!w) continue;
      if (auto* st = dynamic_cast<wxStaticText*>(w)) {
        here = st->GetLabel() == label;
        continue;
      }
      if (!here) continue;
      here = false;
      found = dynamic_cast<wxTextCtrl*>(w);
      for (wxWindow* k : w->GetChildren())
        if (!found) found = dynamic_cast<wxTextCtrl*>(k);
    }
  };
  std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
    if (w->GetSizer()) row(w->GetSizer());
    for (wxWindow* c : w->GetChildren())
      if (!found && !c->IsTopLevel()) walk(c);
  };
  walk(root);
  return found;
}

// Center view: opens with the middle of the chart, on an iPhone with the pad.
void CenterView(GoToPositionDialog* d) {
  if (Done(d)) return;
  auto* card = new wxStaticBoxSizer(wxVERTICAL, d, wxString());
  wxSizer* top = d->GetSizer();
  wxSizer* old = d->m_MarkLatCtl->GetContainingSizer();
  // The group box "Position" of the two fields goes: the title and the labels say it. Not
  // at the first place: the room under the sheet's header may stand there already.
  size_t at = 0;
  for (size_t i = 0; i < top->GetItemCount(); i++)
    if (top->GetItem(i)->GetSizer() == old) at = i;
  for (wxTextCtrl* t : {d->m_MarkLatCtl, d->m_MarkLonCtl}) TakeOut(old, t);
  top->Show(old, false);
  auto* panel = new BlockPanel(card->GetStaticBox(), d->m_MarkLatCtl, d->m_MarkLonCtl);
  panel->block->SetMaxLat(80);  // as GoToPositionDialog takes
  panel->block->SetPad(8);
  // Clear of the card's round corners: the panel paints its own background.
  card->Add(panel, 0, wxEXPAND | wxALL, 8);
  // No heading: wxQt keeps a line free for it (as FormPanel in watchdog_ios.cpp).
  wxFont tiny = card->GetStaticBox()->GetFont();
  tiny.SetPointSize(1);
  card->GetStaticBox()->SetFont(tiny);
  if (QWidget* bq = card->GetStaticBox()->GetHandle())
    bq->setStyleSheet(bq->styleSheet() + "QGroupBox { margin-top: 0px; padding-top: 0px; }");
  top->Insert(at, card, 0, wxEXPAND | wxALL, 8);
  panel->Guard(d->m_OKButton);
  wxWeakRef<BlockPanel> wp(panel);
  auto fill = [d, wp] {
    if (!wp || !wp->block) return;
    if (auto* cc = dynamic_cast<ChartCanvas*>(d->GetCanvas())) wp->block->Set(cc->GetVP().clat, cc->GetVP().clon);
    if (auto* dw = d->GetHandle() ? d->GetHandle()->window() : nullptr) dw->setProperty("ocpnios_above_keyboard", true);
    wp->block->StartTyping();
  };
  // Its own answer: OpenCPN's takes 0°, 0° for no position at all.
  d->m_OKButton->Bind(wxEVT_BUTTON, [d, wp](wxCommandEvent& e) {
    if (!wp || !wp->block || !wp->block->Valid()) return e.Skip();
    if (auto* cc = dynamic_cast<ChartCanvas*>(d->GetCanvas()))
      top_frame::Get()->JumpToPosition(cc, wp->block->Value(0), wp->block->Value(1), cc->GetVPScale());
    d->Hide();
  });
  QWidget* w = d->GetHandle();
  QPointer<QWidget> qw(w ? w->window() : nullptr);
  if (qw) {
    QObject::connect(QGuiApplication::inputMethod(), &QInputMethod::keyboardRectangleChanged, qw, [qw] { if (qw->isVisible()) ocpnios_RefitSheet(qw); });
    QObject::connect(QGuiApplication::inputMethod(), &QInputMethod::visibleChanged, qw, [qw] { if (qw->isVisible()) ocpnios_RefitSheet(qw); });
  }
  d->Bind(wxEVT_SHOW, [fill](wxShowEvent& e) {
    e.Skip();
    if (e.IsShown()) fill();
  });
  fill();
}

// Below the rows of the form, where the two fields were.
void Properties(MarkInfoDlg* d) {
  if (Done(d)) return;
  wxTextCtrl *lat = After(d, _("Latitude")), *lon = After(d, _("Longitude"));
  if (!lat || !lon) return;
  wxWindow* rows = lat->GetParent()->GetParent();
  wxSizer* in = rows->GetContainingSizer();
  if (!in) return;
  TakeOut(rows->GetSizer(), lat);
  TakeOut(rows->GetSizer(), lon);
  auto* panel = new BlockPanel(rows->GetParent(), lat, lon);
  size_t at = 0;
  for (wxSizerItem* it : in->GetChildren()) {
    at++;
    if (it->GetWindow() == rows) {
      it->SetFlag((it->GetFlag() & ~wxBOTTOM));
      break;
    }
  }
  in->Insert(at, panel, 0, wxEXPAND | wxRIGHT | wxBOTTOM, 10);
  panel->Guard(d->FindWindow(wxID_OK));
}

// The anchor alarm of Watchdog, after its form (watchdog_ios.cpp).
void AnchorAlarm(wxWindow* root) {
  const wxString names[2] = {wxGetTranslation("Latitude", "opencpn-watchdog_pi"), wxGetTranslation("Longitude", "opencpn-watchdog_pi")};
  wxTextCtrl *lat = After(root, names[0]), *lon = After(root, names[1]);
  if (!lat || !lon || lat->GetHandle()->property("ocpnios_position_done").toBool()) return;
  wxSizer *a = lat->GetContainingSizer(), *b = lon->GetContainingSizer();
  auto* card = dynamic_cast<wxStaticBox*>(lat->GetParent());
  wxSizer* in = nullptr;
  for (wxWindow* c : lat->GetParent()->GetChildren())
    if (auto* sb = dynamic_cast<wxStaticBox*>(c); sb && sb->GetContainingSizer() && sb->GetContainingSizer()->GetItem(a, true))
      in = sb->GetContainingSizer();
  (void)card;
  if (!in && lat->GetParent()->GetSizer())
    for (wxSizerItem* it : lat->GetParent()->GetSizer()->GetChildren())
      if (it->IsSizer() && it->GetSizer()->GetItem(a)) in = it->GetSizer();
  if (!in || a == b) return;
  Done(lat);
  size_t at = 0;
  for (wxSizerItem* it : in->GetChildren()) {
    if (it->GetSizer() == a) break;
    at++;
  }
  TakeOut(a, lat);
  TakeOut(b, lon);
  in->Show(a, false);
  in->Show(b, false);
  auto* panel = new BlockPanel(lat->GetParent(), lat, lon);
  panel->block->SetPad(8);
  in->Insert(at, panel, 0, wxEXPAND);
  if (wxWindow* top = wxGetTopLevelParent(root)) panel->Guard(top->FindWindow(wxID_OK));
  lat->GetParent()->Layout();
}

}  // namespace

void ocpnios_PositionFields(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (auto* g = dynamic_cast<GoToPositionDialog*>(top)) return CenterView(g);
  if (auto* m = dynamic_cast<MarkInfoDlg*>(top)) return Properties(m);
}
void ocpnios_PositionAnchorAlarm(wxWindow* root) { AnchorAlarm(root); }
