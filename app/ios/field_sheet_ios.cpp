// A sheet that sets which fields a box shows and in what order (B-19, Xander 8 Dec 2026):
// the status box ("Status Box": its style and fields) and the route box ("Route Box":
// XTE, BRG, VMG, RNG, TTG) each open one with a long press. The sheet has, top to bottom:
// - optionally a segmented control (the status box's Floating Box | Bar at Bottom);
// - optionally a card of switches (Tactics: what it draws on the chart, OCI-80);
// - "Shown": the fields in their order, a red minus on the left takes one away at once,
//   the grip on the right drags it to another place;
// - "Not Shown": the other fields, a green plus on the left adds one at the end.
// The last shown field has no minus: with no fields the box is gone and there is nothing
// left to press on.
//
// One painted Qt view in a scrolled wx panel, as the Toolbar page (toolbar_edit_ios.cpp):
// a grip moves a row (touch_ui.cpp leaves a press on the right edge to it,
// "ocpnios_grip_right"); the sheet scrolls elsewhere. Every change is applied at once
// through the caller's callback (iOS style, no Save button).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

#include <wx/wx.h>
#include <wx/scrolwin.h>

#include <QCoreApplication>
#include <QFontMetrics>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QStringList>
#include <QPainterPath>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "ocpn_frame.h"
#include "ocpn_platform.h"
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_UiNight, ocpnios_Destructive

#ifdef __OCPN__IOS__

#include "field_sheet_ios.h"

wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp
int ocpnios_TextPx(int px);                           // ios_look.mm

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }
// Texts with a context of their own (ocpnios_TrC "fieldsheet"): OpenCPN's catalogue has
// "Style" for something else ("Stijl").

bool Dark() { return QCoreApplication::instance()->property("ocpnios_dark").toBool(); }

class FieldView : public QWidget {
 public:
  FieldView(QWidget* parent, const ocpnios_FieldSheet& spec)
      : QWidget(parent), m_spec(spec), m_shown(spec.shown), m_style(spec.style) {
    setAttribute(Qt::WA_TranslucentBackground);
    setProperty("ocpnios_grip_right", kGrip);
    m_notes.resize(m_spec.switches.size());
    if (std::any_of(m_spec.switches.begin(), m_spec.switches.end(), [](const ocpnios_FieldSwitch& s) { return bool(s.note); })) {
      ReadNotes();
      auto* t = new QTimer(this);
      QObject::connect(t, &QTimer::timeout, this, [this] { Notes(); });
      t->start(1000);
    }
  }

