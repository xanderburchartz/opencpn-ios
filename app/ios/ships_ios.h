// The AIS target list on iOS as a card "Ships" and a popup at a ship (OCI-183, version E).
// ships_ios.cpp gathers the targets from OpenCPN and does the actions; ships_card.mm shows
// the card and the popup in UIKit. Points are in window points (Qt's global coordinates).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QStringList>

#include <vector>

struct OcpniosShipRow {
  int mmsi = 0;
  QString name;
  QString detail;  // distance · speed
  QString cpa;     // "0.38 NMi", or "–" without a CPA
  QString tcpa;    // "10.3 min", or empty
  bool alarm = false;
  QColor colour;   // as the target is drawn on the chart
};

struct OcpniosShipInfo {
  int mmsi = 0;
  QString name;
  QString subtitle;  // class · status
  QString cpa;       // "0.38 NMi in 10.3 min", or "–"
  QString cpa_label;
  bool alarm = false;
  QString dist, brg, sog;
  QString dist_label, brg_label, sog_label;
  bool track = false;
  QString mmsi_text;
  bool on_screen = false;
  QPointF at;  // the ship, in window points
};

// The texts of the card, in the app's language.
struct OcpniosShipTexts {
  QString title, search, empty, count;
  QString sort_by, auto_sort, limit_range, show_tracks, hide_tracks, reverse;
  QStringList sort_fields;  // in the order of sort_keys
  std::vector<int> sort_keys;
  int sort_key = 0;
  bool sort_reverse = false;
  bool auto_sort_on = true;
  std::vector<int> ranges;  // NMi
  int range = 0;
  QString range_unit;
  QString centre, waypoint, track, info, copied;
};

// ships_card.mm
void ocpnios_ShipsCardShow(const OcpniosShipTexts& texts);
void ocpnios_ShipsCardRows(const std::vector<OcpniosShipRow>& rows, const OcpniosShipTexts& texts);
void ocpnios_ShipsCardHide();
bool ocpnios_ShipsCardShown();
void ocpnios_ShipPopupShow(const OcpniosShipInfo& info, const OcpniosShipTexts& texts);
void ocpnios_ShipPopupClose();
bool ocpnios_ShipPopupShown();
// Hides card and popup while an OpenCPN dialog (a target's info, an alarm) is open.
void ocpnios_ShipsCovered(bool covered);

// ships_ios.cpp, called from the card
enum OcpniosShipAction { kShipCentre, kShipWaypoint, kShipTrack, kShipInfo, kShipCopy };
void ocpnios_ShipsPick(int mmsi);           // a row
void ocpnios_ShipsAction(int mmsi, int action);
void ocpnios_ShipsSearch(const QString& text);
void ocpnios_ShipsSort(int key);            // the same key again: reverse
void ocpnios_ShipsAutoSort(bool on);
void ocpnios_ShipsRange(int nmi);
void ocpnios_ShipsAllTracks(bool show);
void ocpnios_ShipsCardClosed();             // × on the card
void ocpnios_ShipPopupClosed();             // × on the popup
