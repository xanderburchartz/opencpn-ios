// Paste in the chart's menu (OCI-166). OpenCPN read the clipboard each time the menu opened,
// to offer "Paste Waypoint", "Paste Route" or "Paste Track"; iOS then asked the user for
// permission on every long press when another app or device had copied something. On iOS the
// menu has one line Paste, and the clipboard is read when that line is chosen.
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gl_headers.h"  // Must come before anything using GL stuff

#include <wx/intl.h>
#include <wx/log.h>
#include <wx/menu.h>
#include <wx/weakref.h>

#include <QApplication>
#include <QTimer>

#include "chcanv.h"
#include "gui_lib.h"  // OCPNMessageBox
#include "kml.h"
#include "ocpn_frame.h"

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

namespace {

// A route copied as KML has its points and a line, so it can be pasted as a route or as a
// track: the same two choices OpenCPN has in its menu.
void AskRouteOrTrack(ChartCanvas* cc) {
  wxMenu menu;
  const int route = wxWindow::NewControlId(), track = wxWindow::NewControlId();
  menu.Append(route, _("Paste Route"));
  menu.Append(track, _("Paste Track"));
  const int id = cc->GetPopupMenuSelectionFromUser(menu);
  if (id == route) pupHandler_PasteRoute();
  if (id == track) pupHandler_PasteTrack();
}

}  // namespace

void ocpnios_PasteOnChart(ChartCanvas* cc) {
  int what = KML_PASTE_INVALID;
  {
    Kml kml;
    what = kml.ParsePasteBuffer();
  }
  wxLogMessage("ocpnios paste: kind %d", what);
  switch (what) {
    case KML_PASTE_WAYPOINT: return pupHandler_PasteWaypoint();
    case KML_PASTE_ROUTE: return pupHandler_PasteRoute();
    case KML_PASTE_TRACK: return pupHandler_PasteTrack();
    case KML_PASTE_ROUTE_TRACK: {
      // After the chart's own menu has closed.
      wxWeakRef<ChartCanvas> wc(cc);
      QTimer::singleShot(0, qApp, [wc]() { if (wc) AskRouteOrTrack(wc); });
      return;
    }
    default:
      OCPNMessageBox(gFrame,
                     ocpnios_Tr("No waypoint, route or track on the clipboard.",
                                "Geen routepunt, route of track op het klembord."),
                     "OpenCPN", wxOK);
  }
}
