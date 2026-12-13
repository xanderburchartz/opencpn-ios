// A sheet that sets which fields a box shows and in what order (field_sheet_ios.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <vector>

#include <wx/bitmap.h>
#include <wx/string.h>

class wxWindow;
class wxPanel;

struct ocpnios_FieldItem {
  int id;
  wxString label;
  // The picture beside the name, as in the list it comes from (a Dashboard's dial or
  // text instrument share some names), or none.
  wxBitmap icon = wxBitmap();
};

// A row in a card of its own below the fields ("All Settings…", "Hide Panel").
struct ocpnios_FieldAction {
  wxString label;
  bool destructive = false;  // red text
  bool chevron = false;      // ">" on the right: it leads to another screen
  std::function<void()> run;
};

// A row with a switch, in a card of its own between the styles and the fields; it acts at
// once.
struct ocpnios_FieldSwitch {
  wxString label;
  bool on = false;
  std::function<void(bool on)> run;
  // A grey line under the name, asked again every second; empty: none.
  std::function<wxString()> note = nullptr;
};

struct ocpnios_FieldSheet {
  wxString title;
  std::vector<ocpnios_FieldItem> all;  // every field, in the order of "Not Shown"
  std::vector<int> shown;              // ids, in their order
  // Two labels for a segmented control at the top, or empty for none; `style` is the
  // chosen one (0 or 1). `styleHeader` is its section title (default "Style").
  std::vector<wxString> styles;
  int style = 0;
  wxString styleHeader;
  std::vector<ocpnios_FieldSwitch> switches;
  wxString switchHeader;
  std::vector<ocpnios_FieldAction> actions;
  // After every change: the shown ids in their order and the style.
  std::function<void(const std::vector<int>& shown, int style)> changed;
  std::function<void(int height)> resized;  // set by the sheet itself
};

// Shows the sheet and waits until it is closed (Done).
void ocpnios_ShowFieldSheet(ocpnios_FieldSheet spec);

// The same fields and actions as a panel in another window (the Dashboard and Tactics
// preferences, B-20): as high as its content; `resized` (if set) is called when that
// height changes, after the panel's minimum size has been set.
wxPanel* ocpnios_MakeFieldPanel(wxWindow* parent, ocpnios_FieldSheet spec);
