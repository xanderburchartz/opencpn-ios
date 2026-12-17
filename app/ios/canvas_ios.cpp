// iOS parts of the chart canvas and its option dialog: pinch zoom, drag inertia
// limits, zoom/pan limits at the poles, Retina scale of the canvas and compass,
// redraw of newly covered chart area, and the extra Chart Options toggles.
// These are members of ChartCanvas (gui/include/gui/chcanv.h) and CanvasOptions
// (gui/include/gui/canvas_options.h); they live here so that gui/src/chcanv.cpp
// and gui/src/canvas_options.cpp only carry the hooks that call them.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <cmath>
#include <map>

#include <wx/wx.h>
#include <wx/checkbox.h>

#include "model/ais_state_vars.h"
#include "model/config_vars.h"
#include "model/georef.h"
#include "model/gui_vars.h"

#include "canvas_options.h"
#include "chart_ctx_factory.h"
#include "chartdb.h"
#include "chcanv.h"
#include "compass.h"
#include "gl_chart_canvas.h"
#include "notification_manager_gui.h"
#include "ocpn_frame.h"
#include "quilt.h"
#include "s52plib.h"
#include "styles.h"

#ifdef __OCPN__IOS__

#include <QPoint>
#include <QWidget>

// ---------------------------------------------------------------------------
// ChartCanvas
// ---------------------------------------------------------------------------

void ChartCanvas::IosOnZoom(wxZoomGestureEvent &event) {
  // iOS: pinch zoom. Begin and end come from app/ios/pinch_zoom.cpp (ID 0x51A7).
  // Factors during the gesture can come from either source: the touch filter sends
  // them itself when it receives the touches, otherwise wxQt does (QPinchGesture).
  // Both are cumulative from the start; we zoom by the change relative to the
  // previous event, so duplicate events (same factor) do nothing and the base of the
  // factor does not matter. Each step is clamped to 0.5..2.
  // No panning: the positions of the two sources use different coordinate systems.
  static double s_lastPinchFactor = -1.0;
  static bool s_inPinch = false;
  const bool ours = event.GetId() == 0x51A7;
  if (ours && (event.IsGestureStart() || event.IsGestureEnd())) {
    s_inPinch = event.IsGestureStart();
    s_lastPinchFactor = s_inPinch ? 1.0 : -1.0;
    // Stop running motions: smooth zoom/pan, the jump animation after the own-ship
    // button and drag inertia. Otherwise they reset the scale or position or move
    // the chart away.
    StopMovement();
    if (m_animationActive) {
      m_easeTimer.Stop();
      m_animationActive = false;
    }
    m_chart_drag_inertia_timer.Stop();
    m_chart_drag_inertia_active = false;
    m_bChartDragging = false;
    m_drag_vec_x.clear();
    m_drag_vec_y.clear();
    m_drag_vec_t.clear();
    m_iosPinchSeen = true;
    return;
  }
  if (!s_inPinch || event.IsGestureStart() || event.IsGestureEnd()) return;

  double factor = event.GetZoomFactor();
  if (!std::isfinite(factor) || factor <= 0 || s_lastPinchFactor <= 0) return;
  double step = factor / s_lastPinchFactor;
  s_lastPinchFactor = factor;
  if (!std::isfinite(step) || step <= 0) return;
  step = wxMax(0.5, wxMin(2.0, step));
  if (fabs(step - 1.0) < 0.005) return;
  // Zoom directly: with "smooth zoom" ZoomCanvas lagged behind the gestures.
  DoZoomCanvas(step, false);
}

