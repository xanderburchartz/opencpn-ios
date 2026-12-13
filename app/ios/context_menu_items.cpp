// Items of OpenCPN's chart context menu (gui/src/canvas_menu.cpp) for the iOS menu in
// context_menu_ios.mm: which SF Symbol goes with a line, which lines are destructive (red,
// at the bottom) and which are left out on iOS. Matched on the translated text, the way
// the user sees it, so the core menu stays as it is.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QString>

#include <cstring>

#include <wx/intl.h>
#include <wx/translation.h>
#include <wx/string.h>

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

namespace {

struct Item {
  const char* msgid;   // as in canvas_menu.cpp
  const char* symbol;  // SF Symbol, or nullptr
  bool destructive;
  bool drop;
  const char* domain = nullptr;  // translation catalogue of a plugin
  const char* nl = nullptr;      // Dutch text for a label the plugin never translates
};

// Longest texts first where one starts with another ("Measure Off" before "Measure").
const Item kItems[] = {
    // On iOS the compass box at the top right switches north, course and heading up
    // (Xander 26 nov 2026: "dat hebben we al met het icoontje bovenin").
    {"North Up Mode", nullptr, false, true},
    {"Course Up Mode", nullptr, false, true},
    {"Heading Up Mode", nullptr, false, true},
    {"Chart Up Mode", nullptr, false, true},
    // The menu of a waypoint, route or track had the general menu as a submenu.
    {"Main Menu", nullptr, false, true},
    {"Toggle Full Screen", nullptr, false, true},
    {"Measure Off", "ruler.fill", false, false},
    {"Measure", "ruler", false, false},
    {"Undo", "arrow.uturn.backward", false, false},
    {"Redo", "arrow.uturn.forward", false, false},
    {"End Route", "checkmark.circle", false, false},
    {"Max Detail Here", "plus.magnifyingglass", false, false},
    // The menu holds only what acts on the spot under the finger or on an object
    // (Xander, 27 Nov 2026); zoom, chart groups and the debug tools are elsewhere.
    {"Scale In", nullptr, false, true},
    {"Scale Out", nullptr, false, true},
    {"Object Query...", "info.circle", false, false},
    {"Object Query", "info.circle", false, false},
    {"Drop Mark at Boat", "mappin.circle", false, false},
    {"Drop Mark", "mappin.and.ellipse", false, false},
    // "Route from here": the route starts at the spot (context_menu_ios.mm); a new
    // route without a start point is the toolbar's route button.
    {"New Route...", "point.topleft.down.curvedto.point.bottomright.up", false, false},
    {"Move Boat Here", "ferry", false, false},
    {"Navigate To Here", "location.north.line", false, false},
    {"Navigate To This", "location.north.line", false, false},
    {"Center view", "scope", false, false},
    {"Zero XTE", "arrow.right.to.line", false, false},
    {"Paste", "doc.on.clipboard", false, false},
    {"Paste Waypoint", "doc.on.clipboard", false, false},
    {"Paste Route", "doc.on.clipboard", false, false},
    {"Paste Track", "doc.on.clipboard", false, false},
    {"Chart Groups", nullptr, false, true},
    {"CM93 Offset Dialog...", "slider.horizontal.3", false, false},
    {"Target Query...", "info.circle", false, false},
    {"Show Target CPA", "exclamationmark.triangle", false, false},
    {"Hide Target CPA", "exclamationmark.triangle", false, false},
    {"Target List...", "list.bullet", false, false},
    // The chart menu's own entry (canvas_menu.cpp: "AIS target list" + "..."); in Dutch
    // it has the same text as "Target List...", in English it had no symbol.
    {"AIS target list", "list.bullet", false, false},
    {"Show Target Track", "scribble", false, false},
    {"Hide Target Track", "scribble", false, false},
    {"Copy Target MMSI", "doc.on.doc", false, false},
    {"Properties", "slider.horizontal.3", false, false},
    {"Activate Next Waypoint", "forward.end", false, false},
    {"Activate", "play.circle", false, false},
    {"Deactivate", "stop.circle", false, false},
    {"Insert Waypoint", "plus.circle", false, false},
    {"Append Waypoint", "plus.circle", false, false},
    {"Split around Leg", "scissors", false, false},
    {"Split Route at Waypoint", "scissors", false, false},
    {"Copy as KML", "doc.on.doc", false, false},
    {"Remove from Route", "minus.circle", true, false},
    {"Delete", "trash", true, false},
    {"Reverse...", "arrow.left.arrow.right", false, false},
    {"Show Waypoint Names", "textformat", false, false},
    {"Hide Waypoint Names", "textformat", false, false},
    {"Resequence Waypoints...", "list.number", false, false},
    {"Send to new GPS", "antenna.radiowaves.left.and.right", false, false},
    {"Send to GPS", "antenna.radiowaves.left.and.right", false, false},
    {"Send to Peer", "paperplane", false, false},
    {"Send Route to OpenCPN Peer", "paperplane", false, false},
    {"Send Track to OpenCPN Peer", "paperplane", false, false},
    {"Send Waypoint to OpenCPN Peer", "paperplane", false, false},
    {"Set Anchor Watch", "bell", false, false},
    {"Clear Anchor Watch", "bell.slash", false, false},
    {"Show Tide Information", "water.waves", false, false},
    {"Show Current Information", "arrow.right.circle", false, false},
    {"Show Data Monitor", "waveform", false, false},
    {"Debug", nullptr, false, true},
    // Route & Mark Manager actions (its "..." menu, route_manager_ios.cpp).
    {"&Properties", "slider.horizontal.3", false, false},
    {"&Activate", "play.circle", false, false},
    {"&Center View", "scope", false, false},
    {"&Reverse", "arrow.left.arrow.right", false, false},
    {"&Delete All", "trash", true, false},
    {"Delete All", "trash", true, false},
    {"&Delete", "trash", true, false},
    {"&Export selected...", "square.and.arrow.up", false, false},
    {"&Start Track", "record.circle", false, false},
    {"Route from Track", "point.topleft.down.curvedto.point.bottomright.up", false, false},
    {"Send to &Peer", "paperplane", false, false},
    {"&Send to GPS", "antenna.radiowaves.left.and.right", false, false},
    {"&New", "plus.circle", false, false},
    {"&Go To", "location.north.line", false, false},
    {"I&mport GPX...", "square.and.arrow.down", false, false},
    {"Export All Visible...", "square.and.arrow.up", false, false},
    {"Backup...", "externaldrive", false, false},
    // Route & Mark Manager: share as GPX (route_manager_ios.cpp; not in OpenCPN's catalogue).
    {"Share", "square.and.arrow.up", false, false, nullptr, "Delen"},
    {"Create Temporary layer", "square.stack.3d.up", false, false},
    {"Create Persistent layer", "square.stack.3d.up.fill", false, false},
    // Items plugins add to the chart menu.
    {"Weather Route Position", "mappin.and.ellipse", false, false, "opencpn-weather_routing_pi"},
    // Global switches and windows of plugins: their toolbar buttons.
    {"Weather Route Analysis", nullptr, false, true, "opencpn-weather_routing_pi"},
    {"Show radar", nullptr, false, true, "opencpn-radar_pi"},
    {"Hide radar", nullptr, false, true, "opencpn-radar_pi"},
    {"Control", nullptr, false, true, "opencpn-radar_pi"},
    {"Acquire radar target", "scope", false, false, "opencpn-radar_pi"},
    {"Delete radar target", "xmark.circle", true, false, "opencpn-radar_pi"},
    {"Delete all radar targets", "trash", true, false, "opencpn-radar_pi"},
    {"Mayara radar overlay", nullptr, false, true, "opencpn-mayara_pi"},
    {"Mayara radar menu", nullptr, false, true, "opencpn-mayara_pi"},
    {"Show Mayara PPI", nullptr, false, true, "opencpn-mayara_pi"},
    {"Acquire Mayara radar target", "scope", false, false, "opencpn-mayara_pi"},
    {"Delete Mayara radar target", "xmark.circle", true, false, "opencpn-mayara_pi"},
    {"Delete all Mayara radar targets", "trash", true, false, "opencpn-mayara_pi"},
    // tactics_pi writes this label with _T(), so it is never translated.
    {"Set Tactics Mark", "flag", false, false, "opencpn-tactics_pi", "Tactics-markering plaatsen"},
};

// Text as the user sees it: no accelerator (&), no shortcut after a tab, no trailing
// "..." or "…" (iOS menus have none), trimmed.
QString Clean(QString s) {
  s.remove('&');
  const int tab = s.indexOf('\t');
  if (tab >= 0) s = s.left(tab);
  s = s.trimmed();
  while (s.endsWith("...") || s.endsWith(QChar(0x2026))) {
    s.chop(s.endsWith("...") ? 3 : 1);
    s = s.trimmed();
  }
  // "Waypoint ( name )" as OpenCPN writes its menu titles: "Waypoint (name)".
  s.replace("( ", "(");
  s.replace(" )", ")");
  // A translation ending in a full stop ("Toon routepuntnaam.").
  if (s.endsWith('.') && !s.endsWith("..")) s.chop(1);
  return s;
}

QString Translated(const Item& it) {
  const wxString id = wxString::FromUTF8(it.msgid);
  const wxString t = it.domain ? wxGetTranslation(id, wxString(it.domain)) : wxGetTranslation(id);
  return Clean(QString::fromUtf8(t.utf8_str().data()));
}

// Not in OpenCPN's catalogue; Dutch as the app's own text.
QString RouteFromHere() {
  return QString::fromUtf8(ocpnios_Tr("Route from Here", "Route vanaf hier").utf8_str().data());
}

}  // namespace

