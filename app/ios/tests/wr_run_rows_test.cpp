// Test of the Weather Routing run count (app/ios/wr_run_rows.h) on the Mac:
//   c++ -std=c++17 -I app/ios app/ios/tests/wr_run_rows_test.cpp -o wr_run_rows_test && ./wr_run_rows_test
// Each case is a list of ticks, the states of the rows as the list shows them. The run
// starts as wr_progress_ios.cpp starts it: a tick with a computing or waiting row while no
// run is going; it ends at the first tick without one.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>
#include <cstdint>
#include <vector>

#include "wr_run_rows.h"

namespace {
enum { N = kWrNone, B = kWrBusy, D = kWrDone, F = kWrFailed, W = kWrWaiting };

struct Result {
  WrRunCount count;
  bool cleared = false;
};

// Rows keyed by routing; as wr_progress_ios.cpp: a new run clears the parts, not the states
// of the last tick (review 4, point 2).
Result RunK(const std::vector<std::vector<WrRow>>& ticks) {
  WrStates kinds;
  WrParts parts;
  bool inRun = false;
  Result r;
  for (const auto& now : ticks) {
    int busy = 0;
    for (const WrRow& row : now) busy += ocpnios_WrActive(row.state);
    if (busy && !inRun) {
      parts.clear();
      inRun = true;
    }
    if (ocpnios_WrRunRows(parts, kinds, now, inRun)) r.cleared = true;
    if (inRun) r.count = ocpnios_WrRunCount(parts);
    if (!busy) inRun = false;
    kinds = ocpnios_WrStates(now);
  }
  return r;
}

// Rows in a fixed order: routing i+1 at position i.
Result Run(const std::vector<std::vector<int>>& ticks) {
  std::vector<std::vector<WrRow>> keyed;
  for (const auto& now : ticks) {
    std::vector<WrRow> rows;
    for (size_t i = 0; i < now.size(); i++) rows.push_back({i + 1, now[i]});
    keyed.push_back(rows);
  }
  return RunK(keyed);
}

int failures = 0;
void Expect(const char* name, const Result& r, int total, int finished, int stopped) {
  const bool ok =
      r.count.total == total && r.count.finished == finished && r.count.stopped == stopped;
  if (!ok) failures++;
  std::printf("%s %s: total %d finished %d stopped %d (want %d %d %d)\n", ok ? "ok  " : "FAIL",
              name, r.count.total, r.count.finished, r.count.stopped, total, finished, stopped);
}
}  // namespace

int main() {
  // Review point 6: a row stopped and started again in the same run counts once (6/6, not 6/7).
  Expect("6 stop and restart row 0",
         Run({{B, B, B, B, B, B}, {N, B, B, B, B, B}, {B, B, B, B, B, B}, {D, D, D, D, D, D}}), 6,
         6, 0);
  // B1 (a): a row not in the run started while another one is stopped.
  Expect("a new row while one stopped",
         Run({{B, B, N, N, N, N}, {B, B, B, N, N, N}, {B, B, N, N, N, N}, {B, B, N, N, B, N},
              {D, D, N, N, D, N}}),
         4, 3, 1);
  // B1 (b): a row done in an earlier run computed again (via not computed, and straight).
  Expect("b again via not computed",
         Run({{B, B, N}, {D, D, N}, {D, N, N}, {D, B, N}, {D, D, N}}), 1, 1, 0);
  Expect("b again straight", Run({{B, B, N}, {D, D, N}, {D, B, N}, {D, D, N}}), 1, 1, 0);
  // A short routing started and done between two ticks, while another one computes.
  Expect("between ticks", Run({{B, N, N}, {B, D, N}, {D, D, N}}), 2, 2, 0);
  // Stop on all rows: stopped, none finished ("Stopped").
  Expect("all stopped", Run({{B, B, W}, {N, N, N}}), 3, 0, 3);
  // Reset All after a run: the block hides (cleared).
  {
    const Result r = Run({{B, B}, {D, D}, {N, N}});
    std::printf("%s reset after run: cleared %d (want 1)\n", r.cleared ? "ok  " : "FAIL",
                r.cleared);
    if (!r.cleared) failures++;
  }
  // A failed row counts as finished and failed.
  {
    const Result r = Run({{B, B}, {D, F}});
    const bool ok = r.count.total == 2 && r.count.finished == 2 && r.count.failed == 1;
    std::printf("%s failed row: finished %d failed %d (want 2 1)\n", ok ? "ok  " : "FAIL",
                r.count.finished, r.count.failed);
    if (!ok) failures++;
  }
  // Review 4, point 2: the first tick of a run sees a routing started and done since the
  // tick before it.
  Expect("between ticks on the first tick", Run({{N, N}, {B, D}, {D, D}}), 2, 2, 0);
  // Review 4, point 1: a routing added during a run (New), at the end of the list.
  Expect("row added", Run({{B, B}, {B, D}, {B, D, B}, {D, D, D}}), 3, 3, 0);
  // A routing deleted during a run: Delete stops all, the deleted one counts as stopped.
  Expect("row deleted", RunK({{{1, B}, {2, B}, {3, B}}, {{1, N}, {3, N}}}), 3, 0, 3);
  // Review 4, point 3: the list sorted during a run (rows swap places).
  Expect("list sorted", RunK({{{1, B}, {2, D}, {3, B}}, {{3, B}, {2, D}, {1, D}},
                              {{3, D}, {2, D}, {1, D}}}),
         2, 2, 0);
  std::printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
