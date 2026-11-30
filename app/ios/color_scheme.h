// Kleuren van menubalk, statusregel en iOS-statusbalk (zie color_scheme.mm).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QCoreApplication>
#include <QVariant>

class QWidget;

// Achtergrond (bg) en tekst (fg) voor menubalk, statusregel en uitklapmenu's van het
// hoofdvenster; `dark` zet de iOS-statusbalk, alerts en systeemvensters op donker.
void OcpnIosApplyUiColors(QWidget* mainWindow, int bgR, int bgG, int bgB, int fgR,
                          int fgG, int fgB, bool dark);

// True when iOS (or macOS) is in dark mode; the app's own windows are overridden, so
// this reads the scene (color_scheme.mm).
bool ocpnios_SystemDark();

// The look of the interface (frame_ios.cpp sets it with every colour scheme change and
// when the system switches between light and dark): Day follows the system, Dusk and
// Night are always dark with a dimmed red accent, so the interface is never bright at
// night. The chart's colours stay OpenCPN's scheme.
enum OcpnIosUiLook { kUiLight = 0, kUiDark = 1, kUiDusk = 2, kUiNight = 3 };
inline int ocpnios_UiLook() {
  return QCoreApplication::instance()
             ? QCoreApplication::instance()->property("ocpnios_look").toInt()
             : kUiLight;
}
// Dusk or night: dimmed red instead of blue.
inline bool ocpnios_UiNight() { return ocpnios_UiLook() >= kUiDusk; }
// Accent colour (iOS tint): blue, a lighter blue in dark mode, dimmed red at night.
inline const char* ocpnios_Accent() {
  switch (ocpnios_UiLook()) {
    case kUiDark: return "#0a84ff";
    case kUiDusk:
    case kUiNight: return "#d06060";
    default: return "#007aff";
  }
}

// Buttons (Xander, 28 Nov 2026: "alle knoppen" in iOS 26 glass): the text or symbol in
// the standard label colour, no blue. Red only for a destructive action. Dusk and night:
// light grey, which the red filter over every sheet (night_filter.cpp) turns into the
// full night red; red itself came out a dim brown-red (it has little brightness).
inline const char* ocpnios_ButtonText() {
  switch (ocpnios_UiLook()) {
    case kUiDark: return "#ffffff";
    case kUiDusk:
    case kUiNight: return "#ececec";
    default: return "#000000";
  }
}
// The glass of a button on a card or sheet (iOS tertiary fill), and pressed.
inline const char* ocpnios_ButtonFill() {
  switch (ocpnios_UiLook()) {
    case kUiDark: return "rgba(118,118,128,0.30)";
    case kUiDusk:
    case kUiNight: return "rgba(120,60,60,0.30)";
    default: return "rgba(118,118,128,0.14)";
  }
}
inline const char* ocpnios_ButtonPressed() {
  switch (ocpnios_UiLook()) {
    case kUiDark: return "rgba(118,118,128,0.50)";
    case kUiDusk:
    case kUiNight: return "rgba(120,60,60,0.50)";
    default: return "rgba(118,118,128,0.30)";
  }
}
inline const char* ocpnios_Destructive() {
  return ocpnios_UiNight() ? "#ff6b60" : ocpnios_UiLook() == kUiDark ? "#ff453a" : "#ff3b30";
}
// Secondary label (a value on the right of a row): iOS secondaryLabel, readable in each
// look (Xander, 28 Nov 2026: the grey sound name was hard to read).
inline const char* ocpnios_SecondaryText() {
  switch (ocpnios_UiLook()) {
    case kUiDark: return "rgba(235,235,245,0.62)";
    // Dusk and night a light grey: every sheet goes through the red filter
    // (night_filter.cpp), which made the red #a05050 about 1.5:1 on black. This becomes a
    // red a step below the text.
    case kUiDusk:
    case kUiNight: return "#b0b0b0";
    default: return "rgba(60,60,67,0.62)";
  }
}
