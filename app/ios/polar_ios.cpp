// The Polar plugin's window (polar_pi, "Polar Diagram") on iOS (design B-15, 7 Dec 2026):
// the diagram fills the window under a segment Diagram | Table, a row of wind speed chips
// and, in the NMEA mode, one record button. The title bar has a View button (a sheet with
// the data source, the boat speed, the circles and the angle step, and a Filter page) and a File
// button (load, save, clear data). Every control selects in the plugin's own choice or
// presses its own button, so the plugin does what it always does. The plugin itself is
// not changed.
//
// Copyright (C) 2026 the OpenCPN for iOS contributors. GPL-2.0-or-later.

#ifdef __OCPN__IOS__

#include <QAction>
#include <QBoxLayout>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QRegularExpression>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QGuiApplication>
#include <QIcon>
#include <QLineEdit>
#include <QMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/config.h>
#include <wx/dialog.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/pen.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/statline.h>
#include <wx/textctrl.h>
#include <wx/tglbtn.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/toplevel.h>
#include <wx/weakref.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

QPushButton* ocpnios_MakeHeaderButton(QWidget* parent, const QString& text, bool bold);  // window_fit.cpp
QImage ocpnios_SymbolImage(const char* name, int pointSize);                       // ios_look.mm
#include "color_scheme.h"  // ocpnios_ButtonText
#include "navutil.h"      // pConfig
#include "polar_table.h"
#include "polar_view_ios.h"
#include "share_sheet.h"
#include "wr_form_view.h"

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
wxString ocpnios_TrC(const char* ctx, const char* en, const char* nl);  // ios_tr.cpp
void ocpnios_ShowChoiceSheet(const QString& title, const QString& message,
                             const std::vector<QString>& choices,
                             const std::vector<bool>& destructive, QWidget* anchor,
                             const QString& cancel, std::function<void(int)> done,
                             const std::vector<bool>& at_once = {});  // action_sheet.mm
void ocpnios_SetPopoverAnchor(QWidget* button);                 // window_fit.cpp
void ocpnios_SetPopover(wxWindow* dlg, bool on);               // window_fit.cpp
void ocpnios_AskText(const QString& title, const QString& message, const QString& value, bool number, const QString& ok,
                     const QString& cancel, std::function<void(QString)> done, const QString& unit = {},
                     const QString& clear = {});  // action_sheet.mm
void ocpnios_RefitSheet(QWidget* w);                            // window_fit.cpp
void ocpnios_BalanceTitle(QWidget* header);                      // window_fit.cpp
void ocpnios_NextPickIs(const QString& path);                    // file_picker.mm
QString ocpnios_LastPickedFile();                                // file_picker.mm
void ocpnios_ClearLastPickedFile();                              // file_picker.mm
bool ocpnios_pick_open_file(const QString& title, const QString& dir, QString* out);  // file_picker.mm

namespace {

bool IsPolar(wxWindow* top) {
  auto* tl = dynamic_cast<wxTopLevelWindow*>(top);
  if (!tl) return false;
  const wxString t = tl->GetTitle();
  return t == wxGetTranslation("Polar Diagram", "opencpn-polar_pi") || t == "Polar Diagram";
}

QString Q(const wxString& s) { return QString::fromUtf8(s.utf8_str().data()); }

void ForEachWindow(wxWindow* w, const std::function<void(wxWindow*)>& f) {
  for (wxWindow* c : w->GetChildren()) {
    if (c->IsTopLevel()) continue;
    f(c);
    ForEachWindow(c, f);
  }
}

// The label in front of a choice: the static text just before it in its sizer.
wxStaticText* LabelOf(wxChoice* ch) {
  wxSizer* s = ch->GetContainingSizer();
  if (!s) return nullptr;
  wxStaticText* prev = nullptr;
  for (wxSizerItem* it : s->GetChildren()) {
    if (it->GetWindow() == ch) return prev;
    prev = it->IsWindow() ? dynamic_cast<wxStaticText*>(it->GetWindow()) : nullptr;
  }
  return nullptr;
}

// As a tap in the plugin's own list: through the Qt combo box, so wxQt sends the choice
// event as it always does (an event made here left the diagram empty).
void Send(wxChoice* ch, int i) {
  if (auto* cb = qobject_cast<QComboBox*>(ch->GetHandle())) {
    cb->setCurrentIndex(i);
    emit cb->activated(i);
  }
}

// The splitter with the diagram (first pane) and the data table (second pane, with
// "Clear Data" and "Record Start"). The segment over the window shows one of the two.
struct TableState {
  wxWeakRef<wxSplitterWindow> sp;
  wxWeakRef<wxWindow> diagram;
  wxWeakRef<wxWindow> pane;
  wxSplitMode mode = wxSPLIT_HORIZONTAL;
};
TableState s_table;

// The main screen (design B-15, 7 Dec 2026): a segment Diagram | Table, a row of chips
// for the wind speed (the plugin's wind choice: any, 2 to 40 kn, max only; only the
// speeds the table has data for) and one record button (the plugin's record toggle).
// What the plugin does stays its own: a chip selects in its choice, the button presses
// its toggle.
struct MainState {
  wxWeakRef<wxWindow> top;
  wxWeakRef<wxChoice> wind;
  wxWeakRef<wxChoice> mode;
  wxWeakRef<wxToggleButton> record;
  wxWeakRef<wxGrid> grid;
  wxWeakRef<wxRadioButton> segDiagram;
  wxWeakRef<wxRadioButton> segTable;
  wxSizer* seg = nullptr;  // the segment's row in the window's sizer
  wxSizer* lowRow = nullptr;  // segment, chips and record button in one row (Low)
  QPointer<QPushButton> viewButton;
  QPointer<QPushButton> saveButton;  // in the place of Done while there is something to save
  QPointer<QLabel> title;
  wxWeakRef<wxChoice> rings;    // speed circles: 6, 9, 12, 18, 24 kn
  wxWeakRef<wxChoice> degrees;  // angle step: 5, 10, 15 degrees
  wxWeakRef<wxChoice> source;   // boat speed: Speedo (STW), GPS (SOG)
  wxWeakRef<wxButton> filter, save, load, clear;
  wxWeakRef<wxWindow> chipHost;
  wxWeakRef<wxWindow> recordHost;
  wxWeakRef<wxWindow> usedHost;  // the boats with this polar (OCI-197)
  QPointer<QLabel> usedText;
  QPointer<QPushButton> useButton;
  QString usedKey;
  QPointer<QWidget> chips;
  QPointer<QPushButton> recordButton;
  QPointer<QTimer> timer;
  QString chipKey;  // the chips shown now, rebuilt only when that changes
  qint64 recordSince = 0;
};
MainState s_main;

void UpdateMain();

QString QTr(const char* en, const char* nl) { return Q(ocpnios_Tr(en, nl)); }

// Wind speed in m/s (design B-15, View > Wind). The plugin keeps a preference for this
// (PolarUseMS) but nothing reads it: an own setting, shown in the chips, the table's
// column labels, the legend and the cell sheet. Stored and entered values stay knots.
int s_windMs = -1;  // -1: not read yet

bool WindMs() {
  if (s_windMs < 0) {
    long v = 0;
    if (wxConfigBase* c = wxConfigBase::Get(false)) c->Read("/Settings/iOS/PolarWindMS", &v, 0L);
    s_windMs = v ? 1 : 0;
  }
  return s_windMs == 1;
}

// A wind speed of the table (2 to 40 kn) as shown: "6 kn" or "3.1 m/s".
wxString WindText(int kn) {
  if (WindMs()) return wxString::Format("%.1f m/s", kn * 1852.0 / 3600.0);
  return wxString::Format("%d kn", kn);
}

// The table's column labels: the wind speed in knots (as the plugin sets them) or m/s.
void ColumnLabels() {
  wxGrid* g = s_main.grid.get();
  if (!g) return;
  const bool ms = WindMs();
  for (int c = 0; c < std::min(20, g->GetNumberCols()); c++) {
    const int kn = 2 * (c + 1);
    const wxString l = ms ? wxString::Format("%.1f", kn * 1852.0 / 3600.0) : wxString::Format("%d", kn);
    if (g->GetColLabelValue(c) != l) g->SetColLabelValue(c, l);
  }
  // Room for a speed at a large text size: the plugin's 40 cut off both ends of it (OCI-190).
  int w = 0, h = 0;
  const wxFont cells = g->GetDefaultCellFont(), labels = g->GetLabelFont();
  g->GetTextExtent("88.88", &w, &h, nullptr, nullptr, &cells);
  const int col = std::max(40, w + 8);
  g->GetTextExtent(wxString::FromUTF8("180\xC2\xB0"), &w, &h, nullptr, nullptr, &labels);
  const int row = std::max(50, w + 8);
  if (g->GetColSize(0) != col) g->SetDefaultColSize(col, true);
  if (g->GetRowLabelSize() != row) g->SetRowLabelSize(row);
}

void SetWindMs(bool on) {
  s_windMs = on ? 1 : 0;
  if (wxConfigBase* c = wxConfigBase::Get(false)) {
    c->Write("/Settings/iOS/PolarWindMS", on ? 1L : 0L);
    c->Flush();
  }
  ColumnLabels();
  s_main.chipKey.clear();
  if (s_table.diagram) s_table.diagram->Refresh();
}

// Shows one pane of the splitter: the diagram or the table.
void ShowPane(wxWindow* show) {
  wxSplitterWindow* sp = s_table.sp.get();
  if (!sp || !show) return;
  wxWindow* other = show == s_table.diagram.get() ? s_table.pane.get() : s_table.diagram.get();
  if (sp->IsSplit()) {
    if (other) sp->Unsplit(other);
  } else if (sp->GetWindow1() != show) {
    if (wxWindow* cur = sp->GetWindow1()) cur->Hide();
    show->Show();
    sp->Initialize(show);
  }
  // Initialize keeps the pane where it was in the split (the table in the lower third):
  // it fills the splitter.
  const wxSize cs = sp->GetClientSize();
  if (sp->GetWindow1() == show && show->GetSize() != cs) {
    show->SetSize(0, 0, cs.x, cs.y);
    show->Layout();
  }
}

// A wide window (an iPad, design B-15): the diagram on the left, the table on the right,
// without the segment.
// A low window (an iPhone in landscape): segment, chips and record button in one row
// above the diagram, which gets the rest of the height.
bool Low(wxWindow* top) { return top && top->GetClientSize().y < 560; }
bool Wide(wxWindow* top) { return top && !Low(top) && top->GetClientSize().x >= 900; }
// An iPad sheet (720 pt and wider): View, Filter and a cell open as popovers. Not an
// iPhone in landscape, which is as wide.
bool PadSheet(wxWindow* top) { return top && !Low(top) && top->GetClientSize().x >= 700; }

void ShowBoth() {
  wxSplitterWindow* sp = s_table.sp.get();
  wxWindow* d = s_table.diagram.get();
  wxWindow* t = s_table.pane.get();
  if (!sp || !d || !t) return;
  const int w = sp->GetClientSize().x;
  if (sp->IsSplit() && sp->GetSplitMode() == wxSPLIT_VERTICAL && sp->GetWindow1() == d) {
    // Half and half, also after the iPad turned.
    if (std::abs(sp->GetSashPosition() - w / 2) > 4) sp->SetSashPosition(w / 2);
    return;
  }
  if (sp->IsSplit()) sp->Unsplit();
  d->Show();
  t->Show();
  sp->SplitVertically(d, t, w / 2);
}

// Wind speeds with data: the table's columns are 2, 4, ... 40 kn (choice items 1 to 20).
std::vector<int> WindsWithData() {
  std::vector<int> out;
  wxGrid* g = s_main.grid.get();
  if (!g) return out;
  for (int c = 0; c < std::min(20, g->GetNumberCols()); c++)
    for (int r = 0; r < g->GetNumberRows(); r++)
      if (!g->GetCellValue(r, c).Trim().IsEmpty()) {
        out.push_back(c + 1);
        break;
      }
  return out;
}

QString ChipStyle() {
  const bool night = ocpnios_UiNight();
  const int look = ocpnios_UiLook();
  const QString fill = ocpnios_ButtonFill();
  const QString text = ocpnios_ButtonText();
  // At night the red filter over the sheet (night_filter.cpp) turns light grey into the
  // full night red: the chosen chip in that, with black text.
  const QString accent = night ? "#ececec" : ocpnios_Accent();
  const QString onText = night ? "#000000" : "#ffffff";
  (void)look;
  return QString("QPushButton { background: %1; color: %2; border: none; border-radius: 15px;"
                 " padding: 0px 14px; min-height: 30px; max-height: 30px; }"
                 "QPushButton:checked { background: %3; color: %4; }")
      .arg(fill, text, accent, onText);
}

void SelectWind(int i) {
  if (s_main.wind && s_main.wind->GetSelection() != i) Send(s_main.wind.get(), i);
  UpdateMain();
}

void RebuildChips(const std::vector<int>& items) {
  std::vector<std::pair<int, QString>> chips;
  for (int i : items)
    chips.emplace_back(i, i == 0    ? Q(ocpnios_TrC("polar wind chip", "All", "Alle"))
                          : i == 21 ? Q(ocpnios_TrC("polar wind chip", "Max", "Max"))
                                    : Q(WindText(2 * i)));
  ocpnios_PolarSetChips(s_main.chips, chips, s_main.wind ? s_main.wind->GetSelection() : 0,
                        [](int i) { SelectWind(i); });
}

QString RecordStyle(bool on) {
  return QString("QPushButton { background: %1; color: %2; border: none; border-radius: 22px;"
                 " padding: 0px 22px; min-height: 44px; max-height: 44px; font-weight: 600; }")
      .arg(on ? "#ff3b30" : QString(ocpnios_ButtonFill()),
           on ? "#ffffff" : QString(ocpnios_ButtonText()));
}

void PressRecord() {
  wxToggleButton* t = s_main.record.get();
  if (!t) return;
  t->SetValue(!t->GetValue());
  wxCommandEvent ev(wxEVT_TOGGLEBUTTON, t->GetId());
  ev.SetEventObject(t);
  ev.SetInt(t->GetValue() ? 1 : 0);
  t->GetEventHandler()->ProcessEvent(ev);
  s_main.recordSince = t->GetValue() ? QDateTime::currentMSecsSinceEpoch() : 0;
  UpdateMain();
}

// The table in the colours of the look. The plugin's grid stays white with grey labels in
// every colour scheme; under the red filter at night (night_filter.cpp) that became a bright
// red sheet. Dark, dusk and night: a dark table with light grey text, which the filter turns
// into the night red. Light: the plugin's own colours again.
void GridColours(bool force = false) { ocpnios_PolarGridColours(s_main.grid.get(), force); }

// A new look (day, dusk, night) at once, not with the next tick of the timer: the table
// was a bright red sheet under the night filter for a moment.
class LookWatch : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (obj == qApp && ev->type() == QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent*>(ev)->propertyName() == "ocpnios_look") {
      GridColours();
      // Once more after the sheets got their new look (ocpnios_RefreshSheetLooks, after
      // this): the strip under the scroll bar stayed bright red at night.
      QTimer::singleShot(300, [] { GridColours(true); });
    }
    return false;
  }
};

