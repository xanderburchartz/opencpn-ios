// CPA with the rate of turn (OCI-228) and only the curved line where there is one (OCI-227).
// The built-in Course Predictor tells once a second what it draws (ocpnios_CoursePredictorState);
// where it draws a curved line, the CPA alarm follows that curve and OpenCPN's straight course
// line is left out. Without word from the plugin, or without a valid rate of turn, OpenCPN
// calculates and draws as it always does.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <chrono>
#include <cmath>
#include <map>

#include <wx/string.h>

#include "model/ais_decoder.h"
#include "model/ais_state_vars.h"
#include "model/ais_target_data.h"
#include "model/ios_hooks.h"
#include "model/own_ship.h"

#include "cpa_turn_calc.h"

namespace {

constexpr double kStale = 5;        // seconds without word from the plugin: as without it
constexpr double kAisWindow = 30;   // seconds: an AIS target's rate of turn is the mean of these
constexpr double kMargin = 1.2;     // safe again at this much more than the alarm limit
constexpr double kPrune = 60;       // seconds between clearing out targets OpenCPN no longer has
// As in the plugin (turn_curve.cpp): no curved line below these.
constexpr double kMinTurn = 1, kMinSog = 0.3, kMinAisSog = 0.2;

struct Limits {
  double minutes = 3, miles = 1, degrees = 90;
};

struct Plugin {
  bool own = false, ais = false;
  double ownTurn = NAN, ownSog = NAN;
  double ownTarget = NAN;  // the autopilot's heading to steer in AUTO (OCI-229)
  bool measured = false;
  Limits ownLimits, aisLimits;
  double at = -1e9;
} s_pi;

struct Target {
  cpa_turn::Damper turns{kAisWindow};
  time_t report = 0;
  bool curved = false;
  double turn = NAN;  // the rate of turn of the last curved CPA
  double tLat = NAN, tLon = NAN, oLat = NAN, oLon = NAN;
};
std::map<int, Target> s_targets;
double s_pruned = 0;

double Now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

bool Fresh() { return Now() - s_pi.at < kStale; }

/** The own ship's turn: as fast as it turns now, up to its turn limit; in AUTO the short way
 *  round to the autopilot's heading to steer instead (as the plugin, TurnCurve::OwnWay). */
struct OwnTurn {
  double turn, degrees;
};
OwnTurn OwnTurnNow() {
  const double cog = (std::isnan(gCog) || gCog == 360) ? 0 : gCog;
  if (!std::isfinite(s_pi.ownTarget)) return {s_pi.ownTurn, s_pi.ownLimits.degrees};
  const double left = cpa_turn::ShortestTurn(cog, s_pi.ownTarget);
  return {std::copysign(std::fabs(s_pi.ownTurn), left), std::fabs(left)};
}

/** The plugin draws a curved line for the own ship from a measured rate of turn. */
bool OwnCurve() {
  if (!Fresh() || !s_pi.own || !s_pi.measured || !std::isfinite(s_pi.ownTurn) || !(s_pi.ownSog >= kMinSog))
    return false;
  const Limits& l = s_pi.ownLimits;
  const OwnTurn o = OwnTurnNow();
  return std::fabs(o.turn * cpa_turn::ReachMinutes(l.minutes, l.miles, o.degrees, s_pi.ownSog, o.turn)) >= kMinTurn;
}

/** A target's rate of turn as the CPA has it: the one of its last curved CPA, so that the
 *  line ends on the CPA point; else the mean of its reports, else `reported`. */
double AveragedTurn(int mmsi, double reported) {
  const auto it = s_targets.find(mmsi);
  if (it != s_targets.end() && it->second.curved && std::isfinite(it->second.turn)) return it->second.turn;
  const double damped = it == s_targets.end() ? NAN : it->second.turns.Get(Now());
  return std::isfinite(damped) ? damped : reported;
}

double TargetTurn(const AisTargetData* t) {
  const double reported = cpa_turn::AisTurn(t->ROTAIS);
  return std::isfinite(reported) ? AveragedTurn(t->MMSI, reported) : reported;
}

/** The plugin draws a curved line for this target. */
bool TargetCurve(const AisTargetData* t) {
  if (!Fresh() || !s_pi.ais || !t || !t->b_active || t->b_OwnShip) return false;
  const double turn = TargetTurn(t);
  if (!std::isfinite(turn)) return false;
  if (t->COG < 0 || t->COG >= 360 || t->SOG <= kMinAisSog || t->SOG > 102.2) return false;
  const Limits& l = s_pi.aisLimits;
  return std::fabs(turn * cpa_turn::ReachMinutes(l.minutes, l.miles, l.degrees, t->SOG, turn)) >= kMinTurn;
}

/** The target's rate of turn, the mean over the last kAisWindow seconds, so that one odd
 *  report does not move the alarm. A report counts once, when its position is new. */
double DampedTurn(Target& d, const AisTargetData* t) {
  const double now = Now();
  const double turn = cpa_turn::AisTurn(t->ROTAIS);
  double damped = d.turns.Get(now);
  if (t->PositionReportTicks != d.report || std::isnan(damped)) {
    d.report = t->PositionReportTicks;
    damped = d.turns.Add(turn, now);
  }
  return std::isfinite(damped) ? damped : 0;
}

/** Minutes to the CPA where OpenCPN draws this target's curved CPA (in alarm, or shown by
 *  hand: ais.cpp), else NAN. */
double ShownCpaMinutes(const AisTargetData& t) {
  const auto it = s_targets.find(t.MMSI);
  if (it == s_targets.end() || !it->second.curved || !t.bCPA_Valid || !(t.TCPA > 0)) return NAN;
  return t.n_alert_state == AIS_ALERT_SET || t.b_show_AIS_CPA ? t.TCPA : NAN;
}

/** Forgets the targets that are no longer in OpenCPN's list. */
void Prune(double now) {
  if (now - s_pruned < kPrune || !g_pAIS) return;
  s_pruned = now;
  const auto& list = g_pAIS->GetTargetList();
  for (auto it = s_targets.begin(); it != s_targets.end();)
    it = list.count(it->first) ? std::next(it) : s_targets.erase(it);
}

}  // namespace

