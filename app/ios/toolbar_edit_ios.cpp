// The Toolbar page (B-22, Xander 8 Dec 2026): how many plugins are on the toolbar itself
// ("Direct visible", 3 by default) and their order. The plugins below the row "Behind More"
// are in the "•••" menu of the toolbar. Which plugins there are is Settings > Plugins
// (on or off); this page has no switches. Two routes lead here: a long press on the
// toolbar ("Customise Toolbar…", a sheet with Done) and Settings > Plugins > Toolbar (a
// page with "‹ Plugins"). Both show this one view.
//
// One painted Qt view in a wx panel: the stepper and the grips are touch controls the wx
// form code has no iOS form for. A grip moves a row (touch_ui.cpp leaves a press on the
// right edge to it, "ocpnios_grip_right"); the page scrolls elsewhere.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <functional>
#include <vector>

#include <wx/wx.h>
#include <wx/scrolwin.h>

#include <QCoreApplication>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QWidget>

#include "ocpn_frame.h"
#include "color_scheme.h"  // ocpnios_UiLook, ocpnios_UiNight, ocpnios_Accent
#include "toolbar_ios.h"

#ifdef __OCPN__IOS__

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
int ocpnios_TextPx(int px);                           // ios_look.mm
void ocpnios_ForgetSizer(wxWindow* host, wxSizer* root);  // fit_width.cpp

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }
QString Tr(const char* en, const char* nl) { return Q(ocpnios_Tr(en, nl)); }

bool Dark() { return QCoreApplication::instance()->property("ocpnios_dark").toBool(); }

class EditView : public QWidget {
 public:
  explicit EditView(QWidget* parent, std::function<void()> resized)
      : QWidget(parent), m_resized(std::move(resized)) {
    m_plugins = ocpnios_ToolbarPlugins();
    m_direct = std::min<int>(ocpnios_ToolbarDirect(), (int)m_plugins.size());
    setAttribute(Qt::WA_TranslucentBackground);
    setProperty("ocpnios_grip_right", kGrip);
  }

  int ContentHeight() const { return Top(Rows()) + 8; }

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;

 private:
  static constexpr int kGrip = 56;
  static constexpr int kMargin = 16;  // card to the page edge
  static constexpr int kRadius = 24;  // as the cards (QGroupBox) of the settings pages

  int RowH() const { return std::max(44, ocpnios_TextPx(17) + 27); }
  int HeadH() const { return ocpnios_TextPx(17) + 22; }
  // The stepper card: higher than a row, or its rounding is half a circle.
  int StepH() const { return RowH() + 16; }
  // Rows of the order card: the plugins with "Behind More" after the first m_direct.
  int Rows() const { return (int)m_plugins.size() + 1; }
  int StepperTop() const { return HeadH(); }
  int OrderTop() const { return StepperTop() + StepH() + 12 + HeadH(); }
  int Top(int row) const { return OrderTop() + row * RowH(); }
  // The row on screen of a plugin and the plugin of a row (-1: the "Behind More" row).
  int RowOf(int plugin) const { return plugin < m_direct ? plugin : plugin + 1; }
  int PluginAt(int row) const {
    if (row == m_direct) return -1;
    return row < m_direct ? row : row - 1;
  }
  QRect CardRect(int top, int h) const { return QRect(kMargin, top, width() - 2 * kMargin, h); }
  QRect MinusRect() const {
    const QRect c = CardRect(StepperTop(), StepH());
    return QRect(c.right() - 12 - 94, c.center().y() - 16, 47, 32);
  }
  QRect PlusRect() const { return MinusRect().translated(47, 0); }
  void Save() {
    std::vector<wxString> order;
    for (const auto& p : m_plugins) order.push_back(p.key);
    ocpnios_SetToolbarLayout(order, m_direct);
  }

  std::vector<ocpnios_ToolbarPlugin> m_plugins;
  int m_direct = 3;
  std::function<void()> m_resized;
  int m_drag = -1;  // plugin being moved
  int m_dragY = 0, m_grab = 0;
  QPoint m_press;
  bool m_pressed = false;
};

