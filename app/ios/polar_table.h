// A polar file of Weather Routing as a table of which single values can be changed while all
// the rest stays as it is (OCI-151): the Polar plugin knows angles in steps of 5 degrees and
// even wind speeds only, and writes a whole new file of those. Plain C++, so it can be tested on
// its own (app/ios/tests/polar_table_test.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

class PolarTable {
 public:
  // False: not a polar as Weather Routing reads them (Polar::Open in weather_routing_pi).
  bool Parse(const std::string& text) {
    m_lines.clear();
    m_head = -1;
    m_eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    for (size_t at = 0; at < text.size();) {
      size_t end = text.find('\n', at);
      if (end == std::string::npos) end = text.size();
      std::string s = text.substr(at, end - at);
      if (!s.empty() && s.back() == '\r') s.pop_back();
      m_lines.push_back({Split(s), s, false, false});
      at = end + 1;
    }
    // One line of description may come first.
    for (int i = 0; i < 2 && i < int(m_lines.size()) && m_head < 0; i++)
      if (IsHead(m_lines[i].cells[0])) m_head = i;
    if (m_head < 0) return false;
    const size_t sep = m_lines[m_head].raw.find_first_of(";,\t ", m_lines[m_head].raw.find_first_not_of(' '));
    if (sep == std::string::npos) return false;
    m_sep = m_lines[m_head].raw[sep];
    double last = -1;
    for (size_t c = 1; c < Head().size(); c++) {
      const double w = Number(Head()[c]);
      if (std::isnan(w) && c + 1 == Head().size()) break;  // a separator at the end
      if (!(w > last)) return false;
      last = w;
    }
    int rows = 0;
    last = -1;
    for (size_t i = m_head + 1; i < m_lines.size(); i++) {
      const double a = Number(m_lines[i].cells[0]);
      if (std::isnan(a) || a < 0 || a > 180 || a <= last) continue;
      last = a;
      m_lines[i].row = true;
      rows++;
    }
    return rows > 0 && Winds() > 0;
  }

  std::string Text() const {
    std::string out;
    for (const Line& l : m_lines) {
      if (!l.changed) {
        out += l.raw;
      } else {
        for (size_t i = 0; i < l.cells.size(); i++) {
          if (i) out += m_sep;
          out += l.cells[i];
        }
      }
      out += m_eol;
    }
    return out;
  }

  bool HasWind(double tws) const { return Col(tws) > 0; }
  bool HasAngle(double twa) const { return Row(twa) >= 0; }
  // The speed in the file; for an angle or a wind speed it does not have, the one between those
  // beside it. NAN: none.
  double Speed(double twa, double tws) const {
    int r0, r1, c0, c1;
    if (!Rows(twa, &r0, &r1) || !Cols(tws, &c0, &c1)) return NAN;
    const double w0 = Number(Head()[c0]), w1 = Number(Head()[c1]);
    const double a0 = Number(m_lines[r0].cells[0]), a1 = Number(m_lines[r1].cells[0]);
    const double v0 = Between(tws, w0, w1, At(r0, c0), At(r0, c1));
    const double v1 = r1 == r0 ? v0 : Between(tws, w0, w1, At(r1, c0), At(r1, c1));
    return Between(twa, a0, a1, v0, v1);
  }

  // Sets one speed ("6.5"), or takes it out (empty). An angle or a wind speed the file does not
  // have comes in between, with the speeds it had there until now.
  void Set(double twa, double tws, const std::string& value) {
    if (value.empty() && (!HasAngle(twa) || !HasWind(tws))) return;
    if (!HasWind(tws)) AddWind(tws);
    if (!HasAngle(twa)) AddAngle(twa);
    const int c = Col(tws);
    Line& l = m_lines[Row(twa)];
    while (int(l.cells.size()) <= c) l.cells.push_back("");
    l.cells[c] = value;
    l.changed = true;
  }

  int Winds() const {
    int n = 0;
    for (size_t c = 1; c < Head().size(); c++) n += !std::isnan(Number(Head()[c]));
    return n;
  }