// Called from StartChartDragInertia() with the summed sample time; returns true
// when no inertia must be applied (the caller then returns).
bool ChartCanvas::IosClampDragTime(size_t n_vel, double &tacc) {
  // iOS: the timestamps are processing times, not touch times. While the main
  // thread is busy drawing, motion events arrive back to back and the velocity
  // becomes far too high (the chart flew across half the globe). Therefore count
  // no sample as shorter than one display frame (8 ms at 120 Hz), and cap the
  // velocity at 3000 points/s (IosCapDragVelocity).
  const double ocpnios_tmin = n_vel * 0.008;
  if (tacc > 0 && tacc < ocpnios_tmin) tacc = ocpnios_tmin;
  // iOS: with tacc == 0 (all samples in the same ms, or no samples, e.g. after a
  // pinch) the velocity became infinite, followed by wxRound asserts and the chart
  // at an unusable position. Never apply inertia after a pinch.
  if (!(tacc > 0) || m_iosPinchSeen) {
    m_iosPinchSeen = false;
    m_drag_vec_x.clear();
    m_drag_vec_y.clear();
    m_drag_vec_t.clear();
    return true;
  }
  return false;
}

void ChartCanvas::IosCapDragVelocity(size_t n_vel, double tacc) {
  const double vmax = 3000.0 * m_displayScale;  // pixels per second
  const double v = std::hypot(m_chart_drag_velocity_x, m_chart_drag_velocity_y);
  if (std::isfinite(v) && v > vmax) {
    m_chart_drag_velocity_x *= vmax / v;
    m_chart_drag_velocity_y *= vmax / v;
  }
  wxLogMessage("iOS: inertia n=%d t=%.3fs v=%.0f px/s (capped %.0f)",
               (int)n_vel, tacc, v, std::hypot(m_chart_drag_velocity_x,
                                                m_chart_drag_velocity_y));
}

// Called at the start of SetViewPoint(); adjusts its lat and scale_ppm arguments.
void ChartCanvas::IosClampViewPoint(double &lat, double &scale_ppm,
                                    int projection) {
  // iOS: the S52 library sizes symbols, lines and soundings in pixels per mm, but
  // with OpenGL the chart is drawn in device pixels (Retina: 2x or 3x the points
  // that SetDisplaySizeMM counts). Buoys came out at a third of their size
  // (TestFlight feedback, iPhone 13 mini). Give the library device pixels per mm.
  // Checked here because SetDisplaySizeMM (startup, Options) sets it back.
  //
  // The library also estimates the display width in mm, as display width / ppmm /
  // its display scale. With the device pixels per mm above that came out at about a
  // ninth of the real width, and light rings are capped at a tenth of it: the ring
  // round a light was 1-2 mm (B-30). Give it a width that comes out at the real
  // width, at most 100 mm: below 100 mm buoys and soundings are sized the same
  // (the library takes at least 100 there), so only the ring changes. The library's
  // display scale is set first (as s57chart does before each render), so the
  // estimate does not depend on whether a chart was drawn yet.
  if (ps52plib && m_pix_per_mm > 0) {
    const double want = m_pix_per_mm * m_displayScale;
    const double cs = GetContentScaleFactor();
    const double width_mm = wxMin(m_display_size_mm, 100.0);
    const size_t width = (size_t)(width_mm * want * cs + 0.5);
    static size_t s_width = 0;
    const bool ppmm_changed = fabs(ps52plib->GetPPMM() - want) > 0.01;
    if (ppmm_changed || width != s_width) {
      ViewPort &vp = GetVP();
      ps52plib->SetVPointCompat(vp.pix_width, vp.pix_height, vp.view_scale_ppm,
                                vp.rotation, vp.clat, vp.clon, vp.chart_scale,
                                vp.rv_rect, vp.GetBBox(), vp.ref_scale, cs);
      ps52plib->SetDisplayWidth(width);
      ps52plib->SetPPMM(want);
      ps52plib->FlushSymbolCaches(ChartCtxFactory());
      s_width = width;
      wxLogMessage("iOS: S52 display %.0f mm (ppmm %.2f, scale %.1f)", width_mm, want, cs);
    }
  }
  // iOS: enforce the same zoom-out limit as in OnSize/DoZoomCanvas here too.
  // The startup scale comes from opencpn.conf; a saved scale beyond the limit let
  // the chart extend past the poles on the first swipe.
  if (m_canvas_width > 0 && m_canvas_height > 0) {
    double min_ppm = wxMax(m_canvas_width, m_canvas_height) /
                     (1.2 * WGS84_semimajor_axis_meters * PI);
    if (scale_ppm < min_ppm) scale_ppm = min_ppm;
    // Also don't pan past the poles: Mercator y goes to infinity there and Qt then
    // draws the basemap as a solid fill. Clamp the center so that the top and bottom
    // edges of the screen stay within 85 degrees.
    if (projection == PROJECTION_UNKNOWN || projection == PROJECTION_MERCATOR) {
      const double a = WGS84_semimajor_axis_meters;
      const double y_lim = a * log(tan(PI / 4 + (85.0 * PI / 180.0) / 2));
      const double half = (m_canvas_height / 2.0) / scale_ppm;
      double y = a * log(tan(PI / 4 + (lat * PI / 180.0) / 2));
      const double y_max = wxMax(0.0, y_lim - half);
      if (y > y_max) y = y_max;
      if (y < -y_max) y = -y_max;
      lat = (2 * atan(exp(y / a)) - PI / 2) * 180.0 / PI;
    }
  }
}

