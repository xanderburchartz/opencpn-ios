// A place by its name, from OpenStreetMap's Nominatim (place_search_ios.mm), and a position
// by a tap on the chart (chart_pick_ios.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <vector>

#include <QString>

struct ocpnios_Place {
  QString name, detail;
  double lat = 0, lon = 0;
};

// `done` on the main thread: whether the service answered, and what it found.
void ocpnios_SearchPlaces(const QString& text, const QString& lang,
                          std::function<void(bool, std::vector<ocpnios_Place>)> done);

// One tap on the chart chooses a position; a bar at the top says so and has Cancel. The
// chart can be moved and zoomed until then. `done(false, 0, 0)` after Cancel.
void ocpnios_PickOnChart(const QString& text, std::function<void(bool, double, double)> done);
