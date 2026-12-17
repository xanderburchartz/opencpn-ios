// The AIS target list on iOS (OCI-183, version E, Xander 14 and 15 Dec 2026). OpenCPN's
// list is a desktop table of fourteen columns with three rows of buttons under it; on a
// phone the rows were cut off before CPA and TCPA. Here it is a small card "Ships" with a
// search field and a row per ship: name, distance and speed, and on the right the CPA and
// its time, red when OpenCPN marks the ship as dangerous. A tap on a row, or on a ship on
// the chart, opens a popup that points at the ship, with what the list's buttons did:
// centre, waypoint, track on or off, the target's info, and the MMSI to copy. Sorting,
// auto sort, the range limit and all tracks on or off are in the card's ••• menu, with
// OpenCPN's own settings (sort column, reverse, range). Everything else of a target is
// in its info window (Info), as before.
//
// The data and the actions are OpenCPN's (the same calls as ais_target_list_dlg.cpp);
// the card and the popup are UIKit (ships_card.mm). A double tap on a ship still opens
// the info window: a single tap waits for that.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <wx/wx.h>
#include <wx/intl.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

#include "model/ais_decoder.h"
#include "model/ais_state_vars.h"
#include "model/ais_target_data.h"
#include "model/config_vars.h"  // g_default_wp_icon
#include "model/navobj_db.h"
#include "model/navutil_base.h"
#include "model/route_point.h"
#include "model/select.h"
#include "ais_target_list_dlg.h"
#include "ais_target_query_dlg.h"  // tlNAME, ...
#include "chcanv.h"
#include "color_handler.h"
#include "ocpn_frame.h"
#include "rollover_win.h"
#include "routemanagerdialog.h"
#include "ocpn_platform.h"
#include "top_frame.h"
#include "undo_defs.h"

#include "ships_ios.h"

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp

namespace {

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

const QString kDash = QString::fromUtf8("–");
const QString kDot = QString::fromUtf8(" · ");

// State of the card.
QString g_search;
std::vector<int> g_order;   // MMSIs in the order shown (kept as is without auto sort)
bool g_sort_once = false;   // sort once although auto sort is off
bool g_auto_sort = true;    // as OpenCPN's list: on when the list opens
int g_popup_mmsi = 0;
bool g_popup_from_card = false;
QPointer<QTimer> g_tick;

ChartCanvas* Canvas() {
  return gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
}

bool NoMotion(const AisTargetData* t) {
  return t->Class == AIS_ATON || t->Class == AIS_BASE || t->Class == AIS_METEO;
}

bool HasCPA(const AisTargetData* t) { return t->bCPA_Valid && !NoMotion(t); }

// Red as on the chart (ais.cpp, AISDrawTarget): an alarm OpenCPN has set.
bool Alarm(const AisTargetData* t) {
  if (!t->bCPA_Valid) return false;
  return t->n_alert_state == AIS_ALERT_SET ||
         (t->n_alert_state == AIS_ALERT_NO_DIALOG_SET && !t->b_isFollower);
}

QColor Colour(const AisTargetData* t) {
  wxColour c = GetGlobalColor("UINFG");
  if (t->b_isEuroInland && !g_bInlandEcdis) c = GetGlobalColor("TEAL1");
  if (t->b_nameFromCache) c = GetGlobalColor("GREEN5");
  if (!t->b_nameValid) c = GetGlobalColor("CHYLW");
  if (t->Class == AIS_DSC && (t->ShipType == 12 || t->ShipType == 16)) c = GetGlobalColor("URED");
  if (t->b_SarAircraftPosnReport) c = GetGlobalColor("UINFG");
  if (Alarm(t)) c = GetGlobalColor("URED");
  if (t->b_positionDoubtful) c = GetGlobalColor("UINFF");
  return QColor(c.Red(), c.Green(), c.Blue());
}

QString Name(AisTargetData* t) {
  wxString n = trimAISField(t->ShipName);
  if (n.IsEmpty() || n == "Unknown" || (!t->b_nameValid && t->Class == AIS_BASE) ||
      t->Class == AIS_SART)
    n = wxString::Format("%09d", t->MMSI);
  return Q(n);
}

// As the target's info (ais_target_data.cpp): the same text for the same CPA.
QString Dist(double nm) { return Q(FormatDistanceAdaptive(nm)).trimmed(); }

QString Speed(const AisTargetData* t) {
  if (t->SOG > 100. || NoMotion(t)) return kDash;
  return Q(wxString::Format("%.1f ", toUsrSpeed(t->SOG)) + getUsrSpeedUnit());
}

// A copy of FormatTimeAdaptive in ais_target_data.cpp (static there).
QString Minutes(double minutes) {
  const int seconds = (int)(minutes * 60.);
  wxString s;
  if (seconds < 100)
    s = wxString::Format("%3ds", seconds);
  else if (seconds < 3600)
    s = wxString::Format("%2dmin %02ds", seconds / 60, seconds % 60);
  else
    s = wxString::Format("%2dh %02dmin", seconds / 3600, (seconds / 60) % 60);
  return Q(s).trimmed();
}

QString Status(AisTargetData* t) {
  if (t->Class == AIS_SART) {
    if (t->NavStatus == RESERVED_14) return Q(_("Active"));
    if (t->NavStatus == UNDEFINED) return Q(_("Testing"));
  }
  if (t->Class == AIS_CLASS_A && t->NavStatus >= 0 && t->NavStatus <= 15)
    return Q(ais_get_status(t->NavStatus));
  if (t->Class == AIS_CLASS_A || t->Class == AIS_CLASS_B)
    return Q(t->Get_vessel_type_string(false));
  return QString();
}

QString ClassText(AisTargetData* t) {
  if (t->Class == AIS_CLASS_A || t->Class == AIS_CLASS_B)
    return Q(_("Class") + " " + t->Get_class_string(true));
  return Q(t->Get_class_string(false));
}

// The sort keys OpenCPN's list has (its columns), written out: a menu has the room the
// column headers had not.
struct SortField {
  int key;
  wxString name;
};
std::vector<SortField> SortFields() {
  return {
      {tlCPA, ocpnios_Tr("Closest approach", "Dichtste nadering")},
      {tlTCPA, ocpnios_Tr("Time to approach", "Tijd tot nadering")},
      {tlRNG, _("Range")},
      {tlBRG, _("Bearing")},
      {tlSOG, _("Speed")},
      {tlCOG, ocpnios_Tr("Course over ground", "Koers over grond")},
      {tlNAME, _("Name")},
      {tlCALL, ocpnios_Tr("Call sign", "Roepnaam")},
      {tlMMSI, "MMSI"},
      {tlCLASS, _("Class")},
      {tlTYPE, _("Type")},
      {tlFLAG, _("Flag")},
      {tlNAVSTATUS, ocpnios_Tr("Navigation status", "Navigatiestatus")},
      {tlTRK, _("Track")},
  };
}

// OpenCPN's comparison (ais_target_list_dlg.cpp, ItemCompare), as a "less than".
bool Before(AisTargetData* a, AisTargetData* b) {
  if (a->Class == AIS_SART && b->Class != AIS_SART) return true;
  if (b->Class == AIS_SART && a->Class != AIS_SART) return false;
  wxString s1, s2;
  double n1 = 0, n2 = 0;
  bool num = true;
  auto big = [](bool none, double v) { return none ? 99999.0 : v; };
  switch (g_AisTargetList_sortColumn) {
    case tlTRK: n1 = a->b_show_track; n2 = b->b_show_track; break;
    case tlNAME: num = false; s1 = wxString::FromUTF8(Name(a).toUtf8().constData()); s2 = wxString::FromUTF8(Name(b).toUtf8().constData()); break;
    case tlCALL: num = false; s1 = trimAISField(a->CallSign); s2 = trimAISField(b->CallSign); break;
    case tlMMSI: n1 = a->MMSI; n2 = b->MMSI; break;
    case tlCLASS: num = false; s1 = a->Get_class_string(true); s2 = b->Get_class_string(true); break;
    case tlTYPE: num = false; s1 = a->Get_vessel_type_string(false); s2 = b->Get_vessel_type_string(false); break;
    case tlFLAG: num = false; s1 = a->GetCountryCode(true); s2 = b->GetCountryCode(true); break;
    case tlNAVSTATUS: num = false; s1 = wxString::FromUTF8(Status(a).toUtf8().constData()); s2 = wxString::FromUTF8(Status(b).toUtf8().constData()); break;
    case tlBRG: n1 = std::fmod(std::round(a->Brg), 360.); n2 = std::fmod(std::round(b->Brg), 360.); break;
    case tlCOG:
      n1 = (a->COG >= 360. || NoMotion(a)) ? -1 : std::fmod(std::round(a->COG), 360.);
      n2 = (b->COG >= 360. || NoMotion(b)) ? -1 : std::fmod(std::round(b->COG), 360.);
      break;
    case tlSOG:
      n1 = (a->SOG > 100. || NoMotion(a)) ? -1 : a->SOG;
      n2 = (b->SOG > 100. || NoMotion(b)) ? -1 : b->SOG;
      break;
    case tlCPA: n1 = big(!HasCPA(a), a->CPA); n2 = big(!HasCPA(b), b->CPA); break;
    case tlTCPA: n1 = big(!HasCPA(a), a->TCPA); n2 = big(!HasCPA(b), b->TCPA); break;
    case tlRNG:
    default: n1 = a->Range_NM; n2 = b->Range_NM; break;
  }
  const bool rev = g_bAisTargetList_sortReverse;
  if (!num) {
    const int c = s1.CmpNoCase(s2);
    if (c != 0) return rev ? c > 0 : c < 0;
  } else if (n1 != n2) {
    return rev ? n1 > n2 : n1 < n2;
  }
  return a->Range_NM < b->Range_NM;  // as OpenCPN: equal values by range
}

OcpniosShipTexts Texts() {
  OcpniosShipTexts t;
  t.title = Q(ocpnios_TrC("AIS target list", "Ships", "Schepen"));
  t.search = Q(ocpnios_Tr("Search by name", "Zoek op naam"));
  t.empty = Q(ocpnios_Tr("No AIS targets", "Geen AIS-doelen"));
  t.sort_by = Q(ocpnios_Tr("Sort by", "Sorteer op"));
  t.auto_sort = Q(ocpnios_Tr("Auto sort", "Automatisch sorteren"));
  t.limit_range = Q(ocpnios_Tr("Limit range", "Beperk afstand"));
  t.show_tracks = Q(_("Show all tracks"));
  t.hide_tracks = Q(ocpnios_Tr("Hide all tracks", "Verberg alle tracks"));
  t.reverse = Q(ocpnios_Tr("Reverse order", "Omgekeerde volgorde"));
  for (const SortField& f : SortFields()) {
    t.sort_fields << Q(f.name);
    t.sort_keys.push_back(f.key);
  }
  t.sort_key = g_AisTargetList_sortColumn;
  t.sort_reverse = g_bAisTargetList_sortReverse;
  t.auto_sort_on = g_auto_sort;
  t.ranges = {1, 2, 5, 10, 20, 50, 100, 20000};
  t.range = g_AisTargetList_range;
  t.range_unit = Q(getUsrDistanceUnit(DISTANCE_NMI));
  t.centre = Q(ocpnios_Tr("Centre", "Centreer"));
  t.waypoint = Q(ocpnios_Tr("Waypoint", "Waypoint"));
  t.track = Q(_("Track"));
  t.info = Q(ocpnios_Tr("Info", "Info"));
  t.copied = Q(ocpnios_Tr("Copied", "Gekopieerd"));
  return t;
}

// The targets the list shows: as OpenCPN's (UpdateAISTargetList): within the range limit
// or without a position yet, not lost; and the search text in name, call sign or MMSI.
std::vector<std::shared_ptr<AisTargetData>> Targets() {
  std::vector<std::shared_ptr<AisTargetData>> out;
  if (!g_pAIS) return out;
  const wxString find = wxString::FromUTF8(g_search.trimmed().toUtf8().constData()).Upper();
  for (const auto& it : g_pAIS->GetTargetList()) {
    const auto& t = it.second;
    if (!t || t->b_lost) continue;
    if (t->b_positionOnceValid && t->Range_NM > g_AisTargetList_range) continue;
    if (!find.IsEmpty()) {
      const wxString hay = wxString::FromUTF8(Name(t.get()).toUtf8().constData()).Upper() + " " +
                           trimAISField(t->CallSign).Upper() +
                           wxString::Format(" %09d", t->MMSI);
      if (!hay.Contains(find)) continue;
    }
    out.push_back(t);
  }
  return out;
}

void RefreshCard() {
  if (!ocpnios_ShipsCardShown()) return;
  auto targets = Targets();
  std::map<int, std::shared_ptr<AisTargetData>> by;
  for (auto& t : targets) by[t->MMSI] = t;
  if (g_auto_sort || g_sort_once || g_order.empty()) {
    std::stable_sort(targets.begin(), targets.end(),
                     [](const auto& a, const auto& b) { return Before(a.get(), b.get()); });
    g_order.clear();
    for (auto& t : targets) g_order.push_back(t->MMSI);
    g_sort_once = false;
  } else {
    // Without auto sort the rows stay where they are; new ones at the end.
    std::vector<int> keep;
    for (int m : g_order)
      if (by.count(m)) keep.push_back(m);
    for (auto& t : targets)
      if (std::find(keep.begin(), keep.end(), t->MMSI) == keep.end()) keep.push_back(t->MMSI);
    g_order = keep;
  }
  std::vector<OcpniosShipRow> rows;
  for (int m : g_order) {
    AisTargetData* t = by[m].get();
    OcpniosShipRow r;
    r.mmsi = m;
    r.name = Name(t);
    r.detail = (t->b_positionOnceValid ? Dist(t->Range_NM) : kDash) + kDot + Speed(t);
    if (HasCPA(t)) {
      r.cpa = Dist(t->CPA);
      r.tcpa = Minutes(t->TCPA);
    } else {
      r.cpa = kDash;
    }
    r.alarm = Alarm(t) && HasCPA(t);
    r.colour = Colour(t);
    rows.push_back(r);
  }
  OcpniosShipTexts texts = Texts();
  texts.count = rows.size() == 1
                    ? Q(ocpnios_Tr("1 ship", "1 schip"))
                    : Q(wxString::Format(ocpnios_Tr("%d ships", "%d schepen"), (int)rows.size()));
  ocpnios_ShipsCardRows(rows, texts);
}

// Where the ship is on the screen, in window points.
bool ShipPoint(const AisTargetData* t, QPointF* at) {
  ChartCanvas* cc = Canvas();
  if (!cc || !cc->GetHandle() || !t->b_positionOnceValid) return false;
  wxPoint p;
  cc->GetCanvasPointPix(t->Lat, t->Lon, &p);
  const double s = cc->GetDisplayScale() > 0 ? cc->GetDisplayScale() : 1;
  const QPointF local(p.x / s, p.y / s);
  const QWidget* view = cc->GetHandle();
  if (local.x() < 0 || local.y() < 0 || local.x() > view->width() || local.y() > view->height())
    return false;
  *at = QPointF(view->mapToGlobal(QPoint(0, 0))) + local;
  return true;
}

OcpniosShipInfo Info(AisTargetData* t) {
  OcpniosShipInfo i;
  i.mmsi = t->MMSI;
  i.name = Name(t);
  i.subtitle = ClassText(t);
  const QString st = Status(t);
  if (!st.isEmpty()) i.subtitle += kDot + st;
  if (HasCPA(t))
    i.cpa = Dist(t->CPA) + " " + Q(_("in ")).trimmed() + " " + Minutes(t->TCPA);
  else
    i.cpa = kDash;
  i.cpa_label = Q(ocpnios_Tr("Closest approach", "Dichtste nadering"));
  i.alarm = Alarm(t) && HasCPA(t);
  i.dist = t->b_positionOnceValid ? Dist(t->Range_NM) : kDash;
  i.brg = (t->b_positionOnceValid && t->Brg >= 0)
              ? Q(wxString::Format("%03d°", (int)std::lround(t->Brg) % 360))
              : kDash;
  i.sog = Speed(t);
  i.dist_label = Q(_("Range"));
  i.brg_label = Q(_("Bearing"));
  i.sog_label = Q(_("Speed"));
  i.track = t->b_show_track;
  i.mmsi_text = Q(wxString::Format("%09d", t->MMSI));
  i.on_screen = ShipPoint(t, &i.at);
  return i;
}

// The rollover box OpenCPN opens at a ship under the finger: the popup says more. With
// OpenGL the box is drawn into the chart while it is active, so it is switched off, not
// hidden.
void HideRollover() {
  ChartCanvas* cc = Canvas();
  if (!cc) return;
  bool was = false;
  for (wxWindow* c : cc->GetChildren())
    if (auto* r = dynamic_cast<RolloverWin*>(c))
      if (r->IsActive()) {
        r->IsActive(false);
        was = true;
      }
  if (was) cc->Refresh(false);
}

void RefreshPopup() {
  if (!g_popup_mmsi || !ocpnios_ShipPopupShown()) return;
  auto t = g_pAIS ? g_pAIS->Get_Target_Data_From_MMSI(g_popup_mmsi) : nullptr;
  if (!t) return;
  ocpnios_ShipPopupShow(Info(t.get()), Texts());
  HideRollover();
}

// An OpenCPN dialog over the chart (a target's info, an alarm, settings) comes first.
bool DialogOpen() {
  // Normally the chart frame is the only window; any other is a dialog over it.
  for (wxWindow* w : wxTopLevelWindows)
    if (w != gFrame && w->IsShown()) return true;
  return false;
}

void Tick() {
  ocpnios_ShipsCovered(DialogOpen());
  RefreshCard();
  RefreshPopup();
}

void StartTicking() {
  if (g_tick) return;
  g_tick = new QTimer(qApp);
  QObject::connect(g_tick, &QTimer::timeout, qApp, [] {
    if (!ocpnios_ShipsCardShown() && !ocpnios_ShipPopupShown()) {
      g_tick->stop();
      g_tick->deleteLater();
      return;
    }
    Tick();
  });
  g_tick->start(250);  // the popup follows the ship while the chart moves
}

void OpenPopup(int mmsi, bool from_card) {
  auto t = g_pAIS ? g_pAIS->Get_Target_Data_From_MMSI(mmsi) : nullptr;
  if (!t) return;
  QPointF at;
  ChartCanvas* cc = Canvas();
  // From the list a ship can be off the chart: bring it in, at the same scale.
  if (!ShipPoint(t.get(), &at) && cc && t->b_positionOnceValid)
    gFrame->JumpToPosition(cc, t->Lat, t->Lon, cc->GetVPScale());
  g_popup_mmsi = mmsi;
  g_popup_from_card = from_card;
  if (from_card) ocpnios_ShipsCardHide();
  ocpnios_ShipPopupShow(Info(t.get()), Texts());
  HideRollover();
  StartTicking();
}

// A single tap on a ship on the chart opens the popup. Waits for a second tap: a double
// tap is OpenCPN's (the info window).
class TapWatch : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    const QEvent::Type ty = ev->type();
    if (ty != QEvent::MouseButtonPress && ty != QEvent::MouseButtonRelease &&
        ty != QEvent::MouseButtonDblClick)
      return false;
    if (!obj->isWidgetType()) return false;
    auto* me = static_cast<QMouseEvent*>(ev);
    if (me->button() != Qt::LeftButton) return false;
    ChartCanvas* cc = CanvasOf(static_cast<QWidget*>(obj));
    if (!cc || cc != Canvas()) return false;
    const QPointF g = me->globalPosition();
    if (ty == QEvent::MouseButtonDblClick) {
      m_wait.stop();
      return false;
    }
    if (ty == QEvent::MouseButtonPress) {
      if (m_wait.isActive()) m_wait.stop();  // the second tap of a double tap
      m_down = g;
      m_clock.start();
      return false;
    }
    if (!m_clock.isValid() || m_clock.elapsed() > 500 ||
        std::hypot(g.x() - m_down.x(), g.y() - m_down.y()) > 10)
      return false;
    m_at = g;
    m_wait.start(QApplication::doubleClickInterval());
    return false;
  }

  TapWatch() {
    m_wait.setSingleShot(true);
    connect(&m_wait, &QTimer::timeout, this, [this] { Tapped(); });
  }

