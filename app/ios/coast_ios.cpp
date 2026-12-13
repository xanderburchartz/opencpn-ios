// The coast that Weather Routing keeps clear of, and whether a point is on land in it. At sea
// the coastline is the one the chart's background is drawn with (data/basemap_shp/basemap_low,
// OpenStreetMap, ODbL), which the app has anyway; OpenCPN tests routes against the crude GSHHS
// coastline, where a harbour is often miles inland (OCI-145). Behind that coast all is land,
// also the IJsselmeer: there the shores of GSHHS count, as before. Without the basemap: GSHHS.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#ifndef OCPNIOS_COAST_TEST
#include "gl_headers.h"  // Must come before anything using GL stuff

#include <wx/log.h>
#include <wx/string.h>

#include "gshhs.h"
#include "ocpn_platform.h"  // g_Platform

#endif

namespace {

std::vector<unsigned char> ReadAll(const char* path) {
  std::vector<unsigned char> d;
  FILE* f = std::fopen(path, "rb");
  if (!f) return d;
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::rewind(f);
  if (size > 0) {
    d.resize(size);
    if (std::fread(d.data(), 1, size, f) != size_t(size)) d.clear();
  }
  std::fclose(f);
  return d;
}

// Land as polygons, cut in tiles of one degree. Their sides, per cell of a quarter degree that
// they pass. A side along the edge of its tile is a cut, not a coast.
class Land {
 public:
  // basemap_low.shp. Its tiles overlap by a thousandth of a degree.
  bool LoadShapes(const char* path) {
    const std::vector<unsigned char> d = ReadAll(path);
    std::vector<Side> all;
    // Records: the length (big endian, in words) is at 4, the shape at 8.
    for (size_t at = 100; at + 8 <= d.size();) {
      const size_t len = 2 * ((size_t(d[at + 4]) << 24) | (d[at + 5] << 16) | (d[at + 6] << 8) | d[at + 7]);
      const size_t rec = at + 8;
      at = rec + len;
      if (at > d.size() || len < 44 || I32(d, rec) != 5) continue;
      double box[4];
      std::memcpy(box, &d[rec + 4], sizeof box);
      const int parts = I32(d, rec + 36), points = I32(d, rec + 40);
      const size_t xy = rec + 44 + 4 * size_t(std::max(0, parts));
      if (parts < 1 || points < 2 || xy + 16 * size_t(points) > at) continue;
      const int tile = Tile((box[0] + box[2]) / 2, (box[1] + box[3]) / 2);
      for (int p = 0; p < parts; p++) {
        const int from = I32(d, rec + 44 + 4 * p), to = p + 1 < parts ? I32(d, rec + 48 + 4 * p) : points;
        if (from < 0 || to > points) continue;
        for (int k = from + 1; k < to; k++) {
          double v[4];
          std::memcpy(v, &d[xy + 16 * size_t(k - 1)], sizeof v);
          Add(all, v[0], v[1], v[2], v[3], tile);
        }
      }
    }
    return Index(all);
  }

  // poly-c-1.dat (gshhs.cpp): a table of the tiles, per tile five lists of polygons in
  // millionths of a degree. The first list is the land.
  bool LoadGshhs(const char* path) {
    const std::vector<unsigned char> d = ReadAll(path);
    std::vector<Side> all;
    const size_t head = 12 * 4;
    if (d.size() < head + 360 * 180 * 4 || I32(d, 4) != 1 || I32(d, 8) != 1) return false;
    for (int x = 0; x < 360; x++)
      for (int y = 0; y < 180; y++) {
        size_t at = size_t(uint32_t(I32(d, head + 4 * (size_t(x) * 180 + y))));
        if (at + 4 > d.size()) continue;
        const int n = I32(d, at);
        at += 4;
        const double turn = x >= 180 ? 360 : 0;
        for (int c = 0; c < n && at + 8 <= d.size(); c++) {
          const int points = I32(d, at + 4);
          at += 8;
          if (points < 0 || at + 16 * size_t(points) > d.size()) break;
          for (int k = 0; k < points; k++) {
            double a[2], b[2];
            std::memcpy(a, &d[at + 16 * size_t(k)], sizeof a);
            std::memcpy(b, &d[at + 16 * size_t((k + 1) % points)], sizeof b);
            Add(all, a[0] * 1e-6 - turn, a[1] * 1e-6, b[0] * 1e-6 - turn, b[1] * 1e-6,
                Tile(x - turn + 0.5, y - 90 + 0.5));
          }
          at += 16 * size_t(points);
        }
      }
    return Index(all);
  }