// Width of the record button's host in the low row: 230 pt, or more when the text needs
// it (large text: "Start opname" ran out of its button). Measured for the longer of the
// two texts, with a running time, so the button does not grow while recording.
int RecordRowWidth() {
  int w = 230;
  if (QPushButton* b = s_main.recordButton.data()) {
    b->ensurePolished();
    const QFontMetrics fm(b->font());
    const int text =
        std::max(fm.horizontalAdvance(QString::fromUtf8("●  ") +
                                      QTr("Start recording", "Start opname")),
                 fm.horizontalAdvance(QString::fromUtf8("■  ") +
                                      QTr("Stop recording", "Stop opname") + "  88:88"));
    w = std::max(w, text + 2 * 22 + 2 * 12 + 8);  // padding of RecordStyle, host margins
  }
  return w;
}

// Keeps the main screen in step with the plugin: the pane of the segment (a new mode
// splits the window again), the chips (data comes in while recording), the record
// button (only in the NMEA mode, where the plugin shows its toggle).
// Moves segment, chips and record button into one row at the top (low) or back to
// their own rows: the segment above the chips, the button under the diagram.
void Arrange(wxWindow* top, bool low) {
  wxSizer* root = top->GetSizer();
  wxWindow* chips = s_main.chipHost.get();
  wxWindow* rec = s_main.recordHost.get();
  if (!root || !s_main.seg || !chips || !rec) return;
  if (low && s_main.lowRow) {
    // The width fit of narrow sheets (fit_width.cpp) narrows what runs off the right edge
    // while the sheet turns and is still narrow: the widths of the row once more.
    const int rw = RecordRowWidth();
    if (rec->GetMinSize() != wxSize(rw, 56) || chips->GetMinSize() != wxSize(1, 40)) {
      rec->SetMinSize(wxSize(rw, 56));
      chips->SetMinSize(wxSize(1, 40));
      top->Layout();
    }
    return;
  }
  if (low == (s_main.lowRow != nullptr)) return;
  // The diagram's labels in a smaller letter in the low window: the plugin places them
  // a fixed step apart along a circle half as large, where they ran into each other.
  static wxFont diagramFont;
  if (wxWindow* d = s_table.diagram.get()) {
    if (low) {
      diagramFont = d->GetFont();
      wxFont f = diagramFont;
      f.SetFractionalPointSize(diagramFont.GetFractionalPointSize() * 0.75);
      d->SetFont(f);
    } else if (diagramFont.IsOk()) {
      d->SetFont(diagramFont);
    }
    d->Refresh();
  }
  if (low) {
    root->Detach(s_main.seg);
    root->Detach(chips);
    root->Detach(rec);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    s_main.seg->SetMinSize(wxSize(220, -1));
    row->Add(s_main.seg, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 12);
    // The chips take what is left (they scroll sideways); without a width of their own a
    // plain window asks for the width it had, after turning that of the portrait sheet,
    // which pushed the record button off the sheet.
    chips->SetMinSize(wxSize(1, 40));
    chips->InvalidateBestSize();
    row->Add(chips, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, 4);
    rec->SetMinSize(wxSize(RecordRowWidth(), 56));
    row->Add(rec, 0, wxALIGN_CENTER_VERTICAL);
    root->Insert(1, row, 0, wxEXPAND | wxTOP, 4);
    s_main.lowRow = row;
  } else {
    wxSizer* row = s_main.lowRow;
    row->Detach(s_main.seg);
    row->Detach(chips);
    row->Detach(rec);
    root->Detach(row);
    delete row;
    s_main.lowRow = nullptr;
    s_main.seg->SetMinSize(wxSize(-1, -1));
    chips->SetMinSize(wxSize(-1, 40));
    rec->SetMinSize(wxSize(-1, 56));
    root->Insert(1, s_main.seg, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 12);
    root->Insert(2, chips, 0, wxEXPAND | wxTOP, 6);
    root->Add(rec, 0, wxEXPAND | wxBOTTOM, 8);
  }
  top->Layout();
}

void FollowWr();
void MarkCells();
void SaveState();
void UsedState();
void UseForBoat(QWidget* anchor);

void UpdateMain() {
  wxWindow* top = s_main.top.get();
  if (!top || !top->IsShown()) return;
  FollowWr();
  GridColours();
  MarkCells();
  SaveState();
  UsedState();
  const bool wide = Wide(top);
  Arrange(top, Low(top));
  if (s_main.seg && top->GetSizer() && !s_main.lowRow &&
      top->GetSizer()->IsShown(s_main.seg) == wide) {
    top->GetSizer()->Show(s_main.seg, !wide);
    top->Layout();
  }
  if (wide)
    ShowBoth();
  else if (s_main.segDiagram && s_main.segTable && s_table.diagram && s_table.pane)
    ShowPane(s_main.segTable->GetValue() ? s_table.pane.get() : s_table.diagram.get());
  // The plugin shows and hides its toggle with the mode: it stays hidden, the button
  // under the diagram takes its place.
  if (s_main.record && s_main.record->IsShown()) s_main.record->Hide();

  std::vector<int> items{0};
  for (int i : WindsWithData()) items.push_back(i);
  items.push_back(21);
  const int sel = s_main.wind ? s_main.wind->GetSelection() : 0;
  if (sel > 0 && sel < 21 && std::find(items.begin(), items.end(), sel) == items.end())
    items.insert(std::upper_bound(items.begin() + 1, items.end() - 1, sel), sel);
  ColumnLabels();
  QString key = QString::number(sel) + ":" + QString::number(ocpnios_UiLook()) + ":" +
                QString::number(WindMs()) + ":";
  for (int i : items) key += QString::number(i) + ",";
  if (key != s_main.chipKey) {
    s_main.chipKey = key;
    RebuildChips(items);
  }

  const bool nmea = s_main.mode && s_main.mode->GetSelection() == 1;
  if (s_main.recordHost && s_main.recordHost->IsShown() != nmea) {
    s_main.recordHost->Show(nmea);
    top->Layout();
  }
  if (QPushButton* b = s_main.recordButton.data()) {
    const bool on = s_main.record && s_main.record->GetValue();
    if (on && !s_main.recordSince) s_main.recordSince = QDateTime::currentMSecsSinceEpoch();
    if (!on) s_main.recordSince = 0;
    QString text;
    if (on) {
      const qint64 s = (QDateTime::currentMSecsSinceEpoch() - s_main.recordSince) / 1000;
      text = QString::fromUtf8("■  ") + QTr("Stop recording", "Stop opname") +
             QString("  %1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
    } else {
      text = QString::fromUtf8("●  ") + QTr("Start recording", "Start opname");
    }
    if (b->text() != text) b->setText(text);
    const QString ss = RecordStyle(on);
    if (b->styleSheet() != ss) b->setStyleSheet(ss);
  }
}

// A wx window that holds a Qt widget over its whole area (the chips, the record button).
wxWindow* QtHost(wxWindow* parent, QWidget* child, int height) {
  auto* host = new wxWindow(parent, wxID_ANY, wxDefaultPosition, wxSize(-1, height));
  host->SetMinSize(wxSize(-1, height));
  QWidget* hq = host->GetHandle();
  // Not painted: the sheet shows through (a light default became bright red under the
  // night filter).
  hq->setAutoFillBackground(false);
  hq->setAttribute(Qt::WA_NoSystemBackground);
  hq->setObjectName("ocpniosPolarHost");
  hq->setStyleSheet("#ocpniosPolarHost { background: transparent; }");
  // wx clears the window itself in its background colour once one is set (the colour
  // scheme sets one on every window of the dialog): nothing to erase.
  host->Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});
  child->setParent(hq);
  child->show();
  QPointer<QWidget> wc(child);
  host->Bind(wxEVT_SIZE, [wc](wxSizeEvent& e) {
    e.Skip();
    if (wc) wc->setGeometry(0, 0, e.GetSize().x, e.GetSize().y);
  });
  return host;
}

