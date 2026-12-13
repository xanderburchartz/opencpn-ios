// A window under one that waits in ShowModal() stays open and gets no taps (OCI-150).
//
// wxQt shows a dialog before it makes it modal, and Qt blocks the other windows only for a
// window that is modal when it is shown. So the sheet under a modal one still took taps: its
// own Close deleted it, its children with it, also the dialog that waited in ShowModal() on
// the stack of one of its functions (Navico autopilot, Settings, Snapshots: the app aborted).
//
// Only the windows that were open when the modal one came: what the modal window opens itself
// works as before. Not the main window and the floating panels: the chart can be moved, and an
// autopilot panel be used, beside a sheet.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#include <cstdlib>
#include <vector>

#include <QWidget>

#include <wx/app.h>
#include <wx/dialog.h>
#include <wx/eventfilter.h>
#include <wx/log.h>
#include <wx/modalhook.h>
#include <wx/weakref.h>

#include "ocpn_frame.h"

extern MyFrame* gFrame;

namespace {

struct Modal {
  wxDialog* dialog;
  std::vector<wxWeakRef<wxWindow>> below;  // open when it came
};
std::vector<Modal> s_modals;                     // the last one is on top
std::vector<wxWeakRef<wxWindow>> s_closeLater;  // closed as soon as nothing waits on them

// The window that waits on top of `w`, or null.
wxDialog* ModalOver(wxWindow* w) {
  if (!w || w == gFrame) return nullptr;
  for (auto m = s_modals.rbegin(); m != s_modals.rend(); ++m) {
    if (m->dialog == w) return nullptr;
    for (const auto& b : m->below)
      if (b.get() == w) return s_modals.back().dialog;
  }
  return nullptr;
}

class Hook : public wxModalDialogHook {
 protected:
  int Enter(wxDialog* d) override {
    Modal m{d, {}};
    for (wxWindow* t : wxTopLevelWindows)
      if (t != d && t != gFrame && t->IsShown()) m.below.emplace_back(t);
    s_modals.push_back(std::move(m));
    return wxID_NONE;
  }
  void Exit(wxDialog* d) override {
    for (auto m = s_modals.rbegin(); m != s_modals.rend(); ++m)
      if (m->dialog == d) {
        s_modals.erase(std::next(m).base());
        break;
      }
    if (s_closeLater.empty()) return;
    // After the function that waited has returned.
    wxTheApp->CallAfter([]() {
      auto later = std::move(s_closeLater);
      s_closeLater.clear();
      for (const auto& w : later)
        if (w) w->Close();
    });
  }
};

class CloseFilter : public wxEventFilter {
 public:
  int FilterEvent(wxEvent& ev) override {
    if (s_modals.empty() || ev.GetEventType() != wxEVT_CLOSE_WINDOW) return Event_Skip;
    auto* w = dynamic_cast<wxWindow*>(ev.GetEventObject());
    wxDialog* top = ModalOver(w);
    if (!top) return Event_Skip;
    auto& close = static_cast<wxCloseEvent&>(ev);
    const QWidget* q = top->GetHandle();
    const bool alert = q && q->property("ocpnios_nativealert").toBool();
    wxLogMessage("opencpn-ios: '%s' stays open under '%s'", w->GetLabel(), top->GetLabel());
    if (!close.CanVeto() || !top->IsShown() || alert) {
      // It has to close, or the one on top is closing already or is an iOS alert.
      s_closeLater.emplace_back(w);
    } else {
      wxWeakRef<wxDialog> guard(top);
      top->CallAfter([guard]() {
        if (guard && guard->IsShown()) guard->Close();
      });
    }
    if (close.CanVeto()) close.Veto();
    return Event_Processed;
  }
};

bool Off() {  // to see the fault again
  static const bool off = std::getenv("OCPNIOS_TEST_NO_MODAL_GUARD") != nullptr;
  return off;
}

}  // namespace

bool ocpnios_UnderModal(QWidget* top) {
  return !s_modals.empty() && top && ModalOver(wxWindow::QtRetrieveWindowPointer(top));
}

void ocpnios_ModalGuardStart() {
  if (Off()) return;
  (new Hook)->Register();
  wxEvtHandler::AddFilter(new CloseFilter);
}