void EditView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);
  const bool dark = Dark() || ocpnios_UiNight();
  const QColor card = dark ? QColor(0x1c, 0x1c, 0x1e) : QColor(Qt::white);
  const QColor fg = ocpnios_UiNight() ? QColor(200, 200, 204) : dark ? QColor(Qt::white) : QColor(Qt::black);
  const QColor grey(0x8e, 0x8e, 0x93);
  const QColor line = dark ? QColor(0x38, 0x38, 0x3a) : QColor(0xc6, 0xc6, 0xc8);
  const QColor grip = dark ? QColor(0x63, 0x63, 0x66) : QColor(0xc7, 0xc7, 0xcc);
  const QColor fill = dark ? QColor(0x2c, 0x2c, 0x2e) : QColor(0xe9, 0xe9, 0xeb);
  QFont body = font();
  body.setPixelSize(ocpnios_TextPx(17));
  // Section titles as on the settings pages ("On", "Available"): grey, body size.
  QFont head = font();
  head.setPixelSize(ocpnios_TextPx(17));

  auto header = [&](int bottom, const QString& text) {
    p.setFont(head);
    p.setPen(grey);
    p.drawText(QRect(kMargin + 16, bottom - HeadH(), width() - 2 * kMargin - 32, HeadH() - 6),
               Qt::AlignLeft | Qt::AlignBottom, text);
  };
  auto cardAt = [&](const QRect& r) {
    p.setPen(Qt::NoPen);
    p.setBrush(card);
    p.drawRoundedRect(r, kRadius, kRadius);
  };

  // Direct visible: n [ − | + ]
  header(StepperTop(), Tr("Plugins on the Toolbar", "Plugins op de werkbalk"));
  const QRect sc = CardRect(StepperTop(), StepH());
  cardAt(sc);
  const QRect mr = MinusRect(), pr = PlusRect();
  p.setFont(body);
  p.setPen(fg);
  p.drawText(QRect(sc.left() + 16, sc.top(), mr.left() - sc.left() - 60, sc.height()),
             Qt::AlignLeft | Qt::AlignVCenter, Tr("Direct Visible", "Direct zichtbaar"));
  p.setPen(grey);
  p.drawText(QRect(mr.left() - 52, sc.top(), 40, sc.height()), Qt::AlignRight | Qt::AlignVCenter,
             QString::number(m_direct));
  p.setPen(Qt::NoPen);
  p.setBrush(fill);
  p.drawRoundedRect(mr.united(pr), 8, 8);
  p.setPen(QPen(grip, 1));
  p.drawLine(pr.left(), pr.top() + 7, pr.left(), pr.bottom() - 7);
  auto sign = [&](const QRect& r, bool plus, bool enabled) {
    p.setPen(QPen(enabled ? fg : grip, 2, Qt::SolidLine, Qt::RoundCap));
    const QPoint c = r.center();
    p.drawLine(c.x() - 7, c.y(), c.x() + 7, c.y());
    if (plus) p.drawLine(c.x(), c.y() - 7, c.x(), c.y() + 7);
  };
  sign(mr, false, m_direct > 0);
  sign(pr, true, m_direct < (int)m_plugins.size());

  // Order, with "Behind More" after the plugins on the bar.
  header(OrderTop(), Tr("Order", "Volgorde"));
  const QRect oc = CardRect(OrderTop(), Rows() * RowH());
  cardAt(oc);
  const int rh = RowH();
  const int is = std::min(30, rh - 14);
  auto drawPlugin = [&](int i, int top, bool lifted) {
    const QRect r(oc.left(), top, oc.width(), rh);
    if (lifted) {
      p.setPen(Qt::NoPen);
      p.setBrush(card);
      p.drawRoundedRect(r, 10, 10);
      p.setBrush(dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 14));
      p.drawRoundedRect(r, 10, 10);
    }
    int x = r.left() + 16;
    const QImage& img = m_plugins[i].image;
    if (!img.isNull()) {
      QPainterPath clip;
      const QRectF ir(x, r.center().y() - is / 2.0, is, is);
      clip.addRoundedRect(ir, 7, 7);
      p.save();
      p.setClipPath(clip);
      // At dusk and at night the image is already the red one of the toolbar.
      p.drawImage(ir, img);
      p.restore();
    }
    x += is + 14;
    const int gx = r.right() - 16 - 20;
    p.setFont(body);
    p.setPen(fg);
    const QRect tr(x, r.top(), std::max(10, gx - 12 - x), rh);
    p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetrics(body).elidedText(m_plugins[i].label, Qt::ElideRight, tr.width()));
    p.setPen(QPen(grip, 2, Qt::SolidLine, Qt::RoundCap));
    for (int k = -1; k <= 1; k++) p.drawLine(gx, r.center().y() + 6 * k, gx + 20, r.center().y() + 6 * k);
  };
  for (int row = 0; row < Rows(); row++) {
    const int top = Top(row);
    const QRect r(oc.left(), top, oc.width(), rh);
    const int pi = PluginAt(row);
    if (pi < 0) {
      // "••• Behind More": a band in the grey of a grouped table, no grip.
      QPainterPath band;
      band.addRect(QRectF(r));
      p.save();
      QPainterPath cardPath;
      cardPath.addRoundedRect(QRectF(oc), kRadius, kRadius);
      p.setClipPath(cardPath);
      p.fillRect(r, fill);
      p.restore();
      p.setPen(Qt::NoPen);
      p.setBrush(grey);
      for (int k = 0; k < 3; k++) p.drawEllipse(QPointF(r.left() + 16 + 4 + k * 10, r.center().y()), 3.5, 3.5);
      p.setFont(body);
      p.setPen(grey);
      p.drawText(QRect(r.left() + 16 + is + 14, r.top(), r.width() - 60 - is, rh),
                 Qt::AlignLeft | Qt::AlignVCenter, Tr("Behind More", "Achter Meer"));
    } else if (pi != m_drag) {
      drawPlugin(pi, top, false);
    }
    if (row < Rows() - 1) {
      p.setPen(QPen(line, 0.5));
      p.drawLine(QPointF(oc.left() + 16 + is + 14, r.bottom() + 0.5), QPointF(oc.right(), r.bottom() + 0.5));
    }
  }
  if (m_drag >= 0) {
    const int top = std::clamp(m_dragY - m_grab, oc.top(), oc.bottom() - rh);
    drawPlugin(m_drag, top, true);
  }
}

