// iOS: the chart bar (piano) only while there is a choice, i.e. more than one chart at
// the current position (HIG review 26 Nov 2026, round 2; Xander's choice). With a single
// chart the bar only took space at the bottom of the chart.
//
// Without a core change: the user's own choice ("Show chart bar" in Options) is kept in
// /Settings/iOS/ChartBarWanted; g_bShowChartBar follows that choice and the chart count.
// A change of g_bShowChartBar that this file did not make came from the user and
// becomes the new choice. Called once a second (status_panel.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <set>

#include <wx/wx.h>

#include <cmath>

#include "model/config_vars.h"
#include "model/ios_hooks.h"  // ocpnios_ChartBarKeyText, ocpnios_ChartBarKeyHeight
#include "chartbase.h"        // CHART_TYPE_*, CHART_FAMILY_*
#include "chartdb.h"
#include "chcanv.h"
#include "color_handler.h"  // GetGlobalColor
#include "color_scheme.h"     // ocpnios_UiLook
#include "navutil.h"  // pConfig
#include "ocpn_frame.h"
#include "ocpndc.h"
#include "piano.h"
#include "quilt.h"

#ifdef __OCPN__IOS__

namespace {

int s_set = -1;      // value of g_bShowChartBar this file set last; -1 = none yet
int s_wanted = -1;   // the user's choice

void SaveWanted() {
  if (!pConfig) return;
  const wxString old = pConfig->GetPath();
  pConfig->SetPath("/Settings/iOS");
  pConfig->Write("ChartBarWanted", (long)s_wanted);
  pConfig->SetPath(old);
  pConfig->Flush();
}

int ChartsHere(ChartCanvas* cc) {
  if (!cc) return 0;
  if (cc->GetQuiltMode()) return (int)cc->GetQuiltExtendedStackdbIndexArray().size();
  ChartStack* st = cc->GetpCurrentStack();
  return st ? st->nEntry : 0;
}

}  // namespace

// MBTiles shown by default (B-23, Xander 8 Dec 2026: "A, en C moet ook blijven werken").
// The core hides an MBTiles set until its chart bar key is tapped (it goes on the no-show
// list unless it is on the yes-show list). Every set goes on the yes-show list of each
// canvas, so it shows under the vector charts (ocpnios_MbTilesClip); a tap on its key
// still takes it off and puts it back, as on the desktop.
// A set the core drew before this tick is already on the no-show list: it comes off once.
void ocpnios_MbTilesShown() {
  if (!ChartData || ChartData->IsBusy()) return;
  const int n = ChartData->GetChartTableEntries();
  for (unsigned c = 0; c < g_canvasArray.GetCount(); c++) {
    ChartCanvas* cc = g_canvasArray.Item(c);
    if (!cc) continue;
    for (int i = 0; i < n; i++) {
      if (ChartData->GetDBChartType(i) != CHART_TYPE_MBTILES) continue;
      if (cc->IsTileOverlayIndexInYesShow(i)) continue;
      cc->m_tile_yesshow_index_array.push_back(i);
      auto& no = cc->m_tile_noshow_index_array;
      no.erase(std::remove(no.begin(), no.end(), i), no.end());
    }
  }
}

// The MBTiles go under the vector charts: the area the vector charts of the quilt cover
// is taken out of the MBTiles' clip region (core hook in ChartMbTiles::
// RenderRegionViewOnGL). CM93 is left in: it covers the whole world and would hide the
// MBTiles everywhere. The core does not call this for an overlay set (sea marks and the
// like), which lies on top of the vector charts.
void ocpnios_MbTilesClip(const ViewPort& vpoint, LLRegion& region) {
  if (!gFrame || !ChartData) return;
  ChartCanvas* cc = gFrame->GetPrimaryCanvas();
  if (!cc || !cc->GetQuiltMode()) return;
  ViewPort vp = vpoint;
  LLRegion vector;
  for (int db : cc->GetQuiltIndexArray()) {
    if (db < 0 || db >= ChartData->GetChartTableEntries()) continue;
    const ChartTableEntry& cte = ChartData->GetChartTableEntry(db);
    if (cte.GetChartFamily() != CHART_FAMILY_VECTOR) continue;
    if (cte.GetChartType() == CHART_TYPE_CM93 || cte.GetChartType() == CHART_TYPE_CM93COMP)
      continue;
    // Only a cell that is loaded and ready to draw: while it still loads, the MBTiles
    // stay under it, or its area was empty blue until it was ready (OCI-71).
    if (!ChartData->IsChartInCache(db)) continue;
    vector.Union(Quilt::GetChartQuiltRegion(cte, vp));
  }
  if (!vector.Empty()) region.Subtract(vector);
}

// The user's choice, -1 while not known yet (options_ios.cpp shows it in Options).
int ocpnios_ChartBarWanted() { return s_wanted; }
void ocpnios_ChartBarTick();

// Set the user's choice (chart display options, canvas_ios.cpp) and apply it now.
void ocpnios_ChartBarSetWanted(bool wanted) {
  s_wanted = wanted ? 1 : 0;
  SaveWanted();
  ocpnios_ChartBarTick();
}

