// A page of grouped rows as the iOS Settings app: cards with a heading and a note, rows
// with a value, a switch, a slider, a segment, a wheel for day and time, an action or a
// swipe (Weather Routing's sheet, wr_sheet_ios.cpp, OCI-91). One painted Qt view in a
// QScrollArea; only the sliders are widgets of their own.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include <QContextMenuEvent>
#include <QDateTime>
#include <QFontMetrics>
#include <QIcon>
#include <QImage>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSlider>
#include <QTimer>
#include <QWidget>

#include "color_scheme.h"

int ocpnios_TextPx(int px);                                  // ios_look.mm
QImage ocpnios_SymbolImage(const char* name, int pointSize);  // ios_look.mm
void ocpnios_WrDrawState(QPainter* p, const QRectF& r, int kind, int pct, const QColor& c);
QColor ocpnios_WrStateColour(int kind);  // wr_progress_ios.cpp

namespace wrform {

struct SwipeAct {
  QString text;
  bool destructive = false;
  std::function<void()> run;
};

enum RowKind {
  kNav,      // title, value, chevron: opens something
  kInfo,     // title, value
  kTwoLine,  // title and a grey line under it (a routing, a place)
  kSwitch,
  kSlider,
  kSegment,
  kWheel,    // day, hour and minute
  kAction,   // a text to tap
  kPrimary,  // the filled button of a page
  kNote,     // a text over more lines in the card
  kCells,    // a line of a table
  kWidget    // a drawing of the plugin's own (a plot), `height` high
};

struct Row {
  RowKind kind = kInfo;
  QString title, sub, value;
  bool enabled = true, destructive = false, chevron = false, check = false, on = false;
  int fold = 0;                  // a group of rows under this one: 1 closed, 2 open
  const char* symbol = nullptr;  // SF Symbol at the left
  QColor tint;                   // its colour, when not the app's
  int state = 0, pct = 0;        // kTwoLine: a routing's state at the right
  std::function<void()> tap;
  std::function<void()> info;  // the i at the right, for more about the row than its tap does
  std::function<void(bool)> toggled;
  double v = 0, lo = 0, hi = 1, step = 1;
  std::function<QString(double)> fmt;
  std::function<void(double)> changed;
  QStringList cells;  // kSegment: its parts; kCells: the columns
  int sel = 0;
  std::function<void(int)> pick;
  QDateTime when, from;  // kWheel: the time and the first day
  int days = 17;
  std::function<void(QDateTime)> timed;
  std::vector<SwipeAct> swipe;
  std::function<void(QPoint)> menu;  // a long press, at a global point
  QPointer<QWidget> widget;  // kWidget; stays the caller's
  int height = 0;
};

struct Section {
  QString head, foot;
  std::vector<Row> rows;
};

struct Look {
  bool night = ocpnios_UiNight();
  bool dark = ocpnios_UiLook() != kUiLight;
  QColor card = dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white);
  // Dusk and night in light grey: the red filter over every sheet (night_filter.cpp).
  QColor fg = night ? QColor(0xec, 0xec, 0xec) : dark ? QColor(Qt::white) : QColor(Qt::black);
  QColor grey = night ? QColor(0xb0, 0xb0, 0xb0) : dark ? QColor(0x98, 0x98, 0x9f) : QColor(0x6c, 0x6c, 0x70);
  QColor line = dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8);
  QColor fill = dark ? QColor(0x2c, 0x2c, 0x2e) : QColor(0xe9, 0xe9, 0xeb);
  QColor accent = night ? QColor(0xec, 0xec, 0xec) : QColor(QString(ocpnios_Accent()));
  QColor onAccent = night ? QColor(Qt::black) : QColor(Qt::white);
  QColor red = QColor(QString(ocpnios_Destructive()));
};

