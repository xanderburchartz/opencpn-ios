// Test of a polar file of which single values change (app/ios/polar_table.h) on the Mac:
//   c++ -std=c++17 -I app/ios app/ios/tests/polar_table_test.cpp -o /tmp/polar_table_test && /tmp/polar_table_test [polars folder]
// With a folder: every polar in it that parses comes out with the same cells.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <filesystem>
#include <fstream>
#include <iterator>

#include "polar_table.h"

static int bad = 0;
static void Is(const char* what, const std::string& got, const std::string& want) {
  if (got == want) return;
  bad++;
  std::printf("FAIL %s\n got: %s\nwant: %s\n", what, got.c_str(), want.c_str());
}
static void Near(const char* what, double got, double want) {
  if ((std::isnan(got) && std::isnan(want)) || std::fabs(got - want) < 1e-4) return;
  bad++;
  std::printf("FAIL %s: %g, want %g\n", what, got, want);
}

int main(int argc, char** argv) {
  const std::string odd = "my boat\r\nTWA\\TWS;5;8;11\r\n0;0.0;0.0;0.0\r\n52;4.123;6.0;7\r\n60;5;7;8\r\n# end\r\n";
  PolarTable p;
  if (!p.Parse(odd)) return std::printf("FAIL parse\n"), 1;
  Is("unchanged", p.Text(), odd);
  Near("own", p.Speed(52, 8), 6);
  Near("between winds", p.Speed(60, 6.5), 6);
  Near("between angles", p.Speed(56, 8), 6.5);
  Near("outside", p.Speed(60, 12), NAN);
  Near("outside", p.Speed(90, 8), NAN);
  PolarTable q = p;
  q.Set(52, 8, "6.5");
  Is("one cell", q.Text(), "my boat\r\nTWA\\TWS;5;8;11\r\n0;0.0;0.0;0.0\r\n52;4.123;6.5;7\r\n60;5;7;8\r\n# end\r\n");
  q = p;
  q.Set(55, 8, "6.9");
  Is("new angle", q.Text(),
     "my boat\r\nTWA\\TWS;5;8;11\r\n0;0.0;0.0;0.0\r\n52;4.123;6.0;7\r\n55;4.4519;6.9;7.375\r\n60;5;7;8\r\n# end\r\n");
  q = p;
  q.Set(60, 6, "5.5");
  Near("new wind", q.Speed(60, 6), 5.5);
  Near("beside it as it was", q.Speed(52, 6), 4.123 + (6 - 4.123) / 3);
  Near("stays", q.Speed(52, 5), 4.123);
  q = p;
  q.Set(60, 8, "");
  Is("taken out", q.Text(), "my boat\r\nTWA\\TWS;5;8;11\r\n0;0.0;0.0;0.0\r\n52;4.123;6.0;7\r\n60;5;;8\r\n# end\r\n");
  q.Set(70, 8, "");
  Near("nothing to take out", q.HasAngle(70), 0);
  PolarTable t;
  if (!t.Parse("twa/tws\t6\t10\n40\t5\t6\n90\t7\t8")) bad++;
  t.Set(120, 14, "9");
  Is("beyond the last", t.Text(), "twa/tws\t6\t10\t14\n40\t5\t6\t\n90\t7\t8\t\n120\t\t\t9\n");
  if (PolarTable().Parse("6 40 5.1 60 6.2\n8 40 5.5 60 6.9\n")) bad++, std::printf("FAIL Expedition is no table\n");
  if (PolarTable().Parse("")) bad++;

  int n = 0, no = 0;
  if (argc > 1)
    for (const auto& e : std::filesystem::recursive_directory_iterator(argv[1])) {
      if (!e.is_regular_file()) continue;
      std::ifstream f(e.path(), std::ios::binary);
      const std::string s((std::istreambuf_iterator<char>(f)), {});
      PolarTable x, y;
      if (!x.Parse(s)) {
        no++;
        if (e.path().string().find("Not Polar") == std::string::npos) std::printf("no table: %s\n", e.path().c_str());
        continue;
      }
      n++;
      x.Set(55, 8, "6.66");
      x.Set(93, 7, "7.77");
      if (!y.Parse(x.Text()) || y.Speed(55, 8) != 6.66 || y.Speed(93, 7) != 7.77) bad++, std::printf("FAIL %s\n", e.path().c_str());
      PolarTable o;
      o.Parse(s);
      for (double a = 0; a <= 180; a++)
        for (double w = 0; w <= 40; w++) {
          if (!o.HasAngle(a) || !o.HasWind(w) || (a == 55 && w == 8)) continue;
          const double v0 = o.Speed(a, w), v1 = y.Speed(a, w);
          if (std::isnan(v0) ? !std::isnan(v1) : v0 != v1) bad++, std::printf("FAIL %s: %g %g\n", e.path().c_str(), a, w);
        }
    }
  std::printf("%s, %d polars, %d others\n", bad ? "FAILED" : "ok", n, no);
  return bad != 0;
}