void ocpnios_ChartBarTick() {
  if (!gFrame || !pConfig) return;
  ChartCanvas* cc = gFrame->GetPrimaryCanvas();
  if (!cc) return;
  ocpnios_MbTilesShown();
  if (s_wanted < 0) {
    const wxString old = pConfig->GetPath();
    pConfig->SetPath("/Settings/iOS");
    long w = -1;
    pConfig->Read("ChartBarWanted", &w, -1L);
    pConfig->SetPath(old);
    // No stored choice yet: the bar is on. Taking g_bShowChartBar here lost the choice,
    // because this tick hides the bar at a single chart and the config then keeps
    // ShowChartBar=0 (B-45). Store it at once so the next start reads it.
    if (w < 0) {
      s_wanted = 1;
      SaveWanted();
    } else {
      s_wanted = (int)w;
    }
  }
  // Changed elsewhere (Options, plugin API): that is the user's choice now.
  if (s_set >= 0 && (int)g_bShowChartBar != s_set) {
    s_wanted = g_bShowChartBar ? 1 : 0;
    SaveWanted();
  }
  const bool show = s_wanted == 1 && ChartsHere(cc) > 1;
  if (g_bShowChartBar != show) gFrame->ToggleChartBar(cc);
  s_set = g_bShowChartBar ? 1 : 0;
}