  int ContentHeight() const {
    return ActionTop((int)m_spec.actions.size()) - 24 + 8;
  }

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  // The page around the sheet (a wx scroll area) scrolls on Qt's pan gesture of
  // the touch; a drag on a grip moved the page with the finger, not the row. While a
  // row is dragged, that gesture goes nowhere.
  // Narrower or wider: the rows may need another height, the panel follows.
  void resizeEvent(QResizeEvent*) override {
    const int h = ContentHeight();
    if (h == m_lastH) return;
    m_lastH = h;
    setMinimumHeight(h);
    if (height() != h) resize(width(), h);
    if (m_spec.resized) m_spec.resized(h);
  }
  void showEvent(QShowEvent*) override {
    for (QWidget* w = parentWidget(); w; w = w->parentWidget())
      if (!m_watched.contains(w)) {
        w->installEventFilter(this);
        m_watched.push_back(w);
      }
  }
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() != QEvent::Gesture || m_drag < 0) return false;
    e->accept();
    return true;
  }

 private:
  enum Card { kShown, kHidden };
  // The grey lines under the switches. True: another one.
  std::vector<QString> m_notes;
  bool ReadNotes() {
    bool other = false;
    for (size_t i = 0; i < m_notes.size(); i++) {
      const ocpnios_FieldSwitch& s = m_spec.switches[i];
      const QString n = s.note ? Q(s.note()) : QString();
      other = other || n != m_notes[i];
      m_notes[i] = n;
    }
    return other;
  }
  void Notes() {
    if (!isVisible() || !ReadNotes()) return;
    const int h = ContentHeight();
    if (h != m_lastH) {
      m_lastH = h;
      setMinimumHeight(h);
      resize(width(), h);
      if (m_spec.resized) m_spec.resized(h);
    }
    update();
  }
  QFont NoteFont() const {
    QFont f = font();
    f.setPixelSize(ocpnios_TextPx(13));
    return f;
  }
  int SwitchRoom() const { return std::max(40, width() - 2 * kMargin - 16 - 16 - 51 - 12); }
  int SwitchH(int i) const {
    if (m_notes[i].isEmpty()) return RowH();
    const QFontMetrics fm(NoteFont());
    return RowH() + int(TextLines(m_notes[i], fm, SwitchRoom()).size()) * fm.lineSpacing();
  }
  int SwitchesH(int n) const {
    int h = 0;
    for (int i = 0; i < n; i++) h += SwitchH(i);
    return h;
  }
  // The actions: each in a card of its own, 24 pt apart, below the fields.
  int ActionTop(int i) const {
    const int n = (int)Hidden().size();
    const int fieldsEnd = n ? Top(kHidden, n) : CardTop(kHidden) - HeadH() - 12;
    return fieldsEnd + 24 + i * (RowH() + 24);
  }
  static constexpr int kGrip = 56;
  static constexpr int kMargin = 16;  // card to the page edge
  static constexpr int kRadius = 24;  // as the cards (QGroupBox) of the settings pages

  // The height of a row without a name of two lines.
  int RowH() const { return std::max(44, ocpnios_TextPx(17) + 27); }
  // A row is a line higher when its name needs two lines (very large text on a small
  // iPhone: "Apparent Wind Angle & Speed"). Measured with the room of a shown row, so
  // a field keeps its height when it moves between the cards.
  int RowHOf(int id) const {
    const int base = RowH();
    if (m_rowW != width() || m_rowBase != base) {
      m_rowW = width();
      m_rowBase = base;
      m_rowHs.clear();
    }
    auto it = m_rowHs.find(id);
    if (it != m_rowHs.end()) return it->second;
    QFont f = font();
    f.setPixelSize(ocpnios_TextPx(17));
    const QFontMetrics fm(f);
    const int h = TextLines(Label(id), fm, TextRoom()).size() > 1 ? base + fm.lineSpacing() : base;
    m_rowHs[id] = h;
    return h;
  }
  std::vector<int> Ids(int card) const { return card == kShown ? m_shown : Hidden(); }
  int CardH(int card) const {
    int h = 0;
    for (int id : Ids(card)) h += RowHOf(id);
    return h;
  }
  // The row of a card at height y, or -1.
  int RowAt(int card, int y) const {
    int top = CardTop(card);
    const std::vector<int> ids = Ids(card);
    for (int k = 0; k < (int)ids.size(); k++) {
      const int h = RowHOf(ids[k]);
      if (y >= top && y < top + h) return k;
      top += h;
    }
    return -1;
  }
  // The text of a shown row: from after the circle to before the grip.
  int TextRoom() const {
    return std::max(10, width() - 2 * kMargin - 14 - 24 - 14 - IconRoom() - 16 - 20 - 12);
  }
  // Room for the pictures, when any field has one: all names then start at one place.
  int IconRoom() const {
    for (const auto& f : m_spec.all)
      if (f.icon.IsOk() && f.icon.GetHandle()) return kIcon + 12;
    return 0;
  }
  static constexpr int kIcon = 28;
  const wxBitmap* IconOf(int id) const {
    for (const auto& f : m_spec.all)
      if (f.id == id) return f.icon.IsOk() && f.icon.GetHandle() ? &f.icon : nullptr;
    return nullptr;
  }
  // Two lines, broken at a space; what does not fit on the second ends in "...".
  static QStringList TextLines(const QString& text, const QFontMetrics& fm, int room) {
    if (fm.horizontalAdvance(text) <= room) return {text};
    int cut = -1;
    for (int k = text.size(); k > 0; k--) {
      if (text[k - 1] != ' ' && k < text.size() && text[k] != ' ') continue;
      if (fm.horizontalAdvance(text.left(k).trimmed()) <= room) {
        cut = k;
        break;
      }
    }
    if (cut <= 0) return {fm.elidedText(text, Qt::ElideRight, room)};
    return {text.left(cut).trimmed(), fm.elidedText(text.mid(cut).trimmed(), Qt::ElideRight, room)};
  }
  mutable int m_rowW = -1, m_rowBase = 0;
  mutable std::map<int, int> m_rowHs;
  int m_lastH = -1;
  int HeadH() const { return ocpnios_TextPx(15) + 22; }
  bool HasStyle() const { return m_spec.styles.size() == 2; }
  int SegH() const { return std::max(36, ocpnios_TextPx(15) + 18); }
  int StyleCardH() const { return SegH() + 16; }
  int StyleTop() const { return HeadH(); }
  int SwitchTop() const { return (HasStyle() ? StyleTop() + StyleCardH() + 12 : 0) + HeadH(); }
  QRect SwitchRow(int i) const { return CardRect(SwitchTop() + SwitchesH(i), SwitchH(i)); }
  int CardTop(int card) const {
    const int n = (int)m_spec.switches.size();
    const int shownTop = SwitchTop() + (n ? SwitchesH(n) + 12 + HeadH() : 0);
    if (card == kShown) return shownTop;
    return shownTop + std::max(RowH(), CardH(kShown)) + 12 + HeadH();
  }
  int Top(int card, int row) const {
    int top = CardTop(card);
    const std::vector<int> ids = Ids(card);
    for (int k = 0; k < row && k < (int)ids.size(); k++) top += RowHOf(ids[k]);
    return top;
  }
  QRect CardRect(int top, int h) const { return QRect(kMargin, top, width() - 2 * kMargin, h); }
  QRect SegRect(int i) const {
    const QRect c = CardRect(StyleTop(), StyleCardH()).adjusted(8, 8, -8, -8);
    const int w = c.width() / 2;
    return QRect(c.left() + i * w, c.top(), i ? c.width() - w : w, c.height());
  }
  // The circle (− or +) at the left of a row.
  QRect SignRect(int top, int h = 0) const {
    return QRect(kMargin + 14, top + (h ? h : RowH()) / 2 - 12, 24, 24);
  }

  std::vector<int> Hidden() const {
    std::vector<int> h;
    for (const auto& f : m_spec.all)
      if (std::find(m_shown.begin(), m_shown.end(), f.id) == m_shown.end()) h.push_back(f.id);
    return h;
  }
  QString Label(int id) const {
    for (const auto& f : m_spec.all)
      if (f.id == id) return Q(f.label);
    return QString();
  }
  void Changed() {
    // The change may run a nested modal loop (the plus of a dashboard), in which the panel
    // and this view can be destroyed.
    QPointer<FieldView> self(this);
    if (m_spec.changed) m_spec.changed(m_shown, m_style);
    if (!self) return;
    // The cards change height: the panel and the sheet follow.
    setMinimumHeight(ContentHeight());
    resize(width(), ContentHeight());
    if (m_spec.resized) m_spec.resized(ContentHeight());
    update();
  }

  ocpnios_FieldSheet m_spec;
  std::vector<int> m_shown;
  int m_style;
  QList<QPointer<QWidget>> m_watched;
  // The row under a grip at pos, or -1.
  int GripRow(const QPoint& pos) const {
    const QRect sc = CardRect(CardTop(kShown), CardH(kShown));
    if (!sc.contains(pos) || pos.x() < width() - kGrip || m_shown.size() < 2) return -1;
    return RowAt(kShown, pos.y());
  }
  int m_drag = -1;  // index in m_shown of the row being moved
  int m_dragY = 0, m_grab = 0;
  QPoint m_press;
  bool m_pressed = false;
};