inline void PaintSegments(QPainter& p, const QRect& all, const QStringList& parts, int sel,
                          const QFont& base) {
  const Look k;
  p.setPen(Qt::NoPen);
  p.setBrush(k.fill);
  p.drawRoundedRect(all, all.height() / 2.0, all.height() / 2.0);
  const int n = std::max(1, int(parts.size()));
  for (int i = 0; i < n; i++) {
    const int x0 = all.left() + all.width() * i / n, x1 = all.left() + all.width() * (i + 1) / n;
    const QRect r(x0, all.top(), x1 - x0, all.height());
    if (i == sel) {
      const QRect s = r.adjusted(2, 2, -2, -2);
      p.setPen(Qt::NoPen);
      p.setBrush(k.dark ? QColor(0x63, 0x63, 0x66) : QColor(Qt::white));
      p.drawRoundedRect(s, s.height() / 2.0, s.height() / 2.0);
    }
    QFont f = base;
    f.setPixelSize(ocpnios_TextPx(15));
    f.setWeight(i == sel ? QFont::DemiBold : QFont::Normal);
    // A part that does not fit in a smaller letter, as UISegmentedControl.
    while (f.pixelSize() > 11 && QFontMetrics(f).horizontalAdvance(parts[i]) > r.width() - 10)
      f.setPixelSize(f.pixelSize() - 1);
    p.setFont(f);
    p.setPen(k.fg);
    p.drawText(r.adjusted(4, 0, -4, 0), Qt::AlignCenter,
               QFontMetrics(f).elidedText(parts[i], Qt::ElideRight, r.width() - 8));
  }
}

// The segment under the title (Routings | Settings | Result).
class SegmentBar : public QWidget {
 public:
  SegmentBar(QWidget* parent, std::function<void(int)> pick)
      : QWidget(parent), m_pick(std::move(pick)) {}
  void Set(const QStringList& parts, int sel) {
    m_parts = parts;
    m_sel = sel;
    setFixedHeight(std::max(36, ocpnios_TextPx(15) + 18) + 16);
    update();
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    PaintSegments(p, rect().adjusted(16, 10, -16, -6), m_parts, m_sel, font());
  }
  void mousePressEvent(QMouseEvent* e) override { e->accept(); }
  void mouseReleaseEvent(QMouseEvent* e) override {
    if (!rect().contains(e->position().toPoint()) || m_parts.isEmpty()) return;
    const int n = m_parts.size();
    const int i = std::clamp(int((e->position().x() - 16) * n / std::max(1, width() - 32)), 0, n - 1);
    if (i == m_sel) return;
    auto f = m_pick;
    QTimer::singleShot(0, this, [f, i] { f(i); });
  }

 private:
  QStringList m_parts;
  int m_sel = 0;
  std::function<void(int)> m_pick;
};