void BuildMain(wxWindow* top) {
  wxSizer* root = top->GetSizer();
  if (!root || s_main.segDiagram) return;
  s_main.top = top;

  // Diagram | Table: two radio buttons side by side are drawn as one segmented control
  // (fit_width.cpp, ocpnios_Segments).
  auto* seg = new wxBoxSizer(wxHORIZONTAL);
  auto* d = new wxRadioButton(top, wxID_ANY, ocpnios_Tr("Diagram", "Diagram"), wxDefaultPosition,
                              wxDefaultSize, wxRB_GROUP);
  auto* t = new wxRadioButton(top, wxID_ANY, ocpnios_Tr("Table", "Tabel"));
  d->SetValue(true);
  for (wxRadioButton* rb : {d, t}) {
    rb->Bind(wxEVT_RADIOBUTTON, [](wxCommandEvent& e) {
      e.Skip();
      UpdateMain();
    });
    seg->Add(rb, 1, wxALIGN_CENTER_VERTICAL);
  }
  s_main.segDiagram = d;
  s_main.segTable = t;
  s_main.seg = seg;
  root->Insert(0, seg, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 12);

  // Under the name: which boats sail with this polar, or a button to let one do so.
  auto* used = new QWidget;
  used->setAutoFillBackground(false);
  auto* ul = new QBoxLayout(QBoxLayout::LeftToRight, used);
  ul->setContentsMargins(16, 0, 16, 0);
  ul->setSpacing(10);
  auto* text = new QLabel(used);
  text->setObjectName("ocpnios_polar_used");
  auto* use = new QPushButton(used);
  use->setFocusPolicy(Qt::NoFocus);
  use->setProperty("ocpnios_keepstyle", true);
  ul->addStretch(1);
  ul->addWidget(text, 0, Qt::AlignCenter);
  ul->addWidget(use, 0, Qt::AlignCenter);
  ul->addStretch(1);
  QObject::connect(use, &QPushButton::clicked, use, [use] { QTimer::singleShot(0, use, [use] { UseForBoat(use); }); });
  s_main.usedText = text;
  s_main.useButton = use;
  wxWindow* usedHost = QtHost(top, used, 24);
  s_main.usedHost = usedHost;
  root->Insert(0, usedHost, 0, wxEXPAND | wxTOP, 8);
  usedHost->Hide();

  s_main.chips = ocpnios_PolarChipRow();
  wxWindow* chips = QtHost(top, s_main.chips, 40);
  s_main.chipHost = chips;
  root->Insert(2, chips, 0, wxEXPAND | wxTOP, 6);

  auto* rec = new QPushButton;
  rec->setFocusPolicy(Qt::NoFocus);
  QObject::connect(rec, &QPushButton::clicked, rec, []() {
    QTimer::singleShot(0, [] { PressRecord(); });
  });
  auto* recWrap = new QWidget;
  recWrap->setAutoFillBackground(false);
  auto* rl = new QHBoxLayout(recWrap);
  rl->setContentsMargins(12, 6, 12, 6);
  rl->addStretch(1);
  rl->addWidget(rec);
  rl->addStretch(1);
  s_main.recordButton = rec;
  wxWindow* recHost = QtHost(top, recWrap, 56);
  s_main.recordHost = recHost;
  root->Add(recHost, 0, wxEXPAND | wxBOTTOM, 8);
  recHost->Hide();

  // Data comes in once a second while recording (the plugin's timer): the same pace.
  auto* timer = new QTimer(top->GetHandle());
  timer->setInterval(1000);
  QObject::connect(timer, &QTimer::timeout, [] { UpdateMain(); });
  timer->start();
  s_main.timer = timer;
  qApp->installEventFilter(new LookWatch(top->GetHandle()));
  // After turning: the row at once, and again once the width fit has run.
  top->Bind(wxEVT_SIZE, [](wxSizeEvent& e) {
    e.Skip();
    QTimer::singleShot(0, [] { UpdateMain(); });
    QTimer::singleShot(600, [] { UpdateMain(); });
  });
  QTimer::singleShot(0, [] { UpdateMain(); });
}

void Press(wxButton* b) {
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
}

// A title bar button with an SF Symbol in the label colour.
QPushButton* HeaderButton(QWidget* header, const char* symbol, const wxString& name) {
  QImage img = ocpnios_SymbolImage(symbol, 22).convertToFormat(QImage::Format_ARGB32_Premultiplied);
  {
    QPainter p(&img);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(img.rect(), QColor(QString(ocpnios_ButtonText())));
  }
  QPushButton* b = ocpnios_MakeHeaderButton(header, QString(), false);
  b->setIcon(QIcon(QPixmap::fromImage(img)));
  b->setIconSize(QSize(24, 24));
  b->setMinimumWidth(44);
  b->setAccessibleName(Q(name));
  return b;
}

void ShowView(wxWindow* top);
void ShowFile(QPushButton* anchor);

// The title in the middle while it fits there whole; else moved towards Done as far as it
// needs, as a navigation bar of iOS does ("Polair-diagram" was cut off on an iPhone between
// View and File on the left and Done on the right).
class TitleFit : public QObject {
 public:
  explicit TitleFit(QWidget* header) : QObject(header), m_header(header) {}
  bool eventFilter(QObject*, QEvent* ev) override {
    if (ev->type() == QEvent::Resize && m_header)
      QTimer::singleShot(0, this, [this] { Fit(); });
    return false;
  }
  void Fit() {
    QWidget* br = m_header ? m_header->findChild<QWidget*>("ocpnios_title_balance_r") : nullptr;
    auto* title = m_header ? m_header->findChild<QLabel*>("ocpnios_sheet_title") : nullptr;
    if (!br || !title) return;
    const int full = br->property("ocpnios_balance_full").toInt();
    if (full <= 0) return;
    if (m_header->layout()) m_header->layout()->activate();
    title->ensurePolished();
    const int need = title->fontMetrics().horizontalAdvance(
                         title->property("ocpnios_full").toString()) + 8;
    const int centred = title->width() + br->width() - full;  // the title's room in the middle
    const int w = full - std::clamp(need - centred, 0, full);
    if (w != br->width()) br->setFixedWidth(w);
  }

 private:
  QPointer<QWidget> m_header;
};

// The title in the middle between the buttons that show now.
void BalanceHeader(QWidget* header) {
  ocpnios_BalanceTitle(header);
  auto* row = qobject_cast<QBoxLayout*>(header->layout());
  QWidget* br = header->findChild<QWidget*>("ocpnios_title_balance_r");
  if (!row || !br) return;
  br->setProperty("ocpnios_balance_full", br->minimumWidth());
  // Between the title and Done, so Done stays at the edge as in the design.
  if (QWidget* t = header->findChild<QWidget*>("ocpnios_sheet_title")) {
    row->removeWidget(br);
    row->insertWidget(row->indexOf(t) + 1, br, 0);
  }
  // Its room (TitleFit, on a resize of the header), then shortened to it (window_fit.cpp).
  QPointer<QWidget> h(header);
  QTimer::singleShot(0, header, [h] {
    QResizeEvent ev(h->size(), h->size());
    QCoreApplication::sendEvent(h, &ev);
    QTimer::singleShot(50, h, [h] {
      if (auto* t = h->findChild<QLabel*>("ocpnios_sheet_title")) {
        QResizeEvent ev2(t->size(), t->size());
        QCoreApplication::sendEvent(t, &ev2);
      }
    });
  });
}

void SaveNow();

void AddHeaderButtons(wxWindow* top) {
  QWidget* tq = top->GetHandle();
  QWidget* header = tq ? tq->findChild<QWidget*>("ocpnios_sheet_header") : nullptr;
  auto* row = header ? qobject_cast<QBoxLayout*>(header->layout()) : nullptr;
  if (!row || header->property("ocpnios_polarmenu").toBool()) return;
  header->setProperty("ocpnios_polarmenu", true);
  QPushButton* view =
      HeaderButton(header, "slider.horizontal.3", ocpnios_TrC("polar", "View", "Weergave"));
  QPushButton* file = HeaderButton(header, "doc", ocpnios_TrC("polar", "File", "Bestand"));
  // On the left; the title is centred again with a block on the side with fewer buttons.
  // Close together as one group, so the title keeps its room (design B-15: "Polair-diagram"
  // whole on an iPhone).
  auto* pair = new QWidget(header);
  auto* pl = new QHBoxLayout(pair);
  pl->setContentsMargins(0, 0, 0, 0);
  pl->setSpacing(0);
  pl->addWidget(view);
  pl->addWidget(file);
  row->insertWidget(0, pair, 0);
  s_main.viewButton = view;
  s_main.title = header->findChild<QLabel*>("ocpnios_sheet_title");
  // Shown first: a new child counts as hidden until then, and the balance skips hidden ones.
  pair->show();
  // Save in the place of Done, as on the polar page of Weather Routing (OCI-190).
  if (QPushButton* done = header->findChild<QPushButton*>("ocpnios_sheet_done"); done && row->indexOf(done) >= 0) {
    QPushButton* save = ocpnios_MakeHeaderButton(header, Q(wxGetTranslation("Save", "opencpn")), true);
    row->insertWidget(row->indexOf(done), save, 0);
    save->hide();
    s_main.saveButton = save;
    QObject::connect(save, &QPushButton::clicked, save, [save]() {
      QTimer::singleShot(0, save, [] { SaveNow(); });
    });
  }
  auto* fit = new TitleFit(header);
  BalanceHeader(header);
  header->installEventFilter(fit);
  wxWeakRef<wxWindow> wtop(top);
  // A sheet waits in ShowModal, and Load waits for the document picker. Not inside the tap
  // that UIKit is still delivering (Qt hands it over synchronously): there UIKit's count of
  // nested events ended one too low after the picker, and a later tap stopped the app
  // (SIGTRAP in -[UIApplication sendEvent:], "nesting level exceeded", build 13.2.1).
  // After the tap, from Qt's event loop.
  QObject::connect(view, &QPushButton::clicked, view, [wtop, view]() {
    QTimer::singleShot(0, view, [wtop]() {
      if (wtop) ShowView(wtop.get());
    });
  });
  QObject::connect(file, &QPushButton::clicked, file, [file]() {
    QTimer::singleShot(0, file, [file]() { ShowFile(file); });
  });
}

// The View sheet: cards in the form of iOS Settings. Two to five radio buttons side by
// side become a segmented control (fit_width.cpp, ocpnios_Segments), a group box a card.
// A cell of the table (design B-15): a tap asks the speed in a small window with the
// angle and the wind speed as its title, and Clear Value. The value goes
// into the cell and the plugin gets its own cell change event, as after typing in the cell.
void ShowCell(int row, int col) {
  wxGrid* g = s_main.grid.get();
  wxWindow* top = s_main.top.get();
  if (!g || !top || row < 0 || col < 0 || row >= g->GetNumberRows() || col >= g->GetNumberCols())
    return;
  // The cell has a point, the number pad the decimal sign of the region.
  QString old = Q(g->GetCellValue(row, col)).trimmed();
  old.replace('.', QLocale::system().decimalPoint());
  // The row is the true wind angle in steps of 5 degrees, the column the wind speed.
  ocpnios_PolarAskCell(QString::number((row + 1) * 5) + QChar(0xB0), Q(WindText(2 * (col + 1))), old, [row, col](double x) {
    wxGrid* g = s_main.grid.get();
    if (!g || row >= g->GetNumberRows() || col >= g->GetNumberCols()) return;
    g->SetCellValue(row, col, std::isfinite(x) ? wxString::FromCDouble(x, 2) : wxString());
    wxGridEvent ev(g->GetId(), wxEVT_GRID_CELL_CHANGED, g, row, col);
    ev.SetEventObject(g);
    g->GetEventHandler()->ProcessEvent(ev);
    UpdateMain();
  });
}

