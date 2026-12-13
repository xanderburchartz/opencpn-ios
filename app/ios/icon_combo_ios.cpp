// OCPNIconCombo for iOS (gui/include/gui/mark_info.h): wxOwnerDrawnComboBox does
// not work in wxQt, so the core declares a wxChoice (QComboBox) with a QIcon per
// item on iOS.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>

#include <wx/wx.h>
#include <wx/choice.h>

#include <QComboBox>
#include <QCoreApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>

#include "color_scheme.h"  // ocpnios_UiNight
#include "mark_info.h"

OCPNIconCombo::OCPNIconCombo(wxWindow* parent, wxWindowID id,
                             const wxString& value, const wxPoint& pos,
                             const wxSize& size, int n,
                             const wxString choices[], long style,
                             const wxValidator& validator, const wxString& name)
    : wxChoice(parent, id, pos, size, n, choices, 0, validator, name) {}

namespace {

// The icons are made for a light chart, most of them black: on the dark cards of dark mode,
// dusk and night they could not be seen (OCI-171). There they stand on a light plate, which
// the red filter (night_filter.cpp) dims with the rest at dusk and night.
QPixmap OnPlate(const QPixmap& icon) {
  if (!QCoreApplication::instance()->property("ocpnios_dark").toBool()) return icon;
  QPixmap out(icon.size());
  out.setDevicePixelRatio(icon.devicePixelRatio());
  out.fill(Qt::transparent);
  const QRectF r(QPointF(0, 0), QSizeF(icon.size()) / icon.devicePixelRatio());
  QPainter p(&out);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  p.setPen(Qt::NoPen);
  p.setBrush(ocpnios_UiNight() ? QColor(0x98, 0x98, 0x98) : QColor(0xc4, 0xc4, 0xc8));
  p.drawRoundedRect(r, r.height() * 0.2, r.height() * 0.2);
  const qreal m = r.height() * 0.1;
  p.drawPixmap(r.adjusted(m, m, -m, -m), icon, QRectF(icon.rect()));
  return out;
}

}  // namespace

int OCPNIconCombo::Append(const wxString& item, wxBitmap bmp) {
  int idx = wxChoice::Append(item);
  QComboBox* cb = GetQComboBox();
  if (cb && bmp.IsOk() && bmp.GetHandle()) {
    cb->setItemIcon(idx, QIcon(OnPlate(*bmp.GetHandle())));
    const int h = std::max(cb->iconSize().height(), bmp.GetHeight());
    cb->setIconSize(QSize(h, h));
  }
  return idx;
}

void OCPNIconCombo::Clear(void) { wxChoice::Clear(); }
