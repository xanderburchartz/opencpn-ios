// Files shared with OpenCPN (open_in.mm receives them): handled once the app has started
// and nothing modal is open, one at a time.
//   GPX            imported as OpenCPN does with a file opened on the desktop (MyApp::OpenFile).
//   GRIB           copied to Documents/GRIB and opened in the GRIB panel, through its own
//                  open button.
//   Polar          (.pol, .csv) copied to Weather Routing's polar folder.
//   Charts         (.mbtiles, .kap, a .zip of charts) to Documents/Charts/<name> ("Kaarten"
//                  in an older installation, chart_folder_ios.cpp), which is added to
//                  the chart folders (and saved in the settings) when no listed folder
//                  holds it, then the chart database is updated. A CM93 zip: its
//                  root folder (8-digit cell folders) becomes the chart folder.
// A file with the same name and contents as one already there is used as it is; nothing
// is replaced (B-57, 8 Dec 2026).
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gl_headers.h"  // Must come before anything using GL stuff

#include <cstdlib>
#include <deque>
#include <memory>
#include <set>
#include <string>

#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <functional>
#include <thread>
#include <QWidget>

#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/wfstream.h>
#include <wx/xml/xml.h>
#include <wx/zipstrm.h>

#include "chartdb.h"
#include "gui_lib.h"  // OCPNMessageBox
#include "model/gui_vars.h"  // g_bDeferredInitDone, ChartListFileName
#include "navutil.h"  // pConfig
#include "ocpn_app.h"
#include "ocpn_frame.h"
#include "options.h"  // g_options
#include "ocpn_plugin.h"  // GetpPrivateApplicationDataLocation

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
std::string ocpnios_ChartFolder(const std::string& documents);  // chart_folder_ios.cpp
bool ocpnios_PressToolbarButton(const wxString& what);  // toolbar_ios.cpp
void ocpnios_PresetNextPick(const QString& path);    // file_picker.mm

namespace {

std::deque<wxString> s_pending;  // staged copies (open_in.mm), oldest first
QTimer* s_timer = nullptr;
bool s_busy = false;

void Message(const wxString& text) {
  wxLogMessage("ocpnios open-in: message \"%s\"", text);
  // Own tests only: with a test screen running, the message closes itself after 4 s (time
  // for a screenshot), as no one is there to tap OK.
  if (std::getenv("OCPNIOS_TEST_SCREEN"))
    QTimer::singleShot(4000, qApp, []() {
      // The Qt dialog stays open out of sight behind the iOS alert (alert_ios.mm).
      QWidget* m = QApplication::activeModalWidget();
      QDialog* d = qobject_cast<QDialog*>(m);
      for (QWidget* top : QApplication::topLevelWidgets())
        if (auto* q = qobject_cast<QDialog*>(top); !d && q && q->isModal() && q->isVisible()) d = q;
      wxLogMessage("ocpnios open-in: test closes the message: %s",
                   d ? d->metaObject()->className() : (m ? m->metaObject()->className() : "none"));
      if (d) d->accept();
    });
  OCPNMessageBox(gFrame, text, "OpenCPN", wxOK);
}

// The staged copy and its folder (NSTemporaryDirectory()/ocpnios-open/<uuid>/name).
void RemoveStaged(const wxString& staged) {
  const QString dir = QFileInfo(QString::fromUtf8(staged.utf8_str().data())).absolutePath();
  if (dir.contains("/ocpnios-open/")) QDir(dir).removeRecursively();
}

bool SameContents(const QString& a, const QString& b) {
  QFile fa(a), fb(b);
  if (fa.size() != fb.size() || !fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly))
    return false;
  while (!fa.atEnd())
    if (fa.read(1 << 20) != fb.read(1 << 20)) return false;
  return true;
}