  bool On(double lat, double lon) const {
    lon = std::remainder(lon, 360);
    if (!(lat > -90 && lat < 90)) return false;
    // Even or odd, with the polygons of its own tile: how many sides are west of the point.
    const int tile = Tile(lon, lat), row = Row(lat), last = Col(lon);
    bool in = false;
    for (int col = std::max(0, Col(std::floor(lon)) - 1); col <= last; col++)
      for (uint32_t i = m_start[Cell(col, row)]; i < m_start[Cell(col, row) + 1]; i++) {
        const Side& s = m_sides[i];
        if (s.tile >> 1 != tile || (s.y1 > lat) == (s.y2 > lat)) continue;
        const double x = s.x1 + (double(s.x2) - s.x1) * (lat - s.y1) / (double(s.y2) - s.y1);
        if (x < lon && Col(x) == col) in = !in;  // once, also when it is in more cells
      }
    return in;
  }

  // Whether the line meets a coast at a point that `counts`.
  template <class F>
  bool Crosses(double lat1, double lon1, double lat2, double lon2, F counts) const {
    lon1 = std::remainder(lon1, 360);
    lon2 = lon1 + std::remainder(lon2 - lon1, 360);  // the short way round
    if (Flat(lon1, lat1, lon2, lat2, counts)) return true;
    if (std::max(lon1, lon2) > 180) return Flat(lon1 - 360, lat1, lon2 - 360, lat2, counts);
    if (std::min(lon1, lon2) < -180) return Flat(lon1 + 360, lat1, lon2 + 360, lat2, counts);
    return false;
  }

 private:
  struct Side {
    float x1, y1, x2, y2;
    int32_t tile;  // twice its number, plus one for a cut
  };
  static constexpr int kPer = 4, kCols = 360 * kPer, kRows = 180 * kPer;
  std::vector<uint32_t> m_start;
  std::vector<Side> m_sides;

  static int32_t I32(const std::vector<unsigned char>& d, size_t at) {
    int32_t v;
    std::memcpy(&v, &d[at], 4);
    return v;
  }
  static int Tile(double lon, double lat) {
    return std::clamp(int(std::floor(lon)) + 180, 0, 359) * 180 + std::clamp(int(std::floor(lat)) + 90, 0, 179);
  }
  static int Col(double lon) { return std::clamp(int(std::floor((lon + 180) * kPer)), 0, kCols - 1); }
  static int Row(double lat) { return std::clamp(int(std::floor((lat + 90) * kPer)), 0, kRows - 1); }
  static size_t Cell(int col, int row) { return size_t(col) * kRows + row; }

  static void Add(std::vector<Side>& all, double x1, double y1, double x2, double y2, int tile) {
    // Along a whole degree, or as far past it as the tiles overlap (wider near the poles).
    auto edge = [](double v, double w) { return v == w && std::abs(v - std::round(v)) < 0.006; };
    const bool cut = edge(x1, x2) || edge(y1, y2);
    all.push_back({float(x1), float(y1), float(x2), float(y2), tile * 2 + (cut ? 1 : 0)});
  }

  bool Index(const std::vector<Side>& all) {
    if (all.empty()) return false;
    // Counted first, then filled: one block of sides in the order of the cells.
    auto cells = [](const Side& s, auto f) {
      Walk(s.x1, s.y1, s.x2, s.y2, [&f](size_t c) {
        f(c);
        return false;
      });
    };
    m_start.assign(size_t(kCols) * kRows + 1, 0);
    for (const Side& s : all) cells(s, [this](size_t c) { m_start[c + 1]++; });
    for (size_t c = 1; c < m_start.size(); c++) m_start[c] += m_start[c - 1];
    m_sides.resize(m_start.back());
    std::vector<uint32_t> next(m_start.begin(), m_start.end() - 1);
    for (const Side& s : all) cells(s, [&](size_t c) { m_sides[next[c]++] = s; });
    return true;
  }