void ocpnios_CoursePredictorState(bool own, bool ais, double ownTurn, bool ownMeasured, double ownSog,
                                  double ownTarget, double ownMinutes, double ownMiles, double ownDegrees,
                                  double aisMinutes, double aisMiles, double aisDegrees) {
  s_pi.own = own;
  s_pi.ais = ais;
  s_pi.ownTurn = ownTurn;
  s_pi.measured = ownMeasured;
  s_pi.ownSog = ownSog;
  s_pi.ownTarget = ownTarget;
  s_pi.ownLimits = {ownMinutes, ownMiles, ownDegrees};
  s_pi.aisLimits = {aisMinutes, aisMiles, aisDegrees};
  s_pi.at = Now();
}

bool ocpnios_CurvedCPA(AisTargetData* t) {
  Prune(Now());
  Target& d = s_targets[t->MMSI];
  const bool target = TargetCurve(t), own = OwnCurve();
  const double targetTurn = target ? DampedTurn(d, t) : 0;
  if (!target) d.turns.Clear();
  d.turn = target ? targetTurn : NAN;
  d.curved = target || own;
  if (!d.curved) return false;

  // A flat sheet around the own ship, in miles, as OpenCPN's straight calculation, but the
  // short way across 180 degrees of longitude.
  const double rad = M_PI / 180;
  const double kx = 60 * std::cos(gLat * rad), ky = 60;
  const double ownCog = (std::isnan(gCog) || gCog == 360) ? 0 : gCog;
  const double targetCog = t->COG == 360 ? 0 : t->COG;
  cpa_turn::Mover tm{cpa_turn::LonDelta(t->Lon, gLon) * kx, (t->Lat - gLat) * ky, targetCog, t->SOG, targetTurn,
                     s_pi.aisLimits.degrees};
  const OwnTurn ot = OwnTurnNow();
  cpa_turn::Mover om{0, 0, ownCog, gSog, own ? ot.turn : 0, ot.degrees};
  // No limit in time, as OpenCPN: after the turns both go straight on, and that part is worked
  // out in one go. OpenCPN's TCPA limit, where set, applies to the alarm as for any target.
  const cpa_turn::Result r = cpa_turn::Closest(tm, om);

  t->CPA = r.cpa;
  t->TCPA = r.tcpa;
  t->bCPA_Valid = r.tcpa > 0;
  d.tLat = gLat + r.target.north / ky;
  d.tLon = cpa_turn::LonDelta(gLon + r.target.east / kx, 0);  // within -180..180
  d.oLat = gLat + r.own.north / ky;
  d.oLon = cpa_turn::LonDelta(gLon + r.own.east / kx, 0);
  return true;
}

double ocpnios_CPAWarnLimit(const AisTargetData* t, double limit) {
  const auto it = s_targets.find(t->MMSI);
  if (it == s_targets.end() || !it->second.curved) return limit;
  // In alarm: the limit with the margin, so that it ends only above limit * kMargin
  // (cpa_turn::Alarm).
  return t->n_alert_state == AIS_NO_ALERT ? limit : limit * kMargin;
}

bool ocpnios_CPAPoints(const AisTargetData* t, double* tLat, double* tLon, double* oLat, double* oLon) {
  const auto it = s_targets.find(t->MMSI);
  if (it == s_targets.end() || !it->second.curved || std::isnan(it->second.tLat)) return false;
  *tLat = it->second.tLat;
  *tLon = it->second.tLon;
  *oLat = it->second.oLat;
  *oLon = it->second.oLon;
  return true;
}

bool ocpnios_CurveReplacesCourseLine(const AisTargetData* t) { return TargetCurve(t); }

bool ocpnios_OwnCurveReplacesCourseLine() { return OwnCurve(); }

double ocpnios_AisTurn(int mmsi, double reported) { return AveragedTurn(mmsi, reported); }

// The curved line runs to the CPA point where OpenCPN draws a curved CPA (OCI-228): along the
// same way as the calculation, the turn up to its limit and straight on from there.
double ocpnios_AisCurveMinutes(int mmsi) {
  if (!g_pAIS) return NAN;
  const auto t = g_pAIS->Get_Target_Data_From_MMSI(mmsi);
  return t && TargetCurve(t.get()) ? ShownCpaMinutes(*t) : NAN;
}

// The own ship's line: to the farthest of its CPA points of the targets in alarm, so that they
// are all on it. Not for a CPA shown by hand: with much traffic the line would grow long.
double ocpnios_OwnCurveMinutes() {
  if (!g_pAIS || !OwnCurve()) return NAN;
  double most = NAN;
  for (const auto& [mmsi, t] : g_pAIS->GetTargetList())
    if (t && t->n_alert_state == AIS_ALERT_SET) {
      const double m = ShownCpaMinutes(*t);
      if (std::isfinite(m) && !(m <= most)) most = m;
    }
  return most;
}