// The plugin's filter (its "Polar Filter" dialog, a child of the window): how a new speed
// goes into a cell of the table. Its three check boxes are one choice (the plugin keeps
// exactly one checked), with the range in percent below the highest for the third.
// The dialog's Sails page is left out: it filters the logbook data, a mode iOS does not
// offer. Returns false when the dialog is not found (then the plugin's own dialog shows).
bool ShowFilter(wxWindow* top) {
  wxCheckBox *mx = nullptr, *avg = nullptr, *rng = nullptr;
  wxChoice* pct = nullptr;
  auto is = [](const wxString& l, const char* en) {
    return l == wxGetTranslation(en, "opencpn-polar_pi") || l == en;
  };
  for (wxWindow* c : top->GetChildren()) {
    if (!dynamic_cast<wxDialog*>(c)) continue;
    ForEachWindow(c, [&](wxWindow* w) {
      if (auto* cb = dynamic_cast<wxCheckBox*>(w)) {
        const wxString l = cb->GetLabel();
        if (is(l, "Use Max-Speed only")) mx = cb;
        if (is(l, "Use Average from all speed-data")) avg = cb;
        if (is(l, "Range from maximum speed to minus")) rng = cb;
      } else if (auto* ch = dynamic_cast<wxChoice*>(w);
                 ch && ch->GetCount() == 7 && ch->GetString(0) == "5 %") {
        pct = ch;
      }
    });
    if (mx && avg && rng && pct) break;
    mx = avg = rng = nullptr;
    pct = nullptr;
  }
  if (!mx || !avg || !rng || !pct) return false;

  wxDialog dlg(top, wxID_ANY, ocpnios_TrC("polar", "Filter", "Filter"));
  auto* root = new wxBoxSizer(wxVERTICAL);
  auto* sb = new wxStaticBoxSizer(wxVERTICAL, &dlg,
                                  ocpnios_TrC("polar", "Speed in a Cell", "Snelheid per vak"));
  root->Add(sb, 0, wxEXPAND | wxALL, 8);
  wxWindow* box = sb->GetStaticBox();
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  wxCheckBox* boxes[3] = {mx, avg, rng};
  const wxString texts[3] = {ocpnios_TrC("polar filter", "Highest", "Hoogste"),
                             ocpnios_TrC("polar filter", "Average", "Gemiddeld"),
                             ocpnios_TrC("polar filter", "Range", "Bereik")};
  auto* range = new wxChoice(box, wxID_ANY);
  for (unsigned i = 0; i < pct->GetCount(); i++) range->Append(pct->GetString(i));
  range->SetSelection(pct->GetSelection());
  range->Enable(rng->GetValue());
  for (int k = 0; k < 3; k++) {
    auto* rb = new wxRadioButton(box, wxID_ANY, texts[k], wxDefaultPosition, wxDefaultSize,
                                 k == 0 ? wxRB_GROUP : 0);
    rb->SetValue(boxes[k]->GetValue());
    rb->Bind(wxEVT_RADIOBUTTON, [boxes, k, range](wxCommandEvent&) {
      for (int j = 0; j < 3; j++) boxes[j]->SetValue(j == k);
      range->Enable(k == 2);
    });
    row->Add(rb, 1, wxALIGN_CENTER_VERTICAL);
  }
  sb->Add(row, 0, wxEXPAND | wxALL, 8);
  auto* rr = new wxBoxSizer(wxHORIZONTAL);
  rr->Add(new wxStaticText(box, wxID_ANY,
                           ocpnios_TrC("polar filter", "Range below highest", "Bereik onder hoogste")),
          1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
  rr->Add(range, 0, wxALIGN_CENTER_VERTICAL);
  sb->Add(rr, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
  range->Bind(wxEVT_CHOICE, [pct, range](wxCommandEvent&) { pct->SetSelection(range->GetSelection()); });
  dlg.SetSizerAndFit(root);
  // On an iPad in the same place as View, which it opens from (design B-15).
  if (PadSheet(top) && s_main.viewButton) {
    ocpnios_SetPopoverAnchor(s_main.viewButton.data());
    ocpnios_SetPopover(&dlg, true);
  }
  dlg.ShowModal();
  return true;
}

void ShowView(wxWindow* top) {
  wxDialog dlg(top, wxID_ANY, ocpnios_TrC("polar", "View", "Weergave"));
  auto* root = new wxBoxSizer(wxVERTICAL);
  int after = 0;  // 1: VDR file chosen, 2: Filter (each opens a sheet of its own)
  auto card = [&](const wxString& title) {
    auto* sb = new wxStaticBoxSizer(wxVERTICAL, &dlg, title);
    root->Add(sb, 0, wxEXPAND | wxALL, 8);
    return sb;
  };
  auto label = [&](wxStaticBoxSizer* sb, const wxString& text) {
    sb->Add(new wxStaticText(sb->GetStaticBox(), wxID_ANY, text), 0, wxLEFT | wxRIGHT | wxTOP, 8);
  };
  // A segment for the items of one of the plugin's choices.
  auto segment = [&](wxStaticBoxSizer* sb, wxChoice* ch,
                     const std::vector<std::pair<int, wxString>>& items,
                     std::function<bool(int)> instead = nullptr) {
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    wxWeakRef<wxChoice> wch(ch);
    bool first = true;
    for (const auto& [idx, text] : items) {
      auto* rb = new wxRadioButton(sb->GetStaticBox(), wxID_ANY, text, wxDefaultPosition,
                                   wxDefaultSize, first ? wxRB_GROUP : 0);
      first = false;
      rb->SetValue(ch && ch->GetSelection() == idx);
      // One row, also with large text (fit_width.cpp): a smaller letter, not a wrap.
      if (QWidget* q = rb->GetHandle()) q->setProperty("ocpnios_one_row", true);
      const int i = idx;
      rb->Bind(wxEVT_RADIOBUTTON, [wch, i, instead](wxCommandEvent&) {
        if (instead && instead(i)) return;
        if (wch && wch->GetSelection() != i) Send(wch.get(), i);
        QTimer::singleShot(0, [] { UpdateMain(); });
      });
      row->Add(rb, 1, wxALIGN_CENTER_VERTICAL);
    }
    sb->Add(row, 0, wxEXPAND | wxALL, 8);
  };

  // Data from: NMEA, a VDR file or entered by hand. The logbooks (logbookkonni) are left
  // out: that plugin does not exist on iOS, the mode only gives an error.
  if (s_main.mode) {
    wxStaticBoxSizer* sb = card(ocpnios_TrC("polar", "Data From", "Gegevens van"));
    segment(sb, s_main.mode.get(),
            {{1, "NMEA"},
             {2, ocpnios_TrC("polar", "VDR File", "VDR-bestand")},
             {3, ocpnios_TrC("polar", "Manual", "Handmatig")}},
            [&dlg, &after](int i) {
              if (i != 2) return false;
              // The plugin asks for the file: after this sheet.
              after = 1;
              dlg.EndModal(wxID_OK);
              return true;
            });
  }
  if (s_main.source) {
    wxStaticBoxSizer* sb = card(ocpnios_TrC("polar", "Boat Speed", "Bootsnelheid"));
    segment(sb, s_main.source.get(), {{0, "STW"}, {1, "SOG"}});
  }
  if (s_main.rings || s_main.degrees) {
    wxStaticBoxSizer* sb = card(ocpnios_TrC("polar", "Diagram", "Diagram"));
    if (wxChoice* ch = s_main.rings.get()) {
      label(sb, ocpnios_TrC("polar", "Boat speed up to", "Bootsnelheid tot"));
      std::vector<std::pair<int, wxString>> items;
      for (unsigned i = 0; i < ch->GetCount(); i++) items.push_back({(int)i, ch->GetString(i)});
      segment(sb, ch, items);
    }
    if (wxChoice* ch = s_main.degrees.get()) {
      label(sb, ocpnios_TrC("polar", "Angle Step", "Hoekstap"));
      std::vector<std::pair<int, wxString>> items;
      for (unsigned i = 0; i < ch->GetCount(); i++)
        items.push_back({(int)i, ch->GetString(i) + wxString::FromUTF8("\xC2\xB0")});
      segment(sb, ch, items);
    }
  }
  {
    wxStaticBoxSizer* sb = card(ocpnios_TrC("polar", "Wind", "Wind"));
    auto* cb = new wxCheckBox(sb->GetStaticBox(), wxID_ANY,
                              ocpnios_TrC("polar", "Wind Speed in m/s", "Windsnelheid in m/s"));
    cb->SetValue(WindMs());
    cb->Bind(wxEVT_CHECKBOX, [cb](wxCommandEvent&) {
      SetWindMs(cb->GetValue());
      QTimer::singleShot(0, [] { UpdateMain(); });
    });
    sb->Add(cb, 0, wxEXPAND | wxALL, 8);
  }
  if (s_main.filter) {
    wxStaticBoxSizer* sb = card(wxString());
    auto* b = new wxButton(sb->GetStaticBox(), wxID_ANY, ocpnios_TrC("polar", "Filter", "Filter"));
    b->Bind(wxEVT_BUTTON, [&dlg, &after](wxCommandEvent&) {
      after = 2;
      dlg.EndModal(wxID_OK);
    });
    sb->Add(b, 0, wxEXPAND | wxALL, 4);
  }
  dlg.SetSizerAndFit(root);
  // On an iPad a popover at the View button (design B-15); on the iPhone the sheet.
  if (PadSheet(top) && s_main.viewButton) {
    ocpnios_SetPopoverAnchor(s_main.viewButton.data());
    ocpnios_SetPopover(&dlg, true);
  }
  dlg.ShowModal();
  if (after == 1 && s_main.mode) Send(s_main.mode.get(), 2);
  if (after == 2) {
    // Back to this sheet when the filter is done, as a page that opens from it.
    if (ShowFilter(top)) ShowView(top);
    else if (s_main.filter) Press(s_main.filter.get());
  }
  QTimer::singleShot(0, [] { UpdateMain(); });
}

// The File sheet: load and save a polar, clear the data (asked once more, in red).
// The last polar file, loaded or saved, comes back when the window first opens (B-34):
// polar_pi starts with an empty table and keeps it only in a file. Until polar_pi
// remembers the file itself.
const char* kLastPolar = "/Settings/iOS/PolarLastFile";

// OpenCPN's own config file: wxConfigBase::Get(false) is not set in this app.
void RememberPolar(const QString& path) {
  if (path.isEmpty() || !QFileInfo(path).isFile() || !pConfig) return;
  // Relative to the app's home: its container path changes when the app is reinstalled.
  const QString home = QDir::homePath() + "/";
  const QString keep = path.startsWith(home) ? path.mid(home.size()) : path;
  pConfig->Write(kLastPolar, wxString::FromUTF8(keep.toUtf8().constData()));
  pConfig->Flush();
}

// ---- a polar of Weather Routing (OCI-151): both plugins work on the same file. The plugin
// loads it as it is, at its own angles and wind speeds; what the file has in between stays in the
// file, and a cell it has no value for shows the one between its neighbours, in grey. Save puts
// only the cells that changed into the file.

constexpr int kRows = 36, kCols = 20;  // 5 to 180 degrees, 2 to 40 kn
struct WrFile {
  QString path;  // empty: the polar is not one of Weather Routing
  std::pair<qint64, qint64> stamp;
  wxString base[kRows][kCols];  // the cells as the file has them
  bool between[kRows][kCols] = {};
  QString markKey;
  int version = 0;
  bool coloured = false;
};
WrFile s_wr;

std::pair<qint64, qint64> Stamp(const QString& path) {
  const QFileInfo f(path);
  return {f.lastModified().toMSecsSinceEpoch(), f.size()};
}
bool ReadTable(const QString& path, PolarTable* t) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) && t->Parse(f.readAll().toStdString());
}
bool WriteFile(const QString& path, const std::string& text) {
  QSaveFile f(path);
  return f.open(QIODevice::WriteOnly) && f.write(text.data(), qint64(text.size())) == qint64(text.size()) && f.commit();
}
void Tell(const wxString& t) { wxMessageBox(t, wxGetTranslation("Polar Diagram", "opencpn-polar_pi"), wxOK, s_main.top.get()); }

