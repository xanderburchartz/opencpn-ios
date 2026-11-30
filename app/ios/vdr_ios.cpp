// The VDR plugin's playback window (vdr_pi, "VDR Control") in the look of the other sheets:
// it is a plain wxWindow painted in the dialog colour DILG1 (a beige band in the grey
// sheet), its file name row did not fill the width (the name was cut at its start: "...n
// bestand geladen") and the time stood against the screen edge. The plugin itself is not
// changed.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QCoreApplication>
#include <QVariant>
#include <QWidget>

#include <wx/bmpbuttn.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/window.h>

void ocpnios_VdrLook(wxWindow* root) {
  if (!root) return;
  wxWindow* c = wxWindow::FindWindowByName("VDR Control", root);
  if (!c || !c->GetSizer()) return;
  // The sheet colour (grouped background), in every look; the plugin sets DILG1 again
  // when the colour scheme changes.
  const bool dark = QCoreApplication::instance() &&
                    QCoreApplication::instance()->property("ocpnios_dark").toBool();
  const wxColour sheet = dark ? wxColour(0, 0, 0) : wxColour(0xf2, 0xf2, 0xf7);
  if (c->GetBackgroundColour() != sheet) {
    c->SetBackgroundColour(sheet);
    c->Refresh();
  }
  QWidget* q = c->GetHandle();
  if (!q || q->property("ocpnios_vdrlook").toBool()) return;
  q->setProperty("ocpnios_vdrlook", true);
  wxSizer* main = c->GetSizer();
  for (wxSizerItem* it : main->GetChildren()) {
    // The row with the settings and load buttons and the file name: over the width.
    if (it->IsSizer()) {
      for (wxSizerItem* k : it->GetSizer()->GetChildren())
        if (k->IsWindow() && dynamic_cast<wxBitmapButton*>(k->GetWindow())) {
          it->SetFlag(it->GetFlag() | wxEXPAND);
          break;
        }
      continue;
    }
    // The time: in line with the labels below it, off the screen edge.
    if (it->IsWindow() && dynamic_cast<wxStaticText*>(it->GetWindow())) {
      it->SetFlag(it->GetFlag() | wxLEFT | wxRIGHT);
      it->SetBorder(16);
    }
  }
  c->Layout();
}

#endif  // __OCPN__IOS__
