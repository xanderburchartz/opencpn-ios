// Crash report after a restart (crash_report.mm).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// One user action for the report ("tool: Route", "open: Settings"). Kept on disk, the last
// 50, so they survive a crash. No positions, no file names: the text is cut to a short label.
void ocpnios_Crumb(const char* utf8);

// From ocpnios_OnStartupDone (frame_ios.cpp): event filters for the actions, and the report
// sheet when the previous run stopped unexpectedly.
void ocpnios_CrashReportStart();
