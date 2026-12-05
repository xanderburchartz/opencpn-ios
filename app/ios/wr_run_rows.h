// Weather Routing progress (opencpn-ios #8): each routing's part in a run, from the states
// its row shows tick by tick. Plain C++, so it can be tested on its own
// (app/ios/tests/wr_run_rows_test.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

// A row's state as its status text says (wr_progress_ios.cpp, ocpnios_WrState).
enum { kWrNone = 0, kWrBusy, kWrDone, kWrFailed, kWrWaiting, kWrStopped };
// A row's part in the present run.
enum { kRunOut = 0, kRunActive, kRunFinished, kRunFailed, kRunStopped };

struct WrRunCount {
  int total = 0;     // routings in this run
  int finished = 0;  // of which finished (failed ones included)
  int failed = 0;    // of which failed
  int stopped = 0;   // of which stopped (Stop, Reset All): back to not computed
};

// A row of the list: its routing (the item data, a WeatherRoute*) and its state. Keyed by
// routing, not by position: the list can be sorted (a click on a column header), and
// routings added or deleted, while a run goes on.
struct WrRow {
  std::uintptr_t key;
  int state;
};
using WrStates = std::map<std::uintptr_t, int>;  // per routing: its state at the last tick
using WrParts = std::map<std::uintptr_t, int>;   // per routing: its part in this run

inline bool ocpnios_WrActive(int k) { return k == kWrBusy || k == kWrWaiting; }

// One tick: `was` the states of the last tick, `now` those of this one. With `inRun` each
// routing's part in `parts` follows its own states: one started in this run (again, or for
// the first time while another one was stopped) counts once. A routing gone from the list
// while computing (Delete stops all) counts as stopped.
// Returns true when a finished or failed row went back to not computed (Reset All).
inline bool ocpnios_WrRunRows(WrParts& parts, const WrStates& was,
                              const std::vector<WrRow>& now, bool inRun) {
  bool cleared = false;
  std::vector<std::uintptr_t> seen;
  for (const WrRow& r : now) {
    seen.push_back(r.key);
    const auto it = was.find(r.key);
    const bool known = it != was.end();
    const int w = known ? it->second : kWrNone;
    const int n = r.state;
    if (known && (w == kWrDone || w == kWrFailed) && n == kWrNone) cleared = true;
    if (!inRun) continue;
    int& part = parts[r.key];
    if (ocpnios_WrActive(n))
      part = kRunActive;
    else if (part == kRunActive)
      part = n == kWrNone ? kRunStopped : n == kWrFailed ? kRunFailed : kRunFinished;
    else if (known && w == kWrNone && (n == kWrDone || n == kWrFailed))
      // Started and done between two ticks (a short routing): in this run all the same.
      part = n == kWrFailed ? kRunFailed : kRunFinished;
  }
  std::sort(seen.begin(), seen.end());
  for (auto& p : parts)
    if (p.second == kRunActive && !std::binary_search(seen.begin(), seen.end(), p.first))
      p.second = kRunStopped;
  return cleared;
}

inline WrStates ocpnios_WrStates(const std::vector<WrRow>& now) {
  WrStates s;
  for (const WrRow& r : now) s[r.key] = r.state;
  return s;
}

inline WrRunCount ocpnios_WrRunCount(const WrParts& parts) {
  WrRunCount c;
  for (const auto& p : parts) {
    const int row = p.second;
    if (row != kRunOut) c.total++;
    if (row == kRunFinished || row == kRunFailed) c.finished++;
    if (row == kRunFailed) c.failed++;
    if (row == kRunStopped) c.stopped++;
  }
  return c;
}