// "name.ext" -> "name (n).ext"
QString Numbered(const QString& name, int n) {
  if (n < 2) return name;
  const QFileInfo fi(name);
  const QString ext = fi.completeSuffix().isEmpty() ? QString() : "." + name.section('.', 1);
  return name.section('.', 0, 0) + QString(" (%1)").arg(n) + ext;
}

// Copies `src` into `dir` under a free name; an equal file already there is used.
QString PlaceFile(const QString& src, const QString& dir) {
  QDir().mkpath(dir);
  const QString name = QFileInfo(src).fileName();
  for (int n = 1; n < 1000; n++) {
    const QString c = dir + "/" + Numbered(name, n);
    const QFileInfo ci(c);
    if (!ci.exists()) {
      const QString tmp = dir + "/.ocpnios-" + QString::number(QDateTime::currentMSecsSinceEpoch());
      if (!QFile::copy(src, tmp)) return QString();
      if (!QFile::rename(tmp, c)) {
        QFile::remove(tmp);
        return QString();
      }
      return c;
    }
    if (ci.isFile() && SameContents(src, c)) return c;
  }
  return QString();
}

// Lower-case extension, after a .bz2 or .gz around it: "a.grb2.bz2" -> "grb2".
QString InnerExt(const QString& name, bool* packed = nullptr) {
  QString n = name.toLower();
  const bool p = n.endsWith(".bz2") || n.endsWith(".gz");
  if (p) n = n.left(n.lastIndexOf('.'));
  if (packed) *packed = p;
  return n.contains('.') ? n.section('.', -1) : QString();
}

QString Documents() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation); }

// ---- GPX ------------------------------------------------------------------------------

bool IsGpx(const wxString& path) {
  wxLogNull quiet;
  wxXmlDocument doc;
  return doc.Load(path) && doc.GetRoot() && doc.GetRoot()->GetName().Lower() == "gpx";
}

void OpenGpx(const wxString& staged) {
  if (!IsGpx(staged)) return Message(ocpnios_Tr("Unknown file", "Onbekend bestand"));
  if (wxGetApp().OpenFile(staged.ToStdString())) Message(ocpnios_Tr("GPX imported", "GPX geïmporteerd"));
}

// ---- GRIB -----------------------------------------------------------------------------

// The GRIB panel's "open file" button, when the panel is open. The panel (grib_pi
// GRIBUICtrlBarBase, a wxDialog) holds its buttons itself: ID_TIMELINE 1009,
// ID_BTNOPENFILE 1010, ID_BTNSETTING 1011, ID_BTNREQUEST 1012.
wxWindow* GribOpenButton() {
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (!top->isVisible()) continue;
    auto* panel = wxDynamicCast(wxWindow::QtRetrieveWindowPointer(top), wxDialog);
    if (!panel) continue;
    wxWindow* b = panel->FindWindow(1010);
    if (!b || b->GetParent() != panel || !b->IsShownOnScreen()) continue;
    if (panel->FindWindow(1009) && panel->FindWindow(1011) && panel->FindWindow(1012)) return b;
  }
  return nullptr;
}

// Opens the file as the panel's open button does after a pick: the plugin's own way, with
// its own messages (a file it cannot read shows in the panel's title).
void PressGribOpen(const QString& file, int tries) {
  wxWindow* b = GribOpenButton();
  if (!b) {
    if (tries <= 0) {
      wxLogMessage("ocpnios open-in: GRIB panel did not open");
      return;
    }
    QTimer::singleShot(250, qApp, [file, tries]() { PressGribOpen(file, tries - 1); });
    return;
  }
  ocpnios_PresetNextPick(file);
  wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
  ev.SetEventObject(b);
  b->GetEventHandler()->ProcessEvent(ev);
  ocpnios_PresetNextPick(QString());  // not taken: not for a later pick
  wxLogMessage("ocpnios open-in: GRIB %s opened in the panel", file.toUtf8().constData());
}

