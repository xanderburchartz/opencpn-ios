// Charts and chart catalogues never stay in the app's own data folder.
//
// Before 13 Nov 2026 the chart downloader could take the app's data folder
// (Library/Application Support/opencpn) as the folder of a chart source: choose "Custom"
// first, then a predefined source (logboek 13 Nov 2026). The catalogue, the download record
// (chartdldr_pi.dat) and the unpacked charts (ENC_ROOT) then land in that folder, and the
// plugin adds it as a chart folder. Every chart database update then searches all of it
// (SENC cache, plugin data, settings) once per chart type: ~27 s after Done in Download
// Charts on an iPhone (29 Nov 2026), and iOS once killed the app during that search.
//
// At every start, before OpenCPN reads its settings: a chart source in the data folder gets
// the folder a new catalogue gets (BaseChartDir/<dir from chart_sources.xml>, so
// Documents/Kaarten/ENC/NL_INLAND, Xander 27 Nov 2026; "NL_INLAND (2)" when that folder holds
// a download already, kept in chart-move-dest.txt until the move is done). Its catalogue, its download record,
// the folders with charts and loose files the catalogue or the record names move there (a
// rename: same volume, nothing is copied). Anything else stays, such as a VDR recording.
// Only when nothing of that is left behind do the settings change: the source points to
// the new folder, which joins the chart folders, and the data folder leaves them when it
// holds no charts any more. A start that is cut short does the rest next time. The SENC
// files of the moved cells get the name of their new path, so they are not made again.
// The first time a copy of opencpn.conf is kept as opencpn.conf.vooraf-kaarten.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <Foundation/Foundation.h>
#include <CommonCrypto/CommonDigest.h>

#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <set>
#include <string>
#include <vector>

std::string ocpnios_StablePathStd(const std::string& path);  // stable_cache.mm

std::string ocpnios_ChartFolder(const std::string& documents);  // chart_folder_ios.cpp

namespace {

std::string StripSlash(std::string p) {
  while (p.size() > 1 && p.back() == '/') p.pop_back();
  return p;
}

// The app's data folder, also in an earlier container (a path from before a reinstall). Any
// path ending in Library/Application Support/opencpn is one: Files shows no app's Library,
// so a chart folder there was never chosen by the user and can only be this app's own.
bool IsDataDir(const std::string& path, const std::string& dataDir) {
  const std::string p = StripSlash(path);
  if (p == StripSlash(dataDir)) return true;
  static const std::string tail = "/Library/Application Support/opencpn";
  return p.size() > tail.size() && p.compare(p.size() - tail.size(), tail.size(), tail) == 0;
}

bool IsDir(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool Exists(const std::string& p) {
  struct stat st;
  return lstat(p.c_str(), &st) == 0;
}

std::vector<std::string> List(const std::string& dir) {
  std::vector<std::string> out;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      const std::string n = e->d_name;
      if (n != "." && n != "..") out.push_back(n);
    }
    closedir(d);
  }
  return out;
}

std::string Lower(std::string s) {
  for (char& c : s) c = char(tolower((unsigned char)c));
  return s;
}

