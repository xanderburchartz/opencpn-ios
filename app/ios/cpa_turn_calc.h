// CPA and TCPA of two ships that may turn (OCI-228): each keeps its rate of turn until it has
// turned by its limit, then goes straight on, as the curved line of the Course Predictor.
// Pure arithmetic, so that it can be checked without the app (tests/cpa_turn_test.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef OCPNIOS_CPA_TURN_CALC_H
#define OCPNIOS_CPA_TURN_CALC_H

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>

namespace cpa_turn {

/** A ship on a flat sheet around the own ship: miles east and north. */
struct Mover {
  double east, north;
  double cog;      ///< degrees
  double sog;      ///< knots
  double turn;     ///< degrees per minute, positive to starboard; 0 is straight
  double degrees;  ///< turns this far, then straight on
};

struct Result {
  double cpa;      ///< miles
  double tcpa;     ///< minutes
  Mover target, own;  ///< where they are at the CPA (east, north)
};

/** Longest turn worked out step by step, in minutes; after it the course counts as fixed. */
constexpr double kMaxCurve = 360;

/** Steps of `step` minutes while either ship still turns (up to `horizon` and at most
 *  kMaxCurve). Each step goes along the chord, with the course halfway, as the plugin draws its
 *  line; between two steps the ships go in a straight line, and the nearest point of that piece
 *  counts. After the turns both go straight on: that part is worked out in one go, as OpenCPN's
 *  straight CPA, so there is no limit in time unless `horizon` gives one. */
inline Result Closest(Mover t, Mover o, double horizon = INFINITY, double step = 10.0 / 60) {
  const double rad = M_PI / 180;
  auto limitT = [](const Mover& m) { return m.turn != 0 ? m.degrees / std::fabs(m.turn) : 0.0; };
  auto courseAt = [&](const Mover& m, double tt) { return m.cog + m.turn * std::min(tt, limitT(m)); };
  auto advance = [&](Mover& m, double t0, double dt) {
    // Course at the middle of the step, with the turn stopping at its limit.
    const double c = courseAt(m, t0 + dt / 2);
    const double d = m.sog * dt / 60;
    m.east += d * std::sin(c * rad);
    m.north += d * std::cos(c * rad);
  };
  Mover t0 = t, o0 = o;
  Result best{std::hypot(t.east - o.east, t.north - o.north), 0, t, o};
  const double curved = std::min({std::max(limitT(t), limitT(o)), horizon, kMaxCurve});
  const int n = curved > 0 ? std::max(1, int(std::ceil(curved / step))) : 0;
  for (int i = 0; i < n; i++) {
    const double from = i * step, dt = std::min(step, curved - from);
    Mover t1 = t0, o1 = o0;
    advance(t1, from, dt);
    advance(o1, from, dt);
    // The target as seen from the own ship, at both ends of the step.
    const double ax = t0.east - o0.east, ay = t0.north - o0.north;
    const double bx = t1.east - o1.east, by = t1.north - o1.north;
    const double vx = bx - ax, vy = by - ay, vv = vx * vx + vy * vy;
    const double f = vv > 1e-18 ? std::clamp(-(ax * vx + ay * vy) / vv, 0.0, 1.0) : 0;
    const double dist = std::hypot(ax + f * vx, ay + f * vy);
    if (dist < best.cpa - 1e-12) {
      auto at = [f](const Mover& a, const Mover& b) {
        Mover m = a;
        m.east = a.east + f * (b.east - a.east);
        m.north = a.north + f * (b.north - a.north);
        return m;
      };
      best = {dist, from + f * dt, at(t0, t1), at(o0, o1)};
    }
    t0 = t1;
    o0 = o1;
  }
  if (horizon > curved) {
    // Straight on from here: the courses no longer change.
    const double ct = courseAt(t, curved) * rad, co = courseAt(o, curved) * rad;
    const double ax = t0.east - o0.east, ay = t0.north - o0.north;  // miles
    const double vx = (t.sog * std::sin(ct) - o.sog * std::sin(co)) / 60;  // miles per minute
    const double vy = (t.sog * std::cos(ct) - o.sog * std::cos(co)) / 60;
    const double vv = vx * vx + vy * vy;
    const double s = vv > 1e-18 ? std::clamp(-(ax * vx + ay * vy) / vv, 0.0, horizon - curved) : 0;
    const double dist = std::hypot(ax + s * vx, ay + s * vy);
    if (dist < best.cpa - 1e-12) {
      Mover tm = t0, om = o0;
      tm.east += t.sog * std::sin(ct) / 60 * s;
      tm.north += t.sog * std::cos(ct) / 60 * s;
      om.east += o.sog * std::sin(co) / 60 * s;
      om.north += o.sog * std::cos(co) / 60 * s;
      best = {dist, curved + s, tm, om};
    }
  }
  return best;
}

/** The rate in an AIS message (-126..126) in degrees per minute; NAN for none (-128) and for a
 *  ship without a sensor (-127, 127). As AisRateOfTurn in the plugin. */
inline double AisTurn(int r) {
  if (r < -126 || r > 126) return NAN;
  const double v = r / 4.733;
  return r < 0 ? -v * v : v * v;
}

/** How far a curved line goes: the first of time, distance and turn (the plugin's LineLimits). */
inline double ReachMinutes(double minutes, double miles, double degrees, double sog, double turn) {
  if (!std::isfinite(sog) || !std::isfinite(turn) || sog < 0) return 0;
  double m = minutes;
  if (sog * m / 60 > miles) m = miles * 60 / sog;
  if (std::fabs(turn) * m > degrees) m = degrees / std::fabs(turn);
  return m;
}

/** Degrees from `from` to `to` the short way round: -180 < d <= 180, positive to starboard. */
/** Degrees of longitude from `from` to `lon`, the short way: across 180 degrees too. */
inline double LonDelta(double lon, double from) { return std::remainder(lon - from, 360.0); }

inline double ShortestTurn(double from, double to) {
  double d = std::fmod(to - from, 360);
  if (d <= -180) d += 360;
  if (d > 180) d -= 360;
  return d;
}

/** A rate of turn that one odd report does not move: the mean of the reports of the last
 *  `window` seconds, the oldest and the newest at half weight. A rate that differs every
 *  other report then gives the same mean whether the window holds an odd or an even number
 *  of reports, so the curved line and its CPA point do not move to and fro with each one. */
class Damper {
public:
  explicit Damper(double window = 30) : m_window(window) {}
  double Add(double turn, double now) {
    if (std::isfinite(turn)) m_turns.push_back({now, turn});
    return Get(now);
  }
  double Get(double now) {
    while (!m_turns.empty() && now - m_turns.front().first > m_window) m_turns.pop_front();
    if (m_turns.empty()) return NAN;
    if (m_turns.size() == 1) return m_turns.front().second;
    double sum = 0;
    for (const auto& s : m_turns) sum += s.second;
    return (sum - (m_turns.front().second + m_turns.back().second) / 2) / (m_turns.size() - 1);
  }
  void Clear() { m_turns.clear(); }

private:
  double m_window;
  std::deque<std::pair<double, double>> m_turns;  // time, degrees per minute
};

/** Alarm with hysteresis: on below `limit`, off again only above `limit * margin`. */
inline bool Alarm(bool was, double cpa, double limit, double margin = 1.2) {
  return cpa < (was ? limit * margin : limit);
}

}  // namespace cpa_turn

#endif  // OCPNIOS_CPA_TURN_CALC_H