using Cells = std::map<std::pair<int, int>, wxString>;
Cells ChangedCells() {
  Cells out;
  wxGrid* g = s_main.grid.get();
  if (!g || s_wr.path.isEmpty()) return out;
  for (int r = 0; r < kRows; r++)
    for (int c = 0; c < kCols; c++)
      if (const wxString v = g->GetCellValue(r, c); v != s_wr.base[r][c]) out[{r, c}] = v;
  return out;
}
// The cells as they are now are those of the file.
void Based(const QString& path, const PolarTable& t) {
  wxGrid* g = s_main.grid.get();
  s_wr.path = path;
  s_wr.stamp = Stamp(path);
  s_wr.version++;
  for (int r = 0; g && r < kRows; r++)
    for (int c = 0; c < kCols; c++) {
      s_wr.base[r][c] = g->GetCellValue(r, c);
      s_wr.between[r][c] = !t.HasAngle(5 * (r + 1)) || !t.HasWind(2 * (c + 1));
    }
}
void NotWr() {
  s_wr.path.clear();
  s_wr.version++;
}

void CellChanged(int row, int col) {
  wxGrid* g = s_main.grid.get();
  wxGridEvent ev(g->GetId(), wxEVT_GRID_CELL_CHANGED, g, row, col);
  ev.SetEventObject(g);
  g->GetEventHandler()->ProcessEvent(ev);
}

// Through the plugin's own Load, from a copy at its angles and wind speeds.
bool LoadWr(const QString& path) {
  PolarTable t;
  if (!s_main.load || !s_main.grid || !ReadTable(path, &t)) return false;
  std::string out = "TWA\\TWS";
  for (int c = 0; c < kCols; c++) out += ";" + std::to_string(2 * (c + 1));
  out += "\n";
  for (int r = 0; r < kRows; r++) {
    out += std::to_string(5 * (r + 1));
    for (int c = 0; c < kCols; c++) {
      const double v = t.Speed(5 * (r + 1), 2 * (c + 1));
      char b[32];
      std::snprintf(b, sizeof b, ";%.2f", v >= 0.05 ? v : 0.0);
      out += b;
    }
    out += "\n";
  }
  const QString copy = QDir::tempPath() + "/polar-from-wr.pol";
  if (!WriteFile(copy, out)) return false;
  ocpnios_NextPickIs(copy);
  Press(s_main.load.get());
  ocpnios_NextPickIs(QString());
  QFile::remove(copy);
  Based(path, t);
  RememberPolar(path);
  return true;
}

// Weather Routing changed the file, or it is gone. Cells changed here and not saved yet stay.
void FollowWr() {
  if (s_wr.path.isEmpty() || (s_main.record && s_main.record->GetValue())) return;
  if (!QFileInfo(s_wr.path).isFile()) return NotWr();
  if (Stamp(s_wr.path) == s_wr.stamp) return;
  const Cells mine = ChangedCells();
  const bool nmea = s_main.mode && s_main.mode->GetSelection() == 1;
  if (!LoadWr(s_wr.path)) return NotWr();
  for (const auto& [at, v] : mine) {
    s_main.grid->SetCellValue(at.first, at.second, v);
    CellChanged(at.first, at.second);
  }
  if (nmea) Send(s_main.mode.get(), 1);
}

// The changed cells into the polar's own table.
void PutChanges(PolarTable* t) {
  for (const auto& [at, v] : ChangedCells()) {
    wxString n = v;
    n.Replace(",", ".");
    t->Set(5 * (at.first + 1), 2 * (at.second + 1), std::string(n.utf8_str()));
  }
}

void SaveWr() {
  const Cells mine = ChangedCells();
  if (mine.empty()) return;
  const QString to = ocpnios_WrPolarApi().begin(s_wr.path);
  PolarTable t;
  bool ok = !to.isEmpty() && ReadTable(to, &t);
  if (ok) {
    PutChanges(&t);
    ok = WriteFile(to, t.Text());
  }
  if (!ok) return Tell(ocpnios_Tr("The polar could not be saved", "De polair is niet bewaard"));
  ocpnios_WrPolarApi().saved(to);
  Based(to, t);
  // Read again at the next look: the grey cells beside the changed ones, and what Weather
  // Routing had open of it and was saved first. While recording, after that.
  s_wr.stamp = {};
  RememberPolar(to);
}

// The table as a file: only the angles and wind speeds with a value; a cell without one is
// filled in by Weather Routing.
std::string CellsText() {
  wxGrid* g = s_main.grid.get();
  if (!g) return std::string();
  const std::vector<int> winds = WindsWithData();
  std::string out = "twa/tws";
  for (int k : winds) out += ";" + std::to_string(2 * k);
  out += "\n";
  for (int r = 0; r < kRows; r++) {
    std::string line = std::to_string(5 * (r + 1));
    bool any = false;
    for (int k : winds) {
      wxString v = g->GetCellValue(r, k - 1);
      v.Replace(",", ".");
      any = any || !v.IsEmpty();
      line += ";" + std::string(v.utf8_str());
    }
    if (any) out += line + "\n";
  }
  return out;
}
// What is on the screen, with the changes. A polar from a file keeps its own angles and wind
// speeds: 52 degrees does not become the 50 of the table (OCI-184).
std::string PolarText() {
  PolarTable t;
  if (s_wr.path.isEmpty() || !ReadTable(s_wr.path, &t)) return CellsText();
  PutChanges(&t);
  return t.Text();
}
QString PolarName(const QString& path) { return QFileInfo(path).completeBaseName(); }

// As a new polar in the app, under a name the user gives; `then` once it is there.
void SaveAs(std::function<void()> then = {}) {
  ocpnios_AskText(Q(ocpnios_TrC("polar", "Save As", "Bewaar als")), Q(ocpnios_Tr("Name", "Naam")),
                  s_wr.path.isEmpty() ? QString() : PolarName(s_wr.path), false, "OK", Q(wxGetTranslation("Cancel")), [then](QString name) {
                    const QString to = ocpnios_WrPolarApi().fresh(name);
                    if (to.isEmpty()) return;
                    PolarTable t;
                    if (!WriteFile(to, PolarText()) || !ReadTable(to, &t))
                      return Tell(ocpnios_Tr("The polar could not be saved", "De polair is niet bewaard"));
                    Based(to, t);
                    s_wr.stamp = {};  // read again, as after Save
                    RememberPolar(to);
                    UpdateMain();
                    if (then) then();
                  });
}

// A copy for elsewhere: the share sheet, with Save to Files.
void Export() {
  const QString dir = QDir::tempPath() + "/polar-export";
  QDir(dir).removeRecursively();
  QDir().mkpath(dir);
  const QString ext = QFileInfo(s_wr.path).suffix().toLower();
  const QString to = dir + "/" + (s_wr.path.isEmpty() ? QString("Polar") : PolarName(s_wr.path)) + "." +
                     (ext == "csv" || ext == "txt" ? ext : QString("pol"));
  if (!WriteFile(to, PolarText())) return Tell(ocpnios_Tr("The polar could not be saved", "De polair is niet bewaard"));
  ocpnios_ShareFile(to.toUtf8().constData());
}

// A polar from outside becomes one in the app, and that one is used: one place for polars, also
// for Weather Routing (OCI-184). At the start of the app (`quiet`, the loose file an earlier
// version remembered) the app's own polar with that name goes first, whatever is in it (OCI-181).
void Import(const QString& path, bool quiet) {
  const QString was = s_wr.path;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return;
  std::string text = f.readAll().toStdString();
  f.close();
  const QString name = PolarName(path);
  QString have;
  for (const ocpnios_WrPolar& p : ocpnios_WrPolarApi().all())
    if (PolarName(p.path).compare(name, Qt::CaseInsensitive) == 0) {
      have = p.path;
      break;
    }
  if (quiet && !have.isEmpty() && LoadWr(have)) return;
  // What the app has already opens, also under another name, and no copy comes beside it: an
  // export opened again had made a second one, and no boat used the changes in that (OCI-197).
  if (const QString same = ocpnios_WrPolarApi().same(path); !same.isEmpty() && LoadWr(same)) return UpdateMain();
  PolarTable t;
  if (!t.Parse(text)) {
    // Another format that the plugin reads (Expedition): its own Load, then the table.
    ocpnios_NextPickIs(path);
    Press(s_main.load.get());
    ocpnios_NextPickIs(QString());
    NotWr();
    text = CellsText();
    if (WindsWithData().empty() || !t.Parse(text)) {
      if (!was.isEmpty()) LoadWr(was);
      UpdateMain();
      if (!quiet) Tell(ocpnios_Tr("Not a polar", "Geen polair"));
      return;
    }
  }
  auto write = [text](const QString& to) {
    if (to.isEmpty() || !WriteFile(to, text) || !LoadWr(to)) {
      Tell(ocpnios_Tr("The polar could not be saved", "De polair is niet bewaard"));
      return false;
    }
    UpdateMain();
    return true;
  };
  auto said = [] {
    Tell(ocpnios_Tr("You work in a copy in the app. The file itself does not change.",
                    "Je werkt in een kopie in de app. Het bestand zelf verandert niet."));
  };
  if (have.isEmpty()) {
    if (write(ocpnios_WrPolarApi().fresh(name)) && !quiet) said();
    return;
  }
  ocpnios_ShowChoiceSheet(QTr("The app has another polar with this name", "De app heeft al een andere polair met deze naam"), name,
                          {QTr("Replace", "Vervang"), QTr("Another Name", "Andere naam")}, {true, false}, nullptr,
                          Q(wxGetTranslation("Cancel")), [have, name, write, said, was](int i) {
                            if (i == 0) {
                              // One that came with the app stays as it is: an own copy.
                              const QString to = ocpnios_WrPolarApi().begin(have);
                              if (!write(to)) return;
                              ocpnios_WrPolarApi().saved(to);
                              return said();
                            }
                            const QString free = PolarName(ocpnios_WrPolarApi().fresh(name));
                            ocpnios_AskText(QTr("Another Name", "Andere naam"), Q(ocpnios_Tr("Name", "Naam")), free, false, "OK",
                                            Q(wxGetTranslation("Cancel")), [write, said](QString n) {
                                              const QString to = ocpnios_WrPolarApi().fresh(n);
                                              if (!to.isEmpty() && write(to)) said();
                                            });
                          });
}