bool HasSuffix(const std::string& s, const char* suf) {
  const size_t n = strlen(suf);
  return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

// Chart files as OpenCPN's chart database looks for them (chartdbs.cpp), less CM93.
bool IsChartFile(const std::string& name) {
  static const char* ext[] = {".000", ".kap", ".geo", ".mbtiles", ".oesenc",
                              ".oernc", ".oeevc", ".oesu"};
  const std::string l = Lower(name);
  for (const char* e : ext)
    if (HasSuffix(l, e)) return true;
  return false;
}

// A folder with chart files somewhere below it (not deeper than OpenCPN's own layout
// needs: ENC_ROOT/1R/7/<cell>/<cell>.000).
bool HoldsCharts(const std::string& dir, int depth = 0) {
  if (depth > 6) return false;
  for (const std::string& n : List(dir)) {
    const std::string p = dir + "/" + n;
    if (IsDir(p)) {
      if (HoldsCharts(p, depth + 1)) return true;
    } else if (IsChartFile(n)) {
      return true;
    }
  }
  return false;
}

// OpenCPN's own folders in the data folder: never moved, even if they hold chart files.
bool OwnFolder(const std::string& n) {
  static const char* own[] = {"SENC", "plugins", "layers", "UserIcons", "Configs", "filters",
                              "iconCacheSVG", "o_charts_pi", "raster_texture_cache", "log"};
  for (const char* o : own)
    if (n == o) return true;
  return false;
}

// "dir/name.ext" -> "dir/name (2).ext", the first that is free.
std::string FreeName(const std::string& p) {
  const size_t slash = p.rfind('/');
  const size_t dot = p.rfind('.');
  const bool ext = dot != std::string::npos && dot > slash + 1;
  const std::string stem = ext ? p.substr(0, dot) : p, tail = ext ? p.substr(dot) : "";
  for (int i = 2; i < 1000; i++) {
    const std::string c = stem + " (" + std::to_string(i) + ")" + tail;
    if (!Exists(c)) return c;
  }
  return std::string();
}

// Move src to dst; where dst is a folder already, move what is inside it, one by one. A
// name that is taken at dst gets a free one next to it. Returns the number of entries moved.
int MoveInto(const std::string& src, const std::string& dst) {
  if (!Exists(dst)) return std::rename(src.c_str(), dst.c_str()) == 0 ? 1 : 0;
  if (IsDir(src) && IsDir(dst)) {
    int n = 0;
    for (const std::string& c : List(src)) n += MoveInto(src + "/" + c, dst + "/" + c);
    rmdir(src.c_str());  // only when empty
    return n;
  }
  const std::string other = FreeName(dst);
  return !other.empty() && std::rename(src.c_str(), other.c_str()) == 0 ? 1 : 0;
}

bool ReadFile(const std::string& path, std::string* out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  *out = ss.str();
  return true;
}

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

std::vector<std::string> Split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t a = 0;
  for (size_t b; (b = s.find(sep, a)) != std::string::npos; a = b + 1)
    out.push_back(s.substr(a, b - a));
  out.push_back(s.substr(a));
  return out;
}

// The catalogue's file name, as chartdldr_pi stores it: the last part of the URL's path.
std::string CatalogueFile(const std::string& url) {
  std::string p = url.substr(0, url.find_first_of("?#"));
  const size_t slash = p.rfind('/');
  return slash == std::string::npos ? p : p.substr(slash + 1);
}

// A folder name from the catalogue file: "NL_IENC_Catalog.xml" -> "NL_IENC".
std::string FolderName(const std::string& url) {
  std::string n = CatalogueFile(url);
  const size_t dot = n.rfind('.');
  if (dot != std::string::npos) n.resize(dot);
  if (HasSuffix(Lower(n), "_catalog")) n.resize(n.size() - 8);
  std::string out;
  for (char c : n) out += (isalnum((unsigned char)c) || c == '_' || c == '-') ? c : '_';
  return out.empty() ? std::string("Downloads") : out;
}

struct Line {
  std::string section;
  std::string text;
};

// The text of every <tag>...</tag> in xml.
std::vector<std::string> Tagged(const std::string& xml, const std::string& tag) {
  std::vector<std::string> out;
  const std::string open = "<" + tag + ">", close = "</" + tag + ">";
  for (size_t a = xml.find(open); a != std::string::npos; a = xml.find(open, a)) {
    a += open.size();
    const size_t b = xml.find(close, a);
    if (b == std::string::npos) break;
    out.push_back(xml.substr(a, b - a));
    a = b;
  }
  return out;
}

