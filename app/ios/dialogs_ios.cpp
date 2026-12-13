// iOS parts of smaller OpenCPN dialogs: the About dialog (phone layout, Help opens
// the online manual). These are members of the core classes; they live here so that
// the core files only carry the hooks that call them.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <wx/wx.h>
#include <wx/filename.h>
#include <wx/html/htmlwin.h>
#include <wx/hyperlink.h>
#include <wx/scrolwin.h>
#include <wx/spinctrl.h>
#include <wx/listctrl.h>

#include <QHeaderView>
#include <QTreeView>
#include <wx/utils.h>

#include <fstream>
#include <sstream>

#include "about_frame_impl.h"
#include "cm93.h"  // CM93OffsetDialog
#include "chcanv.h"
#include "ocpn_frame.h"  // gFrame
#ifdef OCPNIOS_OCPN_MASTER
#include "manual/manual.h"
#else
#include "manual.h"
#endif
#include "ocpn_platform.h"  // g_Platform
#include "share_sheet.h"

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
void ocpnios_OpenUrl(const wxString& url);             // app_version.mm

#ifdef __OCPN__IOS__
QString ocpnios_AppVersionLine();  // app_version.mm
QString ocpnios_PortLine();
void IosVersionCopy(wxStaticText* ver, wxStaticText* port);  // options_ios.cpp
// A page from OpenCPN's data folder (authors, licence) as a sheet with Done. In the About
// dialog itself it replaced the dialog's content with an empty page and no way back but
// Done (TestFlight build 10). Links in the page open in Safari.
static void IosShowHtmlSheet(wxWindow* parent, const wxString& title, const char* file) {
  wxString dir = g_Platform->GetSharedDataDir();
  if (!dir.EndsWith("/")) dir += "/";
  // The data folder has "authors.html"; OpenCPN asks for "Authors.html", which a
  // case-sensitive file system (the device) does not find.
  std::ifstream in((dir + file).ToStdString());
  std::stringstream ss;
  ss << in.rdbuf();
  wxDialog dlg(parent, wxID_ANY, title);
  auto* vbox = new wxBoxSizer(wxVERTICAL);
  auto* html = new wxHtmlWindow(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                wxHW_SCROLLBAR_AUTO);
  html->SetPage(wxString::FromUTF8(ss.str().c_str()));
  html->Bind(wxEVT_HTML_LINK_CLICKED, [](wxHtmlLinkEvent& e) {
    const wxString href = e.GetLinkInfo().GetHref();
    if (href.StartsWith("http") || href.StartsWith("mailto:")) wxLaunchDefaultBrowser(href);
  });
  vbox->Add(html, 1, wxALL | wxEXPAND, 10);
  auto* buttons = new wxStdDialogButtonSizer();
  buttons->AddButton(new wxButton(&dlg, wxID_OK, _("OK")));
  buttons->Realize();
  vbox->Add(buttons, 0, wxALL | wxEXPAND, 10);
  dlg.SetSizer(vbox);
  dlg.SetSize(parent->GetSize());
  dlg.ShowModal();
}