// Called from OnSize() after m_canvas_width/height are set.
void ChartCanvas::IosOnSizeScale() {
  // iOS: see the constructor; Retina only in the GL path.
  // Also reset to 1 when OpenGL is turned off; otherwise the Retina factor stayed
  // and the raster path used 3x the pixels (zoom jump, oversized text).
  m_displayScale = g_bopengl ? GetContentScaleFactor() : 1.0;
  // AIS symbols (ais.cpp AISSetMetrics) scale with the physical/logical pixel
  // ratio, which the core only sets on macOS. Without it, AIS targets on iOS
  // were drawn at 1/2 (iPad) or 1/3 (iPhone) of their size, while the own ship
  // does scale with the content scale factor (OCI-94).
  g_current_monitor_dip_px_ratio = m_displayScale;
  {
    // Recreate the embossed texts when the chart width changes (first size,
    // rotation): on iOS their size depends on the width.
    static int s_embossWidth = -1;
    if (m_canvas_width != s_embossWidth) {
      s_embossWidth = m_canvas_width;
      CreateDepthUnitEmbossMaps(m_cs);
      SetOverzoomFont();
      CreateOZEmbossMapData(m_cs);
    }
  }
}

// Called from OnPaint() after blitting the shifted cached chart and rendering the
// newly exposed update_region (locals of OnPaint passed in).
void ChartCanvas::IosRedrawNewCoverage(wxMemoryDC &temp_dc, ViewPort &svp,
                                       OCPNRegion &chart_get_region,
                                       OCPNRegion &update_region, int dx,
                                       int dy) {
  // iOS: the shifted old image is only usable if the chart coverage
  // is unchanged. If part of it was first not covered by a chart (black,
  // the world map is not in the cache) and now is, or the quilt was
  // empty then, that part stayed black or showed the old world map.
  // Redraw everything in that case.
  // An empty OCPNRegion counts as invalid (assert in Subtract),
  // so only subtract what is valid.
  m_pQuilt->ComputeRenderRegion(svp, chart_get_region);
  OCPNRegion diff = m_pQuilt->GetFullQuiltRenderedRegion();
  if (diff.IsOk() && !diff.IsEmpty()) {
    if (m_iosCacheRendered.IsOk()) {
      OCPNRegion old_r = m_iosCacheRendered;
      old_r.Offset(-dx, -dy);
      diff.Subtract(old_r);
    }
    if (update_region.IsOk()) diff.Subtract(update_region);
  }
  if (diff.IsOk() && !diff.IsEmpty()) {
    temp_dc.SelectObject(m_working_bm);
    m_pQuilt->RenderQuiltRegionViewOnDCNoText(temp_dc, svp, chart_get_region);
  }
}