// The folder chart_sources.xml gives the catalogue at url, below {USERDATA} (the base
// folder): "ENC/NL_INLAND". The plugin's own copy first, as ChartDldrGuiAddSourceDlg reads
// it, then the one in the app. Empty when the url is not in it.
std::string SourceSubdir(const std::string& dataDir, const std::string& url) {
  const std::string bundled =
      std::string([[NSBundle mainBundle] bundlePath].UTF8String) +
      "/SharedSupport/plugins/chartdldr_pi/data/chart_sources.xml";
  std::string xml;
  if (!ReadFile(dataDir + "/chartdldr_pi-chart_sources.xml", &xml) && !ReadFile(bundled, &xml))
    return std::string();
  for (size_t at = xml.find("<location>" + url + "</location>"); at != std::string::npos;) {
    const size_t a = xml.find("<dir>", at), end = xml.find("</source>", at);
    if (a == std::string::npos || (end != std::string::npos && a > end)) break;
    const size_t b = xml.find("</dir>", a);
    if (b == std::string::npos) break;
    std::string dir = xml.substr(a + 5, b - a - 5);
    static const std::string user = "{USERDATA}/";
    if (dir.rfind(user, 0) != 0 || dir.find("..") != std::string::npos) break;
    return StripSlash(dir.substr(user.size()));
  }
  return std::string();
}

// The chart downloader's base folder in this container. Its setting can still hold the path
// of an earlier container (frame_ios.cpp maps it later): the part from /Documents/ on. Not
// in an app's documents at all: the app's own chart folder, the default (frame_ios.cpp).
std::string BaseDir(const std::string& setting, const std::string& documents) {
  const std::string p = StripSlash(setting);
  if (p == documents || p.rfind(documents + "/", 0) == 0) return p;
  static const std::string app = "/Containers/Data/Application/";
  const size_t c = p.find(app);
  const size_t d = c == std::string::npos ? c : p.find("/Documents", c + app.size());
  if (d != std::string::npos && d == c + app.size() + 36 &&
      (p.size() == d + 10 || p[d + 10] == '/'))
    return documents + p.substr(d + 10);
  return ocpnios_ChartFolder(documents);
}

// What the source's catalogues and download record name, in lower case: chart numbers, cell
// names, archive names. A loose file in the data folder moves only when its name or its
// name without extension is one of them.
std::set<std::string> Named(const std::vector<std::string>& dirs,
                            const std::vector<std::string>& catalogues) {
  std::set<std::string> out;
  for (const std::string& dir : dirs) {
    for (const std::string& c : catalogues) {
      std::string xml;
      if (!ReadFile(dir + "/" + c, &xml)) continue;
      for (const char* tag : {"number", "name", "target_filename"})
        for (const std::string& v : Tagged(xml, tag)) out.insert(Lower(v));
    }
    std::ifstream in(dir + "/chartdldr_pi.dat");
    std::string key;
    long stamp;
    while (in >> key >> stamp) out.insert(Lower(key));
  }
  return out;
}

bool IsNamed(const std::string& file, const std::set<std::string>& named) {
  const std::string l = Lower(file);
  const size_t dot = l.rfind('.');
  return named.count(l) || (dot != std::string::npos && named.count(l.substr(0, dot)));
}

// The settings name dataDir/n itself (not a longer name that starts with n).
bool ConfNames(const std::string& text, const std::string& n) {
  const std::string key = "/Library/Application Support/opencpn/" + n;
  for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
    const size_t e = at + key.size();
    if (e == text.size() || std::strchr("/^|\"\r\n;", text[e])) return true;
  }
  return false;
}

// Charts in the data folder outside OpenCPN's own folders.
bool HoldsLooseCharts(const std::string& dataDir) {
  for (const std::string& n : List(dataDir)) {
    const std::string p = dataDir + "/" + n;
    if (IsDir(p) ? !OwnFolder(n) && HoldsCharts(p) : IsChartFile(n)) return true;
  }
  return false;
}

