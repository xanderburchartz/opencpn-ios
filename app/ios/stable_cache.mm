// Names of cached files that stay the same when the app is updated.
//
// OpenCPN names a prepared ENC cell (SENC) and a cached icon after the full path of the
// source. On iOS the app's folders get another path with each update, so every update made
// all of them again and left the old ones: 937 MB of SENC files for 22 cells and 33,266
// icons on an iPhone (OCI-138, OCI-135, 12 Dec 2026).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <Foundation/Foundation.h>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <set>
#include <string>
#include <vector>

#include <wx/filename.h>
#include <wx/log.h>

#include "chartdb.h"
#include "model/config_vars.h"
#include "model/gui_vars.h"
#include "navutil.h"
#include "s57chart.h"

#include "model/ios_hooks.h"

extern ChartDB* ChartData;

namespace {

// iOS names the same folder /var/... and /private/var/...
std::string Plain(const std::string& p) { return p.rfind("/private/", 0) == 0 ? p.substr(8) : p; }

// The bytes of `path` below `root`, or false when it is not in there.
bool Below(const std::string& path, const std::string& root, std::string* rest) {
  if (root.empty() || path.compare(0, root.size(), root) != 0) return false;
  if (path.size() > root.size() && path[root.size()] != '/') return false;
  *rest = path.substr(root.size());
  return true;
}

// "0123456789AB_CELL.S57" -> "CELL"; empty for any other name.
std::string CellOf(const std::string& name) {
  if (name.size() < 18 || name[12] != '_' || name.compare(name.size() - 4, 4, ".S57") != 0)
    return std::string();
  for (int i = 0; i < 12; i++)
    if (!strchr("0123456789ABCDEF", name[i])) return std::string();
  return name.substr(13, name.size() - 17);
}

}  // namespace

// The path without the part that an update of the app changes: "~/Documents/..." in the
// app's own data, "opencpn.app/..." in the app itself. Any other path (iCloud Drive, a
// folder of another app) stays as it is.
std::string ocpnios_StablePathStd(const std::string& path) {
  static const std::string home = Plain(NSHomeDirectory().UTF8String);
  static const std::string bundle = Plain(NSBundle.mainBundle.bundlePath.UTF8String);
  const std::string p = Plain(path);
  std::string rest;
  if (Below(p, bundle, &rest)) return "opencpn.app" + rest;
  if (Below(p, home, &rest)) return "~" + rest;
  return path;
}

wxString ocpnios_StablePath(const wxString& path) {
  return wxString::FromUTF8(ocpnios_StablePathStd(std::string(path.utf8_str())).c_str());
}

// The icon cache of this version of the app: a folder of its own, so a changed icon is
// never taken from an earlier version. Everything else in the cache folder is from an
// earlier version and goes, in the background and after the start.
wxString ocpnios_IconCacheDir(const wxString& dir) {
  NSDictionary* info = NSBundle.mainBundle.infoDictionary;
  NSString* version =
      [NSString stringWithFormat:@"%@-%@", info[@"CFBundleShortVersionString"],
                                 info[@"CFBundleVersion"]];
  NSString* root = [NSString stringWithUTF8String:dir.utf8_str()];
  NSString* now = [root stringByAppendingPathComponent:version];
  if (![NSFileManager.defaultManager createDirectoryAtPath:now
                               withIntermediateDirectories:YES
                                                attributes:nil
                                                     error:nil])
    return dir;
  dispatch_after(
      dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC),
      dispatch_get_global_queue(QOS_CLASS_BACKGROUND, 0), ^{
        // The folder is only ever the icon cache; checked because files are deleted here.
        if (![root.lastPathComponent isEqualToString:@"iconCacheSVG"]) return;
        NSFileManager* fm = [[NSFileManager alloc] init];
        NSDate* start = NSDate.date;
        int files = 0;
        for (NSString* n in [fm contentsOfDirectoryAtPath:root error:nil]) {
          if ([n isEqualToString:version]) continue;
          @autoreleasepool {
            if ([fm removeItemAtPath:[root stringByAppendingPathComponent:n] error:nil]) files++;
          }
        }
        if (files)
          NSLog(@"ocpnios icon cache: %d old entries removed in %.1f s", files,
                -start.timeIntervalSinceNow);
      });
  return wxString::FromUTF8(now.UTF8String);
}

// Once: the prepared cells that an earlier version named after a path the app no longer
// has. A file stays when it belongs to a chart in the chart list, when its name is not one
// of buildSENCName(), and when its cell is not in the list while the app also uses folders
// outside its own (it can belong to a chart there). When a chart folder is away (iCloud
// Drive), nothing is done until a later start.
void ocpnios_TidySencs() {
  if (!pConfig || !ChartData || g_SENCPrefix.empty()) return;
  long done = 0;
  pConfig->Read("/Settings/iOS/SencNamesTidied", &done, 0L);
  if (done) return;
  const std::string dir(g_SENCPrefix.utf8_str());
  if (ocpnios_StablePathStd(dir) != "~/Library/Application Support/opencpn/SENC") return;

  const int charts = ChartData->GetChartTableEntries();
  if (charts <= 0) return;
  bool outside = false;
  for (size_t i = 0; i < ChartData->GetChartDirArray().GetCount(); i++) {
    const wxString d = ChartData->GetChartDirArray()[i].fullpath;
    if (!wxDirExists(d)) {
      wxLogMessage("iOS: SENC files not tidied, a chart folder is away");
      return;
    }
    if (ocpnios_StablePathStd(std::string(d.utf8_str()))[0] != '~') outside = true;
  }

  std::set<std::string> used, cells;
  for (int i = 0; i < charts; i++) {
    const ChartTableEntry& e = ChartData->GetChartTableEntry(i);
    if (e.GetChartType() != CHART_TYPE_S57) continue;
    const wxFileName senc(s57chart::buildSENCName(e.GetFullSystemPath()));
    const std::string name(senc.GetFullName().utf8_str());
    used.insert(name);
    cells.insert(CellOf(name));
  }

  std::vector<std::string> old;
  int kept = 0, unknown = 0;
  long long bytes = 0, keptBytes = 0;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      const std::string n = e->d_name;
      struct stat st;
      if (stat((dir + "/" + n).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
      const std::string cell = CellOf(n);
      const bool doubt = cell.empty() || (outside && !cells.count(cell));
      if (used.count(n) || doubt) {
        kept++;
        keptBytes += st.st_size;
        if (doubt) unknown++;
        continue;
      }
      old.push_back(dir + "/" + n);
      bytes += st.st_size;
    }
    closedir(d);
  }
  wxLogMessage(
      "iOS: SENC files: %d (%lld MB) of earlier versions go, %d (%lld MB) stay, of which %d "
      "not in the chart list",
      int(old.size()), bytes / 1000000, kept, keptBytes / 1000000, unknown);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    for (const std::string& p : old) unlink(p.c_str());
  });
  pConfig->Write("/Settings/iOS/SencNamesTidied", 1L);
}
