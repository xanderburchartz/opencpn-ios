// The plugins on the iOS toolbar (B-22): shared by toolbar_ios.cpp, which places them, and
// toolbar_edit_ios.cpp, the Toolbar page that sets their order and how many are on the bar.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <vector>

#include <QImage>
#include <QString>

#include <wx/string.h>

struct ocpnios_ToolbarPlugin {
  wxString key;   // the plugin's file name, as kept in /Settings/iOS/ToolbarOrder
  QString label;  // the tool tip of its (first) button
  QImage image;   // OpenCPN's icon of that button
};

// The plugins that are on and have a toolbar button, in the user's order.
std::vector<ocpnios_ToolbarPlugin> ocpnios_ToolbarPlugins();
// How many of them are on the bar itself; the others are behind "•••".
int ocpnios_ToolbarDirect();
void ocpnios_SetToolbarLayout(const std::vector<wxString>& order, int direct);
// The Toolbar page as a sheet (a long press on the toolbar).
void ocpnios_ShowToolbarEditor();