// True for the line that starts a route: on iOS it starts at the spot of the menu.
bool ocpnios_ContextMenuStartsRoute(const QString& text) {
  const QString clean = Clean(text);
  const Item it{"New Route...", nullptr, false, false};
  return clean.compare(Translated(it), Qt::CaseInsensitive) == 0 ||
         clean.compare(Clean(QString::fromUtf8(it.msgid)), Qt::CaseInsensitive) == 0;
}

// Shown text for a menu line (cleaned), its SF Symbol and whether it is destructive.
// Returns false when the line is left out on iOS.
bool ocpnios_ContextMenuItem(const QString& text, QString* shown, QString* symbol,
                             bool* destructive) {
  const QString clean = Clean(text);
  if (shown) {
    *shown = clean;
    // Undo descriptions without a Dutch translation in OpenCPN 5.14.2 (gui/src/undo.cpp;
    // opencpn_nl_NL.po has "Create Mark" and "Delete Mark" empty): "Herstel Create Mark".
    const wxLocale* l = wxGetLocale();
    if (l && l->GetCanonicalName().StartsWith("nl")) {
      shown->replace("Create Mark", QString::fromUtf8("markering plaatsen"));
      shown->replace("Delete Mark", QString::fromUtf8("markering verwijderen"));
    }
  }
  if (symbol) symbol->clear();
  if (destructive) *destructive = false;
  // Exact text first; then the start of the text, for lines with more after it ("Undo
  // Add Route Point"). In that order, so "Resequence Waypoints" ("Opnieuw rangschikken")
  // does not take the symbol of "Redo" ("Opnieuw").
  for (int pass = 0; pass < 2; ++pass) {
    for (const Item& it : kItems) {
      const QString en = Clean(QString::fromUtf8(it.msgid));
      const QString tr = Translated(it);
      const bool match =
          pass == 0 ? (clean.compare(tr, Qt::CaseInsensitive) == 0 ||
                       clean.compare(en, Qt::CaseInsensitive) == 0)
                    : (clean.startsWith(tr + ' ', Qt::CaseInsensitive) ||
                       clean.startsWith(en + ' ', Qt::CaseInsensitive) ||
                       clean.startsWith(tr + '(', Qt::CaseInsensitive));
      if (!match) continue;
      if (it.drop) return false;
      if (shown && it.nl && clean.compare(en, Qt::CaseInsensitive) == 0) {
        const wxLocale* l = wxGetLocale();
        if (l && l->GetCanonicalName().StartsWith("nl")) *shown = QString::fromUtf8(it.nl);
      }
      if (shown && !std::strcmp(it.msgid, "New Route...")) *shown = RouteFromHere();
      if (symbol && it.symbol) *symbol = QString::fromUtf8(it.symbol);
      if (destructive) *destructive = it.destructive;
      return true;
    }
  }
  // "Show CPA alarm" / "Hide CPA alarm": built from two strings (canvas_menu.cpp).
  const QString cpa = Translated(Item{"CPA alarm ", nullptr, false, false});
  if (symbol && !cpa.isEmpty() && clean.contains(cpa, Qt::CaseInsensitive))
    *symbol = "exclamationmark.triangle";
  return true;
}

// Text cleaned as in the menu (for titles of submenus and the menu itself).
QString ocpnios_ContextMenuText(const QString& text) { return Clean(text); }