void OpenFromFiles() {
  QString path;
  ocpnios_ClearLastPickedFile();
  if (!ocpnios_pick_open_file(Q(ocpnios_TrC("polar", "Choose Polar", "Kies polair")), QString(), &path) || path.isEmpty()) return;
  Import(path, false);
}

// Grey: not in the file, but between two values that are. And the name of the polar as title.
void MarkCells() {
  wxGrid* g = s_main.grid.get();
  wxWindow* top = s_main.top.get();
  if (!g || !top) return;
  {
    if (QLabel* title = s_main.title.data()) {
      const QString t = s_wr.path.isEmpty() ? Q(wxGetTranslation("Polar Diagram", "opencpn-polar_pi"))
                                            : QFileInfo(s_wr.path).completeBaseName().replace('_', ' ');
      if (title->property("ocpnios_full").toString() != t) {
        title->setProperty("ocpnios_full", t);
        title->setText(t);
        if (QWidget* h = title->parentWidget()) {
          // Its room (TitleFit), then shortened to it (window_fit.cpp).
          QResizeEvent ev(h->size(), h->size());
          QCoreApplication::sendEvent(h, &ev);
          QTimer::singleShot(50, title, [title] {
            QResizeEvent ev2(title->size(), title->size());
            QCoreApplication::sendEvent(title, &ev2);
          });
        }
      }
    }
  }
  const Cells changed = ChangedCells();
  QString key = QString("%1:%2:").arg(ocpnios_UiLook()).arg(s_wr.version);
  for (const auto& x : changed) key += QString("%1,%2;").arg(x.first.first).arg(x.first.second);
  if (key == s_wr.markKey || (s_wr.path.isEmpty() && !s_wr.coloured)) return;
  s_wr.markKey = key;
  s_wr.coloured = true;
  const wrform::Look k;
  const wxColour own = g->GetDefaultCellTextColour(), grey(k.grey.red(), k.grey.green(), k.grey.blue());
  for (int r = 0; r < kRows; r++)
    for (int c = 0; c < kCols; c++)
      g->SetCellTextColour(r, c, !s_wr.path.isEmpty() && s_wr.between[r][c] && !changed.count({r, c}) ? grey : own);
  g->ForceRefresh();
}

// Something on the screen is in no file: changed cells, or a table without a file. While
// recording it changes all the time, and Done stays.
bool ToSave() {
  if (s_main.record && s_main.record->GetValue()) return false;
  return s_wr.path.isEmpty() ? !WindsWithData().empty() : !ChangedCells().empty();
}
void SaveState() {
  QPushButton* save = s_main.saveButton.data();
  QWidget* header = save ? save->parentWidget() : nullptr;
  QPushButton* done = header ? header->findChild<QPushButton*>("ocpnios_sheet_done") : nullptr;
  const bool to = ToSave();
  if (!done || to != save->isHidden()) return;
  save->setVisible(to);
  done->setVisible(!to);
  BalanceHeader(header);
}
// The line under the name: the boats with this polar, or that there are none, with the button.
void UsedState() {
  wxWindow* host = s_main.usedHost.get();
  QLabel* text = s_main.usedText.data();
  QPushButton* use = s_main.useButton.data();
  if (!host || !text || !use) return;
  QStringList on;
  if (!s_wr.path.isEmpty())
    for (const ocpnios_WrBoat& b : ocpnios_WrPolarApi().boats())
      if (b.polars.contains(s_wr.path)) on << b.name;
  const int w = host->GetParent()->GetClientSize().x;
  const QString key = QString("%1|%2|%3|%4|%5").arg(s_wr.path, on.join("/")).arg(w).arg(ocpnios_UiLook()).arg(ocpnios_TextPx(15));
  if (key == s_main.usedKey) return;
  s_main.usedKey = key;
  const wrform::Look k;
  QFont f = text->font();
  f.setPixelSize(ocpnios_TextPx(13));
  text->setFont(f);
  text->setStyleSheet(QString("#ocpnios_polar_used { color: %1; font-size: %2px; background: transparent; }").arg(k.grey.name()).arg(ocpnios_TextPx(13)));
  const QString t = on.isEmpty() ? QTr("Not used by a boat", "Niet gebruikt door een boot")
                                 : QTr("Used by: %1", "Gebruikt door: %1").arg(on.join(", "));
  text->setText(QFontMetrics(f).elidedText(t, Qt::ElideRight, w - 32));
  use->setVisible(on.isEmpty());
  use->setText(QTr("Use for Boat...", "Gebruik voor boot..."));
  const int h = ocpnios_TextPx(13) + 10, bh = std::max(30, ocpnios_TextPx(15) + 14);
  use->setStyleSheet(QString("QPushButton { color: %1; background: %2; border: none; border-radius: %3px; font-size: %4px;"
                             " padding: 0px 12px; min-height: %5px; max-height: %5px; }")
                         .arg(k.accent.name(), k.fill.name()).arg(bh / 2).arg(ocpnios_TextPx(15)).arg(bh));
  QFont bf = f;
  bf.setPixelSize(ocpnios_TextPx(15));
  // Too wide for one line at a large text size: the button under the text.
  const bool two = on.isEmpty() && QFontMetrics(f).horizontalAdvance(t) + QFontMetrics(bf).horizontalAdvance(use->text()) + 70 > w;
  if (auto* l = qobject_cast<QBoxLayout*>(text->parentWidget()->layout()))
    l->setDirection(two ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  host->SetMinSize(wxSize(-1, on.isEmpty() ? (two ? h + bh + 10 : bh) : h));
  host->Show(!s_wr.path.isEmpty());
  host->GetParent()->Layout();
}

// Which boat, and in the place of which of its polars or beside them.
void UseForBoat(QWidget* anchor) {
  const QString polar = s_wr.path;
  if (polar.isEmpty()) return;
  auto boats = std::make_shared<std::vector<ocpnios_WrBoat>>(ocpnios_WrPolarApi().boats());
  // The user's own; the examples that came with the app only when there are no others.
  if (std::any_of(boats->begin(), boats->end(), [](const ocpnios_WrBoat& b) { return b.own; }))
    boats->erase(std::remove_if(boats->begin(), boats->end(), [](const ocpnios_WrBoat& b) { return !b.own; }), boats->end());
  std::vector<QString> names;
  for (const ocpnios_WrBoat& b : *boats) names.push_back(b.name);
  if (names.empty()) return;
  QPointer<QWidget> at(anchor);
  ocpnios_ShowChoiceSheet(QTr("Use for Boat", "Gebruik voor boot"), PolarName(polar), names, {}, anchor, Q(wxGetTranslation("Cancel")),
                          [boats, polar, at](int i) {
                            const ocpnios_WrBoat b = (*boats)[i];
                            auto use = [b, polar](const QString& instead) {
                              ocpnios_WrPolarApi().use(b.path, polar, instead);
                              UpdateMain();
                            };
                            if (b.polars.isEmpty()) return use(QString());
                            std::vector<QString> what;
                            for (const QString& p : b.polars) what.push_back(QTr("Replace %1", "Vervang %1").arg(PolarName(p)));
                            what.push_back(QTr("Add", "Voeg toe"));
                            ocpnios_ShowChoiceSheet(b.name, PolarName(polar), what, {}, at, Q(wxGetTranslation("Cancel")),
                                                    [b, use](int n) { use(n < b.polars.size() ? b.polars[n] : QString()); });
                          });
}
void SaveNow() {
  if (s_wr.path.isEmpty()) return SaveAs();
  SaveWr();
  UpdateMain();
}

// Before another polar takes the place of one with changes: save those or not.
void Leave(std::function<void()> then) {
  // A table without a file: recorded or typed, and saved nowhere.
  if (s_wr.path.isEmpty() && !WindsWithData().empty())
    return ocpnios_ShowChoiceSheet(QTr("This polar is not saved yet", "Deze polair is nog niet bewaard"), QString(),
                                   {Q(ocpnios_TrC("polar", "Save As...", "Bewaar als...")), QTr("Discard", "Weggooien")}, {false, true}, nullptr,
                                   Q(wxGetTranslation("Cancel")), [then](int i) {
                                     if (i == 0) SaveAs(then);
                                     else then();
                                   });
  if (ChangedCells().empty()) return then();
  ocpnios_ShowChoiceSheet(QTr("The polar has changed", "De polair is gewijzigd"), QFileInfo(s_wr.path).completeBaseName().replace('_', ' '),
                          {Q(wxGetTranslation("Save", "opencpn")), QTr("Discard Changes", "Wijzigingen weggooien")}, {false, true}, nullptr,
                          Q(wxGetTranslation("Cancel")), [then](int i) {
                            if (i == 0) {
                              SaveWr();
                              if (!ChangedCells().empty()) return;  // not saved
                            }
                            then();
                          });
}

// The polars in the app (ocpnios_PolarList), with a search field.
void ChoosePolar(wxWindow* top) {
  const auto all = std::make_shared<std::vector<ocpnios_WrPolar>>(ocpnios_WrPolarApi().all());
  wxDialog dlg(top, wxID_ANY, ocpnios_TrC("polar", "Choose Polar", "Kies polair"));
  QString picked;
  bool files = false;
  auto* body = new QWidget;
  body->setAutoFillBackground(false);
  auto* col = new QVBoxLayout(body);
  col->setContentsMargins(0, 8, 0, 0);
  col->setSpacing(8);
  auto* find = new QLineEdit(body);
  find->setClearButtonEnabled(true);
  find->setFocusPolicy(Qt::ClickFocus);
  find->setInputMethodHints(Qt::ImhNoPredictiveText);
  find->setProperty("enterKeyType", int(Qt::EnterKeySearch));
  find->setProperty("ocpnios_keepstyle", true);
  find->setPlaceholderText(Q(ocpnios_Tr("Search Polars", "Zoek polairs")));
  find->setFixedHeight(std::max(38, ocpnios_TextPx(17) + 20));
  auto style = [find] {
    const wrform::Look k;
    find->setStyleSheet(QString("QLineEdit { background: %1; color: %2; border: none; border-radius: %3px;"
                                " padding: 0px 12px; font-size: %4px; placeholder-text-color: %5; }")
                            .arg(k.fill.name(), k.fg.name()).arg(find->height() / 2)
                            .arg(ocpnios_TextPx(17)).arg(k.grey.name()));
  };
  style();
  // Day or night while the sheet is open: the list paints itself again, a style sheet stays.
  auto* turned = new QTimer(find);
  QObject::connect(turned, &QTimer::timeout, find, [style, look = ocpnios_UiLook()]() mutable {
    if (look == ocpnios_UiLook()) return;
    look = ocpnios_UiLook();
    style();
  });
  turned->start(300);
  auto* fr = new QHBoxLayout;
  fr->setContentsMargins(16, 0, 16, 0);
  fr->addWidget(find);
  col->addLayout(fr);
  auto* area = new QScrollArea(body);
  area->setFrameShape(QFrame::NoFrame);
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setWidgetResizable(true);
  area->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
  area->viewport()->setAutoFillBackground(false);
  auto* view = new wrform::FormView(area);
  area->setWidget(view);
  col->addWidget(area, 1);
  const auto open = std::make_shared<bool>(false);
  const auto again = std::make_shared<std::function<void()>>();
  auto show = [all, find, view, area, open, w = std::weak_ptr(again), &dlg, &picked, &files] {
    view->Set(ocpnios_PolarList(*all, find->text().trimmed(), s_wr.path, {ocpnios_OpenFromFilesRow([&dlg, &files] {
                                  files = true;
                                  dlg.EndModal(wxID_OK);
                                })},
                                *open,
                                [open, w] {
                                  *open = !*open;
                                  if (const auto f = w.lock()) (*f)();
                                },
                                [&dlg, &picked](const QString& path) {
                                  picked = path;
                                  dlg.EndModal(wxID_OK);
                                }));
    area->widget()->updateGeometry();
  };
  *again = show;
  QObject::connect(find, &QLineEdit::textChanged, view, show);
  QObject::connect(find, &QLineEdit::returnPressed, find, [find] { find->clearFocus(); });
  QTimer::singleShot(0, view, show);  // once the sheet has its width
  auto* root = new wxBoxSizer(wxVERTICAL);
  wxWindow* host = QtHost(&dlg, body, std::max(300, wxGetDisplaySize().y * 7 / 10));
  // As wide as the sheet makes it; without a width of its own the dialog was 1 pt wide.
  host->SetMinSize(wxSize(std::min(340, wxGetDisplaySize().x - 40), host->GetMinSize().y));
  root->Add(host, 1, wxEXPAND);
  dlg.SetSizerAndFit(root);
  dlg.ShowModal();
  if (files) return Leave([] { OpenFromFiles(); });
  if (picked.isEmpty()) return;
  Leave([picked] {
    if (!LoadWr(picked)) Tell(ocpnios_Tr("Not a polar", "Geen polair"));
    UpdateMain();
  });
}

// Done with changes that are not in the file yet, or a new polar that is in none: that one is
// asked once, it stays in the window.
void AskSaveWr() {
  if (s_main.record && s_main.record->GetValue()) return;
  if (s_wr.path.isEmpty()) {
    static std::string asked;
    if (WindsWithData().empty() || CellsText() == asked) return;
    asked = CellsText();
    return ocpnios_ShowChoiceSheet(QTr("This polar is not saved yet", "Deze polair is nog niet bewaard"), QString(),
                                   {Q(ocpnios_TrC("polar", "Save As...", "Bewaar als..."))}, {false}, nullptr,
                                   QTr("Not Now", "Niet nu"), [](int) { SaveAs(); });
  }
  if (!ChangedCells().empty())
    Leave([] {
      if (!ChangedCells().empty()) LoadWr(s_wr.path);
    });
}

void LoadLastPolar() {
  wxButton* b = s_main.load.get();
  if (!pConfig || !b) return;
  wxString path;
  pConfig->Read(kLastPolar, &path);
  QString p = Q(path);
  if (!p.isEmpty() && QDir::isRelativePath(p)) p = QDir::homePath() + "/" + p;
  // An absolute path from an earlier install: the same place in today's container.
  static const QRegularExpression container("^.*/Containers/Data/Application/[^/]+/");
  if (!QFileInfo(p).isFile()) p.replace(container, QDir::homePath() + "/");
  if (p.isEmpty() || !QFileInfo(p).isFile()) return;
  if (!p.contains("/plugins/weather_routing/polars/") || !LoadWr(p)) Import(p, true);
  UpdateMain();
}

// One place for polars, the app's own, shared with Weather Routing (OCI-184, Xander 13 Dec 2026
// about the menu before this one, with two places: "Ik snap hier dus helemaal niets van").
void ShowFile(QPushButton* anchor) {
  std::vector<std::function<void()>> acts;
  std::vector<QString> choices;
  std::vector<bool> red;
  auto add = [&](const wxString& text, bool r, std::function<void()> f) {
    choices.push_back(Q(text));
    red.push_back(r);
    acts.push_back(std::move(f));
  };
  add(ocpnios_TrC("polar", "Choose Polar...", "Kies polair..."), false, [] {
    if (s_main.top) ChoosePolar(s_main.top.get());
  });
  if (!ChangedCells().empty())
    add(wxGetTranslation("Save", "opencpn"), false, [] {
      SaveWr();
      UpdateMain();
    });
  if (!WindsWithData().empty()) {
    add(ocpnios_TrC("polar", "Save As...", "Bewaar als..."), false, [] { SaveAs(); });
    add(ocpnios_TrC("polar", "Export...", "Exporteer..."), false, [] { Export(); });
    if (s_main.clear && s_main.clear->IsEnabled())
      add(ocpnios_TrC("polar", "Clear Table", "Maak tabel leeg"), true, [] {
        const QString clear = Q(ocpnios_TrC("polar", "Clear Table", "Maak tabel leeg"));
        ocpnios_ShowChoiceSheet(clear + "?", s_wr.path.isEmpty() ? QString() : QTr("The saved polar stays.", "De bewaarde polair blijft bestaan."),
                                {clear}, {true}, nullptr, Q(wxGetTranslation("Cancel")), [](int i) {
                                  if (i != 0 || !s_main.clear) return;
                                  Press(s_main.clear.get());
                                  NotWr();  // an empty table for something new; the file stays
                                  UpdateMain();
                                });
      });
  }
  if (choices.empty()) return;
  ocpnios_ShowChoiceSheet(QString(), QString(), choices, red, anchor,
                          Q(wxGetTranslation("Cancel")), [acts](int i) {
                            if (i >= 0 && i < (int)acts.size()) acts[i]();
                          },
                          {true});  // Choose Polar, a sheet of the app itself, without a wait
}

}  // namespace