void FieldView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);
  const bool night = ocpnios_UiNight();
  const bool dark = Dark() || night;
  const QColor card = dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white);
  // Dusk and night: light grey, which the red filter over every sheet (night_filter.cpp)
  // turns into the night red.
  const QColor fg = night ? QColor(200, 200, 204) : dark ? QColor(Qt::white) : QColor(Qt::black);
  const QColor grey(0x8e, 0x8e, 0x93);
  const QColor line = dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8);
  const QColor grip = dark ? QColor(0x63, 0x63, 0x66) : QColor(0xc7, 0xc7, 0xcc);
  const QColor fill = dark ? QColor(0x2c, 0x2c, 0x2e) : QColor(0xe9, 0xe9, 0xeb);
  const QColor minus(ocpnios_Destructive());
  // Green by day; at dusk and night dimmer than the minus, which the filter makes red.
  const QColor plus = night ? QColor(0x90, 0x90, 0x90) : dark ? QColor(0x30, 0xd1, 0x58)
                                                              : QColor(0x34, 0xc7, 0x59);
  QFont body = font();
  body.setPixelSize(ocpnios_TextPx(17));
  // Section titles as in iOS Settings: small capitals in grey.
  QFont head = font();
  head.setPixelSize(ocpnios_TextPx(13));
  QFont seg = font();
  seg.setPixelSize(ocpnios_TextPx(15));

  auto header = [&](int bottom, const QString& text) {
    p.setFont(head);
    p.setPen(grey);
    p.drawText(QRect(kMargin + 16, bottom - HeadH(), width() - 2 * kMargin - 32, HeadH() - 6),
               Qt::AlignLeft | Qt::AlignBottom, text.toUpper());
  };
  auto cardAt = [&](const QRect& r) {
    p.setPen(Qt::NoPen);
    p.setBrush(card);
    p.drawRoundedRect(r, kRadius, kRadius);
  };
  auto circle = [&](const QRect& r, const QColor& c, bool isPlus) {
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(r);
    p.setPen(QPen(night ? QColor(0x10, 0x10, 0x10) : QColor(Qt::white), 2.5, Qt::SolidLine,
                  Qt::RoundCap));
    const QPoint m = r.center();
    p.drawLine(m.x() - 6, m.y(), m.x() + 6, m.y());
    if (isPlus) p.drawLine(m.x(), m.y() - 6, m.x(), m.y() + 6);
  };

  if (HasStyle()) {
    header(StyleTop(), m_spec.styleHeader.empty() ? Q(ocpnios_TrC("fieldsheet", "Style", "Weergave")) : Q(m_spec.styleHeader));
    cardAt(CardRect(StyleTop(), StyleCardH()));
    const QRect all = SegRect(0).united(SegRect(1));
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(all, all.height() / 2.0, all.height() / 2.0);
    const QRect sel = SegRect(m_style ? 1 : 0).adjusted(2, 2, -2, -2);
    p.setBrush(dark ? QColor(0x63, 0x63, 0x66) : QColor(Qt::white));
    p.drawRoundedRect(sel, sel.height() / 2.0, sel.height() / 2.0);
    for (int i = 0; i < 2; i++) {
      QFont f = seg;
      f.setWeight((m_style ? 1 : 0) == i ? QFont::DemiBold : QFont::Normal);
      p.setFont(f);
      p.setPen(fg);
      const QRect r = SegRect(i).adjusted(6, 0, -6, 0);
      p.drawText(r, Qt::AlignCenter,
                 QFontMetrics(f).elidedText(Q(m_spec.styles[i]), Qt::ElideRight, r.width()));
    }
  }

  const int rh = RowH();
  if (const int n = (int)m_spec.switches.size()) {
    header(SwitchTop(), Q(m_spec.switchHeader));
    const QRect c = CardRect(SwitchTop(), SwitchesH(n));
    cardAt(c);
    // The images of the app's other switches (fit_width.cpp, ocpnios_DarkSwitchStyle).
    const int look = ocpnios_UiLook();
    const QString kind = look >= kUiDusk ? "_dark" : look == kUiDark ? "_darkmode" : "";
    const QString dir = Q(g_Platform->GetSharedDataDir()) + "uidata/ios/switch_";
    for (int i = 0; i < n; i++) {
      const QRect r = SwitchRow(i);
      const QRect sw(r.right() - 16 - 51, r.center().y() - 15, 51, 31);
      p.setFont(body);
      p.setPen(fg);
      const QRect tr(r.left() + 16, r.top(), sw.left() - 12 - r.left() - 16, rh);
      p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                 QFontMetrics(body).elidedText(Q(m_spec.switches[i].label), Qt::ElideRight, tr.width()));
      if (!m_notes[i].isEmpty()) {
        p.setFont(NoteFont());
        p.setPen(grey);
        p.drawText(QRect(tr.left(), tr.bottom() - 9, tr.width(), r.bottom() - tr.bottom() + 9), Qt::AlignLeft | Qt::AlignTop,
                   TextLines(m_notes[i], QFontMetrics(NoteFont()), tr.width()).join('\n'));
      }
      QIcon(dir + (m_spec.switches[i].on ? "on" : "off") + kind + ".svg").paint(&p, sw);
      if (i < n - 1) {
        p.setPen(QPen(line, 0.5));
        p.drawLine(QPointF(r.left() + 16, r.bottom() + 0.5), QPointF(r.right(), r.bottom() + 0.5));
      }
    }
  }
  auto drawRow = [&](const QRect& r, int id, bool shown, bool lifted, bool canRemove) {
    if (lifted) {
      p.setPen(Qt::NoPen);
      p.setBrush(card);
      p.drawRoundedRect(r, 10, 10);
      p.setBrush(dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 14));
      p.drawRoundedRect(r, 10, 10);
    }
    const QRect sr = SignRect(r.top(), r.height());
    if (shown)
      circle(sr, canRemove ? minus : grip, false);
    else
      circle(sr, plus, true);
    int x = sr.right() + 14;
    if (const int room = IconRoom()) {
      if (const wxBitmap* b = IconOf(id)) {
        const int is = std::min(kIcon, r.height() - 12);
        p.drawPixmap(QRect(x, r.center().y() - is / 2, is, is), *b->GetHandle());
      }
      x += room;
    }
    const int gx = r.right() - 16 - 20;
    p.setFont(body);
    p.setPen(fg);
    const QRect tr(x, r.top(), std::max(10, (shown ? gx - 12 : r.right() - 16) - x), r.height());
    p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
               TextLines(Label(id), QFontMetrics(body), tr.width()).join('\n'));
    if (shown) {
      p.setPen(QPen(grip, 2, Qt::SolidLine, Qt::RoundCap));
      for (int k = -1; k <= 1; k++)
        p.drawLine(gx, r.center().y() + 6 * k, gx + 20, r.center().y() + 6 * k);
    }
  };
  auto separator = [&](const QRect& c, const QRect& r) {
    p.setPen(QPen(line, 0.5));
    p.drawLine(QPointF(SignRect(r.top(), r.height()).right() + 14, r.bottom() + 0.5),
               QPointF(c.right(), r.bottom() + 0.5));
  };

  header(CardTop(kShown), Q(ocpnios_TrC("fieldsheet", "Shown", "Getoond")));
  const QRect sc = CardRect(CardTop(kShown), std::max(rh, CardH(kShown)));
  cardAt(sc);
  const bool canRemove = m_shown.size() > 1;
  for (int i = 0; i < (int)m_shown.size(); i++) {
    const QRect r(sc.left(), Top(kShown, i), sc.width(), RowHOf(m_shown[i]));
    if (i != m_drag) drawRow(r, m_shown[i], true, false, canRemove);
    if (i < (int)m_shown.size() - 1) separator(sc, r);
  }
  if (m_drag >= 0 && m_drag < (int)m_shown.size()) {
    const int dh = RowHOf(m_shown[m_drag]);
    const int top = std::clamp(m_dragY - m_grab, sc.top(), sc.bottom() - dh);
    drawRow(QRect(sc.left(), top, sc.width(), dh), m_shown[m_drag], true, true, canRemove);
  }

  const std::vector<int> hidden = Hidden();
  if (!hidden.empty()) {
    header(CardTop(kHidden), Q(ocpnios_TrC("fieldsheet", "Not Shown", "Niet getoond")));
    const QRect hc = CardRect(CardTop(kHidden), CardH(kHidden));
    cardAt(hc);
    for (int i = 0; i < (int)hidden.size(); i++) {
      const QRect r(hc.left(), Top(kHidden, i), hc.width(), RowHOf(hidden[i]));
      drawRow(r, hidden[i], false, false, false);
      if (i < (int)hidden.size() - 1) separator(hc, r);
    }
  }

  // "All Settings… >" and "Hide Panel" (red), each a card of one row.
  for (int i = 0; i < (int)m_spec.actions.size(); i++) {
    const ocpnios_FieldAction& a = m_spec.actions[i];
    const QRect c = CardRect(ActionTop(i), rh);
    cardAt(c);
    p.setFont(body);
    p.setPen(a.destructive ? minus : fg);
    const QRect tr = c.adjusted(16, 0, a.chevron ? -40 : -16, 0);
    p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(body).elidedText(Q(a.label), Qt::ElideRight, tr.width()));
    if (a.chevron) {
      p.setPen(QPen(grey, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      const QPoint m(c.right() - 22, c.center().y());
      p.drawPolyline(QPolygon({m + QPoint(-4, -7), m + QPoint(3, 0), m + QPoint(-4, 7)}));
    }
  }
}