// Text in the chart bar keys (B-27, Xander 8 Dec 2026): none, the chart type (ENC, RNC,
// CM93, MBT), or the type with the scale under it ("ENC" over "1:22k"). Upstream draws the
// keys as coloured bars only; the colour tells the kind of chart. The type is the default.
// Kept in /Settings/iOS/ChartBarText (0 none, 1 type, 2 type and scale).
namespace {

int s_barText = -1;

int BarText() {
  if (s_barText < 0) {
    long v = 1;
    if (pConfig) {
      const wxString old = pConfig->GetPath();
      pConfig->SetPath("/Settings/iOS");
      pConfig->Read("ChartBarText", &v, 1L);
      pConfig->SetPath(old);
    }
    s_barText = (v >= 0 && v <= 2) ? (int)v : 1;
  }
  return s_barText;
}

wxString TypeText(int family, int type) {
  if (type == CHART_TYPE_CM93 || type == CHART_TYPE_CM93COMP) return "CM93";
  if (type == CHART_TYPE_MBTILES) return "MBT";
  if (family == CHART_FAMILY_VECTOR) return "ENC";
  return "RNC";
}

// 1:22k, 1:350k, 1:1M, 1:1.5M.
wxString ScaleText(int scale) {
  if (scale <= 0) return wxEmptyString;
  if (scale < 1000) return wxString::Format("1:%d", scale);
  if (scale < 999500) return wxString::Format("1:%dk", (int)std::lround(scale / 1000.0));
  const double m = std::round(scale / 100000.0) / 10.0;
  return m == std::floor(m) ? wxString::Format("1:%dM", (int)m) : wxString::Format("1:%.1fM", m);
}

// The colour under the text, as Piano::SetColorScheme and DrawGLSL pick it. An eclipsed
// key (all its charts hidden under others) is filled with the bar background inside a
// thin edge in the key colour.
wxColour KeyColour(int family, int type, bool active, bool eclipsed) {
  if (eclipsed) return GetGlobalColor("UIBDR");
  const char* name;
  if (type == CHART_TYPE_CM93 || type == CHART_TYPE_CM93COMP) name = active ? "YELO1" : "YELO2";
  else if (type == CHART_TYPE_MBTILES) name = active ? "VIO02" : "VIO01";
  else if (family == CHART_FAMILY_VECTOR) name = active ? "GREEN1" : "GREEN2";
  else name = active ? "BLUE1" : "BLUE2";
  return GetGlobalColor(name);
}

double Luminance(const wxColour& c) {
  auto lin = [](int v) {
    const double s = v / 255.0;
    return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * lin(c.Red()) + 0.7152 * lin(c.Green()) + 0.0722 * lin(c.Blue());
}

double Contrast(const wxColour& a, const wxColour& b) {
  const double la = Luminance(a), lb = Luminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Dark or light text, whichever stands out more from the key. The light text is red at
// dusk and night, as on the rest of the chart then. A fixed red was hardly readable on
// the green keys at dusk (contrast 1.5) and night (2.0).
wxColour TextColour(int family, int type, bool active, bool eclipsed) {
  const wxColour key = KeyColour(family, type, active, eclipsed);
  wxColour dark(0, 0, 0), light(255, 255, 255);
  switch (ocpnios_UiLook()) {
    case kUiNight: light = wxColour(235, 110, 110); break;
    case kUiDusk: light = wxColour(245, 150, 150); break;
    default: dark = wxColour(20, 20, 20); break;
  }
  return Contrast(dark, key) >= Contrast(light, key) ? dark : light;
}

wxFont KeyFont(int px, bool bold) {
  wxFont f(wxFontInfo(wxSize(0, std::max(px, 6))).Family(wxFONTFAMILY_SWISS));
  if (bold) f.SetWeight(wxFONTWEIGHT_SEMIBOLD);
  return f;
}

// One line centred in [x, x + w); smaller until it fits the width, false if it never does.
bool CentredLine(ocpnDC& dc, const wxString& s, int x, int w, int yMid, int px, bool bold,
                 const wxColour& c) {
  for (; px >= 7; px--) {
    dc.SetFont(KeyFont(px, bold));
    wxCoord tw = 0, th = 0;
    dc.GetTextExtent(s, &tw, &th);
    if (tw <= w - 4) {
      dc.SetTextForeground(c);
      dc.DrawText(s, x + (w - tw) / 2, yMid - th / 2);
      return true;
    }
  }
  return false;
}

}  // namespace

int ocpnios_ChartBarTextMode() { return BarText(); }

void ocpnios_SetChartBarTextMode(int mode) {
  if (mode < 0 || mode > 2 || mode == BarText()) return;
  s_barText = mode;
  if (pConfig) {
    const wxString old = pConfig->GetPath();
    pConfig->SetPath("/Settings/iOS");
    pConfig->Write("ChartBarText", (long)mode);
    pConfig->SetPath(old);
    pConfig->Flush();
  }
  // The bar is higher with two lines: format the keys again and lay out the chart.
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++) {
    ChartCanvas* cc = g_canvasArray.Item(i);
    if (!cc) continue;
    if (cc->GetPiano()) cc->GetPiano()->FormatKeys();
    cc->m_brepaint_piano = true;
    cc->ReloadVP();
    cc->Refresh(false);
  }
}

// The bar's height (piano.cpp GetHeight, without the home indicator strip): with the
// scale under the type it grows from about 32 to 46 pt, as in the mockup.
int ocpnios_ChartBarKeyHeight(int height) {
  return BarText() == 2 ? height * 46 / 32 : height;
}

// Called by Piano::DrawGLSL for each key after the keys are drawn; y is the top of the bar.
void ocpnios_ChartBarKeyText(ocpnDC& dc, const wxRect& key, int y, int family, int type,
                             int scale, bool active, bool eclipsed) {
  const int mode = BarText();
  if (mode == 0 || key.width < 8 || key.height < 8) return;
  const wxColour c = TextColour(family, type, active, eclipsed);
  const int top = y + key.y, h = key.height;
  const wxString tt = TypeText(family, type);
  if (mode == 2) {
    const wxString st = ScaleText(scale);
    // Both lines inside the inner frame of the active key (about 17 % of the height from
    // the top and the bottom): the type touched its top edge at 33 %.
    if (!st.empty() && CentredLine(dc, st, key.x, key.width, top + h * 69 / 100, h * 24 / 100,
                                   false, c)) {
      CentredLine(dc, tt, key.x, key.width, top + h * 39 / 100, h * 28 / 100, true, c);
      return;
    }
  }
  CentredLine(dc, tt, key.x, key.width, top + h / 2, h * 45 / 100, true, c);
}

// "Show chart outlines" in Options (options_ios.cpp). OpenCPN's Options only set
// g_bShowOutlines, which no chart canvas reads: each canvas draws its outlines by its own
// setting (the switch in the chart display panel), so the switch in Settings did nothing
// (TestFlight feedback #6). Shown and set here as the canvas setting, which the config
// keeps per canvas (canvasShowOutlines).
bool ocpnios_ChartOutlines() {
  ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
  return cc ? cc->GetShowOutlines() : g_bShowOutlines;
}

void ocpnios_SetChartOutlines(bool show) {
  g_bShowOutlines = show;
  for (unsigned int i = 0; i < g_canvasArray.GetCount(); i++) {
    ChartCanvas* cc = g_canvasArray.Item(i);
    if (!cc) continue;
    cc->SetShowOutlines(show);
    cc->Refresh(false);
  }
}

// The same chart folder twice in the list (B-46): after a reinstall the data container
// gets a new path, and two entries that differed only in the old container's UUID were
// both mapped onto the current one (ocpnios_MapContainerChartDir, plugins_ios.cpp), so
// "My charts" showed the folder twice. Called once at startup, after the chart database
// was loaded: keeps the first entry of each folder and writes the list back.
void ocpnios_DedupeChartDirs() {
  if (!ChartData || !pConfig) return;
  auto norm = [](const wxString& p) {
    char buf[PATH_MAX];
    wxString r = realpath(p.utf8_str(), buf) ? wxString::FromUTF8(buf) : p;
    while (r.length() > 1 && r.EndsWith("/")) r.RemoveLast();
    return r;
  };
  ArrayOfCDI& dirs = ChartData->GetChartDirArray();
  ArrayOfCDI kept;
  std::set<wxString> seen;
  for (size_t i = 0; i < dirs.GetCount(); i++)
    if (seen.insert(norm(dirs[i].fullpath)).second) kept.Add(dirs[i]);
  if (kept.GetCount() == dirs.GetCount()) return;
  wxLogMessage("ocpnios charts: %d duplicate chart folder(s) removed",
               (int)(dirs.GetCount() - kept.GetCount()));
  ChartData->SetChartDirArray(kept);
  pConfig->UpdateChartDirs(kept);
}

#endif  // __OCPN__IOS__
