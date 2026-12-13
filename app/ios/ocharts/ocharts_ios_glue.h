// o-charts_pi on iOS: helpers on the plugin side (see ocharts_ios_backend.h).
// Included by the iOS parts of patches/o-charts_pi/0001-ios.patch.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Value of g_sencutil_bin on iOS. Not a path: every "call" of this program goes to the
// functions in ocharts_ios_backend.h (ocharts_ios_glue.cpp).
#define OCIOS_SENCUTIL_SENTINEL "ocharts-ios-backend"

// Starts the decryption (once) where the plugin otherwise starts oexserverd.
// Returns a fake process number (>0) when it worked, else 0. With 0 the function has
// already told the user that decryption is not available on iOS (once per session).
long OcIosStartServer(bool debug);

// true when the decryption runs (or can be started now). Tells nothing.
bool OcIosBackendUsable();

// Shows "o-charts decryption is not available on iOS". With always=false at most once
// per session (automatic paths such as opening a chart), with always=true on every
// action of the user.
void OcIosReportUnavailable(bool always);

// For the safety catch in libs/wxcurl: the plugin does not connect to the o-charts
// shop as long as there is no decryption (without it nothing can be registered or
// used).
extern "C" int OcIosOchartsNetworkAllowed(void);