private:
  static ChartCanvas* CanvasOf(QWidget* w) {
    for (; w; w = w->parentWidget())
      if (wxWindow* x = wxWindow::QtRetrieveWindowPointer(w))
        if (auto* c = dynamic_cast<ChartCanvas*>(x)) return c;
    return nullptr;
  }

  void Tapped() {
    if (!g_pAIS || !g_pAIS->GetNumTargets() || DialogOpen()) return;
    ChartCanvas* cc = Canvas();
    if (!cc) return;
    // The nearest ship within a finger's reach (OpenCPN's select radius).
    const double reach = std::max(22.0, g_Platform ? g_Platform->GetSelectRadiusPix() /
                                                         std::max(1.0, cc->GetDisplayScale())
                                                   : 22.0);
    int best = 0;
    double best_d = reach;
    for (const auto& it : g_pAIS->GetTargetList()) {
      const auto& t = it.second;
      if (!t || t->b_lost) continue;
      QPointF p;
      if (!ShipPoint(t.get(), &p)) continue;
      const double d = std::hypot(p.x() - m_at.x(), p.y() - m_at.y());
      if (d <= best_d) {
        best_d = d;
        best = t->MMSI;
      }
    }
    if (!best) return;
    // With the card open the popup takes its place, and the card comes back after it.
    OpenPopup(best, ocpnios_ShipsCardShown() || (ocpnios_ShipPopupShown() && g_popup_from_card));
  }

  QTimer m_wait;
  QPointF m_down, m_at;
  QElapsedTimer m_clock;
};

