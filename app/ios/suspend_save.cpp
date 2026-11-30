// Plugin settings on the way to the background (iOS).
//
// iOS never quits an app cleanly: it is suspended and later killed, so a plugin's
// DeInit() and destructors never run. Several plugins save (part of) their settings
// only there (watchdog alarms, autopilot_route preferences, radar state, ...), and
// those were lost after every restart. A plugin registers its own save routine in
// Init() and removes it in DeInit() (fixups in app/cmake/ios-plugins.cmake, plugin
// patches); on every transition to the background all registered routines run and
// the shared config file is flushed. OpenCPN's own settings are saved separately
// (frame_ios.cpp).
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QGuiApplication>

#include "ocpn_aui_manager.h"  // g_pauimgr

#include <wx/fileconf.h>
#include <wx/log.h>

#include <algorithm>
#include <utility>
#include <vector>

extern "C" wxFileConfig* GetOCPNConfigObject();  // ocpn_plugin.h (C linkage)
void ocpnios_RemoveSuspendSave(void* ctx);

namespace {
using SaveFn = void (*)(void*);
std::vector<std::pair<SaveFn, void*>>& Savers() {
  static std::vector<std::pair<SaveFn, void*>> v;
  return v;
}

void SaveAll() {
  for (const auto& s : Savers()) s.first(s.second);
  if (wxFileConfig* c = GetOCPNConfigObject()) {
    // The layout of plugin panes (which Dashboard windows are shown, and where) is
    // saved by OpenCPN only on exit (MyFrame::OnCloseWindow).
    if (g_pauimgr) {
      const wxString path = c->GetPath();
      c->SetPath("/AUI");
      c->Write("AUIPerspective", g_pauimgr->SavePerspective());
      c->SetPath(path);
    }
    c->Flush();
  }
  if (!Savers().empty())
    wxLogMessage("iOS: plugin settings saved (background), %d plugins",
                 static_cast<int>(Savers().size()));
}

void Connect() {
  static bool connected = false;
  if (connected || !qGuiApp) return;
  connected = true;
  QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp,
                   [](Qt::ApplicationState st) {
                     if (st != Qt::ApplicationActive) SaveAll();
                   });
}
}  // namespace

// Called by a plugin in Init(): fn(ctx) saves its settings.
void ocpnios_AddSuspendSave(void (*fn)(void*), void* ctx) {
  ocpnios_RemoveSuspendSave(ctx);
  Savers().emplace_back(fn, ctx);
  Connect();
}

// Called by a plugin in DeInit() (switched off, language change): its object goes.
void ocpnios_RemoveSuspendSave(void* ctx) {
  auto& v = Savers();
  v.erase(std::remove_if(v.begin(), v.end(),
                         [ctx](const std::pair<SaveFn, void*>& s) { return s.second == ctx; }),
          v.end());
}
