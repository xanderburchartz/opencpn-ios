// o-charts_pi on iOS: force-included in every source file of the plugin
// (app/cmake/ios-ocharts.cmake), before all other headers.
//
// On iOS an app cannot start a program. The plugin calls oexserverd with wxExecute; by
// replacing that name before wx/utils.h, the plugin declares and uses OcIosWxExecute
// with exactly the same parameters. ocharts_ios_glue.cpp provides those functions and
// passes calls of OCIOS_SENCUTIL_SENTINEL on to ocharts_ios_backend.h.
// Other calls (e.g. "open -R" to show a folder) give a clean error on iOS.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef __cplusplus
#define wxExecute OcIosWxExecute
#endif
