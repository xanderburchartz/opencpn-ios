// Settings and chart list survive an app that is killed.
//
// iOS almost never lets an app quit cleanly: it is suspended and later killed, or
// swiped away. frame_ios.cpp saves the settings on every transition to the
// background; wxFileConfig writes them to a temporary file and renames it, so a kill
// leaves either the old or the new file. Two things remain:
//
// - opencpn.conf can still end up empty or cut short when the device loses power or
//   the disk is full at that moment. OpenCPN then starts as a new installation: all
//   settings and chart folders gone. On every background save a copy is kept
//   (opencpn.conf.bak); at the next start a conf without its [Settings] section is
//   replaced by that copy.
// - chartlist.dat is written in place (ChartDatabase::Write). Killed while it is
//   written (during "Update Charts"), the next start read the part that was written:
//   fewer charts, or a crash in ChartTableEntry::Read, whose path loop has no bound
//   and no end-of-file check (seen 27 Nov 2026). At every start the file is walked
//   through as ChartDatabase::Read reads it (format V018); one that ends early, has
//   bytes left over or a count that runs past the end is set aside
//   (chartlist.dat.damaged), and OpenCPN rebuilds it from the chart folders in the
//   settings, as after "Rebuild Chart Database".
//
// Routes, marks and tracks are in navobj.db (SQLite, with its own journal).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <Foundation/Foundation.h>

#include <wx/log.h>

#include <QCoreApplication>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <cstring>
#include <vector>

namespace {

std::string g_report;  // what the start check did, logged once wx logging runs

std::string DataDir() {
  NSArray* dirs = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory,
                                                      NSUserDomainMask, YES);
  if (dirs.count == 0) return std::string();
  return std::string([dirs[0] UTF8String]) + "/opencpn";
}

bool ReadFile(const std::string& path, std::string* out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  *out = ss.str();
  return true;
}

// A settings file OpenCPN wrote completely has its [Settings] section.
bool GoodConf(const std::string& text) {
  return text.find("[Settings]") != std::string::npos;
}

// The on-disk records of chartdbs.h (ChartTableHeader, ChartTableEntry_onDisk_18),
// with the same member types so the compiler lays them out the same way.
struct DiskHeader {
  char dbVersion[4];
  int nTableEntries;
  int nDirEntries;
};
struct DiskEntry18 {
  int EntryOffset;
  int ChartType;
  int ChartFamily;
  float LatMax;
  float LatMin;
  float LonMax;
  float LonMin;
  int Scale;
  int edition_date;
  int file_date;
  int nPlyEntries;
  int nAuxPlyEntries;
  float skew;
  int ProjectionType;
  bool bValid;
  int nNoCovrPlyEntries;
};

// Walk a chart list as ChartDatabase::Read and ChartTableEntry::Read (version 18) read
// it. Returns why it cannot be read safely, or nullptr. Other versions are left to
// OpenCPN (this app only writes V018).
const char* ChartListProblem(const std::string& d) {
  size_t pos = 0;
  auto take = [&](void* out, size_t n) {
    if (d.size() - pos < n) return false;
    if (out) memcpy(out, d.data() + pos, n);
    pos += n;
    return true;
  };
  auto takeInt = [&](int* v) { return take(v, sizeof(int)); };
  DiskHeader h;
  if (!take(&h, sizeof h)) return "no header";
  if (memcmp(h.dbVersion, "V018", 4) != 0) return nullptr;
  if (h.nDirEntries < 0 || h.nTableEntries < 0) return "bad counts";
  for (int i = 0; i < h.nDirEntries; i++) {
    int len = 0;
    if (!takeInt(&len) || len < 0 || !take(nullptr, len)) return "directory list cut off";
  }
  for (int e = 0; e < h.nTableEntries; e++) {
    // The path, terminated by a zero, read into a 4096-byte buffer.
    const size_t end = d.find('\0', pos);
    if (end == std::string::npos) return "chart path cut off";
    if (end - pos >= 4096) return "chart path too long";
    pos = end + 1;
    DiskEntry18 c;
    if (!take(&c, sizeof c)) return "chart entry cut off";
    if (c.nPlyEntries < 0 || c.nAuxPlyEntries < 0 || c.nNoCovrPlyEntries < 0)
      return "bad table counts";
    if (!take(nullptr, size_t(c.nPlyEntries) * 2 * sizeof(float))) return "table cut off";
    for (int pass = 0; pass < 2; pass++) {
      const int n = pass == 0 ? c.nAuxPlyEntries : c.nNoCovrPlyEntries;
      if (size_t(n) > (d.size() - pos) / sizeof(int)) return "table cut off";
      std::vector<int> cnt(n);
      if (n && !take(cnt.data(), size_t(n) * sizeof(int))) return "table cut off";
      for (int k : cnt)
        if (k < 0 || !take(nullptr, size_t(k) * 2 * sizeof(float))) return "table cut off";
    }
  }
  if (pos != d.size()) return "bytes after the last chart";
  return nullptr;
}

// Write to a temporary file and rename it over the target: a kill leaves the old
// or the new contents, never a part.
bool WriteAtomic(const std::string& path, const std::string& text) {
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    out.flush();
    if (!out) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

// A new installation: no opencpn.conf at the start and no copy to restore it from.
bool g_newInstall = false;

}  // namespace

void ocpnios_MoveChartsOutOfDataDir(const std::string& dataDir, std::string* report);

namespace {

// Before OpenCPN reads its settings and chart list (startup function of the Qt
// application, before wxApp::OnInit).
void CheckAtStart() {
  const std::string dir = DataDir();
  if (dir.empty()) return;
  const std::string conf = dir + "/opencpn.conf";
  const std::string bak = conf + ".bak";
  std::string text, saved;
  const bool have = ReadFile(conf, &text);
  if ((!have || !GoodConf(text)) && ReadFile(bak, &saved) && GoodConf(saved)) {
    if (have) std::rename(conf.c_str(), (conf + ".damaged").c_str());
    if (WriteAtomic(conf, saved))
      g_report += "opencpn.conf was empty or incomplete, restored from opencpn.conf.bak. ";
  }
  std::string now;
  g_newInstall = !ReadFile(conf, &now);
  // Charts and catalogues in this folder make every chart database update search all of
  // it (chart_source_move.mm).
  if (!g_newInstall) ocpnios_MoveChartsOutOfDataDir(dir, &g_report);

  const std::string list = dir + "/chartlist.dat";
  std::string data;
  if (ReadFile(list, &data) && !data.empty()) {
    const char* why = ChartListProblem(data);
    if (why) {
      std::rename(list.c_str(), (list + ".damaged").c_str());
      g_report += std::string("chartlist.dat damaged (") + why +
                  "), set aside; the chart database is rebuilt. ";
    }
  }
}

}  // namespace

// True when this start found no settings: OpenCPN creates them as a new installation.
bool ocpnios_NewInstall() { return g_newInstall; }

// From the background save in frame_ios.cpp, after the settings were flushed.
void ocpnios_DataSafetyBackground() {
  const std::string dir = DataDir();
  if (dir.empty()) return;
  const std::string conf = dir + "/opencpn.conf";
  std::string text;
  if (ReadFile(conf, &text) && GoodConf(text)) WriteAtomic(conf + ".bak", text);
}

// From ocpnios_OnStartupDone: log what the start check did.
void ocpnios_DataSafetyReport() {
  if (!g_report.empty()) wxLogMessage("OCPNIOS data check: %s", g_report.c_str());
}

Q_COREAPP_STARTUP_FUNCTION(CheckAtStart)