// iOS: phone layout of the About dialog (called at the end of the constructor).
void AboutFrameImpl::IosPhoneLayout() {
  // - Hide the logo: it took ~40% of the width.
  m_bitmapLogo->Hide();
  // - The version as TestFlight shows it ("5.14.2 (build 10)"), and below it in small
  //   grey the commit of the port and the OpenCPN version; a tap copies them.
  m_staticTextVersion->SetLabel(
      wxString::FromUTF8(ocpnios_AppVersionLine().toUtf8().constData()));
  {
    auto* port = new wxStaticText(m_staticTextVersion->GetParent(), wxID_ANY,
                                  wxString::FromUTF8(ocpnios_PortLine().toUtf8().constData()));
    if (wxSizer* vs = m_staticTextVersion->GetContainingSizer()) {
      int i = 0;
      for (wxSizerItem* it : vs->GetChildren()) {
        if (it->GetWindow() == m_staticTextVersion) break;
        i++;
      }
      vs->Insert(i + 1, port, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
    }
    IosVersionCopy(m_staticTextVersion, port);
  }
  // - No file paths: an iOS user cannot open them (HIG review 26 Nov 2026, item 17).
  //   The config file row goes; the log file link opens the iOS share sheet, so the
  //   log can be mailed or saved to Files. Rows must not stretch (large empty areas).
  m_staticTextIniFile->Hide();
  m_hyperlinkIniFile->Hide();
  const wxString logPath = m_hyperlinkLogFile->GetURL();
  m_hyperlinkLogFile->SetLabel(_("Send"));
  m_hyperlinkLogFile->SetToolTip(wxEmptyString);
  // Size from the new label (the best size of the long path was still cached). No
  // 44 pt height here: the generic link draws its text at the top, above the label.
  m_hyperlinkLogFile->InvalidateBestSize();
  m_hyperlinkLogFile->Bind(wxEVT_HYPERLINK, [logPath](wxHyperlinkEvent&) {
    ocpnios_ShareFile(logPath.utf8_str());
  });
  if (auto* row = dynamic_cast<wxBoxSizer*>(m_hyperlinkLogFile->GetContainingSizer())) {
    if (wxSizerItem* it = m_scrolledWindowAbout->GetSizer()->GetItem(row))
      it->SetProportion(0);
  }
  // - The source of the background map and of the coastline for Weather Routing, as the
  //   licence of OpenStreetMap (ODbL) asks (OCI-173). The notice itself is not translated.
  {
    auto* col = new wxBoxSizer(wxVERTICAL);
    col->Add(new wxStaticText(m_scrolledWindowAbout, wxID_ANY,
                              ocpnios_Tr("Background map and coastline", "Achtergrondkaart en kustlijn")));
    auto* osm = new wxHyperlinkCtrl(m_scrolledWindowAbout, wxID_ANY,
                                    wxString::FromUTF8("© OpenStreetMap contributors, ODbL"),
                                    "https://www.openstreetmap.org/copyright", wxDefaultPosition,
                                    wxDefaultSize, wxHL_ALIGN_LEFT | wxNO_BORDER);
    osm->SetNormalColour(wxColour(0, 122, 255));
    wxFont plain = m_hyperlinkLogFile->GetFont();  // not underlined, as the other links
    plain.SetUnderlined(false);
    osm->SetFont(plain);
    osm->SetMinSize(wxSize(osm->GetBestSize().x, 44));
    osm->Bind(wxEVT_HYPERLINK, [](wxHyperlinkEvent& e) { ocpnios_OpenUrl(e.GetURL()); });
    col->Add(osm);
    m_scrolledWindowAbout->GetSizer()->Add(col, 0, wxALL | wxEXPAND, 5);
  }
  for (wxSizerItem* it : m_scrolledWindowAbout->GetSizer()->GetChildren())
    it->SetProportion(0);
  // - Bottom links: white on grey became white on white (wxQt does not paint the
  //   background behind the link). Use the normal link colour on the window colour
  //   (wxNullColour gave black).
  const wxColour bg = m_scrolledWindowAbout->GetBackgroundColour();
  m_panelMainLinks->SetBackgroundColour(bg);
  for (wxHyperlinkCtrl* link : {m_hyperlinkWebsite, m_hyperlinkHelp, m_hyperlinkLicense}) {
    link->SetNormalColour(wxColour(0, 122, 255));
    link->SetBackgroundColour(bg);
    // Tap target at least 44 pt high and a bit wider than the text ("Help" was
    // 36x20 pt). On iOS wx counts a tap anywhere in the control (hyperlinkg.cpp).
    link->SetMinSize(wxSize(link->GetBestSize().x + 16, 44));
    // No 20 pt border around each link: License fell off the right edge on an iPhone.
    if (wxSizer* row = link->GetContainingSizer())
      if (wxSizerItem* it = row->GetItem(link)) it->SetBorder(0);
  }
  // Authors and License as a sheet of their own (IosShowHtmlSheet). Bound after the
  // dialog's own handlers, so these run first and the dialog keeps its content.
  m_hyperlinkAuthors->Bind(wxEVT_HYPERLINK, [this](wxHyperlinkEvent&) {
    IosShowHtmlSheet(this, m_hyperlinkAuthors->GetLabel(), "authors.html");
  });
  m_hyperlinkLicense->Bind(wxEVT_HYPERLINK, [this](wxHyperlinkEvent&) {
    IosShowHtmlSheet(this, m_hyperlinkLicense->GetLabel(), "license.html");
  });
  SetMinSize(wxSize(-1, -1));
  m_scrolledWindowAbout->Layout();
  Layout();
}

// iOS: the local help page only links to opencpn.org, and Help was otherwise
// only in the menu bar, which iOS hides. Open the online manual in Safari.
void AboutFrameImpl::IosLaunchManual() {
  wxString datadir = g_Platform->GetSharedDataDir();
  Manual(this, datadir.ToStdString()).Launch("Toc");
}

// iOS: the CM93 cell offset window (cm93.cpp, CM93OffsetDialog) as an iOS sheet (build 11,
// 3c): the list of cells over the full width with only the columns a user reads (cell,
// scale, the two user offsets), under it the two offsets as form rows ("label  [field]").
// OK goes: the sheet's Done presses it (window_fit.cpp). Once per dialog.
void ocpnios_Cm93OffsetLayout(wxWindow* ww) {
  auto* dlg = dynamic_cast<CM93OffsetDialog*>(ww);
  if (!dlg || !dlg->GetHandle() || dlg->GetHandle()->property("ocpnios_cm93form").toBool())
    return;
  dlg->GetHandle()->setProperty("ocpnios_cm93form", true);
  auto* top = dynamic_cast<wxBoxSizer*>(dlg->GetSizer());
  if (!top) return;
  top->SetOrientation(wxVERTICAL);
  wxListCtrl* lc = nullptr;  // OCPNOffsetListCtrl, only declared in cm93.h
  for (wxWindow* c : dlg->GetChildren())
    if (auto* l = dynamic_cast<wxListCtrl*>(c)) lc = l;
  if (lc) {
    if (wxSizerItem* it = top->GetItem(lc)) {
      it->SetFlag(wxEXPAND | wxLEFT | wxRIGHT | wxTOP);
      it->SetBorder(16);
      it->SetProportion(1);
    }
    lc->SetMinSize(wxSize(-1, 200));
    if (auto* tv = qobject_cast<QTreeView*>(lc->GetHandle())) {
      // 0 cell, 1 M_COVR ID, 2 scale, 3 wgsox, 4 wgsoy, 5 user X, 6 user Y.
      for (int c : {1, 3, 4}) tv->setColumnHidden(c, true);
      tv->header()->setSectionResizeMode(QHeaderView::Stretch);
      // Short headers for the offsets ("User X Offset" was cut off): X and Y in metres.
      {
        // "Cell Scale" was cut off on a narrow iPhone: the column holds the scale.
        wxListItem head;
        head.SetMask(wxLIST_MASK_TEXT);
        head.SetText(_("Scale"));
        lc->SetColumn(2, head);
      }
      for (int c : {5, 6}) {
        wxListItem head;
        head.SetMask(wxLIST_MASK_TEXT);
        head.SetText(wxString::Format("%s (%s)", c == 5 ? "X" : "Y", _("meters")));
        lc->SetColumn(c, head);
      }
      tv->setRootIsDecorated(false);
    }
  }
  // The column with the two offsets and OK.
  for (wxSizerItem* it : top->GetChildren()) {
    auto* col = dynamic_cast<wxBoxSizer*>(it->GetSizer());
    if (!col) continue;
    std::vector<std::pair<wxStaticText*, wxSpinCtrl*>> rows;
    wxStaticText* label = nullptr;
    wxButton* ok = nullptr;
    for (wxSizerItem* c : col->GetChildren()) {
      if (auto* st = dynamic_cast<wxStaticText*>(c->GetWindow())) label = st;
      if (auto* sp = dynamic_cast<wxSpinCtrl*>(c->GetWindow()); sp && label)
        rows.push_back({label, sp}), label = nullptr;
      if (auto* b = dynamic_cast<wxButton*>(c->GetWindow())) ok = b;
    }
    if (rows.empty()) continue;
    for (auto& [l, sp] : rows) {
      col->Detach(l);
      col->Detach(sp);
    }
    if (ok) ok->Hide();
    while (col->GetItemCount() > 0) col->Remove(0);  // the spacer at the top
    auto* form = new wxFlexGridSizer(2, 8, 12);
    form->AddGrowableCol(0);
    for (auto& [l, sp] : rows) {
      form->Add(l, 0, wxALIGN_CENTER_VERTICAL);
      sp->SetMinSize(wxSize(120, -1));
      form->Add(sp, 0, wxALIGN_CENTER_VERTICAL);
    }
    // On a card, as the forms in Settings (the sheet style paints a group box as one).
    auto* card = new wxStaticBoxSizer(wxVERTICAL, dlg, "");
    {
      wxFont tiny = card->GetStaticBox()->GetFont();
      tiny.SetPointSize(1);  // no heading line (see options_ios.cpp)
      card->GetStaticBox()->SetFont(tiny);
      if (QWidget* q = card->GetStaticBox()->GetHandle())
        q->setStyleSheet(q->styleSheet() + "QGroupBox { margin-top: 0px; padding-top: 0px; }");
      card->GetStaticBox()->Lower();
    }
    card->Add(form, 0, wxEXPAND | wxALL, 12);
    col->Add(card, 0, wxEXPAND | wxALL, 16);
    if (ok) col->Add(ok, 0);  // kept for the sheet's Done, hidden
    it->SetFlag(wxEXPAND);
    it->SetBorder(0);
    break;
  }
  dlg->Layout();
}

// Settings > Chart Display > CM93 > Offset (Xander, 28 Nov 2026): the offset window as
// the chart menu opens it (canvas_menu.cpp, ID_DEF_MENU_CM93OFFSET_DIALOG), for the CM93
// chart on screen when the chart is a single CM93 chart, otherwise for no chart.
void ocpnios_OpenCm93Offset() {
  ChartCanvas* cc = gFrame ? gFrame->GetPrimaryCanvas() : nullptr;
  if (!cc) return;
  if (!g_pCM93OffsetDialog) g_pCM93OffsetDialog = new CM93OffsetDialog(wxTheApp->GetTopWindow());
  cm93compchart* pch = nullptr;
  if (!cc->GetVP().b_quilt && cc->m_singleChart &&
      cc->m_singleChart->GetChartType() == CHART_TYPE_CM93COMP)
    pch = static_cast<cm93compchart*>(cc->m_singleChart);
  g_pCM93OffsetDialog->SetCM93Chart(pch);
  g_pCM93OffsetDialog->Show();
  g_pCM93OffsetDialog->UpdateMCOVRList(cc->GetVP());
}
#endif