void FieldView::mousePressEvent(QMouseEvent* e) {
  const QPoint pos = e->position().toPoint();
  m_press = pos;
  m_pressed = true;
  {
    const int row = GripRow(pos);
    if (row >= 0) {
      m_drag = row;
      m_dragY = pos.y();
      m_grab = pos.y() - Top(kShown, row);
      update();
    }
  }
  e->accept();
}

void FieldView::mouseMoveEvent(QMouseEvent* e) {
  if (m_drag < 0) return;
  m_dragY = e->position().toPoint().y();
  const int mid = m_dragY - m_grab + RowHOf(m_shown[m_drag]) / 2;
  int to = RowAt(kShown, mid);
  if (to < 0) to = mid < CardTop(kShown) ? 0 : (int)m_shown.size() - 1;
  if (to != m_drag) {
    const int id = m_shown[m_drag];
    m_shown.erase(m_shown.begin() + m_drag);
    m_shown.insert(m_shown.begin() + to, id);
    m_drag = to;
  }
  update();
}

void FieldView::mouseReleaseEvent(QMouseEvent* e) {
  const QPoint pos = e->position().toPoint();
  if (m_drag >= 0) {
    m_drag = -1;
    Changed();
    return;
  }
  if (!m_pressed || (pos - m_press).manhattanLength() > 12) return;
  m_pressed = false;
  if (HasStyle())
    for (int i = 0; i < 2; i++)
      if (SegRect(i).contains(pos) && m_style != i) {
        m_style = i;
        Changed();
        return;
      }
  for (int i = 0; i < (int)m_spec.switches.size(); i++)
    if (SwitchRow(i).contains(pos)) {
      ocpnios_FieldSwitch& s = m_spec.switches[i];
      s.on = !s.on;
      update();
      if (s.run) s.run(s.on);
      Notes();
      return;
    }
  // Shown: a tap on the minus or just beside it removes (the sign is small for a finger).
  // Not shown: a tap anywhere on the row adds.
  const int rh = RowH();
  const QRect sc = CardRect(CardTop(kShown), CardH(kShown));
  if (sc.contains(pos) && pos.x() < width() - kGrip) {
    const int row = RowAt(kShown, pos.y());
    if (row >= 0 && row < (int)m_shown.size() && m_shown.size() > 1 &&
        pos.x() <= SignRect(0).right() + 24) {
      m_shown.erase(m_shown.begin() + row);
      Changed();
    }
    return;
  }
  const std::vector<int> hidden = Hidden();
  const QRect hc = CardRect(CardTop(kHidden), CardH(kHidden));
  if (hc.contains(pos)) {
    const int row = RowAt(kHidden, pos.y());
    if (row >= 0 && row < (int)hidden.size()) {
      m_shown.push_back(hidden[row]);
      Changed();
    }
    return;
  }
  for (int i = 0; i < (int)m_spec.actions.size(); i++)
    if (CardRect(ActionTop(i), rh).contains(pos) && m_spec.actions[i].run) {
      // After this event: the action may close or rebuild the window holding this view.
      auto run = m_spec.actions[i].run;
      QTimer::singleShot(0, qApp, run);
      return;
    }
}

}  // namespace