// Called from UpdateGPSCompassStatusBox() before the compass is positioned.
void ChartCanvas::IosUpdateCompassScale(bool &b_update) {
  // iOS: the compass gets its size in the constructor, when the Retina factor of a
  // new chart canvas may still be 1 (5.14 recreates the canvas). The compass then
  // stayed at a third of its size, and at the top left on iPad. Set it again here
  // once the factor is known or has changed.
  if (g_bopengl && m_Compass) {
    const double cs = GetContentScaleFactor();
    if (cs != m_displayScale) {
      wxLogMessage("iOS: chart scale %.2f -> %.2f", m_displayScale, cs);
      m_displayScale = cs;
      VPoint.SetPixelScale(m_displayScale);
      // The window went to a screen with another scale: its size in points is the same, so no
      // size event comes, while the chart's size in pixels is another one (OCI-205).
      CallAfter([this] {
        SendSizeEvent();
        if (GetglCanvas()) GetglCanvas()->SendSizeEvent();
        Refresh();
      });
    }
    // After rotating the compass/GPS box stood partly off the right edge (TestFlight
    // build 4, iPhone Pro Max with the notification bell): its width (m_rect) came from
    // SetScaleFactor, while CreateBmp draws from backgrounds it keeps from an earlier
    // call. Rebuild the bitmap once per canvas size, so the width used for placing the
    // box below is the width that is drawn.
    static std::map<ChartCanvas *, wxSize> s_lastSize;
    const wxSize size = GetSize();
    if (s_lastSize[this] != size && cs == m_iosCompassScale) {
      s_lastSize[this] = size;
      m_Compass->UpdateStatus(true);
      if (m_notification_button) m_notification_button->UpdateStatus(true);
      b_update = true;
    }
    // Tap target: each icon (compass, GPS status, bell) at least 44 pt, as the HIG asks
    // (HIG review 26 Nov 2026, item 14: they were about 34 pt on iPhone). The icon
    // is the style's tool size times the scale factor, in pt (measured: tool 32, factor
    // 1.0 gave a 34 pt icon on iPhone).
    // Also when other code set the factor back to g_compass_scalefactor.
    ocpnStyle::Style *style = g_StyleManager ? g_StyleManager->GetCurrentStyle() : nullptr;
    const double tool = style ? style->GetToolSize().x : 0;
    const float scale =
        std::max(g_compass_scalefactor, tool > 0 ? float(44.0 / tool) : 0.0f);
    if (cs == m_iosCompassScale && std::fabs(m_Compass->GetScaleFactor() - scale) > 0.01)
      m_iosCompassScale = 0;
    if (cs != m_iosCompassScale) {
      m_iosCompassScale = cs;
      m_Compass->SetScaleFactor(scale);
      // The notification bell has the same problem; UpdateStatus(true) recreates
      // its (static) background at the new size.
      if (m_notification_button) {
        m_notification_button->SetScaleFactor(scale);
        m_notification_button->UpdateStatus(true);
      }
      b_update = true;
    }
  }
}

int ocpnios_ChartBarWanted();                // app/ios/chart_bar_ios.cpp
void ocpnios_ChartBarSetWanted(bool wanted);  // app/ios/chart_bar_ios.cpp

// ---------------------------------------------------------------------------
// CanvasOptions: toggles that were only in the menu bar, which iOS removes.
// ---------------------------------------------------------------------------

void CanvasOptions::IosRefreshControlValues(ChartCanvas *parentCanvas) {
  if (m_iosNavobjects) {
    m_iosNavobjects->SetValue(parentCanvas->m_bShowNavobjects);
    // The user's choice, not the momentary state: with one chart here the chart bar
    // is off without the user turning it off (chart_bar_ios.cpp).
    m_iosChartBar->SetValue(ocpnios_ChartBarWanted() >= 0 ? ocpnios_ChartBarWanted() == 1
                                                           : g_bShowChartBar);
    m_iosHideMoored->SetValue(g_bHideMoored);
    m_iosAISTracks->SetValue(g_bAISShowTracks);
    m_iosCPADialog->SetValue(g_bAIS_CPA_Alert);
    m_iosCPASound->SetValue(g_bAIS_CPA_Alert_Audio);
    m_iosCPASound->Enable(g_bAIS_CPA_Alert);
    m_iosCPAWarn->SetValue(g_bCPAWarn);
  }
}

