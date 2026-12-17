// The app's own chart folder in its documents (Files: On My iPhone > OpenCPN > ...), where
// the chart downloader and "Open in" put charts. A new installation gets "Charts", in every
// language; an installation that already has "Kaarten" (the name until 14 Dec 2026) keeps
// it, and nothing is moved or renamed (Xander, 14 Dec 2026, OCI-210). An older "Charts" of
// the chart downloader next to "Kaarten" (before 27 Nov 2026) does not change the choice:
// "Kaarten" is the one in use there.
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string>

#include <sys/stat.h>

std::string ocpnios_ChartFolder(const std::string& documents) {
  const std::string kept = documents + "/Kaarten";
  struct stat st;
  if (stat(kept.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return kept;
  return documents + "/Charts";
}
