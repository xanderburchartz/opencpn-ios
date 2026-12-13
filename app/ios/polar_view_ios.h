// The parts of the Polar plugin's window that Weather Routing's polar page shares
// (polar_ios.cpp, wr_sheet_ios.cpp; OCI-149): the row of wind speed chips, the look of the
// table, a tap on a cell of it and the small sheet that asks its value.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

#include <functional>
#include <utility>
#include <vector>

class QWidget;
class wxGrid;
class wxString;
class wxWindow;

// A row of chips that scrolls sideways when they do not fit.
QWidget* ocpnios_PolarChipRow();
// (id, text) of each chip and the chosen id; `pick` from Qt's event loop after the tap.
void ocpnios_PolarSetChips(QWidget* chips, const std::vector<std::pair<int, QString>>& items,
                           int chosen, std::function<void(int)> pick);
// Dark, dusk and night: a dark table. Light: the colours the grid had. `force`: draw again.
void ocpnios_PolarGridColours(wxGrid* g, bool force);
// A tap, not the start of a scroll: row and column, -1 for the labels at the left and on top.
void ocpnios_PolarGridTaps(wxGrid* g, std::function<void(int row, int col)> tapped);
// Asks the boat speed of a cell, e.g. at "70°" and "12 kn"; `done` gets the new one, NAN for no
// value, and is not called when nothing changed.
void ocpnios_PolarAskCell(const QString& angle, const QString& wind, const QString& old,
                          std::function<void(double)> done);

// ---- Weather Routing's polars, for the Polar plugin (wr_sheet_ios.cpp; OCI-151): one polar file
// that both plugins change. They work on files, also while Weather Routing is switched off.

struct ocpnios_WrPolar {
  QString path, name;
  QStringList boats;  // the boats that sail with it
  bool own;           // not one that came with the app
  bool yours;         // one of its boats is the user's own
};
struct ocpnios_WrBoat {
  QString path, name;
  bool own;            // not an example that came with the app
  QStringList polars;  // their files, in the order of the boat
};
// Set by Weather Routing's own code, of which the app sees no names (plugin objects are closed),
// when the app starts.
struct ocpnios_WrPolarFiles {
  // All polars, the own ones first, by name.
  std::vector<ocpnios_WrPolar> (*all)() = nullptr;
  // Before a change to `path`: the file to write to. Saves what Weather Routing's polar page has
  // open of it, and makes an own copy, also for the boats with it, of a polar that came with the
  // app. Empty: that failed.
  QString (*begin)(const QString& path) = nullptr;
  // After a change: the boats with it and what was computed with them.
  void (*saved)(const QString& path) = nullptr;
  // A file name that is free, for a new polar; empty without a name.
  QString (*fresh)(const QString& name) = nullptr;
  // The polar in the app that has what this file has, under any name; empty: none.
  QString (*same)(const QString& file) = nullptr;
  // All boats, by name.
  std::vector<ocpnios_WrBoat> (*boats)() = nullptr;
  // The boat sails with this polar from now on: in the place of polar `instead`, or beside its
  // others when that is empty.
  void (*use)(const QString& boat, const QString& polar, const QString& instead) = nullptr;
};
ocpnios_WrPolarFiles& ocpnios_WrPolarApi();  // polar_ios.cpp

// The list to choose a polar from, the same in Polar and Weather Routing (OCI-195): `first` (Open
// from Files) on top, those of the user's boats, the other own ones, and in a closed group those
// that came with the app. `q`: what is searched for; `now`: the path of the one in use.
namespace wrform { struct Row; struct Section; }
std::vector<wrform::Section> ocpnios_PolarList(const std::vector<ocpnios_WrPolar>& all, const QString& q,
                                               const QString& now, const std::vector<wrform::Row>& first, bool open,
                                               std::function<void()> fold, std::function<void(const QString&)> take);
wrform::Row ocpnios_OpenFromFilesRow(std::function<void()> tap);