void CanvasOptions::IosUpdateCanvasOptions(ChartCanvas *parentCanvas,
                                           bool &b_needRefresh) {
  // Same behavior as the menu items (MyFrame::OnToolLeftClick), without a menu bar.
  if (m_iosNavobjects) {
    if (m_iosNavobjects->GetValue() != parentCanvas->m_bShowNavobjects)
      gFrame->ToggleNavobjects(parentCanvas);
    if (ocpnios_ChartBarWanted() >= 0) {
      if (m_iosChartBar->GetValue() != (ocpnios_ChartBarWanted() == 1))
        ocpnios_ChartBarSetWanted(m_iosChartBar->GetValue());
    } else if (m_iosChartBar->GetValue() != g_bShowChartBar) {
      gFrame->ToggleChartBar(parentCanvas);
    }
    if (m_iosHideMoored->GetValue() != g_bHideMoored) {
      g_bHideMoored = m_iosHideMoored->GetValue();
      b_needRefresh = true;
    }
    if (m_iosAISTracks->GetValue() != g_bAISShowTracks) {
      g_bAISShowTracks = m_iosAISTracks->GetValue();
      b_needRefresh = true;
    }
    g_bAIS_CPA_Alert = m_iosCPADialog->GetValue();
    g_bAIS_CPA_Alert_Audio = m_iosCPASound->GetValue();
    if (m_iosCPAWarn->GetValue() != g_bCPAWarn) {
      // Like ChartCanvas::ToggleCPAWarn, but without a message dialog.
      g_bCPAWarn = m_iosCPAWarn->GetValue();
      g_bTCPA_Max = g_bCPAWarn;
      b_needRefresh = true;
    }
  }
}

// Trackpad or mouse wheel scroll over the chart (touch_ui.cpp): pan the chart by
// the scroll distance, as maps do on iPadOS. Qt delivers trackpad scrolling as
// wheel events with a pixel delta; OpenCPN would zoom one step per event.
// Returns false when the widget is not part of a chart canvas.
bool ocpnios_TrackpadPanChart(QWidget *w, const QPoint &delta) {
  wxWindow *ww = nullptr;
  for (QWidget *q = w; q && !ww; q = q->parentWidget())
    ww = wxWindow::QtRetrieveWindowPointer(q);
  for (wxWindow *p = ww; p; p = p->GetParent()) {
    if (p->IsTopLevel()) break;
    auto *cc = dynamic_cast<ChartCanvas *>(p);
    if (!cc) continue;
    if (!delta.isNull()) {
      const double s = cc->GetDisplayScale();
      cc->PanCanvas(-delta.x() * s, -delta.y() * s);
    }
    return true;
  }
  return false;
}

// The app went to a screen with another scale (app_window.mm). Nothing sends a size event: in
// points the chart is as large as it was. Without this it kept its old size in pixels until the
// one second timer saw the new scale: a small chart with black around it on a Retina screen.
// Drawn here and not at the next update, so no frame with the old size comes in between.
void ocpnios_ChartTakeScale() {
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++) {
    ChartCanvas *cc = g_canvasArray.Item(i);
    if (!cc || !g_bopengl || cc->GetDisplayScale() == cc->GetContentScaleFactor()) continue;
    cc->SendSizeEvent();  // OnSize: new scale, size in pixels and view
    if (cc->GetglCanvas()) cc->GetglCanvas()->GetHandle()->repaint();
  }
}

#endif  // __OCPN__IOS__