// The SENC file of a cell, as s57chart::buildSENCName names it: the first 6 bytes of the
// SHA-1 of the cell's folder (with "/") in hex, "_", the cell's name with extension S57.
// The folder is the stable path (stable_cache.mm); up to 14.0.1221 it was the full path.
std::string SencName(const std::string& folder, const std::string& cell) {
  const std::string f = folder + "/";
  unsigned char md[CC_SHA1_DIGEST_LENGTH];
  CC_SHA1(f.data(), CC_LONG(f.size()), md);
  char hex[13];
  for (int i = 0; i < 6; i++) snprintf(hex + 2 * i, 3, "%02X", md[i]);
  const size_t dot = cell.rfind('.');
  return std::string(hex) + "_" + cell.substr(0, dot) + ".S57";
}

// The SENC files of the cells under dest, made while those cells were under one of
// oldRoots, get the name of their new path. Returns how many.
int RenameSencs(const std::string& sencDir, const std::vector<std::string>& oldRoots,
                const std::string& dest, const std::string& rel = std::string(), int depth = 0) {
  if (depth > 8 || !IsDir(sencDir)) return 0;
  int n = 0;
  const std::string here = rel.empty() ? dest : dest + "/" + rel;
  for (const std::string& c : List(here)) {
    const std::string p = here + "/" + c;
    if (IsDir(p)) {
      n += RenameSencs(sencDir, oldRoots, dest, rel.empty() ? c : rel + "/" + c, depth + 1);
      continue;
    }
    if (!HasSuffix(Lower(c), ".000")) continue;
    const std::string now = sencDir + "/" + SencName(ocpnios_StablePathStd(here), c);
    if (Exists(now)) continue;
    for (const std::string& root : oldRoots) {
      const std::string folder = rel.empty() ? root : root + "/" + rel;
      std::string was = sencDir + "/" + SencName(ocpnios_StablePathStd(folder), c);
      if (!Exists(was)) was = sencDir + "/" + SencName(folder, c);
      if (Exists(was) && std::rename(was.c_str(), now.c_str()) == 0) {
        n++;
        break;
      }
    }
  }
  return n;
}

}  // namespace