class FormView : public QWidget {
 public:
  explicit FormView(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TranslucentBackground);
    setProperty("ocpnios_hswipe", true);  // touch_ui.cpp: a swipe sideways is for the rows
  }
  std::function<QString(const QDateTime&)> dayText;  // the wheel's days

  void Set(std::vector<Section> s) {
    m_s = std::move(s);
    m_open = -1;
    m_press = -1;
    for (QSlider* x : m_sliders) x->deleteLater();
    m_sliders.clear();
    for (const QPointer<QWidget>& x : m_widgets) {
      bool again = false;
      for (const Section& c : m_s)
        for (const Row& r : c.rows) again = again || (x && r.widget == x);
      if (x && !again) x->hide();
    }
    m_widgets.clear();
    m_w = -1;
    Arrange();
    update();
  }
  // Another grey line under a row in place (the values at the finger in a plot), without
  // building the page again.
  void SetSub(const QString& title, const QString& sub) {
    for (Section& c : m_s)
      for (Row& r : c.rows)
        if (r.title == title && r.sub != sub) {
          r.sub = sub;
          update();
        }
  }
  // Where the row with this title is, for tests and to scroll to it.
  QRect RectOf(const QString& title) const {
    for (const Item& it : m_items)
      if (it.row >= 0 && m_s[it.sec].rows[it.row].title == title) return it.r;
    return QRect();
  }
  // The place of every row, for the test scripts.
  QStringList Dump() const {
    QStringList out;
    for (const Item& it : m_items) {
      const Row& r = m_s[it.sec].rows[it.row];
      const QPoint g = mapToGlobal(it.r.center());
      out << QString("%1|%2|%3|%4,%5%6").arg(r.title, r.sub, r.value.isEmpty() ? r.cells.join("/") : r.value)
                 .arg(g.x()).arg(g.y()).arg(r.enabled ? "" : " off");
    }
    return out;
  }

 protected:
  struct Item {
    int sec, row;
    QRect r;
  };
  static constexpr int kMargin = 16, kPad = 16, kRadius = 24;

  QFont F(int px, bool bold = false) const {
    QFont f = font();
    f.setPixelSize(ocpnios_TextPx(px));
    f.setWeight(bold ? QFont::DemiBold : QFont::Normal);
    return f;
  }
  int BaseH() const { return std::max(44, ocpnios_TextPx(17) + 27); }
  static int TextH(const QFont& f, const QString& t, int w) {
    return QFontMetrics(f).boundingRect(QRect(0, 0, std::max(20, w), 10000),
                                        Qt::TextWordWrap | Qt::AlignLeft, t).height();
  }
  static int InfoW() { return ocpnios_TextPx(22) + 14; }
  int LeftOf(const Row& r) const { return kPad + (r.symbol ? ocpnios_TextPx(22) + 12 : 0); }
  int RightOf(const Row& r) const {
    int x = kPad;
    if (r.chevron || r.fold || r.kind == kNav) x += 18;
    if (r.check) x += 26;
    if (r.info) x += InfoW();
    return x;
  }
  // A title and a value that do not fit beside each other: the value on a line of its own,
  // as iOS does at the larger text sizes.
  bool Stacked(const Row& r, int w) const {
    if (r.value.isEmpty() || (r.kind != kNav && r.kind != kInfo)) return false;
    const QFontMetrics fm(F(17));
    return fm.horizontalAdvance(r.title) + 12 + fm.horizontalAdvance(r.value) >
           w - LeftOf(r) - RightOf(r);
  }
  int HeightOf(const Row& r, int w) const {
    switch (r.kind) {
      case kTwoLine: {
        const int room = w - LeftOf(r) - RightOf(r) - (r.state ? ocpnios_TextPx(22) + 10 : 0);
        return std::max(BaseH() + 12, TextH(F(17), r.title, room) + (r.sub.isEmpty() ? 0 : TextH(F(14), r.sub, room) + 3) + 22);
      }
      case kSlider: return BaseH() + 34;
      case kSegment: return std::max(36, ocpnios_TextPx(15) + 18) + 16;
      case kWheel: return 5 * WheelStep();
      case kNote: return TextH(F(15), r.title, w - 2 * kPad) + 24;
      case kCells: return ocpnios_TextPx(15) + 20;
      case kWidget: return r.height;
      case kPrimary: return BaseH() + 6;
      case kAction: return std::max(BaseH(), TextH(F(17), r.title, w - LeftOf(r) - RightOf(r)) + 22);
      case kSwitch: return std::max(BaseH(), TextH(F(17), r.title, w - 2 * kPad - 63) + 22);
      default:
        return Stacked(r, w) ? TextH(F(17), r.title, w - LeftOf(r) - RightOf(r)) + QFontMetrics(F(17)).height() + 26
                             : BaseH();
    }
  }
  int WheelStep() const { return ocpnios_TextPx(17) + 17; }

  void Arrange() {
    if (width() == m_w && m_text == ocpnios_TextPx(17)) return;
    m_w = width();
    m_text = ocpnios_TextPx(17);
    m_items.clear();
    m_heads.clear();
    setProperty("ocpnios_own_drag", QRect());
    const int w = std::max(100, width() - 2 * kMargin);
    int y = 6;
    size_t sl = 0;
    for (int s = 0; s < (int)m_s.size(); s++) {
      const Section& sec = m_s[s];
      if (!sec.head.isEmpty()) {
        const int h = TextH(F(13), sec.head.toUpper(), w - 2 * kPad) + 18;
        m_heads.push_back({QRect(kMargin + kPad, y, w - 2 * kPad, h - 6), s, true});
        y += h;
      } else {
        y += 10;
      }
      for (int k = 0; k < (int)sec.rows.size(); k++) {
        const int h = HeightOf(sec.rows[k], w);
        const QRect r(kMargin, y, w, h);
        m_items.push_back({s, k, r});
        // The finger turns the wheel, not the page (touch_ui.cpp).
        if (sec.rows[k].kind == kWheel) setProperty("ocpnios_own_drag", r);
        if (sec.rows[k].kind == kSlider) {
          PlaceSlider(sl++, sec.rows[k], s, k, QRect(r.left() + kPad, r.bottom() - 40, r.width() - 2 * kPad, 34));
        }
        if (QWidget* x = sec.rows[k].kind == kWidget ? sec.rows[k].widget.data() : nullptr) {
          if (x->parentWidget() != this) x->setParent(this);
          x->setGeometry(r.adjusted(kPad / 2, 10, -kPad / 2, -10));
          x->show();
          m_widgets.push_back(x);
        }
        y += h;
      }
      if (!sec.foot.isEmpty()) {
        const int h = TextH(F(13), sec.foot, w - 2 * kPad) + 10;
        m_heads.push_back({QRect(kMargin + kPad, y + 6, w - 2 * kPad, h), s, false});
        y += h;
      }
      y += 12;
    }
    y += 24;
    setFixedHeight(y);
  }
  void PlaceSlider(size_t i, const Row& row, int s, int k, const QRect& r) {
    if (i >= m_sliders.size()) {
      auto* q = new QSlider(Qt::Horizontal, this);
      const double step = row.step > 0 ? row.step : 1;
      q->setRange(0, int(std::lround((row.hi - row.lo) / step)));
      q->setValue(int(std::lround((row.v - row.lo) / step)));
      q->setEnabled(row.enabled);
      q->setFocusPolicy(Qt::NoFocus);
      connect(q, &QSlider::valueChanged, this, [this, s, k](int at) {
        Row& x = m_s[s].rows[k];
        x.v = x.lo + at * (x.step > 0 ? x.step : 1);
        if (x.changed) x.changed(x.v);
        update();
      });
      m_sliders.push_back(q);
    }
    QSlider* q = m_sliders[i];
    const Look lk;
    // The groove, the filled part and the knob as the app's other sliders (fit_width.cpp).
    q->setStyleSheet(QString("QSlider { background: transparent; }"
                             "QSlider::groove:horizontal { height: 4px; background: %1; border-radius: 2px; }"
                             "QSlider::sub-page:horizontal { background: %2; border-radius: 2px; }"
                             "QSlider::handle:horizontal { width: 26px; height: 26px; margin: -11px 0px;"
                             " border-radius: 13px; background: %3; border: 0.5px solid %4; }")
                         .arg(lk.dark ? "#48484a" : "#dcdce0",
                              row.enabled ? (lk.night ? "#b0b0b0" : QString(ocpnios_Accent())) : "#8e8e93",
                              lk.night ? "#ececec" : "#ffffff", lk.dark ? "#48484a" : "#d0d0d4"));
    q->setGeometry(r);
    q->show();
  }
  void resizeEvent(QResizeEvent*) override { Arrange(); }

  int ItemAt(const QPoint& p) const {
    for (size_t i = 0; i < m_items.size(); i++)
      if (m_items[i].r.contains(p)) return int(i);
    return -1;
  }
  Row* RowOf(int i) {
    return i >= 0 && i < (int)m_items.size() ? &m_s[m_items[i].sec].rows[m_items[i].row] : nullptr;
  }
  static bool Tappable(const Row& r) {
    return r.enabled && (r.tap || r.kind == kSwitch || r.kind == kSegment);
  }

  // ---- swipe buttons
  int ActW(const SwipeAct& a) const {
    return std::max(74, QFontMetrics(F(15)).horizontalAdvance(a.text) + 28);
  }
  int SwipeW(const Row& r) const {
    int w = 0;
    for (const auto& a : r.swipe) w += ActW(a);
    return w;
  }

  void paintEvent(QPaintEvent* ev) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Look k;
    const QRect clip = ev->rect();
    for (const Head& h : m_heads) {
      p.setFont(F(13));
      p.setPen(k.grey);
      const Section& s = m_s[h.sec];
      p.drawText(h.r, Qt::TextWordWrap | Qt::AlignLeft | (h.top ? Qt::AlignBottom : Qt::AlignTop),
                 h.top ? s.head.toUpper() : s.foot);
    }
    for (size_t i = 0; i < m_items.size(); i++) {
      const Item& it = m_items[i];
      if (!it.r.intersects(clip)) continue;
      const Row& r = m_s[it.sec].rows[it.row];
      const bool first = it.row == 0, last = it.row == (int)m_s[it.sec].rows.size() - 1;
      // The card, part by part: a row that is first or last has the card's round corners.
      QPainterPath path;
      const qreal rad = std::min<qreal>(kRadius, it.r.height() / 2.0);
      if (first && last) {
        path.addRoundedRect(it.r, rad, rad);
      } else if (first || last) {
        path.setFillRule(Qt::WindingFill);
        path.addRoundedRect(it.r, rad, rad);
        path.addRect(first ? it.r.adjusted(0, int(rad), 0, 0) : it.r.adjusted(0, 0, 0, -int(rad)));
      } else {
        path.addRect(it.r);
      }
      p.save();
      p.setClipPath(path);
      const bool pressed = (int)i == m_press && Tappable(r) && r.kind != kSwitch && r.kind != kSegment;
      QColor bg = k.card;
      if (r.kind == kPrimary) bg = r.enabled ? k.accent : k.fill;
      if (pressed) bg = k.dark ? bg.lighter(150) : bg.darker(112);
      p.fillRect(it.r, bg);
      const int dx = (int)i == m_open ? SwipeW(r) : 0;
      p.save();
      p.translate(-dx, 0);
      PaintRow(p, k, r, it.r);
      p.restore();
      if (dx) {
        int x = it.r.right() + 1 - dx;
        for (const SwipeAct& a : r.swipe) {
          const int w = ActW(a);
          const QRect b(x, it.r.top(), w, it.r.height());
          p.fillRect(b, a.destructive ? k.red : QColor(0x8e, 0x8e, 0x93));
          p.setFont(F(15));
          p.setPen(k.night ? QColor(Qt::black) : QColor(Qt::white));
          p.drawText(b, Qt::AlignCenter, a.text);
          x += w;
        }
      }
      p.restore();
      if (!last && r.kind != kPrimary) {
        p.setPen(QPen(k.line, 0.5));
        p.drawLine(QPointF(it.r.left() + LeftOf(r), it.r.bottom() + 0.5),
                   QPointF(it.r.right(), it.r.bottom() + 0.5));
      }
    }
  }

  void PaintRow(QPainter& p, const Look& k, const Row& r, const QRect& b) {
    const QColor text = !r.enabled ? k.grey : r.destructive ? k.red : k.fg;
    int left = b.left() + LeftOf(r), right = b.right() - kPad;
    if (r.symbol) {
      const int s = ocpnios_TextPx(22);
      Symbol(p, r.symbol, QRectF(b.left() + kPad, b.center().y() - s / 2.0, s, s),
             r.tint.isValid() ? r.tint : r.enabled && !r.destructive ? k.accent : text);
    }
    if (r.chevron || r.fold || r.kind == kNav) {
      const QPoint m(right - 4, b.center().y());
      p.setPen(QPen(k.grey, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      if (r.fold) {
        const int d = r.fold == 1 ? 3 : -3;
        p.drawPolyline(QPolygon({m + QPoint(-6, -d), m + QPoint(0, d), m + QPoint(6, -d)}));
      } else {
        p.drawPolyline(QPolygon({m + QPoint(-4, -6), m + QPoint(2, 0), m + QPoint(-4, 6)}));
      }
      right -= 18;
    }
    if (r.info) {
      const int s = ocpnios_TextPx(22);
      Symbol(p, "info.circle", QRectF(right - s, b.center().y() - s / 2.0, s, s), k.accent);
      right -= InfoW();
    }
    if (r.check) {
      const int s = ocpnios_TextPx(17);
      Symbol(p, "checkmark", QRectF(right - s, b.center().y() - s / 2.0, s, s), k.accent);
      right -= 26;
    }
    const QFont body = F(17);
    switch (r.kind) {
      case kNav:
      case kInfo: {
        p.setFont(body);
        if (Stacked(r, b.width())) {
          const int th = TextH(body, r.title, right - left);
          p.setPen(text);
          p.drawText(QRect(left, b.top() + 11, right - left, th), Qt::TextWordWrap, r.title);
          p.setPen(k.grey);
          p.drawText(QRect(left, b.top() + 15 + th, right - left, QFontMetrics(body).height()),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetrics(body).elidedText(r.value, Qt::ElideRight, right - left));
        } else {
          p.setPen(text);
          p.drawText(QRect(left, b.top(), right - left, b.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     r.value.isEmpty() ? QFontMetrics(body).elidedText(r.title, Qt::ElideRight, right - left) : r.title);
          p.setPen(k.grey);
          p.drawText(QRect(left, b.top(), right - left, b.height()), Qt::AlignRight | Qt::AlignVCenter, r.value);
        }
        break;
      }
      case kTwoLine: {
        if (r.state) {
          const int s = ocpnios_TextPx(22);
          ocpnios_WrDrawState(&p, QRectF(right - s, b.center().y() - s / 2.0, s, s), r.state, r.pct,
                              ocpnios_WrStateColour(r.state));
          right -= s + 10;
        }
        const int room = right - left;
        const int th = TextH(body, r.title, room), sh = r.sub.isEmpty() ? 0 : TextH(F(14), r.sub, room) + 3;
        const int y = b.center().y() - (th + sh) / 2;
        p.setFont(body);
        p.setPen(text);
        p.drawText(QRect(left, y, room, th), Qt::TextWordWrap, r.title);
        p.setFont(F(14));
        p.setPen(k.grey);
        p.drawText(QRect(left, y + th + 3, room, sh), Qt::TextWordWrap, r.sub);
        break;
      }
      case kSwitch: {
        const QRectF sw(right - 51, b.center().y() - 15, 51, 31);
        p.setFont(body);
        p.setPen(text);
        p.drawText(QRect(left, b.top(), int(sw.left()) - 12 - left, b.height()),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignVCenter, r.title);
        p.setPen(Qt::NoPen);
        QColor track = r.on ? (k.night ? QColor(0x9a, 0x9a, 0x9a) : k.dark ? QColor(0x30, 0xd1, 0x58) : QColor(0x34, 0xc7, 0x59))
                            : (k.dark ? QColor(0x39, 0x39, 0x3d) : QColor(0xe4, 0xe4, 0xe6));
        if (!r.enabled) track.setAlpha(110);
        p.setBrush(track);
        p.drawRoundedRect(sw, 15.5, 15.5);
        p.setBrush(k.night ? QColor(0xec, 0xec, 0xec) : QColor(Qt::white));
        p.drawEllipse(QRectF(r.on ? sw.right() - 29 : sw.left() + 2, sw.top() + 2, 27, 27));
        break;
      }
      case kSlider: {
        p.setFont(body);
        const QRect t(left, b.top() + 6, right - left, BaseH() - 10);
        const QString v = r.fmt ? r.fmt(r.v) : QString::number(r.v);
        const int vw = QFontMetrics(body).horizontalAdvance(v);
        p.setPen(text);
        p.drawText(t, Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(body).elidedText(r.title, Qt::ElideRight, t.width() - vw - 10));
        p.setPen(k.grey);
        p.drawText(t, Qt::AlignRight | Qt::AlignVCenter, v);
        break;
      }
      case kSegment:
        PaintSegments(p, b.adjusted(8, 8, -8, -8), r.cells, r.sel, font());
        break;
      case kAction:
        p.setFont(body);
        p.setPen(!r.enabled ? k.grey : r.destructive ? k.red : k.accent);
        p.drawText(QRect(left, b.top(), right - left, b.height()),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignVCenter, r.title);
        break;
      case kPrimary:
        p.setFont(F(17, true));
        p.setPen(r.enabled ? k.onAccent : k.grey);
        p.drawText(b, Qt::AlignCenter, r.title);
        break;
      case kNote:
        p.setFont(F(15));
        p.setPen(r.destructive ? k.red : k.grey);
        p.drawText(b.adjusted(kPad, 12, -kPad, -12), Qt::TextWordWrap, r.title);
        break;
      case kCells: {
        p.setFont(F(15, r.on));
        p.setPen(r.on ? k.grey : k.fg);
        const int n = r.cells.size();
        // The first column (a time) wider than the numbers, the last (an angle and its side) a bit.
        const double unit = (b.width() - 2.0 * kPad) / (n + 1.4);
        double x = b.left() + kPad;
        for (int c = 0; c < n; c++) {
          const double w = !c ? 2 * unit : c == n - 1 ? 1.4 * unit : unit;
          QFont f = p.font();
          QFont g = f;
          while (g.pixelSize() > 9 && QFontMetrics(g).horizontalAdvance(r.cells[c]) > w - 2)
            g.setPixelSize(g.pixelSize() - 1);
          p.setFont(g);
          p.drawText(QRectF(x, b.top(), w, b.height()),
                     (c ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, r.cells[c]);
          p.setFont(f);
          x += w;
        }
        break;
      }
      case kWheel: PaintWheel(p, k, r, b); break;
      case kWidget: break;
    }
  }

  static void Symbol(QPainter& p, const char* name, const QRectF& r, const QColor& c) {
    QImage img = ocpnios_SymbolImage(name, std::max(8, int(r.height() * 0.82)));
    if (img.isNull()) return;
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const qreal dpr = img.devicePixelRatio();
    {
      QPainter q(&img);
      q.setCompositionMode(QPainter::CompositionMode_SourceIn);
      q.fillRect(img.rect(), c);
    }
    img.setDevicePixelRatio(dpr);
    const QSizeF s = QSizeF(img.size()) / dpr;
    p.drawImage(QPointF(r.center().x() - s.width() / 2, r.center().y() - s.height() / 2), img);
  }

  // ---- the wheel: columns for day, hour and minute (steps of 5), and AM or PM where the
  // iOS region or its 24-hour switch says so, as the app's other times (ios_tr.cpp, Time).
  static bool Wheel12() {
    return QLocale::system().timeFormat(QLocale::ShortFormat).contains("AP", Qt::CaseInsensitive);
  }
  static int WheelCols() { return Wheel12() ? 4 : 3; }
  static double WheelEdge(int col) {
    static const double h24[] = {0, 0.56, 0.78, 1, 1}, h12[] = {0, 0.46, 0.64, 0.80, 1};
    return Wheel12() ? h12[col] : h24[col];
  }
  static int WheelCol(const QRect& b, int x) {
    const double f = double(x - b.left()) / std::max(1, b.width());
    int c = 0;
    while (c + 1 < WheelCols() && f >= WheelEdge(c + 1)) c++;
    return c;
  }
  static QRectF WheelRect(const QRect& b, int col) {
    return QRectF(b.left() + WheelEdge(col) * b.width(), b.top(), (WheelEdge(col + 1) - WheelEdge(col)) * b.width(),
                  b.height());
  }
  // The hours go round the whole day, so AM and PM turn with them, as in the iOS picker.
  QString WheelText(const Row& r, int col, int i) const {
    const QLocale sys = QLocale::system();
    switch (col) {
      case 0: return dayText ? dayText(r.from.addDays(i)) : r.from.addDays(i).toString("ddd d MMM");
      case 1: return Wheel12() ? QString::number((i + 11) % 12 + 1) : QString("%1").arg(i, 2, 10, QChar('0'));
      case 2: return QString("%1").arg(i * 5, 2, 10, QChar('0'));
      default: return i ? sys.pmText() : sys.amText();
    }
  }
  static int WheelValue(const Row& r, int col) {
    return col == 0 ? int(r.from.date().daysTo(r.when.date()))
           : col == 1 ? r.when.time().hour()
           : col == 2 ? r.when.time().minute() / 5 : r.when.time().hour() / 12;
  }
  static int WheelCount(const Row& r, int col) { return col == 0 ? r.days : col == 1 ? 24 : col == 2 ? 12 : 2; }
  static bool WheelRound(int col) { return col == 1 || col == 2; }
  void PaintWheel(QPainter& p, const Look& k, const Row& r, const QRect& b) {
    const int st = WheelStep();
    p.setPen(Qt::NoPen);
    p.setBrush(k.fill);
    p.drawRoundedRect(QRectF(b.left() + 8, b.center().y() - st / 2.0, b.width() - 16, st), 9, 9);
    const bool mine = RowOf(m_wheelItem) == &r;
    for (int c = 0; c < WheelCols(); c++) {
      const QRectF cr = WheelRect(b, c);
      const double off = mine && m_wheelCol == c ? m_wheelOff : 0;
      const int val = WheelValue(r, c), n = WheelCount(r, c);
      for (int d = -3; d <= 3; d++) {
        int i = val + d;
        if (!WheelRound(c) && (i < 0 || i >= n)) continue;
        i = (i % n + n) % n;
        const double y = b.center().y() + d * st + off;
        const double far = std::abs(y - b.center().y()) / (2.4 * st);
        if (far > 1) continue;
        QColor col = k.fg;
        col.setAlphaF(std::max(0.0, 1 - far * 0.85));
        QFont f = F(std::abs(y - b.center().y()) < st / 2.0 ? 19 : 17);
        const QString t = WheelText(r, c, i);
        while (f.pixelSize() > 11 && QFontMetrics(f).horizontalAdvance(t) > cr.width() - 8)
          f.setPixelSize(f.pixelSize() - 1);
        p.setFont(f);
        p.setPen(col);
        p.drawText(QRectF(cr.left(), y - st / 2.0, cr.width(), st), Qt::AlignCenter, t);
      }
    }
  }
  void WheelTurn(Row& r, int col, int by) {
    const int n = WheelCount(r, col);
    int v = WheelValue(r, col) + by;
    v = WheelRound(col) ? (v % n + n) % n : std::clamp(v, 0, n - 1);
    const QTime t = r.when.time();
    if (col == 0)
      r.when.setDate(r.from.date().addDays(v));
    else
      r.when.setTime(col == 1   ? QTime(v, t.minute())
                     : col == 2 ? QTime(t.hour(), v * 5)
                                : QTime(t.hour() % 12 + 12 * v, t.minute()));
    if (r.timed) r.timed(r.when);
  }

  void mousePressEvent(QMouseEvent* e) override {
    const QPoint at = e->position().toPoint();
    m_at = at;
    m_moved = false;
    if (m_open >= 0) {
      // The open row: a button, or a tap anywhere else closes it.
      const int open = m_open;
      Row* r = RowOf(open);
      const QRect b = m_items[open].r;
      m_open = -1;
      update();
      m_press = -1;
      if (r && b.contains(at)) {
        int x = b.right() + 1 - SwipeW(*r);
        for (const SwipeAct& a : r->swipe) {
          const int w = ActW(a);
          if (at.x() >= x && at.x() < x + w) {
            auto f = a.run;
            QTimer::singleShot(0, this, [f] { if (f) f(); });
            break;
          }
          x += w;
        }
      }
      e->accept();
      return;
    }
    m_press = ItemAt(at);
    // A long press: pinch_zoom.cpp has one for the chart and the panels only.
    if (Row* r = RowOf(m_press); r && r->menu) {
      const QPoint g = e->globalPosition().toPoint();
      const int n = ++m_hold;
      QTimer::singleShot(500, this, [this, n, g] {
        if (n != m_hold || m_press < 0 || m_moved) return;
        Row* x = RowOf(m_press);
        m_press = -1;
        update();
        if (x && x->menu) {
          auto f = x->menu;
          f(g);
        }
      });
    }
    if (Row* r = RowOf(m_press); r && r->kind == kWheel) {
      m_wheelItem = m_press;
      m_wheelCol = WheelCol(m_items[m_press].r, at.x());
      m_wheelOff = 0;
      m_wheelY = at.y();
    }
    update();
    e->accept();
  }
  void mouseMoveEvent(QMouseEvent* e) override {
    const QPoint at = e->position().toPoint();
    if (m_wheelItem >= 0) {
      Row* r = RowOf(m_wheelItem);
      m_moved = m_moved || std::abs(at.y() - m_at.y()) > 6;
      m_wheelOff = at.y() - m_wheelY;
      const int st = WheelStep();
      while (r && std::abs(m_wheelOff) > st / 2.0) {
        const int by = m_wheelOff > 0 ? -1 : 1;
        WheelTurn(*r, m_wheelCol, by);
        m_wheelY += by > 0 ? -st : st;
        m_wheelOff = at.y() - m_wheelY;
      }
      update();
      return;
    }
    if (m_press < 0) return;
    const QPoint d = at - m_at;
    if (d.manhattanLength() > 12) m_moved = true;
    Row* r = RowOf(m_press);
    if (r && !r->swipe.empty() && d.x() < -30 && std::abs(d.x()) > 2 * std::abs(d.y())) {
      m_open = m_press;
      m_press = -1;
      update();
    }
  }
  void mouseReleaseEvent(QMouseEvent* e) override {
    const QPoint at = e->position().toPoint();
    if (m_wheelItem >= 0) {
      Row* r = RowOf(m_wheelItem);
      if (r && !m_moved && m_items[m_wheelItem].r.contains(at)) {
        const int by = int(std::lround(double(at.y() - m_items[m_wheelItem].r.center().y()) / WheelStep()));
        if (by) WheelTurn(*r, m_wheelCol, by);
      }
      m_wheelItem = -1;
      m_wheelOff = 0;
      m_press = -1;
      update();
      return;
    }
    const int i = m_press;
    m_press = -1;
    ++m_hold;
    update();
    Row* r = RowOf(i);
    if (!r || m_moved || !m_items[i].r.contains(at) || !Tappable(*r)) return;
    if (r->kind == kSwitch) {
      r->on = !r->on;
      auto f = r->toggled;
      const bool on = r->on;
      if (f) QTimer::singleShot(0, this, [f, on] { f(on); });
    } else if (r->kind == kSegment) {
      const QRect b = m_items[i].r;
      const int n = std::max(1, int(r->cells.size()));
      const int s = std::clamp((at.x() - b.left() - 8) * n / std::max(1, b.width() - 16), 0, n - 1);
      if (s == r->sel) return;
      r->sel = s;
      auto f = r->pick;
      if (f) QTimer::singleShot(0, this, [f, s] { f(s); });
    } else {
      // After the tap, from Qt's event loop (polar_ios.cpp, AddHeaderButtons).
      auto f = r->info && at.x() > m_items[i].r.right() - kPad - InfoW() ? r->info : r->tap;
      QTimer::singleShot(0, this, [f] { f(); });
    }
  }
 private:
  struct Head {
    QRect r;
    int sec;
    bool top;
  };
  std::vector<Section> m_s;
  std::vector<Item> m_items;
  std::vector<Head> m_heads;
  std::vector<QSlider*> m_sliders;
  std::vector<QPointer<QWidget>> m_widgets;
  int m_w = -1, m_text = 0, m_press = -1, m_open = -1, m_hold = 0;
  QPoint m_at;
  bool m_moved = false;
  int m_wheelItem = -1, m_wheelCol = 0;
  double m_wheelOff = 0, m_wheelY = 0;
};

}  // namespace wrform