void OpenGrib(const wxString& staged) {
  const QString dest = PlaceFile(QString::fromUtf8(staged.utf8_str().data()), Documents() + "/GRIB");
  if (dest.isEmpty()) return Message(ocpnios_Tr("Not opened", "Niet geopend"));
  wxLogMessage("ocpnios open-in: GRIB at %s", dest.toUtf8().constData());
  if (!GribOpenButton() && !ocpnios_PressToolbarButton("grib_pi"))
    return Message(ocpnios_Tr("GRIB off", "GRIB uit"));
  PressGribOpen(dest, 40);
}

// ---- Polar ----------------------------------------------------------------------------

// A polar table: at least two rows of three or more numbers (separated by commas,
// semicolons, tabs or spaces), the first field of a row and the header row may be text.
bool IsPolar(const QString& path) {
  QFile f(path);
  if (f.size() > 1 << 20 || !f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
  int rows = 0;
  for (int line = 0; line < 400 && !f.atEnd(); line++) {
    const QString l = QString::fromUtf8(f.readLine()).trimmed();
    if (l.isEmpty() || l.startsWith('#') || l.startsWith(';')) continue;
    const QStringList v = l.split(QRegularExpression("[,;\\t ]+"), Qt::SkipEmptyParts);
    int nums = 0;
    for (int i = 1; i < v.size(); i++) {
      bool ok = false;
      v[i].toDouble(&ok);
      if (ok) nums++;
    }
    if (nums >= 2 && nums >= v.size() - 1) rows++;
  }
  return rows >= 2;
}

void SavePolar(const wxString& staged) {
  const QString src = QString::fromUtf8(staged.utf8_str().data());
  if (!IsPolar(src)) return Message(ocpnios_Tr("Unknown file", "Onbekend bestand"));
  const wxString* priv = GetpPrivateApplicationDataLocation();
  if (!priv) return Message(ocpnios_Tr("Not saved", "Niet opgeslagen"));
  const QString dir = QString::fromUtf8(priv->utf8_str().data()) + "/plugins/weather_routing/polars";
  const QString dest = PlaceFile(src, dir);
  if (dest.isEmpty()) return Message(ocpnios_Tr("Not saved", "Niet opgeslagen"));
  wxLogMessage("ocpnios open-in: polar at %s", dest.toUtf8().constData());
  Message(ocpnios_Tr("Polar saved", "Polar opgeslagen"));
}

// ---- Charts ---------------------------------------------------------------------------

bool IsChartExt(const QString& ext) {
  const QString e = ext.toLower();
  return e == "kap" || e == "mbtiles" || e == "000";
}

// Unpacks a zip into `dir`; entries outside it ("..", absolute) are skipped. The number
// of chart files in it, or -1 when the zip cannot be read.
int Unzip(const wxString& zip, const QString& dir) {
  wxLogNull quiet;
  wxFFileInputStream in(zip);
  if (!in.IsOk()) return -1;
  wxZipInputStream z(in);
  if (!z.IsOk()) return -1;
  int charts = 0;
  bool any = false;
  std::unique_ptr<wxZipEntry> e;
  while (e.reset(z.GetNextEntry()), e) {
    any = true;
    const QString name = QString::fromUtf8(e->GetName(wxPATH_UNIX).utf8_str().data());
    if (name.isEmpty() || name.startsWith('/') || name.split('/').contains("..") ||
        name.startsWith("__MACOSX"))
      continue;
    const QString out = dir + "/" + name;
    if (e->IsDir()) {
      QDir().mkpath(out);
      continue;
    }
    QDir().mkpath(QFileInfo(out).absolutePath());
    wxFFileOutputStream os(wxString::FromUTF8(out.toUtf8().constData()));
    if (!os.IsOk()) return -1;
    os.Write(z);
    if (!os.Close()) return -1;
    if (IsChartExt(QFileInfo(name).suffix())) charts++;
  }
  return any ? charts : -1;
}

// A CM93 root folder, as ChartDatabase::Check_CM93_Structure (chartdbs.cpp) sees one: a
// cell folder of 8 digits holding a scale folder of one letter A-G.
bool IsCm93Root(const QString& dir) {
  static const QRegularExpression cell("^[0-9]{8}$"), scale("^[A-Ga-g]$");
  for (const QFileInfo& c : QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (!cell.match(c.fileName()).hasMatch()) continue;
    for (const QFileInfo& s : QDir(c.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
      if (scale.match(s.fileName()).hasMatch()) return true;
  }
  return false;
}

// The CM93 root in `dir` or up to `depth` folders below it ("CM93v2012/00300000/A").
QString Cm93Root(const QString& dir, int depth) {
  if (IsCm93Root(dir)) return dir;
  if (depth > 0)
    for (const QFileInfo& d : QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      const QString r = Cm93Root(d.absoluteFilePath(), depth - 1);
      if (!r.isEmpty()) return r;
    }
  return QString();
}

// All files below `dir`, relative to it.
QStringList FilesBelow(const QString& dir) {
  QStringList out;
  QDir d(dir);
  for (const QFileInfo& fi : d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (fi.isDir())
      for (const QString& s : FilesBelow(fi.absoluteFilePath())) out << fi.fileName() + "/" + s;
    else
      out << fi.fileName();
  }
  return out;
}

// The app's own chart folder, where the chart downloader puts its charts too (frame_ios.cpp).
QString ChartBase() {
  return QString::fromStdString(ocpnios_ChartFolder(Documents().toStdString()));
}

// A folder holding the same files as `staged` (an earlier share), or a free name for it.
QString ChartFolderFor(const QString& staged, const QString& base) {
  const QStringList files = FilesBelow(staged);
  for (int n = 1; n < 1000; n++) {
    const QString c = ChartBase() + "/" + Numbered(base, n);
    if (!QFileInfo::exists(c)) {
      QDir().mkpath(ChartBase());
      return QDir().rename(staged, c) ? c : QString();
    }
    bool same = QFileInfo(c).isDir() && !files.isEmpty();
    for (const QString& f : files)
      if (same && !SameContents(staged + "/" + f, c + "/" + f)) same = false;
    if (same) {
      QDir(staged).removeRecursively();
      return c;
    }
  }
  return QString();
}

bool Below(const QString& path, const QString& dir) {
  const QString p = QDir(path).canonicalPath(), d = QDir(dir).canonicalPath();
  return !d.isEmpty() && (p == d || p.startsWith(d + "/"));
}

// The view on the charts in `folder`, as OpenCPN does with a GPX file opened. Tried until
// they are in the chart database. Earlier, an old entry put the view there and the update
// moved it back, so it is called once the update is done (AfterChartUpdate).
void CenterOnCharts(const QString& folder, int tries) {
  LLBBox box;
  int matched = 0;
  const wxString prefix = wxString::FromUTF8((QDir(folder).canonicalPath() + "/").toUtf8().constData());
  for (int i = 0; ChartData && i < ChartData->GetChartTableEntries(); i++) {
    const ChartTableEntry& e = ChartData->GetChartTableEntry(i);
    const wxString path = wxString::FromUTF8(
        QFileInfo(QString::fromUtf8(e.GetFullSystemPath().utf8_str().data())).canonicalFilePath().toUtf8().constData());
    if (!path.StartsWith(prefix)) continue;
    LLBBox one;
    one.Set(e.GetLatMin(), e.GetLonMin(), e.GetLatMax(), e.GetLonMax());
    box.Expand(one);
    matched++;
  }
  if (!box.GetValid()) {
    if (tries > 0) QTimer::singleShot(250, qApp, [folder, tries]() { CenterOnCharts(folder, tries - 1); });
    else wxLogMessage("ocpnios open-in: no charts of %s in the database", folder.toUtf8().constData());
    return;
  }
  wxLogMessage("ocpnios open-in: view on %d charts", matched);
  if (gFrame && gFrame->GetPrimaryCanvas()) gFrame->CenterView(gFrame->GetPrimaryCanvas(), box);
}

// The chart database is updated in the background (ChartDatabase::IsBusy); once done, the
// view goes to the new charts.
void AfterChartUpdate(const QString& folder, int tries) {
  if (ChartData && ChartData->IsBusy()) {
    if (tries > 0) QTimer::singleShot(250, qApp, [folder, tries]() { AfterChartUpdate(folder, tries - 1); });
    return;
  }
  CenterOnCharts(folder, 20);
}

// Unpacked or copied into a folder of its own in the staging folder; off the main thread
// (OCI-69). 1: done, 0: not a chart file, -1: could not be written (a full disk).
int StageCharts(const wxString& staged, bool zip, const QString& hold) {
  const QString src = QString::fromUtf8(staged.utf8_str().data());
  QDir().mkpath(hold);
  if (zip) {
    const int charts = Unzip(staged, hold);
    if (charts < 0 || (charts == 0 && Cm93Root(hold, 2).isEmpty())) return 0;
    return 1;
  }
  // The staged file is ours (a copy): moved, not copied once more.
  return QFile::rename(src, hold + "/" + QFileInfo(src).fileName()) ? 1 : -1;
}

void AddChartsStaged(const wxString& staged, int result);

void AddCharts(const wxString& staged, bool zip, std::function<void()> done) {
  const QString hold = QFileInfo(QString::fromUtf8(staged.utf8_str().data())).absolutePath() + "/charts";
  std::thread([staged, zip, hold, done]() {
    const int result = StageCharts(staged, zip, hold);
    QMetaObject::invokeMethod(
        qApp, [staged, result, done]() {
          AddChartsStaged(staged, result);
          done();
        },
        Qt::QueuedConnection);
  }).detach();
}

void AddChartsStaged(const wxString& staged, int result) {
  if (result == 0) return Message(ocpnios_Tr("Unknown file", "Onbekend bestand"));
  if (result < 0) return Message(ocpnios_Tr("Not added", "Niet toegevoegd"));
  const QFileInfo fi(QString::fromUtf8(staged.utf8_str().data()));
  const QString base = fi.fileName().section('.', 0, 0);
  const QString hold = fi.absolutePath() + "/charts";
  const QString folder = ChartFolderFor(hold, base);
  if (folder.isEmpty() || !ChartData) return Message(ocpnios_Tr("Not added", "Niet toegevoegd"));
  // CM93 is only found in a chart folder that is its root (chartdbs.cpp), not below one.
  const QString cm93 = Cm93Root(folder, 2);
  const QString chart_dir = cm93.isEmpty() ? folder : cm93;
  wxLogMessage("ocpnios open-in: charts in %s%s", chart_dir.toUtf8().constData(), cm93.isEmpty() ? "" : " (CM93)");
  // The chart folders as they are, with their magic numbers: only a folder that holds the
  // new one is read again. None does: the new folder is added.
  ArrayOfCDI dirs = ChartData->GetChartDirArray();
  bool held = false;
  for (size_t i = 0; i < dirs.GetCount(); i++) {
    const QString d = QString::fromUtf8(dirs[i].fullpath.utf8_str().data());
    if (cm93.isEmpty() ? Below(chart_dir, d) : QDir(d).canonicalPath() == QDir(chart_dir).canonicalPath()) {
      dirs[i].magic_number = "";
      held = true;
    }
  }
  if (!held) {
    ChartDirInfo cdi;
    cdi.fullpath = wxString::FromUTF8(chart_dir.toUtf8().constData());
    cdi.magic_number = "";
    dirs.Add(cdi);
  }
  gFrame->UpdateChartDatabaseInplace(dirs, false, true, ChartListFileName);
  // In the settings ([ChartDirectories]) too, as Settings > Charts does on Done
  // (options.cpp), or the folder is gone after a restart. The update has put the folders'
  // new magic numbers in `dirs` (ChartDatabase::Update).
  if (pConfig) pConfig->UpdateChartDirs(dirs);
  gFrame->RefreshGroupIndices();
  gFrame->ChartsRefresh();
  // CM93 covers the world: the view stays where it is.
  if (cm93.isEmpty()) QTimer::singleShot(250, qApp, [folder]() { AfterChartUpdate(folder, 120); });
  Message(ocpnios_Tr("Charts added", "Kaarten toegevoegd"));
}

// ---- Queue ----------------------------------------------------------------------------

// Returns false when the work goes on off the main thread; `done` is then called after.
bool Handle(const wxString& staged, std::function<void()> done) {
  const QString name = QFileInfo(QString::fromUtf8(staged.utf8_str().data())).fileName();
  bool packed = false;
  const QString ext = InnerExt(name, &packed);
  wxLogMessage("ocpnios open-in: handling %s", name.toUtf8().constData());
  if (ext == "gpx" && !packed)
    OpenGpx(staged);
  else if (ext == "grb" || ext == "grb2" || ext == "grib" || ext == "grib2")
    OpenGrib(staged);
  else if ((ext == "pol" || ext == "csv") && !packed)
    SavePolar(staged);
  else if ((ext == "kap" || ext == "mbtiles" || ext == "zip") && !packed)
    return AddCharts(staged, ext == "zip", done), false;
  else
    Message(ocpnios_Tr("Unknown file", "Onbekend bestand"));
  return true;
}

// Started, and nothing open that it would interrupt: a modal window, a menu, or Settings
// (not modal on iOS; its list of chart folders would be applied over a new one on Done).
bool Ready() {
  return gFrame && g_bDeferredInitDone && !QApplication::activeModalWidget() &&
         !QApplication::activePopupWidget() && !(g_options && g_options->IsShown());
}

void Tick() {
  if (s_busy || s_pending.empty() || !Ready()) return;
  s_busy = true;
  const wxString staged = s_pending.front();
  s_pending.pop_front();
  auto finish = [staged]() {
    RemoveStaged(staged);
    s_busy = false;
    if (s_pending.empty() && s_timer) s_timer->stop();
  };
  if (Handle(staged, finish)) finish();
}

void Kick() {
  if (s_timer && !s_timer->isActive()) s_timer->start();
}

}  // namespace

void ocpnios_OpenInReceivePath(const char* path);  // open_in.mm (own tests)

// From open_in.mm, on the main thread; before the app has started too.
void ocpnios_OpenInQueued(const std::string& staged) {
  s_pending.push_back(wxString::FromUTF8(staged.c_str()));
  Kick();
}

// Once the app has started (frame_ios.cpp, ocpnios_OnStartupDone).
void ocpnios_OpenInStart() {
  if (s_timer) return;
  s_timer = new QTimer(qApp);
  s_timer->setInterval(500);
  QObject::connect(s_timer, &QTimer::timeout, qApp, &Tick);
  // Copies left by an earlier run that ended before they were handled.
  {
    std::set<QString> keep;
    for (const wxString& p : s_pending)
      keep.insert(QFileInfo(QFileInfo(QString::fromUtf8(p.utf8_str().data())).absolutePath()).canonicalFilePath());
    QDir stage(QDir::tempPath() + "/ocpnios-open");
    for (const QFileInfo& fi : stage.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
      if (!keep.count(fi.canonicalFilePath())) QDir(fi.absoluteFilePath()).removeRecursively();
  }
  // Own tests only: with a test screen running, the paths in OCPNIOS_TEST_OPEN
  // (separated by ';') arrive as shared files do.
  if (std::getenv("OCPNIOS_TEST_SCREEN") && std::getenv("OCPNIOS_TEST_OPEN"))
    for (const QString& p : QString::fromUtf8(std::getenv("OCPNIOS_TEST_OPEN")).split(';', Qt::SkipEmptyParts))
      ocpnios_OpenInReceivePath(p.toUtf8().constData());
  if (!s_pending.empty()) s_timer->start();
}

// The chart on this area: its middle and the scale at which it fits, in the part of the
// screen above a sheet (share: that part of the height).
void ocpnios_ShowArea(double latMin, double lonMin, double latMax, double lonMax, double share) {
  wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  if (!top) return;
  const wxSize sz = top->GetClientSize();
  const double lat = (latMin + latMax) / 2;
  const double h = std::max(0.02, latMax - latMin) * 60 * 1852;
  const double w = std::max(0.02, lonMax - lonMin) * 60 * 1852 * std::cos(lat * M_PI / 180);
  double lon = (lonMin + lonMax) / 2;
  // A phone in landscape: the sheet stands at the left, the right third of the chart is free.
  const bool side = share < 1 && sz.x > sz.y && sz.y < 600;
  const double fx = side ? 0.32 : 1, fy = side ? 1 : share;
  const double ppm = std::min(sz.x * fx / (1.25 * w), sz.y * fy / (1.35 * h));  // pixels per metre
  if (side) lon -= sz.x * (1 - fx) / 2 / ppm / 1852 / 60 / std::cos(lat * M_PI / 180);
  while (lon > 180) lon -= 360;
  while (lon < -180) lon += 360;
  JumpToPosition(lat - sz.y * (1 - fy) / 2 / ppm / 1852 / 60, lon,
                 // OpenCPN counts in physical pixels and in the Mercator scale at the equator.
                 ppm * top->GetContentScaleFactor() * std::cos(lat * M_PI / 180));
}

// The GRIB panel's download sheet ("Request Forecast Data", ID_BTNREQUEST) for an area:
// the chart on it first, the sheet takes the area of the chart (Weather Routing, OCI-91).
void ocpnios_GribForView(double latMin, double lonMin, double latMax, double lonMax) {
  if (!GribOpenButton() && !ocpnios_PressToolbarButton("grib_pi"))
    return Message(ocpnios_Tr("GRIB off", "GRIB uit"));
  auto tries = std::make_shared<int>(40);
  auto* t = new QTimer(qApp);
  t->setInterval(250);
  QObject::connect(t, &QTimer::timeout, t, [=] {
    wxWindow* b = GribOpenButton();
    if (!b && --*tries > 0) return;
    t->stop();
    t->deleteLater();
    if (!b) {
      wxLogMessage("ocpnios: GRIB download sheet not asked, no panel");
      return;
    }
    // Only now: the panel moves the chart to its own file when it opens. The sheet reads the
    // area of the chart once the chart has been drawn there.
    ocpnios_ShowArea(latMin, lonMin, latMax, lonMax, 1);
    QTimer::singleShot(900, qApp, [] {
      wxWindow* open = GribOpenButton();
      wxWindow* ask = open ? open->GetParent()->FindWindow(1012) : nullptr;
      if (!ask) return;
      std::set<QWidget*> before;
      for (QWidget* w : QApplication::topLevelWidgets())
        if (w->isVisible()) before.insert(w);
      wxCommandEvent ev(wxEVT_BUTTON, ask->GetId());
      ev.SetEventObject(ask);
      ask->GetEventHandler()->ProcessEvent(ev);
      wxLogMessage("ocpnios: GRIB download sheet asked");
      // Above the panel, also when the panel has just been opened.
      QTimer::singleShot(400, qApp, [before] {
        for (QWidget* w : QApplication::topLevelWidgets())
          if (w->isVisible() && !before.count(w) && qobject_cast<QDialog*>(w)) w->raise();
      });
    });
  });
  t->start();
}