void Install() {
  QMetaObject::invokeMethod(
      qApp, [] { qApp->installEventFilter(new TapWatch()); }, Qt::QueuedConnection);
}

}  // namespace

Q_COREAPP_STARTUP_FUNCTION(Install)

// The chart window, for ships_card.mm.
QWidget* ocpnios_MainWindowWidget() { return gFrame ? gFrame->GetHandle() : nullptr; }

// ChartCanvas::ShowAISTargetList (core hook): the card instead of OpenCPN's list.
bool ocpnios_ShowShipsList(ChartCanvas*) {
  if (ocpnios_ShipPopupShown()) {
    g_popup_mmsi = 0;
    ocpnios_ShipPopupClose();
  }
  g_auto_sort = true;  // OpenCPN's list turns it on when it opens
  g_order.clear();
  ocpnios_ShipsCardShow(Texts());
  RefreshCard();
  StartTicking();
  return true;
}

void ocpnios_ShipsPick(int mmsi) { OpenPopup(mmsi, true); }

void ocpnios_ShipsAction(int mmsi, int action) {
  auto t = g_pAIS ? g_pAIS->Get_Target_Data_From_MMSI(mmsi) : nullptr;
  if (!t) return;
  ChartCanvas* cc = Canvas();
  switch (action) {
    case kShipCentre:
      if (cc && t->b_positionOnceValid) gFrame->JumpToPosition(cc, t->Lat, t->Lon, cc->GetVPScale());
      break;
    case kShipWaypoint: {
      // As the list's "Create WPT" (OnTargetCreateWpt).
      auto* wp = new RoutePoint(t->Lat, t->Lon, g_default_wp_icon, wxEmptyString, wxEmptyString);
      wp->m_bIsolatedMark = true;
      pSelect->AddSelectableRoutePoint(t->Lat, t->Lon, wp);
      NavObj_dB::GetInstance().InsertRoutePoint(wp);
      if (pRouteManagerDialog && pRouteManagerDialog->IsShown()) pRouteManagerDialog->UpdateWptListCtrl();
      top_frame::Get()->BeforeUndoableAction(Undo_CreateWaypoint, wp, Undo_HasParent, NULL);
      top_frame::Get()->AfterUndoableAction(NULL);
      if (cc) cc->Refresh(false);
      break;
    }
    case kShipTrack:
      // As the list's "Toggle track" (OnToggleTrack).
      t->b_show_track_old = t->b_show_track;
      t->b_show_track = !t->b_show_track;
      if (cc) cc->Refresh(false);
      break;
    case kShipInfo:
      if (cc) ShowAISTargetQueryDialog(cc, mmsi);
      break;
    default:
      break;
  }
  Tick();
}