// From CheckAtStart (data_safety.mm), after a damaged opencpn.conf was restored. Appends
// what it did to *report.
void ocpnios_MoveChartsOutOfDataDir(const std::string& dataDir, std::string* report) {
  NSArray* docs =
      NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
  if (docs.count == 0 || dataDir.empty()) return;
  const std::string documents = StripSlash([docs[0] UTF8String]);
  const std::string conf = dataDir + "/opencpn.conf";
  std::string text;
  if (!ReadFile(conf, &text)) return;

  // The settings as lines, each with its section.
  std::vector<Line> lines;
  {
    std::string section;
    for (const std::string& l : Split(text, '\n')) {
      if (!l.empty() && l[0] == '[') section = l.substr(1, l.find(']') - 1);
      lines.push_back({section, l});
    }
  }

  // Chart sources in the data folder (ChartSources=name|url|dir|name|url|dir|...).
  // wxFileConfig escapes backslashes and quotes; with such a value nothing is done.
  std::vector<std::string> urls, catalogues, oldRoots;
  int sourceLine = -1;
  std::vector<std::string> fields;
  std::string base;
  for (size_t i = 0; i < lines.size(); i++) {
    const Line& l = lines[i];
    if (l.section != "Settings/ChartDnldr") continue;
    if (l.text.rfind("BaseChartDir=", 0) == 0) base = l.text.substr(13);
    if (l.text.rfind("ChartSources=", 0) != 0) continue;
    const std::string value = l.text.substr(13);
    if (value.find_first_of("\\\"") != std::string::npos) return;
    fields = Split(value, '|');
    for (size_t k = 0; k + 2 < fields.size(); k += 3) {
      if (!IsDataDir(fields[k + 2], dataDir)) continue;
      urls.push_back(fields[k + 1]);
      catalogues.push_back(CatalogueFile(fields[k + 1]));
      oldRoots.push_back(StripSlash(fields[k + 2]));
      sourceLine = int(i);
    }
  }
  // Chart folders that are the data folder.
  std::vector<int> dirLines;
  int lastDirLine = -1, dirHeader = -1, maxDirNo = 0;
  for (size_t i = 0; i < lines.size(); i++) {
    const Line& l = lines[i];
    if (l.section != "ChartDirectories") continue;
    if (!l.text.empty() && l.text[0] == '[') {
      dirHeader = int(i);
      continue;
    }
    const size_t eq = l.text.find('=');
    if (eq == std::string::npos) continue;
    lastDirLine = int(i);
    const std::string key = l.text.substr(0, eq);
    if (key.rfind("ChartDir", 0) == 0) maxDirNo = std::max(maxDirNo, atoi(key.c_str() + 8));
    const std::string path = l.text.substr(eq + 1, l.text.find('^', eq) - eq - 1);
    if (IsDataDir(path, dataDir)) {
      dirLines.push_back(int(i));
      oldRoots.push_back(StripSlash(path));
    }
  }
  if (sourceLine < 0 && dirLines.empty()) return;
  oldRoots.push_back(StripSlash(dataDir));

  // The settings as they were, once: the way back.
  const std::string before = conf + ".vooraf-kaarten";
  if (!Exists(before)) WriteAtomic(before, text);

  auto write = [&](const std::string& done) {
    std::string out;
    for (size_t i = 0; i < lines.size(); i++) {
      if (lines[i].section == "\x01") continue;  // dropped
      out += lines[i].text;
      if (i + 1 < lines.size()) out += "\n";
    }
    if (WriteAtomic(conf, out)) {
      *report += done;
      return true;
    }
    *report += "opencpn.conf could not be written (" + done + "). ";
    return false;
  };
  auto dropDirLines = [&]() {
    for (int i : dirLines) lines[i].text.clear(), lines[i].section = "\x01";
  };

  // The data folder as a chart folder, without a source in it: only out of the list when no
  // charts are left in it, else they would leave the chart list.
  if (sourceLine < 0) {
    if (HoldsLooseCharts(dataDir)) {
      *report += "data folder is a chart folder and holds charts of no source; left as it is. ";
      return;
    }
    dropDirLines();
    write("data folder without charts left the chart folders. ");
    return;
  }

  // Where a new catalogue of this source would go (frame_ios.cpp).
  std::string sub = SourceSubdir(dataDir, urls[0]);
  if (sub.empty()) sub = "ENC/" + FolderName(urls[0]);
  // A folder that holds a download already (its catalogue or record) is not mixed with this
  // one: "NL_INLAND (2)" and so on. The choice is kept in chart-move-dest.txt until the
  // settings changed, so a start that was cut short goes on into the same folder.
  const std::string marker = dataDir + "/chart-move-dest.txt";
  std::string dest;
  if (ReadFile(marker, &dest)) {
    while (!dest.empty() && (dest.back() == '\n' || dest.back() == '\r')) dest.pop_back();
    if (dest.rfind(documents + "/", 0) != 0) dest.clear();
  }
  if (dest.empty()) {
    const std::string wanted = BaseDir(base, documents) + "/" + sub;
    auto holdsDownload = [&](const std::string& d) {
      if (Exists(d + "/chartdldr_pi.dat")) return true;
      for (const std::string& c : catalogues)
        if (Exists(d + "/" + c)) return true;
      return false;
    };
    dest = wanted;
    for (int i = 2; holdsDownload(dest) && i < 100; i++) dest = wanted + " (" + std::to_string(i) + ")";
    if (!WriteAtomic(marker, dest + "\n")) {
      *report += "chart move: " + marker + " could not be written; charts left in the data folder. ";
      return;
    }
  }
  NSError* err = nil;
  if (![[NSFileManager defaultManager]
          createDirectoryAtPath:[NSString stringWithUTF8String:dest.c_str()]
    withIntermediateDirectories:YES
                     attributes:nil
                          error:&err]) {
    *report += "chart folder " + dest + " could not be created; charts left in the data folder. ";
    return;
  }

  // What moves: the catalogues, the download record, folders with charts that are not
  // OpenCPN's own, chart files, and loose files the catalogue or the record names. A file
  // the settings name (a VDR recording, say) stays.
  const std::set<std::string> named = Named({dataDir, dest}, catalogues);
  std::vector<std::string> record = catalogues;  // last: see below
  record.push_back("chartdldr_pi.dat");
  std::vector<std::string> names;
  for (const std::string& n : List(dataDir)) {
    const std::string p = dataDir + "/" + n;
    if (std::find(record.begin(), record.end(), n) != record.end()) continue;
    if (ConfNames(text, n)) continue;
    if (IsDir(p)) {
      // Also a folder partly moved already (a start cut short between a cell and its
      // updates): what is left of it holds no .000 any more.
      if (!OwnFolder(n) && (HoldsCharts(p) || Exists(dest + "/" + n))) names.push_back(n);
    } else if (IsChartFile(n) || IsNamed(n, named)) {
      names.push_back(n);
    }
  }
  // The charts first, the catalogue and the download record only when all charts moved:
  // until the settings change the plugin looks for them in the data folder, and without its
  // record there it made a new one (5 Dec 2026).
  int moved = 0;
  std::string left;
  auto move = [&](const std::vector<std::string>& which) {
    for (const std::string& n : which)
      if (Exists(dataDir + "/" + n)) moved += MoveInto(dataDir + "/" + n, dest + "/" + n);
    for (const std::string& n : which)
      if (Exists(dataDir + "/" + n)) left += (left.empty() ? "" : ", ") + n;
  };
  move(names);
  if (left.empty()) move(record);
  if (!left.empty()) {
    *report += "moving charts to " + dest + ": " + left +
               " stayed in the data folder; settings unchanged (" + std::to_string(moved) +
               " entries moved). ";
    return;
  }
  // Own tests only: the app killed between moving and the settings (a start cut short).
  if (const char* t = getenv("OCPNIOS_TEST_CONFIG"))
    if (strcmp(t, "1") == 0 && getenv("OCPNIOS_TEST_KILL_AFTER_CHART_MOVE")) kill(getpid(), SIGKILL);
  const int sencs = RenameSencs(dataDir + "/SENC", oldRoots, dest);

  // The settings: the sources point to the new folder; the new folder joins the chart
  // folders (once), the data folder leaves them when no charts are left in it.
  for (size_t k = 0; k + 2 < fields.size(); k += 3)
    if (IsDataDir(fields[k + 2], dataDir)) fields[k + 2] = dest;
  std::string v;
  for (size_t k = 0; k < fields.size(); k++) v += (k ? "|" : "") + fields[k];
  lines[sourceLine].text = "ChartSources=" + v;
  bool haveDest = false;
  for (const Line& l : lines)
    if (l.section == "ChartDirectories") {
      const size_t eq = l.text.find('=');
      if (eq != std::string::npos &&
          StripSlash(l.text.substr(eq + 1, l.text.find('^', eq) - eq - 1)) == dest)
        haveDest = true;
    }
  const bool keepDataDir = HoldsLooseCharts(dataDir);
  if (!keepDataDir) dropDirLines();
  if (!haveDest) {
    const std::string entry = "ChartDir" + std::to_string(maxDirNo + 1) + "=" + dest;
    const int after = lastDirLine >= 0 ? lastDirLine : dirHeader;
    if (after >= 0)
      lines.insert(lines.begin() + after + 1, {"ChartDirectories", entry});
    else
      lines.push_back({"ChartDirectories", "[ChartDirectories]\n" + entry});
  }
  if (write("charts and catalogue moved out of the data folder to " + dest + " (" +
            std::to_string(moved) + " entries, " + std::to_string(sencs) + " SENC renamed" +
            (keepDataDir ? "; data folder kept as chart folder, it still holds charts" : "") +
            "). "))
    unlink(marker.c_str());  // done: the next source in the data folder chooses anew
}
