// iOS: chart information for a key of the chart bar (piano), after a long press.
//
// The desktop shows a tooltip-like window (ChInfoWin) while the mouse is over a key. On
// iOS a long press on a key opens an iOS popover (iPad) that becomes a sheet on the iPhone
// (design kaartbalk-info-14, Xander 7 Dec 2026). A tap still chooses the chart.
//
// One chart: name, type and scale, edition. With "Show extended chart bar information"
// also datum, depth units, projection, ID and the file as Files shows it. A key with a
// group of charts (CM93, a quilt of cells): the number of charts and the scale; extended
// adds up to 4 files and "+ N".
//
// The core calls ocpnios_ChartBarInfo from ChartCanvas::HandlePianoRollover (model/
// ios_hooks.h). The sheet itself is in chart_info_sheet.mm.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <wx/wx.h>
#include <wx/filename.h>

#include "model/config_vars.h"
#include "model/gui_vars.h"  // g_bChartBarEx
#include "chartbase.h"
#include "chartdb.h"
#include "chcanv.h"
#include "piano.h"

#include <QRect>
#include <QString>
#include <QStringList>
#include <QWidget>

#ifdef __OCPN__IOS__

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_DisplayPath(const wxString& path);  // display_path.cpp
void ocpnios_ShowChartInfoSheet(const QString& title, const QString& subtitle,
                                const QStringList& rows, const QString& footer,
                                const QRect& anchor);  // chart_info_sheet.mm

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

wxString TypeWord(const ChartTableEntry& cte) {
  switch (cte.GetChartType()) {
    case CHART_TYPE_S57: return "ENC";
    case CHART_TYPE_CM93:
    case CHART_TYPE_CM93COMP: return "CM93";
    case CHART_TYPE_MBTILES: return "MBTiles";
    case CHART_TYPE_KAP:
    case CHART_TYPE_GEO: return ocpnios_Tr("Raster chart", "Rasterkaart");
    case CHART_TYPE_PLUGIN: {
      const wxString p = cte.GetFullSystemPath().Lower();
      if (p.EndsWith(".oesu") || p.EndsWith(".oesenc") || p.EndsWith(".oernc") ||
          p.EndsWith(".oeevc"))
        return "o-charts";
      return ocpnios_Tr("Plugin chart", "Pluginkaart");
    }
    default: return ocpnios_Tr("Chart", "Kaart");
  }
}

wxString ScaleText(int scale) {
  wxString s = wxString::Format("%d", scale);
  // Thousands with a thin space, as the scale box does not; readable either way.
  for (int i = (int)s.Length() - 3; i > 0; i -= 3) s.insert(i, " ");
  return "1:" + s;
}

wxString ProjectionWord(int p) {
  switch (p) {
    case PROJECTION_MERCATOR: return _("Mercator");
    case PROJECTION_TRANSVERSE_MERCATOR: return _("Transverse Mercator");
    case PROJECTION_POLYCONIC: return _("Polyconic");
    case PROJECTION_WEB_MERCATOR: return _("Web Mercator (EPSG:3857)");
    default: return _("Unknown");
  }
}

// Label and value, one string each, for the sheet's rows.
void Row(QStringList& rows, const wxString& label, const wxString& value) {
  wxString v = value;
  if (v.Trim().Trim(false).IsEmpty()) return;
  rows << Q(label) << Q(value);
}

}  // namespace