wrform::Row ocpnios_OpenFromFilesRow(std::function<void()> tap) {
  wrform::Row r;
  r.kind = wrform::kAction;
  r.symbol = "folder";
  r.title = Q(ocpnios_TrC("polar", "Open from Files...", "Open uit Bestanden..."));
  r.tap = std::move(tap);
  return r;
}

std::vector<wrform::Section> ocpnios_PolarList(const std::vector<ocpnios_WrPolar>& all, const QString& q,
                                               const QString& now, const std::vector<wrform::Row>& first, bool open,
                                               std::function<void()> fold, std::function<void(const QString&)> take) {
  wrform::Section top, boats, own, came;
  top.rows = first;
  boats.head = QTr("Polars of Your Boats", "Polairs van je boten");
  own.head = QTr("Your Other Polars", "Je andere polairs");
  std::vector<wrform::Row> rest;
  int n = 0;
  for (const ocpnios_WrPolar& p : all) {
    const QString on = p.boats.join(", ");
    const bool theirs = !p.yours && !p.own;
    n += theirs;
    if (!q.isEmpty() && !p.name.contains(q, Qt::CaseInsensitive) && !on.contains(q, Qt::CaseInsensitive)) continue;
    const bool used = !now.isEmpty() && p.path == now;
    if (theirs && !open && !used && q.isEmpty()) continue;
    wrform::Row r;
    r.kind = p.yours ? wrform::kTwoLine : wrform::kInfo;
    r.title = p.name;
    if (p.yours) r.sub = on;
    r.check = used;
    r.tap = [take, path = p.path] { take(path); };
    if (!theirs) (p.yours ? boats : own).rows.push_back(r);
    // The one in use and what is searched for are in sight with the group closed.
    else if (r.check || !q.isEmpty()) came.rows.push_back(r);
    else rest.push_back(r);
  }
  if (q.isEmpty()) {
    wrform::Row f;
    f.title = QTr("Included Polars", "Meegeleverde polairs");
    f.value = QString::number(n);
    f.fold = open ? 2 : 1;
    f.tap = std::move(fold);
    came.rows.push_back(f);
    if (open) came.rows.insert(came.rows.end(), rest.begin(), rest.end());
  } else {
    came.head = QTr("Included Polars", "Meegeleverde polairs");
  }
  std::vector<wrform::Section> out;
  for (wrform::Section* s : {&top, &boats, &own, &came})
    if (!s->rows.empty()) out.push_back(std::move(*s));
  return out;
}

ocpnios_WrPolarFiles& ocpnios_WrPolarApi() {
  static ocpnios_WrPolarFiles api;
  return api;
}

// For the legend of the plugin's diagram (fixup in ios-plugins.cmake).
wxString ocpnios_PolarWind(int kn) { return WindText(kn); }

// Curves at dusk and night (B-37): the night filter turns every colour into red by its
// brightness, so the plugin's colours came out as nearly the same dark red. Each curve gets
// its own pattern instead, by its place among the wind speeds with data (solid, long dash,
// dots, short dash, dash-dot), and a chosen wind speed is bright and thicker over the others
// dimmed. In the light and dark looks the plugin's colours.
bool ocpnios_PolarNight() { return ocpnios_UiNight(); }

// The chosen wind speed (index 0-19), -1 for all or for the maximum.
int ocpnios_PolarChosen() {
  wxChoice* ch = s_main.wind.get();
  const int sel = ch ? ch->GetSelection() : 0;
  return sel >= 1 && sel <= 20 ? sel - 1 : -1;
}

wxPen ocpnios_PolarCurvePen(int wsp, const wxColour& colour, int chosen) {
  if (!ocpnios_UiNight()) return wxPen(colour, 2);
  int rank = 0;
  if (wxGrid* g = s_main.grid.get())
    for (int k = 0; k < wsp && k < g->GetNumberCols(); k++)
      for (int r = 0; r < g->GetNumberRows(); r++)
        if (!g->GetCellValue(r, k).IsEmpty()) {
          rank++;
          break;
        }
  // Own dash patterns, in pen widths: wxQt draws LONG_DASH and SHORT_DASH alike. The
  // pen keeps a pointer to them, so they are static.
  static const wxDash longDash[] = {5, 2};
  static const wxDash dot[] = {1, 2};
  static const wxDash dashDot[] = {5, 2, 1, 2};
  static const wxDash shortDash[] = {2, 2};
  static const wxDash* const dashes[] = {nullptr, longDash, dot, dashDot, shortDash};
  static const int counts[] = {0, 2, 2, 4, 2};
  const int grey = chosen < 0 ? 0xe0 : chosen == wsp ? 0xff : 0x70;
  const int i = rank % 5;
  wxPen pen(wxColour(grey, grey, grey), chosen == wsp ? 4 : 2,
            i ? wxPENSTYLE_USER_DASH : wxPENSTYLE_SOLID);
  if (i) pen.SetDashes(counts[i], dashes[i]);
  pen.SetCap(wxCAP_ROUND);
  return pen;
}