wxPanel* ocpnios_MakeFieldPanel(wxWindow* parent, ocpnios_FieldSheet spec) {
  auto* panel = new wxPanel(parent, wxID_ANY);
  panel->SetName("ocpnios_field_sheet");
  QWidget* host = panel->GetHandle();
  if (!host) return panel;
  host->setAutoFillBackground(false);
  wxWeakRef<wxPanel> wp(panel);
  auto outer = spec.resized;
  spec.resized = [wp, outer](int h) {
    if (!wp) return;
    wp->SetMinSize(wxSize(300, h));
    if (outer) outer(h);
  };
  auto* view = new FieldView(host, spec);
  const int h = view->ContentHeight();
  panel->SetMinSize(wxSize(300, h));
  view->setGeometry(0, 0, std::max(300, host->width()), h);
  view->show();
  panel->Bind(wxEVT_SIZE, [panel, view](wxSizeEvent& e) {
    e.Skip();
    if (QWidget* hq = panel->GetHandle()) view->setGeometry(0, 0, hq->width(), view->ContentHeight());
  });
  return panel;
}

void ocpnios_ShowFieldSheet(ocpnios_FieldSheet spec) {
  wxWindow* top = gFrame;
  if (!top) return;
  wxDialog dlg(top, wxID_ANY, spec.title);
  auto* root = new wxBoxSizer(wxVERTICAL);
  auto* scroll = new wxScrolledWindow(&dlg, wxID_ANY);
  scroll->SetScrollRate(0, 10);
  auto* inner = new wxBoxSizer(wxVERTICAL);
  scroll->SetSizer(inner);
  root->Add(scroll, 1, wxEXPAND | wxBOTTOM, 16);
  // At most the screen less room for the sheet's header and the top margin; scrolls
  // when the fields need more (large text).
  const int maxH = std::max(200, wxGetDisplaySize().y - 180);
  wxWeakRef<wxScrolledWindow> ws(scroll);
  spec.resized = [ws](int) {
    if (ws) ws->FitInside();
  };
  wxPanel* panel = ocpnios_MakeFieldPanel(scroll, spec);
  inner->Add(panel, 0, wxEXPAND);
  scroll->SetMinSize(wxSize(300, std::min(panel->GetMinSize().y, maxH)));
  dlg.SetSizerAndFit(root);
  dlg.ShowModal();
}

#endif  // __OCPN__IOS__
