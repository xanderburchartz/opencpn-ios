// The real width of the screen in mm, for OpenCPN's chart scale and symbol sizes.
// Qt guesses the physical size on iOS: on an iPhone 17 Pro Max it gave 69 mm where the
// screen is 72.9 mm wide, so a scale of 1:10000 was 5% off and symbols 5% too large.
// Apple gives each model's pixel density; with the screen's native pixels that is the
// width to well within 1%. Unknown models keep Qt's value.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <UIKit/UIKit.h>
#include <sys/utsname.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

struct ModelPpi {
  const char* model;  // hardware identifier (utsname machine)
  double ppi;         // physical pixels per inch (Apple's technical specifications)
};

// iPhone 11 and later, iPads that run iOS 26. iPads not listed: see Ppi().
const ModelPpi kModels[] = {
    {"iPhone12,1", 326}, {"iPhone12,3", 458}, {"iPhone12,5", 458}, {"iPhone12,8", 326},
    {"iPhone13,1", 476}, {"iPhone13,2", 460}, {"iPhone13,3", 460}, {"iPhone13,4", 458},
    {"iPhone14,2", 460}, {"iPhone14,3", 458}, {"iPhone14,4", 476}, {"iPhone14,5", 460},
    {"iPhone14,6", 326}, {"iPhone14,7", 460}, {"iPhone14,8", 458}, {"iPhone15,2", 460},
    {"iPhone15,3", 460}, {"iPhone15,4", 460}, {"iPhone15,5", 460}, {"iPhone16,1", 460},
    {"iPhone16,2", 460}, {"iPhone17,1", 460}, {"iPhone17,2", 460}, {"iPhone17,3", 460},
    {"iPhone17,4", 460}, {"iPhone17,5", 460}, {"iPhone18,1", 460}, {"iPhone18,2", 460},
    {"iPhone18,3", 460}, {"iPhone18,4", 460},
    // iPad mini (5th, 6th generation, A17 Pro): 326 ppi.
    {"iPad11,1", 326}, {"iPad11,2", 326}, {"iPad14,1", 326}, {"iPad14,2", 326},
    {"iPad16,1", 326}, {"iPad16,2", 326},
};

const char* Model() {
  // The simulator reports "arm64"; the model it simulates is in the environment.
  if (const char* sim = std::getenv("SIMULATOR_MODEL_IDENTIFIER")) return sim;
  static struct utsname u;
  uname(&u);
  return u.machine;
}

double Ppi(const char* model) {
  for (const ModelPpi& m : kModels)
    if (!std::strcmp(model, m.model)) return m.ppi;
  // Every other iPad that runs iOS 26 has 264 ppi (iPad, Air, Pro).
  if (!std::strncmp(model, "iPad", 4)) return 264;
  return 0;
}

}  // namespace

// Points (the unit of the app's coordinates) per mm on this screen, or 0 when the
// model is not known (then OpenCPN keeps Qt's value). The same in both orientations.
double ocpnios_ScreenPointsPerMM() {
  // An iPad app on a Mac reports an iPad model (iPad8,6) but runs on the Mac's own
  // screen: its density is not in this table; macOS gives Qt the real size there.
  if (NSProcessInfo.processInfo.isiOSAppOnMac) return 0;
  const double ppi = Ppi(Model());
  if (ppi <= 0) return 0;
  UIScreen* s = UIScreen.mainScreen;
  // nativeBounds: physical pixels; bounds: points. Their ratio is the screen's own
  // scale (2.88 on an iPhone mini, which draws at 3x and scales down).
  const double px = std::min(s.nativeBounds.size.width, s.nativeBounds.size.height);
  const double pt = std::min(s.bounds.size.width, s.bounds.size.height);
  if (pt <= 0) return 0;
  return ppi / 25.4 / (px / pt);
}

// For the log.
const char* ocpnios_ModelName() { return Model(); }
