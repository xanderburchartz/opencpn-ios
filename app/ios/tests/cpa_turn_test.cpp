// Fixed cases for the CPA with the rate of turn (OCI-228). Build and run on the Mac:
//   clang++ -std=c++17 -I app/ios app/ios/tests/cpa_turn_test.cpp -o /tmp/cpa_turn_test && /tmp/cpa_turn_test
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cstdio>
#include <cmath>

#include "cpa_turn_calc.h"

using cpa_turn::Closest;
using cpa_turn::Mover;

static int failed = 0;

static void Check(const char* name, double got, double want, double tol) {
  const bool ok = std::fabs(got - want) <= tol;
  if (!ok) failed++;
  std::printf("%-58s %10.4f  want %10.4f +- %.4f  %s\n", name, got, want, tol, ok ? "ok" : "FAILED");
}

int main() {
  // 1. Straight, head on: 2 NM apart, 6 and 6 kn towards each other: CPA 0 after 10 min.
  {
    auto r = Closest({0, 2, 180, 6, 0, 90}, {0, 0, 0, 6, 0, 90}, 30);
    Check("straight head on: CPA (NM)", r.cpa, 0, 1e-3);
    Check("straight head on: TCPA (min)", r.tcpa, 10, 0.02);
  }
  // 2. Straight, passing: target 1 NM east, 2 NM north, heading south at 6 kn, own still:
  //    CPA 1 NM after 20 min (the same as OpenCPN's straight formula).
  {
    auto r = Closest({1, 2, 180, 6, 0, 90}, {0, 0, 0, 0, 0, 90}, 30);
    Check("straight passing: CPA (NM)", r.cpa, 1, 1e-3);
    Check("straight passing: TCPA (min)", r.tcpa, 20, 0.02);
  }
  // 3. Turns towards: the same target turning 30 deg/min to starboard (towards the west, as it
  //    heads south) up to 45 deg, then on to the south-west: it passes closer than 1 NM.
  //    Radius: 6 kn at 30 deg/min is 0.1 NM a minute, a circle of 1.2 NM, r = 0.191 NM. After
  //    45 deg it is at P = (1 - r(1 - cos 45), 2 - r sin 45); the CPA is the distance from the
  //    own ship to the line through P heading 225.
  {
    auto straight = Closest({1, 2, 180, 6, 0, 90}, {0, 0, 0, 0, 0, 90}, 30);
    auto curved = Closest({1, 2, 180, 6, 30, 45}, {0, 0, 0, 0, 0, 90}, 30);
    const double r = 1.2 / (2 * M_PI), s = std::sqrt(0.5);
    const double px = 1 - r * (1 - s), py = 2 - r * s;
    Check("turns towards: closer than straight", curved.cpa < straight.cpa - 0.2, 1, 0);
    Check("turns towards: CPA from the geometry (NM)", curved.cpa, s * std::fabs(py - px), 0.005);
  }
  // 4. Turns away: target 2 NM north heading south straight at the own ship (CPA 0), turning
  //    to port 30 deg/min up to 90 deg: it goes away to the east, no CPA near 0.
  {
    auto curved = Closest({0, 2, 180, 6, -30, 90}, {0, 0, 0, 0, 0, 90}, 30);
    Check("turns away: CPA well above 0 (NM)", curved.cpa > 1.5, 1, 0);
  }
  // 5. Limit of the turn: with 180 deg instead of 45 it goes round half a circle of r = 0.191 NM
  //    with its centre at (1 - r, 2); the CPA is the distance to that circle, |centre| - r.
  {
    auto r = Closest({1, 2, 180, 6, 30, 180}, {0, 0, 0, 0, 0, 90}, 30);
    const double rr = 1.2 / (2 * M_PI);
    Check("limit 180: CPA on the half circle (NM)", r.cpa, std::hypot(1 - rr, 2) - rr, 0.005);
  }
  // 6. Own ship turning, target still: own 6 kn north, turning 30 deg/min to starboard up to
  //    90 deg, then east along north = r: a target 1 NM further on that line is hit.
  {
    const double rr = 1.2 / (2 * M_PI);
    auto r = Closest({rr + 1, rr, 0, 0, 0, 90}, {0, 0, 0, 6, 30, 90}, 30);
    Check("own turns to the target: CPA (NM)", r.cpa, 0, 0.005);
    Check("own turns to the target: TCPA = 3 + 10 min", r.tcpa, 13, 0.05);
  }
  // 7. AIS rate: 4.733^2 per unit squared, and the special values.
  Check("AisTurn(10) deg/min", cpa_turn::AisTurn(10), 4.4641, 1e-3);
  Check("AisTurn(-10) deg/min", cpa_turn::AisTurn(-10), -4.4641, 1e-3);
  Check("AisTurn(-128) is NAN", std::isnan(cpa_turn::AisTurn(-128)), 1, 0);
  Check("AisTurn(127) is NAN", std::isnan(cpa_turn::AisTurn(127)), 1, 0);
  // 8. A step size of 10 s against 1 s: the same CPA within 0.005 NM.
  {
    auto a = Closest({1, 2, 180, 12, 20, 90}, {0, 0, 30, 6, -10, 90}, 30);
    auto b = Closest({1, 2, 180, 12, 20, 90}, {0, 0, 30, 6, -10, 90}, 30, 1.0 / 60);
    Check("10 s against 1 s steps: CPA difference (NM)", a.cpa - b.cpa, 0, 0.005);
    Check("10 s against 1 s steps: TCPA difference (min)", a.tcpa - b.tcpa, 0, 0.1);
  }
  // 9. A rate of turn that jumps about the limit (AIS 9 and 16, 3.6 and 11.4 deg/min, every
  //    2 s; the scenario's SPRINGT): straight on each report the CPA goes from one side of the
  //    0.5 NM limit to the other. Damped over 30 s and with the hysteresis, the alarm comes on
  //    once and stays on.
  {
    const double limit = 0.5;
    cpa_turn::Damper damper(30);
    bool raw = false, alarm = false;
    int rawChanges = 0, alarmChanges = 0;
    double least = 1e9, most = 0;
    for (int i = 0; i < 90; i++) {  // 3 minutes
      const double turn = cpa_turn::AisTurn(i % 2 ? 16 : 9);
      const Mover target{-2.5, 1, 30, 9, turn, 90}, own{0, 0, 0, 5, 0, 90};
      const double now = 2.0 * i;
      const bool r = Closest(target, own, 30).cpa < limit;
      if (i > 0 && r != raw) rawChanges++;
      raw = r;
      Mover damped = target;
      damped.turn = damper.Add(turn, now);
      const double cpa = Closest(damped, own, 30).cpa;
      least = std::min(least, cpa);
      most = std::max(most, cpa);
      const bool a = cpa_turn::Alarm(alarm, cpa, limit);
      if (i > 0 && a != alarm) alarmChanges++;
      alarm = a;
    }
    std::printf("    jumping rate: damped CPA %.3f..%.3f NM\n", least, most);
    Check("jumping rate: undamped alarm changes in 3 min", rawChanges, 89, 0);
    Check("jumping rate: damped alarm changes in 3 min", alarmChanges, 0, 0);
    Check("jumping rate: in alarm at the end", alarm, 1, 0);
  }
  // 10. Hysteresis: on below 0.5, still on at 0.55, off at 0.61, not on again at 0.55.
  Check("hysteresis: on at 0.45", cpa_turn::Alarm(false, 0.45, 0.5), 1, 0);
  Check("hysteresis: stays on at 0.55", cpa_turn::Alarm(true, 0.55, 0.5), 1, 0);
  Check("hysteresis: off at 0.61", cpa_turn::Alarm(true, 0.61, 0.5), 0, 0);
  Check("hysteresis: not on again at 0.55", cpa_turn::Alarm(false, 0.55, 0.5), 0, 0);
  // 11. AUTO (OCI-229): the short way to the heading to steer.
  Check("shortest turn 350 -> 10", cpa_turn::ShortestTurn(350, 10), 20, 1e-9);
  Check("shortest turn 10 -> 350", cpa_turn::ShortestTurn(10, 350), -20, 1e-9);
  Check("shortest turn 0 -> 180", cpa_turn::ShortestTurn(0, 180), 180, 1e-9);
  Check("shortest turn 337 -> 337", cpa_turn::ShortestTurn(337, 337), 0, 1e-9);
  // 12. AUTO: own ship on 307, 6 kn, turns 10 deg/min to its heading to steer of 337 and goes
  //     straight on there. A ship at rest 1 NM further on that heading: CPA 0 after 3 + 10 min.
  {
    double e = 0, n = 0;
    const double rad = M_PI / 180;
    for (int i = 0; i < 180000; i++) {  // 3 min in steps of 1 ms
      const double c = (307 + 10 * (i + 0.5) / 60000.0) * rad;
      e += 0.1 / 60000 * std::sin(c);
      n += 0.1 / 60000 * std::cos(c);
    }
    e += std::sin(337 * rad);
    n += std::cos(337 * rad);
    auto r = Closest({e, n, 0, 0, 0, 90}, {0, 0, 307, 6, 10, cpa_turn::ShortestTurn(307, 337)}, 30);
    Check("AUTO to 337: CPA on the heading to steer (NM)", r.cpa, 0, 0.002);
    Check("AUTO to 337: TCPA (min)", r.tcpa, 13, 0.05);
    // The same with the turn limit of 90 degrees instead: it keeps turning and misses.
    auto t = Closest({e, n, 0, 0, 0, 90}, {0, 0, 307, 6, 10, 90}, 30);
    Check("turn limit 90 instead: misses by more than 0.3 NM", t.cpa > 0.3, 1, 0);
  }
  // 13. The same jumping rate (4 and 12 deg/min every 2 s): the damped rate does not move with
  //     each report, as the curved line runs to the CPA point (OCI-228).
  {
    cpa_turn::Damper damper(30);
    double least = 1e9, most = -1e9;
    for (int i = 0; i < 90; i++) {
      const double d = damper.Add(i % 2 ? 12 : 4, 2.0 * i);
      if (i >= 20) least = std::min(least, d), most = std::max(most, d);
    }
    Check("jumping rate: damped rate stays at 8", least, 8, 1e-9);
    Check("jumping rate: damped rate stays at 8 (most)", most, 8, 1e-9);
    cpa_turn::Damper one(30);
    Check("damper: one report", one.Add(5, 0), 5, 1e-9);
    Check("damper: steady rate", (one.Add(5, 2), one.Add(5, 4)), 5, 1e-9);
  }
  // 14. AUTO through north: own ship on 337, 6 kn, the heading to steer changes to 7. It turns
  //     10 deg/min to starboard across 0, for 3 min, and goes straight on 7. A ship at rest
  //     1 NM further on 7: CPA 0 after 3 + 10 min.
  {
    Check("shortest turn 337 -> 7", cpa_turn::ShortestTurn(337, 7), 30, 1e-9);
    Check("shortest turn 7 -> 337", cpa_turn::ShortestTurn(7, 337), -30, 1e-9);
    double e = 0, n = 0;
    const double rad = M_PI / 180;
    for (int i = 0; i < 180000; i++) {
      const double c = (337 + 10 * (i + 0.5) / 60000.0) * rad;
      e += 0.1 / 60000 * std::sin(c);
      n += 0.1 / 60000 * std::cos(c);
    }
    e += std::sin(7 * rad);
    n += std::cos(7 * rad);
    auto r = Closest({e, n, 0, 0, 0, 90}, {0, 0, 337, 6, 10, cpa_turn::ShortestTurn(337, 7)});
    Check("AUTO 337 -> 7: CPA on the heading to steer (NM)", r.cpa, 0, 0.002);
    Check("AUTO 337 -> 7: TCPA (min)", r.tcpa, 13, 0.05);
  }
  // 15. No time limit: a target turns 90 degrees in 3 min (radius 0.191 NM) onto 180 and then
  //     runs straight on to the own ship at rest, 9 NM away: CPA 0 after 93 min. The straight
  //     part after the turn is worked out in one go, as OpenCPN does; with a limit of 60 min
  //     the CPA is the one at 60 min.
  {
    const double rr = 0.1 / (30 * M_PI / 180);
    auto r = Closest({-rr, 9 + rr, 90, 6, 30, 90}, {0, 0, 0, 0, 0, 90});
    Check("no limit: CPA after the turn (NM)", r.cpa, 0, 0.002);
    Check("no limit: TCPA (min)", r.tcpa, 93, 0.05);
    auto l = Closest({-rr, 9 + rr, 90, 6, 30, 90}, {0, 0, 0, 0, 0, 90}, 60);
    Check("limit 60 min: CPA (NM), 57 min straight on", l.cpa, 3.3, 0.002);
    Check("limit 60 min: TCPA (min)", l.tcpa, 60, 1e-6);
    // The same as small steps all the way.
    auto s = Closest({-rr, 9 + rr, 90, 6, 30, 90}, {0, 0, 0, 0, 0, 90}, 200, 1.0 / 60);
    Check("no limit: TCPA as with small steps (min)", r.tcpa, s.tcpa, 0.05);
  }
  // 16. Across 180 degrees of longitude: the short way.
  Check("longitude 179.9 -> -179.9", cpa_turn::LonDelta(-179.9, 179.9), 0.2, 1e-9);
  Check("longitude -179.9 -> 179.9", cpa_turn::LonDelta(179.9, -179.9), -0.2, 1e-9);
  Check("longitude 3 -> 4", cpa_turn::LonDelta(4, 3), 1, 1e-9);
  std::printf("%s\n", failed ? "SOME FAILED" : "all ok");
  return failed ? 1 : 0;
}