void EditView::mousePressEvent(QMouseEvent* e) {
  const QPoint pos = e->position().toPoint();
  m_press = pos;
  m_pressed = true;
  const QRect oc = CardRect(OrderTop(), Rows() * RowH());
  if (oc.contains(pos) && pos.x() >= width() - kGrip) {
    const int row = (pos.y() - OrderTop()) / RowH();
    const int pi = row >= 0 && row < Rows() ? PluginAt(row) : -1;
    if (pi >= 0 && m_plugins.size() > 1) {
      m_drag = pi;
      m_dragY = pos.y();
      m_grab = pos.y() - Top(RowOf(pi));
      update();
    }
  }
  e->accept();
}

void EditView::mouseMoveEvent(QMouseEvent* e) {
  if (m_drag < 0) return;
  m_dragY = e->position().toPoint().y();
  // The row moves to where its middle is now; the "Behind More" row stays after the
  // first m_direct plugins.
  const int mid = m_dragY - m_grab + RowH() / 2;
  int row = std::clamp((mid - OrderTop()) / RowH(), 0, Rows() - 1);
  int to = row <= m_direct ? std::min(row, m_direct) : row - 1;
  if (row == m_direct && RowOf(m_drag) > m_direct) to = m_direct;  // up across the band
  else if (row == m_direct) to = m_direct - 1;                       // down across the band
  to = std::clamp(to, 0, (int)m_plugins.size() - 1);
  if (to != m_drag) {
    auto item = m_plugins[m_drag];
    m_plugins.erase(m_plugins.begin() + m_drag);
    m_plugins.insert(m_plugins.begin() + to, item);
    m_drag = to;
  }
  update();
}

void EditView::mouseReleaseEvent(QMouseEvent* e) {
  const QPoint pos = e->position().toPoint();
  if (m_drag >= 0) {
    m_drag = -1;
    Save();
    update();
    return;
  }
  if (!m_pressed || (pos - m_press).manhattanLength() > 12) return;
  m_pressed = false;
  if (MinusRect().contains(pos) && m_direct > 0) {
    m_direct--;
    Save();
  } else if (PlusRect().contains(pos) && m_direct < (int)m_plugins.size()) {
    m_direct++;
    Save();
  }
  update();
}

// A wx panel holding the view, as high as the view's content.
wxWindow* MakePanel(wxWindow* parent) {
  auto* panel = new wxPanel(parent, wxID_ANY);
  panel->SetName("ocpnios_toolbar_edit");
  QWidget* host = panel->GetHandle();
  if (!host) return panel;
  host->setAutoFillBackground(false);
  auto* view = new EditView(host, nullptr);
  const int h = view->ContentHeight();
  panel->SetMinSize(wxSize(300, h));
  view->setGeometry(0, 0, std::max(300, host->width()), h);
  view->show();
  panel->Bind(wxEVT_SIZE, [panel, view](wxSizeEvent& e) {
    e.Skip();
    if (QWidget* host = panel->GetHandle()) view->setGeometry(0, 0, host->width(), view->ContentHeight());
  });
  return panel;
}

}  // namespace

// Settings > Plugins > Toolbar (plugin_rows_ios.cpp): the view as part of a page.
void ocpnios_ToolbarEditorInto(wxWindow* page, wxSizer* into) {
  if (!page || !into) return;
  into->Add(MakePanel(page), 0, wxEXPAND | wxTOP, 8);
}

// A long press on the toolbar (toolbar_ios.cpp): the view as a sheet with Done.
void ocpnios_ShowToolbarEditor() {
  wxWindow* top = gFrame;
  if (!top) return;
  wxDialog dlg(top, wxID_ANY, ocpnios_Tr("Toolbar", "Werkbalk"));
  auto* root = new wxBoxSizer(wxVERTICAL);
  root->Add(MakePanel(&dlg), 0, wxEXPAND | wxBOTTOM, 16);
  dlg.SetSizerAndFit(root);
  dlg.ShowModal();
}

#endif  // __OCPN__IOS__