void ocpnios_PolarLook(wxWindow* root) {
  wxWindow* top = root ? wxGetTopLevelParent(root) : nullptr;
  if (!top || !IsPolar(top)) return;
  QWidget* tq = top->GetHandle();
  if (!tq) return;
  if (!tq->property("ocpnios_polarform").toBool()) {
    tq->setProperty("ocpnios_polarform", true);
    // On an iPad in landscape a wider sheet, diagram and table side by side (window_fit.cpp).
    tq->setProperty("ocpnios_sheet_wide", true);
    ocpnios_RefitSheet(tq);
    // The sizers that hold a choice with its label: every window in them goes into the
    // menu (choices, buttons) or away (labels, separator lines).
    std::set<wxSizer*> rows;
    ForEachWindow(top, [&](wxWindow* w) {
      if (auto* ch = dynamic_cast<wxChoice*>(w); ch && LabelOf(ch) && ch->GetContainingSizer())
        rows.insert(ch->GetContainingSizer());
    });
    for (wxSizer* s : rows)
      for (wxSizerItem* it : s->GetChildren()) {
        wxWindow* w = it->GetWindow();
        if (!w) continue;
        // The wind speed choice (any, 2-40 kn, max only) becomes the chips over the
        // diagram, not a menu entry.
        if (auto* ch = dynamic_cast<wxChoice*>(w); ch && ch->GetCount() == 22) {
          s_main.wind = ch;
        }
        // The others go into the View sheet; known by their items (the hidden "Current"
        // choice also has three).
        if (auto* ch = dynamic_cast<wxChoice*>(w); ch && ch->GetCount() > 0) {
          const wxString first = ch->GetString(0);
          if (ch->GetCount() == 4) s_main.mode = ch;
          if (ch->GetCount() == 5 && first == "6") s_main.rings = ch;
          if (ch->GetCount() == 3 && first == "5") s_main.degrees = ch;
          if (ch->GetCount() == 2) s_main.source = ch;
        }
        s->Show(w, false);
      }
    // Every other button of the window (Save and Load, which the layout moved out of
    // their row; Clear Data under the table): into the menu as well. The record toggle
    // becomes the record button under the diagram.
    ForEachWindow(top, [&](wxWindow* w) {
      if (auto* t = dynamic_cast<wxToggleButton*>(w)) {
        s_main.record = t;
        w->Hide();
      } else if (auto* b = dynamic_cast<wxButton*>(w)) {
        const wxString l = b->GetLabel();
        auto is = [&l](const char* en) {
          return l == wxGetTranslation(en, "opencpn-polar_pi") || l == en;
        };
        if (is("Filter")) s_main.filter = b;
        if (is("Save")) s_main.save = b;
        if (is("Load")) s_main.load = b;
        if (is("Clear Data")) s_main.clear = b;
        w->Hide();
      }
    });
    ForEachWindow(top, [&](wxWindow* w) {
      if (auto* g = dynamic_cast<wxGrid*>(w)) {
        s_main.grid = g;
        g->Bind(wxEVT_GRID_CELL_LEFT_CLICK, [](wxGridEvent&) {});
        g->Bind(wxEVT_GRID_CELL_LEFT_DCLICK, [](wxGridEvent&) {});
        g->Bind(wxEVT_GRID_EDITOR_SHOWN, [](wxGridEvent& e) { e.Veto(); });
        // No cursor frame and no highlighted labels: a cell is not selected, it opens.
        g->DisableOverlaySelection();
        g->SetCellHighlightPenWidth(0);
        g->SetCellHighlightROPenWidth(0);
        ocpnios_PolarGridTaps(g, [](int row, int col) { ShowCell(row, col); });
      }
      auto* sp = dynamic_cast<wxSplitterWindow*>(w);
      if (!sp || s_table.sp) return;
      s_table.sp = sp;
      s_table.diagram = sp->GetWindow1();
      s_table.pane = sp->GetWindow2();
      s_table.mode = sp->IsSplit() ? sp->GetSplitMode() : wxSPLIT_VERTICAL;
      if (sp->IsSplit()) sp->Unsplit(sp->GetWindow2());
    });
    BuildMain(top);
    top->Bind(wxEVT_SHOW, [](wxShowEvent& e) {
      e.Skip();
      static bool asked = false;  // Done hides the window more than once
      if (!e.IsShown() && !asked) QTimer::singleShot(400, qApp, [] { AskSaveWr(); });
      asked = !e.IsShown();
    });
    top->Layout();
    // After the tap that opened the window, from Qt's event loop (see AddHeaderButtons).
    QTimer::singleShot(0, tq, [] { LoadLastPolar(); });
  }
  // The header is built when the window shows: the button once it is there.
  wxWeakRef<wxWindow> wtop(top);
  QTimer::singleShot(0, tq, [wtop]() {
    if (wtop) AddHeaderButtons(wtop.get());
  });
}

// ---- shared with Weather Routing's polar page (polar_view_ios.h)

QWidget* ocpnios_PolarChipRow() {
  auto* area = new QScrollArea;
  area->setFrameShape(QFrame::NoFrame);
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setWidgetResizable(false);
  area->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
  auto* row = new QWidget;
  auto* lay = new QHBoxLayout(row);
  lay->setContentsMargins(12, 4, 12, 4);
  lay->setSpacing(8);
  area->setWidget(row);
  area->viewport()->setAutoFillBackground(false);
  row->setAutoFillBackground(false);
  return area;
}

void ocpnios_PolarSetChips(QWidget* chips, const std::vector<std::pair<int, QString>>& items,
                           int chosen, std::function<void(int)> pick) {
  auto* area = qobject_cast<QScrollArea*>(chips);
  QWidget* row = area ? area->widget() : nullptr;
  auto* lay = row ? qobject_cast<QHBoxLayout*>(row->layout()) : nullptr;
  if (!lay) return;
  while (QLayoutItem* it = lay->takeAt(0)) {
    if (QWidget* w = it->widget()) w->deleteLater();
    delete it;
  }
  for (const auto& [id, label] : items) {
    auto* b = new QPushButton(label, row);
    b->setCheckable(true);
    b->setChecked(id == chosen);
    b->setFocusPolicy(Qt::NoFocus);
    b->setStyleSheet(ChipStyle());
    b->setProperty("ocpnios_chip", id);
    QObject::connect(b, &QPushButton::clicked, b, [id = id, pick]() {
      // After the tap, from Qt's event loop (see AddMenuButton).
      QTimer::singleShot(0, qApp, [id, pick] { pick(id); });
    });
    lay->addWidget(b);
    // Shown now: a hidden button does not count in the row's size below.
    b->show();
  }
  lay->addStretch(1);
  row->adjustSize();
}

void ocpnios_PolarGridColours(wxGrid* g, bool force) {
  if (!g) return;
  struct Colours { wxColour cellBg, cellFg, labelBg, labelFg, lines, back; };
  static std::map<wxGrid*, Colours> first;
  // The plugin's colours, taken before the first change here (the plugin sets the same in
  // every colour scheme).
  const bool dark = ocpnios_UiLook() != kUiLight;
  if (!first.count(g))
    first[g] = {g->GetDefaultCellBackgroundColour(), g->GetDefaultCellTextColour(),
              g->GetLabelBackgroundColour(), g->GetLabelTextColour(), g->GetGridLineColour(),
              g->GetBackgroundColour()};
  const Colours& plugin = first[g];
  const Colours c = dark ? Colours{wxColour(0, 0, 0), wxColour(0xec, 0xec, 0xec),
                                   wxColour(0x1c, 0x1c, 0x1e), wxColour(0xec, 0xec, 0xec),
                                   wxColour(0x3a, 0x3a, 0x3c), wxColour(0, 0, 0)}
                         : plugin;
  if (!force && g->GetDefaultCellBackgroundColour() == c.cellBg && g->GetDefaultCellTextColour() == c.cellFg &&
      g->GetLabelBackgroundColour() == c.labelBg && g->GetGridLineColour() == c.lines &&
      g->GetBackgroundColour() == c.back)
    return;
  g->SetDefaultCellBackgroundColour(c.cellBg);
  g->SetDefaultCellTextColour(c.cellFg);
  g->SetLabelBackgroundColour(c.labelBg);
  g->SetLabelTextColour(c.labelFg);
  g->SetGridLineColour(c.lines);
  // Beside the last row and column.
  g->SetBackgroundColour(c.back);
  g->ForceRefresh();
  // The strip under the transparent scroll bars is the grid's scroll area, which wx does not
  // colour (it kept the sheet's light grey, bright red at night, when the look changed with
  // the table open; measured with widgetAt).
  // A style sheet: the sheet's own style sheet set it at the switch, a palette did not hold.
  // By name, so the viewport and the scroll bars keep theirs.
  if (QWidget* gq = g->GetHandle()) {
    gq->setObjectName("ocpnios_polar_grid");
    gq->setStyleSheet(QString("#ocpnios_polar_grid { background-color: %1; }")
                          .arg(QColor(c.back.Red(), c.back.Green(), c.back.Blue()).name()));
    gq->update();
  }
}

namespace {

// The grid's own click and in-place editor stay off (typing in the cell did nothing on iOS).
// It gets no mouse at all: a slow swipe, a long press or a tap on a heading selected cells,
// black and with no way to undo it (OCI-180). Swipes scroll as everywhere (touch_ui.cpp).
class GridTaps : public QObject {
 public:
  GridTaps(wxGrid* g, wxWindow* part, std::function<void(int, int)> tapped)
      : QObject(part->GetHandle()), m_grid(g), m_part(part), m_tapped(std::move(tapped)) {
    part->GetHandle()->installEventFilter(this);
  }

 protected:
  bool eventFilter(QObject*, QEvent* ev) override {
    switch (ev->type()) {
      case QEvent::MouseButtonPress:
        m_press = static_cast<QMouseEvent*>(ev)->position();
        m_tracking = true;
        break;
      case QEvent::MouseButtonRelease: {
        if (!m_tracking) break;
        m_tracking = false;
        const QPointF d = static_cast<QMouseEvent*>(ev)->position() - m_press;
        if (std::abs(d.x()) > 10 || std::abs(d.y()) > 10) break;
        int x = 0, y = 0;
        m_grid->CalcUnscrolledPosition(int(m_press.x()), int(m_press.y()), &x, &y);
        const bool left = m_part == m_grid->GetGridRowLabelWindow();
        const bool head = m_part == m_grid->GetGridColLabelWindow();
        const int row = head ? -1 : m_grid->YToRow(y), col = left ? -1 : m_grid->XToCol(x);
        if ((row >= 0 || head) && (col >= 0 || left))
          QTimer::singleShot(0, this, [this, row, col] { m_tapped(row, col); });
        break;
      }
      case QEvent::MouseMove:
      case QEvent::MouseButtonDblClick:
      case QEvent::ContextMenu: break;
      default: return false;
    }
    ev->accept();
    return true;
  }

 private:
  wxGrid* m_grid;
  wxWindow* m_part;
  std::function<void(int, int)> m_tapped;
  QPointF m_press;
  bool m_tracking = false;
};

}  // namespace

void ocpnios_PolarGridTaps(wxGrid* g, std::function<void(int row, int col)> tapped) {
  for (wxWindow* w : {g->GetGridWindow(), g->GetGridRowLabelWindow(), g->GetGridColLabelWindow()})
    new GridTaps(g, w, tapped);
}

void ocpnios_PolarAskCell(const QString& angle, const QString& wind, const QString& old,
                          std::function<void(double)> done) {
  // One small window with one way to confirm (OCI-194); a sheet with the app's bar above the
  // keyboard showed three buttons Done at once.
  ocpnios_AskText(Q(ocpnios_TrC("polar cell", "%1 at %2", "%1 bij %2")).arg(angle, wind), QString(), old,
                  true, "OK", Q(wxGetTranslation("Cancel", "opencpn")),
                  [old, done](QString v) {
                    v = v.trimmed();
                    if (v == old) return;
                    bool ok = false;
                    const double x = v.replace(',', '.').toDouble(&ok);
                    done(ok && x > 0 ? x : NAN);  // 0 is no value, as in the plugin
                  },
                  "kn", old.isEmpty() ? QString() : Q(ocpnios_TrC("polar cell", "Clear Value", "Waarde wissen")));
}

#endif  // __OCPN__IOS__