void ocpnios_ShipsSearch(const QString& text) {
  g_search = text;
  g_sort_once = true;
  RefreshCard();
}

void ocpnios_ShipsSort(int key) {
  // As a tap on a column header in OpenCPN's list: the same column again reverses.
  if (key == g_AisTargetList_sortColumn)
    g_bAisTargetList_sortReverse = !g_bAisTargetList_sortReverse;
  else {
    g_AisTargetList_sortColumn = key;
    g_bAisTargetList_sortReverse = false;
  }
  g_sort_once = true;
  ocpnios_ShipsCardShow(Texts());  // the menu shows the new choice
  RefreshCard();
}

void ocpnios_ShipsAutoSort(bool on) {
  g_auto_sort = on;
  g_sort_once = on;
  ocpnios_ShipsCardShow(Texts());
  RefreshCard();
}

void ocpnios_ShipsRange(int nmi) {
  g_AisTargetList_range = nmi;
  ocpnios_ShipsCardShow(Texts());
  RefreshCard();
}

void ocpnios_ShipsAllTracks(bool show) {
  // As the list's "Show all tracks" and "Hide all tracks": a persistent track stays.
  if (!g_pAIS) return;
  for (const auto& it : g_pAIS->GetTargetList()) {
    const auto& t = it.second;
    if (!t) continue;
    const bool persistent = g_pAIS->m_persistent_tracks.count(t->MMSI) > 0;
    t->b_show_track = show || persistent;
    if (persistent) t->b_show_track_old = show;
  }
  if (ChartCanvas* cc = Canvas()) cc->Refresh(false);
  Tick();
}

void ocpnios_ShipsCardClosed() { g_search.clear(); }

void ocpnios_ShipPopupClosed() {
  g_popup_mmsi = 0;
  if (g_popup_from_card) {
    g_popup_from_card = false;
    ocpnios_ShipsCardShow(Texts());
    RefreshCard();
    StartTicking();
  }
}