 private:
  struct Line {
    std::vector<std::string> cells;
    std::string raw;
    bool row, changed;
  };
  std::vector<Line> m_lines;
  int m_head = -1;
  char m_sep = ';';
  std::string m_eol = "\n";

  const std::vector<std::string>& Head() const { return m_lines[m_head].cells; }
  static bool IsHead(std::string s) {
    while (!s.empty() && static_cast<signed char>(s[0]) < 0) s.erase(0, 1);  // a byte order mark
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s == "twa/tws" || s == "twa\\tws" || s == "twa";
  }
  // As the plugin's strtok_polar: one separator ends a cell, spaces after it are skipped.
  static std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    for (;;) {
      while (i < s.size() && s[i] == ' ') i++;
      const size_t e = std::min(s.find_first_of(" ;,\t", i), s.size());
      out.push_back(s.substr(i, e - i));
      if (e >= s.size()) return out;
      i = e + 1;
    }
  }
  static double Number(const std::string& s) {
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    return end == s.c_str() ? NAN : v;
  }
  // "0" is a value to fill in, as for the plugin.
  double At(int line, int col) const {
    const std::vector<std::string>& c = m_lines[line].cells;
    return col >= int(c.size()) || c[col] == "0" ? NAN : Number(c[col]);
  }
  static double Between(double x, double x0, double x1, double y0, double y1) {
    if (x == x0) return y0;
    if (x == x1) return y1;
    return y0 + (y1 - y0) * (x - x0) / (x1 - x0);
  }
  int Col(double tws) const {
    for (size_t c = 1; c < Head().size(); c++)
      if (Number(Head()[c]) == tws) return int(c);
    return -1;
  }
  int Row(double twa) const {
    for (size_t i = 0; i < m_lines.size(); i++)
      if (m_lines[i].row && Number(m_lines[i].cells[0]) == twa) return int(i);
    return -1;
  }
  bool Cols(double tws, int* c0, int* c1) const {
    *c0 = *c1 = -1;
    for (size_t c = 1; c < Head().size(); c++) {
      const double w = Number(Head()[c]);
      if (w <= tws) *c0 = int(c);
      if (w >= tws && *c1 < 0) *c1 = int(c);
    }
    return *c0 > 0 && *c1 > 0;
  }
  bool Rows(double twa, int* r0, int* r1) const {
    *r0 = *r1 = -1;
    for (size_t i = 0; i < m_lines.size(); i++) {
      if (!m_lines[i].row) continue;
      const double a = Number(m_lines[i].cells[0]);
      if (a <= twa) *r0 = int(i);
      if (a >= twa && *r1 < 0) *r1 = int(i);
    }
    return *r0 >= 0 && *r1 >= 0;
  }
  static std::string Text(double v) {
    if (std::isnan(v)) return "";
    char b[32];
    std::snprintf(b, sizeof b, "%.5g", v);
    return v == 0 ? "0.0" : b;
  }
  void AddWind(double tws) {
    size_t at = 1;
    while (at < Head().size() && Number(Head()[at]) < tws) at++;
    std::vector<std::string> v;
    for (const Line& l : m_lines) v.push_back(l.row ? Text(Speed(Number(l.cells[0]), tws)) : "");
    for (size_t i = 0; i < m_lines.size(); i++) {
      Line& l = m_lines[i];
      if (!l.row && int(i) != m_head) continue;
      while (l.cells.size() < at) l.cells.push_back("");
      l.cells.insert(l.cells.begin() + at, int(i) == m_head ? Text(tws) : v[i]);
      l.changed = true;
    }
  }
  void AddAngle(double twa) {
    Line n{{Text(twa)}, "", true, true};
    for (size_t c = 1; c < Head().size(); c++) {
      const double w = Number(Head()[c]);
      n.cells.push_back(std::isnan(w) ? "" : Text(Speed(twa, w)));
    }
    size_t at = m_head + 1;
    for (size_t i = at; i < m_lines.size(); i++)
      if (m_lines[i].row && Number(m_lines[i].cells[0]) < twa) at = i + 1;
    m_lines.insert(m_lines.begin() + at, n);
  }
};
