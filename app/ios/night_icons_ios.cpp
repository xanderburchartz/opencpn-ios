// Waypoint and mark icons at night (OCI-182). OpenCPN dims every icon to 20 % for the
// night colour scheme (WayPointmanGui::ReloadAllIcons), so a black icon, such as the
// mark of Tactics, stays black on the dark chart. Here the black and dark grey parts
// become a dim red, as the other night colours; coloured and light parts are dimmed
// as before, so green, yellow, blue and red stay that colour. The name beside a mark,
// black by default, gets the same red at night.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>

#include <wx/colour.h>
#include <wx/image.h>

#include "color_types.h"

#include "model/ios_hooks.h"

namespace {
constexpr double kDim = 0.20;                // as OpenCPN at night
constexpr double kRed = 150, kGreen = 28, kBlue = 18;  // the dim red of the night scheme
// A part counts as dark below this brightness and as grey below this saturation; in
// between it turns partly, so that the anti-aliased edges stay smooth.
constexpr double kDarkFull = 0.25, kDarkNone = 0.55;
constexpr double kGreyFull = 0.20, kGreyNone = 0.45;

double Ramp(double v, double full, double none) {
  return std::clamp((none - v) / (none - full), 0.0, 1.0);
}
}  // namespace

wxImage ocpnios_NightIcon(const wxImage& image) {
  wxImage out(image);
  const int w = image.GetWidth(), h = image.GetHeight();
  for (int x = 0; x < w; x++)
    for (int y = 0; y < h; y++) {
      if (image.IsTransparent(x, y)) continue;
      const double r = image.GetRed(x, y), g = image.GetGreen(x, y), b = image.GetBlue(x, y);
      const double hi = std::max({r, g, b}), lo = std::min({r, g, b});
      const double bright = hi / 255, sat = hi > 0 ? (hi - lo) / hi : 0;
      const double dark = Ramp(bright, kDarkFull, kDarkNone) * Ramp(sat, kGreyFull, kGreyNone);
      auto mix = [dark](double dimmed, double red) {
        return static_cast<unsigned char>(dimmed + dark * (red - dimmed) + 0.5);
      };
      out.SetRGB(x, y, mix(r * kDim, kRed), mix(g * kDim, kGreen), mix(b * kDim, kBlue));
    }
  return out;
}

extern ColorScheme global_color_scheme;

wxColour ocpnios_MarkNameColour(const wxColour& colour) {
  const bool night = global_color_scheme == GLOBAL_COLOR_SCHEME_NIGHT ||
                     global_color_scheme == GLOBAL_COLOR_SCHEME_NIGHT_HICON;
  const int hi = std::max({colour.Red(), colour.Green(), colour.Blue()});
  if (!night || hi > kDarkNone * 255) return colour;
  return wxColour(kRed, kGreen, kBlue);
}