  // The cells a line passes, until f returns true: per column the rows between where the line
  // comes in and goes out.
  template <class F>
  static bool Walk(double x1, double y1, double x2, double y2, F f) {
    if (x1 > x2) {
      std::swap(x1, x2);
      std::swap(y1, y2);
    }
    if (x2 < -180 || x1 > 180) return false;
    const int from = Col(x1), to = Col(x2);
    for (int col = from; col <= to; col++) {
      double a = y1, b = y2;
      if (x2 > x1) {
        const double k = (y2 - y1) / (x2 - x1);
        if (col > from) a = y1 + k * (double(col) / kPer - 180 - x1);
        if (col < to) b = y1 + k * (double(col + 1) / kPer - 180 - x1);
      }
      // A hair wider: a point on the edge of a cell is in both.
      const int lo = Row(std::min(a, b) - 1e-6), hi = Row(std::max(a, b) + 1e-6);
      for (int row = lo; row <= hi; row++)
        if (f(Cell(col, row))) return true;
    }
    return false;
  }

  template <class F>
  bool Flat(double x1, double y1, double x2, double y2, F counts) const {
    const double dx = x2 - x1, dy = y2 - y1;
    return Walk(x1, y1, x2, y2, [&](size_t c) {
      for (uint32_t i = m_start[c]; i < m_start[c + 1]; i++) {
        const Side& s = m_sides[i];
        if (s.tile & 1) continue;
        const double ex = double(s.x2) - s.x1, ey = double(s.y2) - s.y1;
        const double den = dx * ey - dy * ex;
        if (den == 0) continue;
        const double px = s.x1 - x1, py = s.y1 - y1;
        const double t = (px * ey - py * ex) / den, u = (px * dy - py * dx) / den;
        if (t >= 0 && t <= 1 && u >= 0 && u <= 1 && counts(y1 + t * dy, x1 + t * dx)) return true;
      }
      return false;
    });
  }
};

class Coast {
 public:
  bool Load(const char* basemap, const char* gshhs) {
    m_fine = m_sea.LoadShapes(basemap);
    return m_inner.LoadGshhs(gshhs);
  }
  bool Fine() const { return m_fine; }
  bool OnLand(double lat, double lon) const { return (!m_fine || m_sea.On(lat, lon)) && m_inner.On(lat, lon); }
  bool Crosses(double lat1, double lon1, double lat2, double lon2) const {
    if (m_fine && m_sea.Crosses(lat1, lon1, lat2, lon2, [](double, double) { return true; })) return true;
    return m_inner.Crosses(lat1, lon1, lat2, lon2,
                           [this](double lat, double lon) { return !m_fine || m_sea.On(lat, lon); });
  }

 private:
  bool m_fine = false;
  Land m_sea, m_inner;
};

}  // namespace

#ifndef OCPNIOS_COAST_TEST
// Once, by whichever thread comes first (a routing is computed in threads of its own).
static const Coast* TheCoast() {
  static Coast coast;
  static bool ok = false;
  static std::once_flag once;
  std::call_once(once, [] {
    const wxString data = g_Platform->GetSharedDataDir();  // both come with the app
    ok = coast.Load((data + "basemap_shp/basemap_low.shp").utf8_str().data(),
                    (data + "gshhs/poly-c-1.dat").utf8_str().data());
    wxLogMessage("ocpnios coast: %s", !ok ? "none" : coast.Fine() ? "basemap_low and GSHHS" : "GSHHS only");
  });
  return ok ? &coast : nullptr;
}

// PlugIn_GSHHS_CrossesLand (ocpn_plugin_gui.cpp), which Weather Routing asks for every step.
bool ocpnios_CrossesLand(double lat1, double lon1, double lat2, double lon2) {
  if (const Coast* c = TheCoast()) return c->Crosses(lat1, lon1, lat2, lon2);
  return gshhsCrossesLand(lat1, lon1, lat2, lon2);
}

bool ocpnios_OnLand(double lat, double lon) {
  const Coast* c = TheCoast();
  return c && c->OnLand(lat, lon);
}
#endif