void ocpnios_ChartBarInfo(ChartCanvas* cc, int key, const std::vector<int>& db_indexes,
                          int scale) {
  if (!cc || !ChartData || db_indexes.empty()) return;
  QWidget* view = cc->GetHandle();
  Piano* piano = cc->GetPiano();
  if (!view || !piano) return;

  // The key in global points: the piano works in physical pixels.
  const double sf = cc->GetContentScaleFactor() > 0 ? cc->GetContentScaleFactor() : 1;
  const wxPoint o = piano->GetKeyOrigin(key);
  const int nKeys = std::max(1, piano->GetnKeys());
  const int keyW = piano->GetWidth() / nKeys;
  const int top = cc->GetCanvasHeight() - piano->GetHeight();
  const QPoint g = view->mapToGlobal(QPoint(0, 0));
  const QRect anchor(g.x() + int(o.x / sf), g.y() + int(top / sf),
                     std::max(1, int(keyW / sf)), std::max(1, int(piano->GetHeight() / sf)));

  QStringList rows;
  wxString title, subtitle, footer;
  if (db_indexes.size() == 1) {
    const int db = db_indexes[0];
    const ChartTableEntry& cte = ChartData->GetChartTableEntry(db);
    // As the desktop: only a chart that is in the cache is opened, for the rest the
    // database entry is enough.
    ChartBase* pc = nullptr;
    // CM93 is one composite chart for the whole world: its database entry has no name
    // and a placeholder scale (1:100 000 000). On its key it is always the chart on
    // screen, so open it for the scale of the cell shown.
    const bool cm93 = cte.GetChartType() == CHART_TYPE_CM93COMP;
    if ((cm93 || ChartData->IsChartInCache(db)) && ChartData->IsValid())
      pc = ChartData->OpenChartFromDBAndLock(db, FULL_INIT);
    int sc = pc ? pc->GetNativeScale() : cte.GetScale();
    if (cm93 && sc >= 100000000) sc = scale > 0 && scale < 100000000 ? scale : 0;
    if (cm93)
      title = "CM93";
    else if (pc)
      title = pc->GetName();
    if (title.Trim().Trim(false).IsEmpty())
      title = wxFileName(cte.GetFullSystemPath()).GetName();
    if (sc > 0) subtitle = TypeWord(cte) + wxString::FromUTF8(" · ") + ScaleText(sc);
    Row(rows, ocpnios_Tr("Type", "Type"), TypeWord(cte));
    if (sc > 0) Row(rows, _("Scale"), ScaleText(sc));
    if (pc) {
      wxString ed = pc->GetSE();
      const wxDateTime d = pc->GetEditionDate();
      if (d.IsValid()) ed += (ed.IsEmpty() ? "" : wxString::FromUTF8(" · ")) + d.FormatISODate();
      Row(rows, ocpnios_Tr("Edition", "Editie"), ed);
    }
    if (g_bChartBarEx) {
      if (pc) {
        Row(rows, ocpnios_Tr("Datum", "Datum"), pc->GetDatumString());
        Row(rows, ocpnios_Tr("Depths", "Dieptes"), pc->GetDepthUnits());
      }
      Row(rows, ocpnios_Tr("Projection", "Projectie"),
          ProjectionWord(cte.GetChartProjectionType()));
      if (pc) Row(rows, "ID", pc->GetID());
      Row(rows, ocpnios_Tr("File", "Bestand"), ocpnios_DisplayPath(cte.GetFullSystemPath()));
    }
    if (pc) ChartData->UnLockCacheChart(db);
  } else {
    const int n = (int)db_indexes.size();
    title = wxString::Format(ocpnios_Tr("%d charts", "%d kaarten"), n);
    const ChartTableEntry& first = ChartData->GetChartTableEntry(db_indexes[0]);
    subtitle = TypeWord(first) + wxString::FromUTF8(" · ") + ScaleText(scale);
    Row(rows, _("Scale"), ScaleText(scale));
    footer = ocpnios_Tr("Zoom in for more", "Zoom in voor meer");
    if (g_bChartBarEx) {
      const int shown = std::min(n, 4);
      for (int i = 0; i < shown; ++i)
        Row(rows, i == 0 ? ocpnios_Tr("Files", "Bestanden") : wxString(""),
            ocpnios_DisplayPath(ChartData->GetChartTableEntry(db_indexes[i]).GetFullSystemPath()));
      if (n > shown) Row(rows, "", wxString::Format("+ %d", n - shown));
    }
  }
  ocpnios_ShowChartInfoSheet(Q(title), Q(subtitle), rows, Q(footer), anchor);
  // The sheet takes the touch, so the piano never sees the finger lift and would keep
  // this key as "hovered": the next long press on the same key would do nothing.
  piano->ResetRollover();
}

#endif  // __OCPN__IOS__
