# Ingebouwde OpenCPN-plugins (dashboard, grib, wmm, chartdldr) statisch in de iOS-app.
#
# Upstream bouwt ze als losse dylibs die PluginLoader met dlopen laadt. Op iOS kan dat niet
# zonder wxWidgets twee keer in het geheugen te krijgen (wx zit statisch in de app). Hier:
#  1. per plugin een statische bibliotheek, met create_pi/destroy_pi hernoemd naar
#     <plugin>_create_pi/<plugin>_destroy_pi (via -D);
#  2. die bibliotheek gedeeltelijk gelinkt (clang -r) tot één objectbestand waarin alleen
#     die twee functies zichtbaar blijven. Alle andere symbolen worden lokaal, zodat eigen
#     kopieën in de plugins (dashboard heeft een eigen nmea0183 en wxJSON) niet botsen met
#     die van OpenCPN of van elkaar;
#  3. het objectbestand gaat in de app; app/ios/static_plugins.cpp zet de functies in een
#     lijst die de (gepatchte) PluginLoader op iOS gebruikt in plaats van dlopen/dlsym.
# SPDX-License-Identifier: GPL-2.0-or-later

set(OCPNIOS_PLUGIN_OBJECTS "")

# Gemeenschappelijke include-mappen, zoals het upstream-doel ocpn::opencpn (CMakeLists ~1065).
# Eerst de GL-shims (GL/gl.h, GL/glew.h, GLES2/gl2.h naar Qt's OpenGL ES), dan
# gl_private.h/glu.h van de Android-headers, zoals de kern.
set(_ocpnios_pi_common_includes
  "${OCPNIOS_ROOT}/app/ios/gl_shim"
  "${CMAKE_SOURCE_DIR}/libs/gl_headers/android"
  "${CMAKE_SOURCE_DIR}/include"
  "${CMAKE_SOURCE_DIR}/gui/include"
  "${CMAKE_SOURCE_DIR}/model/include"
  "${CMAKE_SOURCE_DIR}/resources")

# Vlaggen voor de gedeeltelijke link: zelfde architectuur, SDK en minimale versie als de rest.
if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
  set(_ocpnios_minflag "-mios-simulator-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}")
else()
  set(_ocpnios_minflag "-miphoneos-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}")
endif()

# ocpnios_static_plugin(<naam> SOURCES ... [INCLUDES ...] [DEFINES ...] [LINK ...])
function(ocpnios_static_plugin name)
  cmake_parse_arguments(P "" "" "SOURCES;INCLUDES;DEFINES;LINK" ${ARGN})
  set(lib "_ocpnios_pi_${name}")
  add_library(${lib} STATIC ${P_SOURCES})
  # BEFORE: eigen headers van de plugin (bijv. radar_pi's config.h) vóór OpenCPN's
  # globale build/include.
  target_include_directories(${lib} BEFORE PRIVATE ${P_INCLUDES} ${_ocpnios_pi_common_includes})
  target_compile_definitions(${lib} PRIVATE
    create_pi=${name}_create_pi
    destroy_pi=${name}_destroy_pi
    ${P_DEFINES})
  target_compile_options(${lib} PRIVATE
    -Wno-unused -Wno-overloaded-virtual -Wno-format -Wno-unknown-pragmas
    -Wno-inconsistent-missing-override -Wno-potentially-evaluated-expression)
  if(P_LINK)
    # Alleen voor de include-mappen en definities; de bibliotheken zelf linkt de app.
    target_link_libraries(${lib} PRIVATE ${P_LINK})
  endif()
  if(TARGET nlohmann::json)  # OpenCPN master: manual.h en andere headers gebruiken het
    target_link_libraries(${lib} PRIVATE nlohmann::json)
  endif()

  set(obj "${CMAKE_BINARY_DIR}/ocpnios-plugins/${name}.o")
  add_custom_command(
    OUTPUT "${obj}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/ocpnios-plugins"
    COMMAND "${CMAKE_CXX_COMPILER}" -arch arm64 -isysroot "${CMAKE_OSX_SYSROOT}"
            ${_ocpnios_minflag} -r -nostdlib
            "-Wl,-force_load,$<TARGET_FILE:${lib}>"
            "-Wl,-exported_symbol,_${name}_create_pi"
            "-Wl,-exported_symbol,_${name}_destroy_pi"
            -o "${obj}"
    DEPENDS ${lib}
    COMMENT "plugin ${name}: gedeeltelijk linken, alleen create/destroy zichtbaar"
    VERBATIM)
  set_source_files_properties("${obj}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  set(OCPNIOS_PLUGIN_OBJECTS ${OCPNIOS_PLUGIN_OBJECTS} "${obj}" PARENT_SCOPE)
  if(P_LINK)
    set(OCPNIOS_PLUGIN_LINK ${OCPNIOS_PLUGIN_LINK} ${P_LINK} PARENT_SCOPE)
  endif()
endfunction()

set(PI "${CMAKE_SOURCE_DIR}/plugins")

# version.h uit cmake/version.h.in van de plugin, met de versie uit zijn CMakeLists.
function(_ocpnios_pi_version name out_dir)
  file(STRINGS "${PI}/${name}/CMakeLists.txt" _l REGEX "^set\\(VERSION_")
  foreach(line ${_l})
    if(line MATCHES "set\\((VERSION_[A-Z]+) \"([^\"]*)\"\\)")
      set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endif()
  endforeach()
  set(PROJECT_NAME ${name})
  configure_file("${PI}/${name}/cmake/version.h.in" "${out_dir}/version.h")
  if(EXISTS "${PI}/${name}/cmake/wxWTranslateCatalog.h.in")
    configure_file("${PI}/${name}/cmake/wxWTranslateCatalog.h.in"
                   "${out_dir}/wxWTranslateCatalog.h")
  endif()
endfunction()

# ---------------------------------------------------------------- dashboard_pi
file(GLOB _dash_src "${PI}/dashboard_pi/src/*.cpp" "${PI}/dashboard_pi/src/wxJSON/*.cpp"
                    "${PI}/dashboard_pi/src/nmea0183/*.cpp")
ocpnios_static_plugin(dashboard_pi
  SOURCES ${_dash_src}
  INCLUDES "${PI}/dashboard_pi/include" "${PI}/dashboard_pi/include/wx"
           "${PI}/dashboard_pi/src" "${PI}/dashboard_pi/src/nmea0183"
  LINK ocpn::N2KParser ocpn::manual ocpn::wxjson)

# ---------------------------------------------------------------- wmm_pi
_ocpnios_pi_version(wmm_pi "${CMAKE_BINARY_DIR}/ocpnios-plugins/wmm_pi")
# OpenCPN master (na 5.14) gebruikt kleine letters met underscores voor de bestandsnamen.
if(EXISTS "${PI}/wmm_pi/src/wmm_ui_dialog.cpp")
  set(_wmm_src
    "${PI}/wmm_pi/src/wmm_pi.cpp" "${PI}/wmm_pi/src/magnetic_plot_map.cpp"
    "${PI}/wmm_pi/src/icons.cpp" "${PI}/wmm_pi/src/GeomagnetismLibrary.c"
    "${PI}/wmm_pi/src/wmm_ui_dialog.cpp" "${PI}/wmm_pi/src/pi_tex_font.cpp"
    "${PI}/wmm_pi/src/pi_ocpndc.cpp" "${PI}/wmm_pi/src/pi_shaders.cpp")
else()
  set(_wmm_src
    "${PI}/wmm_pi/src/wmm_pi.cpp" "${PI}/wmm_pi/src/MagneticPlotMap.cpp"
    "${PI}/wmm_pi/src/icons.cpp" "${PI}/wmm_pi/src/GeomagnetismLibrary.c"
    "${PI}/wmm_pi/src/WmmUIDialog.cpp" "${PI}/wmm_pi/src/pi_TexFont.cpp"
    "${PI}/wmm_pi/src/pi_ocpndc.cpp" "${PI}/wmm_pi/src/pi_shaders.cpp")
endif()
ocpnios_static_plugin(wmm_pi
  SOURCES ${_wmm_src}
  INCLUDES "${PI}/wmm_pi/src" "${CMAKE_BINARY_DIR}/ocpnios-plugins/wmm_pi"
  LINK ocpn::N2KParser ocpn::manual ocpn::wxjson GLU_static)  # 5.14: wmm_pi gebruikt N2kMsg.h
# pi_ocpndc.cpp gebruikt std::list zonder <list> te includen (gaat elders goed via wx).
set_source_files_properties("${PI}/wmm_pi/src/pi_ocpndc.cpp"
  PROPERTIES COMPILE_OPTIONS "-include;list")

# ---------------------------------------------------------------- grib_pi
add_subdirectory("${PI}/grib_pi/libs/jasper" "${CMAKE_BINARY_DIR}/plugins/jasper")
if(EXISTS "${PI}/grib_pi/src/grib_ui_dlg.cpp")  # OpenCPN master
  set(_grib_names grib_pi grib_overlay_factory grib_ui_dlg_base grabber_win grib_ui_dlg
      cursor_data grib_settings_dlg grib_request_dlg xy_grib_panel xy_grib_model_def email
      grib_table custom_grid icons grib_reader grib_record grib_v1_record grib_v2_record
      zu_file iso_line pi_ocpndc pi_tex_font pi_shaders)
else()
  set(_grib_names grib_pi GribOverlayFactory GribUIDialogBase GrabberWin GribUIDialog
      CursorData GribSettingsDialog GribRequestDialog XyGribPanel XyGribModelDef email
      GribTable CustomGrid icons GribReader GribRecord GribV1Record GribV2Record zuFile
      IsoLine pi_ocpndc pi_TexFont pi_shaders)
endif()
foreach(f ${_grib_names})
  list(APPEND _grib_src "${PI}/grib_pi/src/${f}.cpp")
endforeach()
# OpenCPN master: GRIB2-compressie via de meegeleverde libaec.
set(_grib_link JASPER ocpn::wxjson ocpn::manual)
if(EXISTS "${PI}/grib_pi/libs/libaec/CMakeLists.txt")
  add_subdirectory("${PI}/grib_pi/libs/libaec" "${CMAKE_BINARY_DIR}/plugins/libaec")
  list(APPEND _grib_link AEC)
endif()
ocpnios_static_plugin(grib_pi
  SOURCES ${_grib_src}
  INCLUDES "${PI}/grib_pi/src" "${PI}/grib_pi/src/bzip2"
  DEFINES _WCHAR_H_CPLUSPLUS_98_CONFORMANCE_
  LINK ${_grib_link})

# ---------------------------------------------------------------- chartdldr_pi
# Uitpakken via libarchive (iOS-SDK; headers uit buildandroid, zie ocpn::libarchive).
_ocpnios_pi_version(chartdldr_pi "${CMAKE_BINARY_DIR}/ocpnios-plugins/chartdldr_pi")
ocpnios_static_plugin(chartdldr_pi
  SOURCES
    "${PI}/chartdldr_pi/src/chartdldr_pi.cpp" "${PI}/chartdldr_pi/src/icons.cpp"
    "${PI}/chartdldr_pi/src/chartdldrgui.cpp" "${PI}/chartdldr_pi/src/chartcatalog.cpp"
  INCLUDES "${PI}/chartdldr_pi/src" "${CMAKE_BINARY_DIR}/ocpnios-plugins/chartdldr_pi"
  DEFINES DLDR_USE_LIBARCHIVE _FILE_OFFSET_BITS=64
  LINK ocpn::libarchive ocpn::manual ocpn::wxjson)

# ---------------------------------------------------------------- radar_pi
# Losse bron (github.com/opencpn-radar-pi/radar_pi, GPL-2), in upstream/radar_pi met
# submodule opencpn-libs (nmea0183, wxJSON). Tekent met oude desktop-OpenGL; op iOS via de
# vertaallaag app/ios/glcompat (zie daar en docs/logboek.md, 9 nov 2026).
set(RPI "${OCPNIOS_ROOT}/upstream/radar_pi")
if(EXISTS "${RPI}/Plugin.cmake" AND EXISTS "${RPI}/opencpn-libs/nmea0183/src")
  set(PROJECT_VERSION_MAJOR 5)
  set(PROJECT_VERSION_MINOR 7)
  set(PROJECT_VERSION_PATCH 2)
  set(PROJECT_VERSION_TWEAK 0)
  set(VERSION "5.7.2")
  set(API_VERSION "1.18")
  set(pkg_semver "5.7.2")
  set(PKG_PRERELEASE "")
  set(pkg_vers_build_info "ios")
  configure_file("${RPI}/config.h.in" "${CMAKE_BINARY_DIR}/ocpnios-plugins/radar_pi/config.h")
  # Bronlijst uit Plugin.cmake (set(SRC ...)), alleen .cpp.
  file(READ "${RPI}/Plugin.cmake" _rpi_cmake)
  string(REGEX MATCH "set\\(SRC([^)]*)\\)" _rpi_block "${_rpi_cmake}")
  string(REGEX MATCHALL "src/[A-Za-z0-9_/]+\\.cpp" _rpi_rel "${_rpi_block}")
  set(_rpi_src "")
  foreach(f ${_rpi_rel})
    list(APPEND _rpi_src "${RPI}/${f}")
  endforeach()
  file(GLOB _rpi_nmea "${RPI}/opencpn-libs/nmea0183/src/*.cpp")
  file(GLOB _rpi_json "${RPI}/opencpn-libs/wxJSON/src/*.cpp")
  ocpnios_static_plugin(radar_pi
    SOURCES ${_rpi_src} ${_rpi_nmea} ${_rpi_json}
            "${OCPNIOS_ROOT}/app/ios/glcompat/glcompat.cpp"
    INCLUDES "${CMAKE_BINARY_DIR}/ocpnios-plugins/radar_pi"
             "${OCPNIOS_ROOT}/app/ios/glcompat"
             "${RPI}/include" "${RPI}/include/emulator" "${RPI}/include/garminhd"
             "${RPI}/include/garminxhd" "${RPI}/include/navico" "${RPI}/include/raymarine"
             "${RPI}/opencpn-libs/nmea0183/src" "${RPI}/opencpn-libs/wxJSON/include"
    DEFINES OCPNIOS_GLCOMPAT_WANT_PFN)
  set(OCPNIOS_HAVE_RADAR_PI ON)
else()
  message(STATUS "radar_pi niet gevonden in ${RPI}; plugin overgeslagen")
endif()

# ---------------------------------------------------------------- losse plugins (algemeen)
# Plugins uit eigen repo's (rgleason e.a., GPL), in upstream/<naam> met submodule
# opencpn-libs. ocpnios_ext_plugin(<naam> LIBS <opencpn-libs-mappen> [COMMON <naam>]
#   [DEFINES ...] [EXTRA_SRC ...] [EXCLUDE <regex>] [GLCOMPAT])
# - versie en namen uit de eigen CMakeLists.txt/Plugin.cmake (set(VERSION_MAJOR ...) e.d.);
# - version.h, wxWTranslateCatalog.h en config.h uit hun .in-bestanden;
# - bronnen: src/**/*.cpp|*.c van de plugin en src/**/*.cpp|*.c van elke opgegeven lib;
# - GLCOMPAT: oude desktop-GL via app/ios/glcompat (geforceerd ingesloten).
# OCPNIOS_EXT_PLUGINS houdt naam;map;gewone naam bij voor data, vertalingen en de lijst.
set(OCPNIOS_EXT_PLUGINS "")

# Fixups voor alle losse plugins (gedeelde opencpn-libs):
# - plugin_dc TexFont.h: m_dx/m_dy alleen voor __ANDROID__, maar gebruikt onder
#   USE_ANDROID_GLES2 (die op iOS aan staat).
set(_ocpnios_common_fixups
  "opencpn-libs/plugin_dc/dc_utils/include/TexFont.h@@#ifdef __ANDROID__@@#if defined(__ANDROID__) || defined(__OCPN__IOS__)")

function(ocpnios_ext_plugin name)
  cmake_parse_arguments(E "GLCOMPAT" "COMMON;API" "LIBS;DEFINES;EXTRA_SRC;EXCLUDE;INCLUDES;FIXUPS" ${ARGN})
  set(dir "${OCPNIOS_ROOT}/upstream/${name}")
  if(NOT EXISTS "${dir}/CMakeLists.txt")
    message(STATUS "${name} niet gevonden in ${dir}; overgeslagen")
    return()
  endif()
  set(out "${CMAKE_BINARY_DIR}/ocpnios-plugins/${name}")
  file(MAKE_DIRECTORY "${out}")

  # Versievariabelen lezen (beide sjablonen).
  set(_txt "")
  foreach(f CMakeLists.txt Plugin.cmake)
    if(EXISTS "${dir}/${f}")
      file(READ "${dir}/${f}" _t)
      string(APPEND _txt "${_t}\n")
    endif()
  endforeach()
  foreach(v VERSION_MAJOR VERSION_MINOR VERSION_PATCH VERSION_TWEAK VERSION_DATE
            COMMON_NAME SHORT_DESCRIPTION LONG_DESCRIPTION PKG_VERSION PKG_NAME)
    # Eerste letterlijke waarde; verwijzingen als ${PROJECT_VERSION_MAJOR} overslaan.
    string(REGEX MATCHALL "[sS][eE][tT][ \t]*\\([ \t]*${v}[ \t]+\"?[^\"\\)\n]*\"?[ \t]*\\)" _all "${_txt}")
    set(${v} "")
    foreach(_m ${_all})
      if(_m MATCHES "${v}[ \t]+\"?([^\"\\)\n]*)\"?")
        set(_val "${CMAKE_MATCH_1}")
        string(STRIP "${_val}" _val)
        if(NOT _val MATCHES "\\$")
          set(${v} "${_val}")
          break()
        endif()
      endif()
    endforeach()
  endforeach()
  if(PKG_VERSION AND NOT VERSION_MAJOR)
    string(REPLACE "." ";" _pv "${PKG_VERSION}")
    list(LENGTH _pv _n)
    list(GET _pv 0 VERSION_MAJOR)
    if(_n GREATER 1)
      list(GET _pv 1 VERSION_MINOR)
    endif()
    if(_n GREATER 2)
      list(GET _pv 2 VERSION_PATCH)
    endif()
    if(_n GREATER 3)
      list(GET _pv 3 VERSION_TWEAK)
    endif()
  endif()
  foreach(v VERSION_MAJOR VERSION_MINOR VERSION_PATCH VERSION_TWEAK)
    if(NOT ${v})
      set(${v} 0)
    endif()
  endforeach()
  set(PACKAGE_NAME ${name})
  set(PACKAGE ${name})
  set(PROJECT_NAME ${name})
  set(PKG_NAME ${name})
  set(VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}")
  set(PROJECT_VERSION_MAJOR ${VERSION_MAJOR})
  set(PROJECT_VERSION_MINOR ${VERSION_MINOR})
  set(PROJECT_VERSION_PATCH ${VERSION_PATCH})
  set(PROJECT_VERSION_TWEAK ${VERSION_TWEAK})
  set(OCPN_API_VERSION_MAJOR 1)
  set(OCPN_API_VERSION_MINOR 18)
  if(E_API)  # bijv. API 21 voor een plugin op opencpn_plugin_121
    set(OCPN_API_VERSION_MINOR ${E_API})
  endif()
  set(API_VERSION "1.${OCPN_API_VERSION_MINOR}")
  set(pkg_semver "${VERSION}")
  set(pkg_vers_build_info "ios")
  set(EXTRA_VERSION_INFO "")
  # Naam, samenvatting en beschrijving uit Plugin.cmake van de plugin (nieuwere
  # shipdriver-sjabloon). Zonder dit was PLUGIN_API_NAME leeg en toonde de
  # pluginlijst WeatherRouting zonder naam en met het puzzelstuk (9 nov 2026).
  unset(PLUGIN_API_NAME)
  unset(PKG_SUMMARY)
  unset(PKG_DESCRIPTION)
  if(EXISTS "${dir}/Plugin.cmake")
    file(READ "${dir}/Plugin.cmake" _pc)
    if(_pc MATCHES "set\\(PLUGIN_API_NAME[ \t]+\"?([^\")\n]+)\"?[ \t]*\\)")
      string(STRIP "${CMAKE_MATCH_1}" PLUGIN_API_NAME)
    endif()
    if(_pc MATCHES "set\\(PKG_SUMMARY[ \t]+\"([^\"]*)\"")
      set(PKG_SUMMARY "${CMAKE_MATCH_1}")
    endif()
    if(_pc MATCHES "set\\(PKG_DESCRIPTION[ \t]+\\[=\\[(.*)\\]=\\]")
      string(STRIP "${CMAKE_MATCH_1}" PKG_DESCRIPTION)
    endif()
  endif()
  foreach(tpl version.h wxWTranslateCatalog.h config.h)
    foreach(cand "${dir}/cmake/in-files/${tpl}.in" "${dir}/cmake/${tpl}.in"
                 "${dir}/${tpl}.in" "${dir}/config-templates/${tpl}.in")
      if(EXISTS "${cand}")
        configure_file("${cand}" "${out}/${tpl}")
        break()
      endif()
    endforeach()
  endforeach()

  file(GLOB_RECURSE _src "${dir}/src/*.cpp" "${dir}/src/*.c")
  set(_inc "${out}" "${dir}/include" "${dir}/src")
  file(GLOB _srcsub LIST_DIRECTORIES true "${dir}/src/*")
  foreach(d ${_srcsub})
    if(IS_DIRECTORY "${d}")
      list(APPEND _inc "${d}")
    endif()
  endforeach()
  foreach(lib ${E_LIBS})
    set(ld "${dir}/opencpn-libs/${lib}")
    file(GLOB_RECURSE _ls "${ld}/*.cpp" "${ld}/*.c")
    list(FILTER _ls EXCLUDE REGEX "/(test|tests|example|examples|test_lib_json|jsontestrunner|fuzz)/")
    list(APPEND _src ${_ls})
    list(APPEND _inc "${ld}")
    file(GLOB_RECURSE _li LIST_DIRECTORIES true "${ld}/*")
    foreach(d ${_li})
      if(IS_DIRECTORY "${d}" AND (d MATCHES "/include$" OR d MATCHES "/src$"))
        list(APPEND _inc "${d}")
      endif()
    endforeach()
  endforeach()
  # priorityq-heap.c wordt door priorityq.c ingesloten (GLU-kopie in plugin_dc).
  list(FILTER _src EXCLUDE REGEX "/priorityq-heap\\.c$")
  if(E_EXCLUDE)
    list(FILTER _src EXCLUDE REGEX "${E_EXCLUDE}")
  endif()
  # Fixups zonder de bron te wijzigen: "relpad@@zoek@@vervang" (relatief aan de plugin- of
  # opencpn-libs-map). Kopie in ${out}/fix; headers vóór de rest in het zoekpad, .cpp/.c
  # vervangen in de bronlijst. Ook voor alle plugins gelijk: _ocpnios_common_fixups.
  set(_fix "${out}/fix")
  file(MAKE_DIRECTORY "${_fix}")
  foreach(fx ${_ocpnios_common_fixups} ${E_FIXUPS})
    string(REPLACE "@@" ";" fx "${fx}")
    list(GET fx 0 _rel)
    list(GET fx 1 _from)
    list(GET fx 2 _to)
    # ";" is in CMake het lijstscheidingsteken; in fixups als %SEMI% geschreven.
    string(REPLACE "%SEMI%" ";" _from "${_from}")
    string(REPLACE "%SEMI%" ";" _to "${_to}")
    set(_orig "${dir}/${_rel}")
    if(NOT EXISTS "${_orig}")
      continue()
    endif()
    get_filename_component(_base "${_rel}" NAME)
    set(_copy "${_fix}/${_base}")
    # Per configure opnieuw vanaf het origineel; meerdere fixups op één bestand stapelen.
    list(FIND _fixed "${_copy}" _seen)
    if(_seen GREATER -1)
      file(READ "${_copy}.tmp" _c)
    else()
      file(READ "${_orig}" _c)
      list(APPEND _fixed "${_copy}")
    endif()
    string(REPLACE "${_from}" "${_to}" _c "${_c}")
    file(WRITE "${_copy}.tmp" "${_c}")
    configure_file("${_copy}.tmp" "${_copy}" COPYONLY)
    if(_rel MATCHES "\\.(cpp|c)$")
      list(TRANSFORM _src REPLACE "^${_orig}$" "${_copy}")
      # De kopie staat elders; de map van het origineel voor relatieve includes erbij.
      get_filename_component(_od "${_orig}" DIRECTORY)
      list(APPEND _inc "${_od}")
    endif()
  endforeach()
  list(PREPEND _inc "${_fix}")
  ocpnios_static_plugin(${name}
    SOURCES ${_src} ${E_EXTRA_SRC}
    INCLUDES ${E_INCLUDES} ${_inc}
    DEFINES ${E_DEFINES})
  target_compile_options(_ocpnios_pi_${name} PRIVATE
    "SHELL:-include ${OCPNIOS_ROOT}/app/ios/gl_shim/ocpnios_prefix.h")
  if(E_GLCOMPAT)
    target_sources(_ocpnios_pi_${name} PRIVATE "${OCPNIOS_ROOT}/app/ios/glcompat/glcompat.cpp")
    target_include_directories(_ocpnios_pi_${name} BEFORE PRIVATE "${OCPNIOS_ROOT}/app/ios/glcompat")
    target_compile_options(_ocpnios_pi_${name} PRIVATE
      "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${OCPNIOS_ROOT}/app/ios/glcompat/glcompat.h>")
  endif()
  set(_common "${E_COMMON}")
  if(NOT _common)
    set(_common "${COMMON_NAME}")
  endif()
  set(OCPNIOS_PLUGIN_OBJECTS ${OCPNIOS_PLUGIN_OBJECTS} PARENT_SCOPE)
  set(OCPNIOS_EXT_PLUGINS ${OCPNIOS_EXT_PLUGINS} "${name}|${dir}|${_common}" PARENT_SCOPE)
endfunction()

# Volgorde van Xander (9 nov 2026): Watchdog, VDR, Polar, Tactics, WeatherRouting, autopilots.
# Plugin settings on the way to the background (app/ios/suspend_save.cpp): iOS never runs
# DeInit(), where watchdog saves its alarms, so every alarm was lost after a restart.
set(_ocpnios_suspend_decl "void ocpnios_AddSuspendSave(void (*)(void*), void*)%SEMI% void ocpnios_RemoveSuspendSave(void*)%SEMI%")
ocpnios_ext_plugin(watchdog_pi GLCOMPAT
  LIBS tinyxml odapi jsonlib wxJSON plugin_dc nmea0183
  FIXUPS
    "src/watchdog_pi.cpp@@    Alarm::LoadConfigAll()%SEMI%@@    Alarm::LoadConfigAll()%SEMI%\n    { ${_ocpnios_suspend_decl} ocpnios_AddSuspendSave([](void*) { Alarm::SaveConfigAll()%SEMI% }, this)%SEMI% }"
    "src/watchdog_pi.cpp@@    Alarm::SaveConfigAll()%SEMI%\n    Alarm::DeleteAll()%SEMI%@@    { ${_ocpnios_suspend_decl} ocpnios_RemoveSuspendSave(this)%SEMI% }\n    Alarm::SaveConfigAll()%SEMI%\n    Alarm::DeleteAll()%SEMI%"
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57)
ocpnios_ext_plugin(vdr_pi COMMON vdr
  EXCLUDE "/src/plugingl/"
  INCLUDES "${OCPNIOS_ROOT}/upstream/vdr_pi/libs/std_filesystem/include"
           "${OCPNIOS_ROOT}/upstream/vdr_pi/libs/fast-cpp-csv-parser/fast-cpp-csv-parser"
  FIXUPS
    # Opnames in OpenCPN > VDR, zichtbaar in de Bestanden-app (Documents/VDR); de oude standaard
    # (de afgeschermde map van de app) en een map die niet meer bestaat (pad uit een vorige
    # container) gaan ook daarheen. Een zelfgekozen map die bestaat blijft (Xander, 28 nov 2026).
    "src/vdr_pi.cpp@@#include \"wx/display.h\"@@#include \"wx/display.h\"\n#include \"wx/stdpaths.h\""
    "src/vdr_pi.cpp@@  wxString defaultDir = *GetpPrivateApplicationDataLocation()%SEMI%\n#endif@@  wxString defaultDir = *GetpPrivateApplicationDataLocation()%SEMI%\n#endif\n#ifdef __OCPN__IOS__\n  const wxString oldDefaultDir = defaultDir%SEMI%\n  defaultDir = wxStandardPaths::Get().GetDocumentsDir() + \"/VDR\"%SEMI%\n#endif"
    "src/vdr_pi.cpp@@  pConf->Read(_T(\"RecordingDirectory\"), &m_recording_dir, defaultDir)%SEMI%@@  pConf->Read(_T(\"RecordingDirectory\"), &m_recording_dir, defaultDir)%SEMI%\n#ifdef __OCPN__IOS__\n  if (m_recording_dir == oldDefaultDir || !wxDirExists(m_recording_dir)) m_recording_dir = defaultDir%SEMI%\n#endif")
ocpnios_ext_plugin(polar_pi GLCOMPAT
  LIBS wxJSON plugin_dc nmea0183
  EXCLUDE "/src/Options\\.cpp$"
  FIXUPS
    "src/Polar.cpp@@#ifdef __OCPN__ANDROID__\n    wxString stdPath  = std_path.GetUserDataDir()%SEMI%@@#if defined(__OCPN__ANDROID__) || defined(__OCPN__IOS__)\n    wxString stdPath  = std_path.GetUserDataDir()%SEMI%"
    "src/Polar.cpp@@wind_dir = wxRound( ( wind_dir-5 )/5 )%SEMI%@@wind_dir = ( wind_dir-5 )/5%SEMI%"
    # wxQt zet geen tekst in een keuze-event (wxControlWithItemsBase::SendSelectionChangedEvent):
    # event.GetString() was leeg, het aantal vaartcirkels werd 0 en het diagram bleef leeg bij elke
    # andere keuze dan de beginwaarde. De waarde uit de keuzelijst zelf (28 nov 2026).
    "src/PolarDialog.cpp@@polar->knots = wxAtof(event.GetString())%SEMI%@@polar->knots = wxAtof(m_choiceRingsPolar->GetStringSelection())%SEMI%"
    "src/PolarDialog.cpp@@polar->degrees = wxAtof(event.GetString())%SEMI%@@polar->degrees = wxAtof(m_choiceDegreesPolar->GetStringSelection())%SEMI%"
    # Middelpunt en straal zonder bSizerPolar: de rij met instellingen staat op iOS in het
    # ⋯-menu (polar_ios.cpp) en zijn maat was onzin (center.y 137666759, diagram leeg). En niet
    # breder dan wat rechts van het middelpunt overblijft: in een smal, hoog blad liepen de
    # cirkels en gradenlabels rechts buiten het venster (28 nov 2026). Het paneel is breder dan
    # het scherm (de breedte van de desktopindeling): ook de vensterbreedte en het scherm tellen,
    # en ruimte voor een label als "100°" (review build 13, I8).
    "src/Polar.cpp@@    center.y = ( center.y / 2 ) + ( dlg->bSizerPolar->GetSize().GetHeight() / 2 )%SEMI%@@    center.y = center.y / 2%SEMI%"
    "src/Polar.cpp@@    rSpeed[0] = center.y - dlg->bSizerPolar->GetSize().GetHeight()-40%SEMI%@@    rSpeed[0] = center.y - 40%SEMI%\n    { const int room = wxMin(wxMin(dlg->m_panelPolar->GetSize().x, dlg->GetClientSize().x), wxGetDisplaySize().x) - center.x - 65%SEMI% if (room > 40 && rSpeed[0] > room) rSpeed[0] = room%SEMI% }"
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57)
ocpnios_ext_plugin(tactics_pi GLCOMPAT
  LIBS tinyxml wxJSON plugin_dc nmea0183
  EXCLUDE "/src/OLD/"
  FIXUPS
    # The mark "TacticsWP" was looked up with GetSingleWaypoint(.., m_pMark), but m_pMark
    # starts as NULL and is set to NULL after every miss: a found mark was then copied
    # into NULL (crash), and before the waypoint manager existed the call crashed too
    # (OpenCPN 0052). The mark now has storage of its own.
    "src/tactics_pi.cpp@@PlugIn_Waypoint *m_pMark = NULL%SEMI%@@PlugIn_Waypoint *m_pMark = NULL%SEMI%\nPlugIn_Waypoint *OcpniosTacticsMark() {\n  static PlugIn_Waypoint mark%SEMI%\n  return GetSingleWaypoint(_T(\"TacticsWP\"), &mark) ? &mark : NULL%SEMI%\n}"
    "src/tactics_pi.cpp@@GetSingleWaypoint(_T(\"TacticsWP\"), m_pMark)@@(m_pMark = OcpniosTacticsMark())"
    # "Set mark" made a new waypoint on the heap each time and never freed it: the previous one
    # is deleted (only this callback holds it; AddSingleWaypoint copies it).
    "src/tactics_pi.cpp@@    m_pMark = new PlugIn_Waypoint(@@    static PlugIn_Waypoint *ocpnios_set_mark = NULL%SEMI%\n    delete ocpnios_set_mark%SEMI%\n    m_pMark = ocpnios_set_mark = new PlugIn_Waypoint("
    "src/bearingcompass.cpp@@extern PlugIn_Waypoint *m_pMark%SEMI%@@extern PlugIn_Waypoint *m_pMark%SEMI%\nPlugIn_Waypoint *OcpniosTacticsMark()%SEMI%"
    "src/bearingcompass.cpp@@GetSingleWaypoint(_T(\"TacticsWP\"), m_pMark)@@(m_pMark = OcpniosTacticsMark())"
    "src/polarcompass.cpp@@extern PlugIn_Waypoint *m_pMark%SEMI%@@extern PlugIn_Waypoint *m_pMark%SEMI%\nPlugIn_Waypoint *OcpniosTacticsMark()%SEMI%"
    "src/polarcompass.cpp@@GetSingleWaypoint(_T(\"TacticsWP\"), m_pMark)@@(m_pMark = OcpniosTacticsMark())"
    # Laylines, wind barb and current on the chart: the overlay projection and OpenCPN's
    # vertex buffers unbound, as for Weather Routing; without it nothing was drawn.
    "src/tactics_pi.cpp@@        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_ENABLE_BIT | GL_POLYGON_BIT | GL_HINT_BIT)%SEMI%@@        ocpnios_glcompat_begin_overlay()%SEMI%\n        glBindBuffer(GL_ARRAY_BUFFER, 0)%SEMI%\n        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0)%SEMI%\n        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_ENABLE_BIT | GL_POLYGON_BIT | GL_HINT_BIT)%SEMI%"
    # Laylines, wind barb and current in fixed colours (full red, green, blue): at dusk and
    # night they were the brightest thing on the dimmed chart. Dimmed as OpenCPN dims its
    # user colours (user_colors.cpp: half at dusk, a quarter at night). The scheme from the
    # dashboard background colour, read once per overlay (SetColorScheme may come late).
    # The thresholds 200 and 40 lie between DASHB's red in user_colors.cpp: 255 by day,
    # 77 at dusk, 0 at night.
    "src/tactics_pi.cpp@@PlugIn_Route *m_pRoute = NULL%SEMI%@@PlugIn_Route *m_pRoute = NULL%SEMI%\nstatic int ocpnios_tactics_dim = 256%SEMI%\nstatic void OcpniosTacticsSetDim() {\n  wxColour c%SEMI%\n  const bool ok = GetGlobalColor(_T(\"DASHB\"), &c)%SEMI%\n  ocpnios_tactics_dim = !ok || c.Red() > 200 ? 256 : c.Red() > 40 ? 128 : 64%SEMI%\n}\nstatic void OcpniosTacticsColor(GLubyte r, GLubyte g, GLubyte b, GLubyte a) {\n  glColor4ub(r * ocpnios_tactics_dim >> 8, g * ocpnios_tactics_dim >> 8, b * ocpnios_tactics_dim >> 8, a)%SEMI%\n}\n#define glColor4ub(r, g, b, a) OcpniosTacticsColor(r, g, b, a)"
    "src/tactics_pi.cpp@@        ocpnios_glcompat_begin_overlay()%SEMI%@@        ocpnios_glcompat_begin_overlay()%SEMI%\n        OcpniosTacticsSetDim()%SEMI%"
    # The current arrow is 100 canvas pixels: on a Retina screen half as large, hidden under
    # the ship symbol. In points as on the desktop.
    "src/tactics_pi.cpp@@        double m_radius = 100%SEMI%@@        double m_radius = 100 * GetOCPNCanvasWindow()->GetContentScaleFactor()%SEMI%"
    "src/performance.cpp@@extern PlugIn_Waypoint *m_pMark%SEMI%@@extern PlugIn_Waypoint *m_pMark%SEMI%\nPlugIn_Waypoint *OcpniosTacticsMark()%SEMI%"
    "src/performance.cpp@@GetSingleWaypoint(_T(\"TacticsWP\"), m_pMark)@@(m_pMark = OcpniosTacticsMark())"
    # Bestandsnamen in de bron in kleine letters, in data/ met hoofdletter; iOS is
    # hoofdlettergevoelig.
    # Modaal venster vanuit het tekenen van de kaart crasht op iOS (Qt-assert in de
    # eventloop, 9 nov 2026). Melding naar het log in plaats van een venster.
    "src/tactics_pi.cpp@@        wxMessageDialog dlg(GetOCPNCanvasWindow(), message, _T(\"tactics_pi message\"), wxOK)%SEMI%\n        dlg.ShowModal()%SEMI%@@        wxLogMessage(message)%SEMI%"
    "src/tactics_pi.cpp@@_T(\"tactics.svg\")@@_T(\"Tactics.svg\")"
    "src/tactics_pi.cpp@@_T(\"tactics_toggled.svg\")@@_T(\"Tactics_toggled.svg\")"
    "src/tactics_pi.cpp@@_T(\"tactics_rollover.svg\")@@_T(\"Tactics_rollover.svg\")"
    # Titels van de instrumenten minstens 11 pt, rechtop (zoals Dashboard, patch 0035): 10 pt
    # cursief was op een telefoon te klein om te lezen (28 nov 2026).
    "src/tactics_pi.cpp@@        if (!config.IsEmpty()) g_pFontTitle->SetNativeFontInfo(config)%SEMI%@@        if (!config.IsEmpty()) g_pFontTitle->SetNativeFontInfo(config)%SEMI%\n        if (g_pFontTitle->GetPointSize() < 11) g_pFontTitle->SetPointSize(11)%SEMI%\n        g_pFontTitle->SetStyle(wxFONTSTYLE_NORMAL)%SEMI%"
    # Laylinesectoren van Peilkompas en Polair kompas bij schemer en nacht (review 13.1,
    # besluit regie): rood en groen op halve dekking werden door het rode nachtfilter
    # (night_filter.cpp, op afstand tot DASHB) 's nachts felle wiggen en bij schemer bijna
    # onzichtbaar. Daar een grijs met een vaste afstand tot DASHB (30 en 36 na mengen), dat
    # na het filter gedempt rood geeft, de twee boeg verschillend. Overdag ongewijzigd.
    "src/bearingcompass.cpp@@wxColour(204, 41, 41, 128)@@OcpniosSector(true)"
    "src/bearingcompass.cpp@@wxColour(0, 200, 0, 128)@@OcpniosSector(false)"
    "src/bearingcompass.cpp@@void TacticsInstrument_BearingCompass::DrawLaylines(wxGCDC* dc)@@static wxColour OcpniosSector(bool red) {\n  wxColour b%SEMI%\n  if (!GetGlobalColor(_T(\"DASHB\"), &b) || b.Red() > 200)\n    return red ? wxColour(204, 41, 41, 128) : wxColour(0, 200, 0, 128)%SEMI%\n  const int lb = (b.Red() * 77 + b.Green() * 150 + b.Blue() * 29) >> 8%SEMI%\n  const int t = red ? 30 : 36%SEMI%\n  const int c = lb > 2 * t ? lb - 2 * t : lb + 2 * t%SEMI%\n  return wxColour(c, c, c, 128)%SEMI%\n}\nvoid TacticsInstrument_BearingCompass::DrawLaylines(wxGCDC* dc)"
    "src/polarcompass.cpp@@wxColour(204, 41, 41, 128)@@OcpniosSector(true)"
    "src/polarcompass.cpp@@wxColour(0, 200, 0, 128)@@OcpniosSector(false)"
    "src/polarcompass.cpp@@void TacticsInstrument_PolarCompass::DrawLaylines(wxGCDC* dc)@@static wxColour OcpniosSector(bool red) {\n  wxColour b%SEMI%\n  if (!GetGlobalColor(_T(\"DASHB\"), &b) || b.Red() > 200)\n    return red ? wxColour(204, 41, 41, 128) : wxColour(0, 200, 0, 128)%SEMI%\n  const int lb = (b.Red() * 77 + b.Green() * 150 + b.Blue() * 29) >> 8%SEMI%\n  const int t = red ? 30 : 36%SEMI%\n  const int c = lb > 2 * t ? lb - 2 * t : lb + 2 * t%SEMI%\n  return wxColour(c, c, c, 128)%SEMI%\n}\nvoid TacticsInstrument_PolarCompass::DrawLaylines(wxGCDC* dc)"
    # Vaste kleuren van de geschiedenisgrafieken (Performance, Average Wind, Baro History) bij
    # schemer en nacht (besluit regie 30 nov, optie a): rood en blauw lagen bij schemer vlak
    # bij DASHB en waren door het nachtfilter onzichtbaar. Daar de waardekleur (DASHF), een
    # tweede lijn op afstand 39 van DASHB (een stap lager, zoals de tweede naald in 0049).
    # Overdag ongewijzigd.
    "src/performance.cpp@@wxColour(204, 41, 41, 255)@@OcpniosHist(204, 41, 41, 255, 0)"
    "src/performance.cpp@@wxColour(204, 41, 41, 96)@@OcpniosHist(204, 41, 41, 96, 0)"
    "src/performance.cpp@@wxColour(61, 61, 204, 255)@@OcpniosHist(61, 61, 204, 255, 1)"
    "src/performance.cpp@@wxColour(61, 61, 204, 96)@@OcpniosHist(61, 61, 204, 96, 1)"
    "src/performance.cpp@@#include \"performance.h\"@@#include \"performance.h\"\nstatic wxColour OcpniosHist(int r, int g, int b, int a, int step) {\n  wxColour bg, fg%SEMI%\n  if (!GetGlobalColor(_T(\"DASHB\"), &bg) || !GetGlobalColor(_T(\"DASHF\"), &fg) || bg.Red() > 200)\n    return wxColour(r, g, b, a)%SEMI%\n  const int lb = (bg.Red() * 77 + bg.Green() * 150 + bg.Blue() * 29) >> 8%SEMI%\n  const int lf = (fg.Red() * 77 + fg.Green() * 150 + fg.Blue() * 29) >> 8%SEMI%\n  if (step == 0) return wxColour(fg.Red(), fg.Green(), fg.Blue(), a)%SEMI%\n  const int c = lf >= lb ? lb + 39 : lb - 39%SEMI%\n  return wxColour(c, c, c, a)%SEMI%\n}\n"
    "src/baro_history.cpp@@wxColour(61,61,204,255)@@OcpniosHist(61, 61, 204, 255, 0)"
    "src/baro_history.cpp@@#include \"baro_history.h\"@@#include \"baro_history.h\"\nstatic wxColour OcpniosHist(int r, int g, int b, int a, int step) {\n  wxColour bg, fg%SEMI%\n  if (!GetGlobalColor(_T(\"DASHB\"), &bg) || !GetGlobalColor(_T(\"DASHF\"), &fg) || bg.Red() > 200)\n    return wxColour(r, g, b, a)%SEMI%\n  const int lb = (bg.Red() * 77 + bg.Green() * 150 + bg.Blue() * 29) >> 8%SEMI%\n  const int lf = (fg.Red() * 77 + fg.Green() * 150 + fg.Blue() * 29) >> 8%SEMI%\n  if (step == 0) return wxColour(fg.Red(), fg.Green(), fg.Blue(), a)%SEMI%\n  const int c = lf >= lb ? lb + 39 : lb - 39%SEMI%\n  return wxColour(c, c, c, a)%SEMI%\n}\n"
    "src/avg_wind.cpp@@col = wxColour(wxColour(204, 41, 41, 128))@@col = OcpniosHist(204, 41, 41, 255, 0)"
    "src/avg_wind.cpp@@col = wxColour(wxColour(0, 200, 0, 192))@@col = OcpniosHist(0, 200, 0, 255, 0)"
    "src/avg_wind.cpp@@wxColour(0, 0, 255,60)@@OcpniosHist(0, 0, 255, 60, 0)"
    "src/avg_wind.cpp@@wxColour(0, 0, 255, 128)@@OcpniosHist(0, 0, 255, 128, 0)"
    "src/avg_wind.cpp@@wxColour(0, 200, 0, 128)@@OcpniosHist(0, 200, 0, 128, 1)"
    "src/avg_wind.cpp@@wxColour(204, 41, 41, 128)@@OcpniosHist(204, 41, 41, 128, 1)"
    "src/avg_wind.cpp@@wxColour(255, 0, 0, 255)@@OcpniosHist(255, 0, 0, 255, 0)"
    "src/avg_wind.cpp@@#include \"avg_wind.h\"@@#include \"avg_wind.h\"\nstatic wxColour OcpniosHist(int r, int g, int b, int a, int step) {\n  wxColour bg, fg%SEMI%\n  if (!GetGlobalColor(_T(\"DASHB\"), &bg) || !GetGlobalColor(_T(\"DASHF\"), &fg) || bg.Red() > 200)\n    return wxColour(r, g, b, a)%SEMI%\n  const int lb = (bg.Red() * 77 + bg.Green() * 150 + bg.Blue() * 29) >> 8%SEMI%\n  const int lf = (fg.Red() * 77 + fg.Green() * 150 + fg.Blue() * 29) >> 8%SEMI%\n  if (step == 0) return wxColour(fg.Red(), fg.Green(), fg.Blue(), a)%SEMI%\n  const int c = lf >= lb ? lb + 39 : lb - 39%SEMI%\n  return wxColour(c, c, c, a)%SEMI%\n}\n"
    "src/performance.cpp@@#ifdef __OCPN__ANDROID__\n    wxString stdPath = std_path.GetUserDataDir()%SEMI%@@#if defined(__OCPN__ANDROID__) || defined(__OCPN__IOS__)\n    wxString stdPath = std_path.GetUserDataDir()%SEMI%"
    # Voorkeuren: wxQt verliest de selectie in de lijst met panelen vóór het tonen, alle
    # velden bleven leeg en grijs (zoals bij Dashboard, iPad 10 nov 2026). Na het tonen
    # de eerste regel kiezen.
    "src/tactics_pi.cpp@@    UpdateTacticsButtonsState()%SEMI%\n    UpdateButtonsState()%SEMI%\n    SetMinSize(wxSize(450, -1))%SEMI%@@    UpdateTacticsButtonsState()%SEMI%\n    UpdateButtonsState()%SEMI%\n    CallAfter([this]() { if (m_pListCtrlTacticss->GetItemCount() > 0 && m_pListCtrlTacticss->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) == -1) { m_pListCtrlTacticss->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED)%SEMI% UpdateTacticsButtonsState()%SEMI% UpdateButtonsState()%SEMI% } })%SEMI%\n    SetMinSize(wxSize(450, -1))%SEMI%"
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57)
# climatology_pi (github.com/rgleason/climatology_pi, GPL-3.0-or-later): monthly climate
# data and cyclone tracks; WeatherRouting uses it beyond the end of a GRIB (TestFlight #4).
# Version 2.0.1.0 (commit ac01791, as in the catalogue). Its data/ (about 11 MB, gzipped)
# goes into the app like the other plugins' data (ios-bundle-data.cmake), so nothing is
# downloaded.
ocpnios_ext_plugin(climatology_pi GLCOMPAT COMMON climatology
  LIBS tinyxml jsonlib wxJSON plugin_dc bzip2
  FIXUPS
    # As WeatherRouting: the overlay was drawn only while the dialog was open, and on iOS
    # the dialog covers the chart. After the first open the overlay stays; the switches in
    # the dialog choose what is drawn.
    "src/climatology_pi.cpp@@void climatology_pi::OnToolbarToolCallback(int id)@@bool g_ocpnios_clim_overlay = false%SEMI%\nvoid climatology_pi::OnToolbarToolCallback(int id)"
    "src/climatology_pi.cpp@@    m_pClimatologyDialog->Show(!m_pClimatologyDialog->IsShown())%SEMI%@@#ifdef __OCPN__IOS__\n    g_ocpnios_clim_overlay = true%SEMI%\n#endif\n    m_pClimatologyDialog->Show(!m_pClimatologyDialog->IsShown())%SEMI%"
    "src/climatology_pi.cpp@@!m_pClimatologyDialog->IsShown() ||@@!(m_pClimatologyDialog->IsShown() || g_ocpnios_clim_overlay) ||"
    # GL overlay as WeatherRouting: overlay projection and OpenCPN's vertex buffers unbound.
    "src/climatology_pi.cpp@@    piDC pidc%SEMI%\n    glEnable( GL_BLEND )%SEMI%@@    ocpnios_glcompat_begin_overlay()%SEMI%\n    glBindBuffer(GL_ARRAY_BUFFER, 0)%SEMI%\n    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0)%SEMI%\n    piDC pidc%SEMI%\n    glEnable( GL_BLEND )%SEMI%"
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57)

ocpnios_ext_plugin(weather_routing_pi GLCOMPAT COMMON weatherrouting
  LIBS tinyxml odapi jsonlib plugin_dc pugixml bzip2 libtess2
  # Alleen de bronnen uit de eigen CMakeLists (oude kopieën, Windows-geheugenmonitor eruit).
  # Versie 1.15.45.9 (commit 64ca7af, zoals de catalogus); SailboatTransform zit niet in
  # de eigen bronlijst (Plugin.cmake).
  EXCLUDE "/src/SailboatTransform\\.cpp$"
  FIXUPS
    # Venstermaat zoals Android eigen regelt; anders 100x100 (minimum) op iOS.
    "src/WeatherRouting.cpp@@  SetSize(p.x, p.y, m_size.x, m_size.y)%SEMI%@@#ifdef __OCPN__IOS__\n  {\n    wxSize sz = ::wxGetDisplaySize()%SEMI%\n    m_size.x = sz.x - 20%SEMI%\n    m_size.y = sz.y / 2%SEMI%\n    p.x = 10%SEMI%\n    p.y = sz.y / 4%SEMI%\n  }\n#endif\n  SetSize(p.x, p.y, m_size.x, m_size.y)%SEMI%"
    # Inklapbaar paneel kreeg onder wxQt geen hoogte: Posities en Routings bleven een streep
    # (iPhone/iPad, 11 nov 2026). Zoals Android uitzetten.
    "src/WeatherRouting.cpp@@#ifdef __OCPN__ANDROID__\n  m_disable_colpane = true%SEMI%@@#if defined(__OCPN__ANDROID__) || defined(__OCPN__IOS__)\n  m_disable_colpane = true%SEMI%"
    # Lijsten onder elkaar; naast elkaar te smal op de iPhone.
    "src/WeatherRoutingUI.cpp@@  m_splitter1->SplitVertically(m_panel11, m_panel12, -1)%SEMI%@@#ifdef __OCPN__IOS__\n  m_splitter1->SetSashGravity(0.35)%SEMI%\n  m_splitter1->SetMinimumPaneSize(80)%SEMI%\n  m_splitter1->SplitHorizontally(m_panel11, m_panel12, -1)%SEMI%\n  m_splitter1->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { e.Skip()%SEMI% int h = e.GetSize().y%SEMI% if (h > 200 && m_splitter1->GetSashPosition() < h * 3 / 10) m_splitter1->SetSashPosition(h * 2 / 5)%SEMI% })%SEMI%\n#else\n  m_splitter1->SplitVertically(m_panel11, m_panel12, -1)%SEMI%\n#endif"
    # Voorbeeldconfiguraties bevatten Windows-paden (C:\\ProgramData\\...\\boats\\Boat.xml);
    # de plugin plakte het hele pad achter de eigen bootmap: "Vaartuigbestand bestaat niet".
    # Alleen de bestandsnaam gebruiken (11 nov 2026).
    "src/WeatherRouting.cpp@@              wxFileName::GetPathSeparator() + configuration.boatFileName%SEMI%@@              wxFileName::GetPathSeparator() +\n              wxFileName(configuration.boatFileName, wxPATH_WIN).GetFullName()%SEMI%"
    # Routes en isochronen werden alleen getekend zolang het WeatherRouting-venster open
    # stond; op iOS bedekt dat venster de kaart, dus na "Gereed" was er niets te zien
    # (11 nov 2026). iOS: na het eerste openen blijft de laag aan; de wereldbol opent/sluit
    # alleen het venster. Verbergen per routing met "Zichtbaar".
    "src/weather_routing_pi.cpp@@void weather_routing_pi::OnToolbarToolCallback(int id) {@@bool g_ocpnios_wr_overlay = false%SEMI%\nvoid weather_routing_pi::OnToolbarToolCallback(int id) {"
    "src/weather_routing_pi.cpp@@  m_pWeather_Routing->Show(!m_pWeather_Routing->IsShown())%SEMI%@@#ifdef __OCPN__IOS__\n  g_ocpnios_wr_overlay = true%SEMI%\n#endif\n  m_pWeather_Routing->Show(!m_pWeather_Routing->IsShown())%SEMI%"
    "src/weather_routing_pi.cpp@@  if (m_pWeather_Routing && m_pWeather_Routing->IsShown()) {@@  if (m_pWeather_Routing && (m_pWeather_Routing->IsShown() || g_ocpnios_wr_overlay)) {"
    # Tekenen: overlay-projectie zetten zoals radar_pi en de vertex-buffers van OpenCPN
    # losmaken; piDC tekent met client-arrays, met een gebonden VBO werd niets zichtbaar.
    "src/weather_routing_pi.cpp@@    piDC dc%SEMI%\n    dc.SetVP(vp)%SEMI%@@    ocpnios_glcompat_begin_overlay()%SEMI%\n    glBindBuffer(GL_ARRAY_BUFFER, 0)%SEMI%\n    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0)%SEMI%\n    piDC dc%SEMI%\n    dc.SetVP(vp)%SEMI%"
    # Importvraag kwam terug als de app werd beëindigd voor de config bewaard was: direct
    # wegschrijven na OK.
    "src/WeatherRouting.cpp@@                   PLUGIN_VERSION_MAJOR * 100 + PLUGIN_VERSION_MINOR)%SEMI%@@                   PLUGIN_VERSION_MAJOR * 100 + PLUGIN_VERSION_MINOR)%SEMI%\n      pConf->Flush()%SEMI%"
    # A new installation started with the plugin's example routes from 2017 (Provincetown,
    # Lizard, St Lucia), shown as "N/A", "N/B" and "nan" (build 13 review B7). iOS: start with
    # an empty list. The sample is not copied by itself and not ticked in the first-start
    # question; "Import example configurations" still copies it when chosen. An existing
    # WeatherRoutingConfiguration.xml is left as it is.
    "src/WeatherRouting.cpp@@  if (!wxFileName::FileExists(m_default_configuration_path) &&\n      wxFileName::FileExists(cfg)) {\n    wxCopyFile(cfg, m_default_configuration_path)%SEMI%\n  }@@#ifndef __OCPN__IOS__\n  if (!wxFileName::FileExists(m_default_configuration_path) &&\n      wxFileName::FileExists(cfg)) {\n    wxCopyFile(cfg, m_default_configuration_path)%SEMI%\n  }\n#endif"
    # Values of a routing that is not computed showed as "N/A" ("N/B" in Dutch) and "nan"
    # ("nan/26.0"). Xander, 30 Nov 2026: dashes, as a B&G instrument shows them. iOS only.
    "src/WeatherRouting.cpp@@    Comfort = RouteMapOverlay::sailingConditionText(comfort_level)%SEMI%\n  }@@    Comfort = RouteMapOverlay::sailingConditionText(comfort_level)%SEMI%\n#ifdef __OCPN__IOS__\n    // As on a B&G instrument: a value that does not exist shows as \"---\".\n    for (wxString* v : {&EndTime, &Time, &Distance, &AvgSpeed, &MaxSpeed, &AvgSpeedGround,\n                        &MaxSpeedGround, &AvgWind, &MaxWind, &MaxWindGust, &AvgCurrent,\n                        &MaxCurrent, &AvgSwell, &MaxSwell, &UpwindPercentage, &PortStarboard,\n                        &Tacks, &Jibes, &SailPlanChanges, &Comfort}) {\n      if (*v == \"N/A\" || *v == _(\"N/A\")) {\n        *v = \"---\"%SEMI%\n        continue%SEMI%\n      }\n      v->Replace(\"-nan\", \"---\")%SEMI%\n      v->Replace(\"nan\", \"---\")%SEMI%\n      if (v->StartsWith(\"---\") && v->Last() == '%') *v = \"---\"%SEMI%\n    }\n#endif\n  }"
    "src/WeatherRouting.cpp@@      sel.Add(0)%SEMI%\n      sel.Add(1)%SEMI%@@      sel.Add(0)%SEMI%\n#ifndef __OCPN__IOS__\n      sel.Add(1)%SEMI%\n#endif"
    # Boot-XML: contourbestanden kregen het hele absolute polarpad als naam; in de iOS-
    # container is dat langer dan 255 tekens ("File name too long"), dus contouren werden
    # nooit bewaard en elke keer opnieuw berekend. Ook polarpaden van een vorige container
    # werden niet meer gevonden. Naam en zoekpad nu op het pad onder polars/ (12 nov 2026).
    "src/Boat.cpp@@#include \"Boat.h\"@@#include \"Boat.h\"\n\nstatic wxString ocpnios_polar_rel(const wxString& f) {\n  std::string s(f.ToUTF8())%SEMI%\n  size_t k = s.rfind(\"/polars/\")%SEMI%\n  if (k != std::string::npos) return wxString::FromUTF8(s.substr(k + 8).c_str())%SEMI%\n  return f%SEMI%\n}\nstatic wxString ocpnios_contour_name(const wxString& f) {\n  wxString n = ocpnios_polar_rel(f)%SEMI%\n  n.Replace(wxFileName::GetPathSeparator(), _T(\"_\"))%SEMI%\n  return n%SEMI%\n}"
    "src/Boat.cpp@@                         wxFileName::GetPathSeparator() + polar.FileName%SEMI%@@                         wxFileName::GetPathSeparator() + polar.FileName%SEMI%\n      if (!wxFileName::FileExists(polar.FileName))\n        polar.FileName = weather_routing_pi::StandardPath() + _T(\"polars\") +\n                         wxFileName::GetPathSeparator() +\n                         ocpnios_polar_rel(polar.FileName)%SEMI%"
    "src/Boat.cpp@@        wxFile contours(str)%SEMI%@@        wxFile contours%SEMI%\n        if (wxFileName::FileExists(wxString::FromUTF8(str)))\n          contours.Open(wxString::FromUTF8(str))%SEMI%\n        else\n          generateContours = true%SEMI%"
    "src/Boat.cpp@@        wxFile standaloneContours(standaloneStr)%SEMI%@@        wxFile standaloneContours%SEMI%\n        if (wxFileName::FileExists(wxString::FromUTF8(standaloneStr)))\n          standaloneContours.Open(wxString::FromUTF8(standaloneStr))%SEMI%\n        else\n          generateContours = true%SEMI%"
    "src/Boat.cpp@@      wxString ContoursFileName = polar.FileName%SEMI%@@      wxString ContoursFileName = ocpnios_contour_name(polar.FileName)%SEMI%"
    "src/Boat.cpp@@      wxString StandaloneFileName = polar.FileName%SEMI%@@      wxString StandaloneFileName = ocpnios_contour_name(polar.FileName)%SEMI%"
    # Climatology 2.x keeps the three function pointers Weather Routing uses (its README and
    # ABI test); 1.15.45.9 only accepted 0.10 - 1.6 and then used no climatology at all
    # ("No climatology data will be available"). Accept 2.x.
    "src/weather_routing_pi.cpp@@#define CLIMATOLOGY_MAX_MAJOR 1@@#define CLIMATOLOGY_MAX_MAJOR 2"
    # Settings on the way to the background (app/ios/suspend_save.cpp): the display settings
    # and the dialog's own state were saved only in ~WeatherRouting, which iOS never runs.
    "src/WeatherRouting.cpp@@                       this)%SEMI%\n#endif\n}\n\nWeatherRouting::~WeatherRouting() {@@                       this)%SEMI%\n#endif\n  { ${_ocpnios_suspend_decl} ocpnios_AddSuspendSave([](void* p) { auto* wr = static_cast<WeatherRouting*>(p)%SEMI% wr->m_SettingsDialog.SaveSettings()%SEMI% wr->SaveXML(wr->m_FileName.GetFullPath())%SEMI% }, this)%SEMI% }\n}\n\nWeatherRouting::~WeatherRouting() {\n  { ${_ocpnios_suspend_decl} ocpnios_RemoveSuspendSave(this)%SEMI% }"
    # "Weather Route Position" in the chart and waypoint menu (TestFlight #3): upstream shows
    # it only while the Weather Routing window is open. On the iPhone that window covers the
    # chart, so a waypoint could never be used as a position. iOS: always in the menu.
    "src/weather_routing_pi.cpp@@  SetCanvasMenuItemViz(m_position_menu_id, false)%SEMI%@@  SetCanvasMenuItemViz(m_position_menu_id, true)%SEMI%"
    "src/weather_routing_pi.cpp@@  SetCanvasMenuItemViz(m_waypoint_menu_id, false, \"Waypoint\")%SEMI%@@  SetCanvasMenuItemViz(m_waypoint_menu_id, true, \"Waypoint\")%SEMI%"
    "src/weather_routing_pi.cpp@@  SetCanvasMenuItemViz(m_position_menu_id, show)%SEMI%\n  SetCanvasMenuItemViz(m_waypoint_menu_id, show, \"Waypoint\")%SEMI%@@  SetCanvasMenuItemViz(m_position_menu_id, true)%SEMI%\n  SetCanvasMenuItemViz(m_waypoint_menu_id, true, \"Waypoint\")%SEMI%"
    # Progress while routings compute (opencpn-ios #8, Quinton): the State column only said
    # "Computing..." and the list ran off the iPhone. iOS: the share of the great circle done
    # and the shortest distance from the isochrones to the destination so far, refreshed with
    # the chart. app/ios/list_rows_ios.cpp and wr_progress_ios.cpp read it back.
    "src/WeatherRouting.cpp@@  } else if (routemapoverlay->Running())\n    State = _(\"Computing...\")%SEMI%@@  } else if (routemapoverlay->Running()) {\n    State = _(\"Computing...\")%SEMI%\n#ifdef __OCPN__IOS__\n    {\n      RouteMapConfiguration c = routemapoverlay->GetConfiguration()%SEMI%\n      // Read without the lock, as the chart overlay reads it while the thread runs.\n      Position* p = routemapoverlay->GetLastDestination()%SEMI%\n      const double total = DistGreatCircle_Plugin(c.StartLat, c.StartLon, c.EndLat, c.EndLon)%SEMI%\n      if (p && total > 0) {\n        const double left = DistGreatCircle_Plugin(p->lat, p->lon, c.EndLat, c.EndLon)%SEMI%\n        const int pct = wxMax(0, wxMin(99, (int)(100 * (1 - left / total))))%SEMI%\n        State += wxString::Format(\" %d%%, %.0f \", pct, toUsrDistance_Plugin(left)) +\n                 getUsrDistanceUnit_Plugin()%SEMI%\n      }\n    }\n#endif\n  }"
    # A routing that stopped short of the destination with no reason had an empty State;
    # iOS shows it as failed in the list and the progress block (#8).
    "src/WeatherRouting.cpp@@          State += _(\"Failed\")%SEMI%\n        }\n      }\n    } else {@@          State += _(\"Failed\")%SEMI%\n        }\n#ifdef __OCPN__IOS__\n        if (State.IsEmpty()) State = _(\"Failed\")%SEMI%\n#endif\n      }\n    } else {"
    # "Compute all" with nothing left to compute set the bar's range to 0, which Qt draws as
    # an endless busy animation under a finished list (#8). iOS: at least 1.
    "src/WeatherRouting.cpp@@  m_panel->m_gProgress->SetRange(m_RoutesToRun)%SEMI%@@#ifdef __OCPN__IOS__\n  m_panel->m_gProgress->SetRange(wxMax(1, m_RoutesToRun))%SEMI%\n#else\n  m_panel->m_gProgress->SetRange(m_RoutesToRun)%SEMI%\n#endif"
    "src/WeatherRouting.cpp@@  if (++cycles > 50 || !m_RunningRouteMaps.size()) {\n    cycles = 0%SEMI%@@  if (++cycles > 50 || !m_RunningRouteMaps.size()) {\n    cycles = 0%SEMI%\n#ifdef __OCPN__IOS__\n    for (int i = 0%SEMI% i < m_panel->m_lWeatherRoutes->GetItemCount()%SEMI% i++) {\n      WeatherRoute* w = reinterpret_cast<WeatherRoute*>(\n          wxUIntToPtr(m_panel->m_lWeatherRoutes->GetItemData(i)))%SEMI%\n      if (w && w->routemapoverlay->Running()) {\n        w->Update(this, true)%SEMI%\n        UpdateItem(i, true)%SEMI%\n      }\n    }\n#endif"
    # Upstream-telfout: 7 rijen x 2 kolommen, maar 16 items; wx 3.3 gaf bij elke start
    # "too many items (15 > 2*7)". Rijen automatisch (12 nov 2026).
    "src/WeatherRoutingUI.cpp@@new wxFlexGridSizer(7, 2, 3, 10)@@new wxFlexGridSizer(0, 2, 3, 10)"
  # _() met samengestelde tekst; wx 3.3 eist anders letterlijke teksten.
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57 wxNO_REQUIRE_LITERAL_MSGIDS)

# Autopilot-plugins (Xander, 9 nov 2026: zenden mag, zie CLAUDE.md). Testen alleen tegen een
# testbron; aan boord pas met Xander erbij.
ocpnios_ext_plugin(raymarine_autopilot_pi GLCOMPAT
  LIBS tinyxml wxJSON plugin_dc jsonlib nmea0183 n2kparser
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57
  # Knoppen met vaste breedte ("-10", "+10", "Set") toonden hun tekst maar half: de
  # iOS-stijl (laag 1) geeft knoppen opvulling en een rand. Daar de eigen maat
  # (tekst + stijl) laten bepalen: wxDefaultSize en geen vaste minimummaat.
  FIXUPS
    "src/autopilotgui.cpp@@Skalefaktor * FromDIP(wxSize(30, 30))@@wxDefaultSize"
    "src/autopilotgui.cpp@@Skalefaktor * FromDIP(wxSize(34, 34))@@wxDefaultSize"
    "src/autopilotgui.cpp@@Skalefaktor * FromDIP(wxSize(38, 18)), 0)@@wxDefaultSize, 0)"
    "src/autopilotgui.cpp@@buttonSet->SetMinSize(Skalefaktor * FromDIP(wxSize(38, 18)))%SEMI%@@/* iOS: no fixed minimum size */"
    # Waardekeuze naast "Set" toonde alleen "5" half.
    "src/autopilotgui.cpp@@Skalefaktor * FromDIP(wxSize(28, 18))@@wxDefaultSize"
    # Letters 6 tot 13 pt (6 pt voor de parameterkeuze en "Set"): op een telefoon in een
    # varende boot onleesbaar, en de stuurknoppen bleven ~28 pt hoog. Alles x1,85: de kleinste
    # 11 pt (Apple's ondergrens), de knoppen worden mee hoger (28 nov 2026).
    "src/autopilotgui.cpp@@wxFont(Skalefaktor * @@wxFont(1.85 * Skalefaktor * "
    "src/autopilotgui.cpp@@ParameterValue->SetMinSize(FromDIP(wxSize(Skalefaktor * 28, -1)))%SEMI%@@/* iOS: no fixed minimum size */"
    # Letters van 8 pt en knoppen van ~28 pt hoog waren op de iPad te klein om te lezen en
    # te raken (iOS: minstens 44 pt). Alles in dit venster 1,8 keer zo groot (10 nov 2026).
    "src/autopilotgui.cpp@@: wxDialog(parent, id, title, pos, size, style, name)\n{@@: wxDialog(parent, id, title, pos, size, style, name)\n{\n\tSkalefaktor *= 1.8%SEMI% /* iOS */")
ocpnios_ext_plugin(pypilot_pi GLCOMPAT
  LIBS tinyxml jsoncpp wxJSON plugin_dc
  EXCLUDE "/src/CalibrationPlot-sean\\.cpp$"
  # wxServDisc (Bonjour-zoeken) zit in de OpenCPN-kern (libs/wxservdisc).
  INCLUDES "${CMAKE_SOURCE_DIR}/libs/wxservdisc"
  FIXUPS
    # wx 3.3: wxTimerEvent zonder timer bestaat niet meer.
    "src/pypilotDialog.cpp@@wxTimerEvent e%SEMI%@@wxTimerEvent e(m_ManualTimer)%SEMI%"
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57)
ocpnios_ext_plugin(autopilot_route_pi GLCOMPAT
  LIBS tinyxml jsoncpp wxJSON plugin_dc nmea0183
  DEFINES TIXML_USE_STL PLUGIN_USE_SVG USE_S57)
# Eigen Navico-autopilotplugin (B&G/Simrad NAC via Simnet-PGN's over de N2K-verbinding van
# OpenCPN; aparte repo, opgehaald met fetch-upstream.sh). Alleen de plugin-API en wx.
# COMMON is nodig: zonder gewone naam geldt een ingebouwde plugin als wees zonder catalogus
# en verdwijnt hij uit de pluginlijst (iPhone, 10 nov 2026). Waarde = GetCommonName() in
# kleine letters (PLUGIN_API_NAME "NavicoAutopilot").
ocpnios_ext_plugin(navico_autopilot_pi COMMON navicoautopilot
  DEFINES PLUGIN_USE_SVG
  # Het paneel heeft eigen knoppen (ApButton, geen wxButton); window_fit zag daardoor een
  # instrumentpaneel en liet het zweven, half over de werkbalk (iPhone, 13 nov 2026). Met
  # de markering ocpnios_panel wordt het een paneel onderin, zoals GRIB.
  FIXUPS
    "src/navico_autopilot_pi.cpp@@#include <chrono>@@#include <chrono>\n#include <QWidget>"
    "src/navico_autopilot_pi.cpp@@    m_panel->ApplyColours(m_scheme)%SEMI%@@    m_panel->ApplyColours(m_scheme)%SEMI%\n    m_panel->GetHandle()->setProperty(\"ocpnios_panel\", true)%SEMI% /* iOS */")

# mayara_pi (github.com/opencpn-radar-pi/mayara_pi, GPL-3.0): radarbeeld van een mayara-server
# via REST en WebSocket (TCP 6502), dus zonder radar-multicast op het toestel. Besluit Xander
# (24 nov 2026): radar via Mayara op de navpi in plaats van radar_pi. Server zoeken via Bonjour
# (dns_sd, NSBonjourServices in finish-bundle.sh) of een ingevuld adres. IXWebSocket zonder
# TLS (ws:// op het LAN), met zlib, zoals upstream.
set(_mpi "${OCPNIOS_ROOT}/upstream/mayara_pi")
if(EXISTS "${_mpi}/third_party/IXWebSocket/ixwebsocket/IXWebSocket.cpp")
  set(_ix_names Bench CancellationRequest ConnectionState DNSLookup ExponentialBackoff
    GetFreePort GzipCodec Http HttpClient HttpServer NetSystem SelectInterrupt
    SelectInterruptFactory SelectInterruptPipe SelectInterruptEvent SetThreadName Socket
    SocketConnect SocketFactory SocketServer SocketTLSOptions StrCaseCompare UdpSocket
    UrlParser Uuid UserAgent WebSocket WebSocketCloseConstants WebSocketHandshake
    WebSocketHttpHeaders WebSocketPerMessageDeflate WebSocketPerMessageDeflateCodec
    WebSocketPerMessageDeflateOptions WebSocketProxyServer WebSocketServer
    WebSocketTransport)
  set(_ix_src "")
  foreach(n ${_ix_names})
    if(EXISTS "${_mpi}/third_party/IXWebSocket/ixwebsocket/IX${n}.cpp")
      list(APPEND _ix_src "${_mpi}/third_party/IXWebSocket/ixwebsocket/IX${n}.cpp")
    endif()
  endforeach()
  ocpnios_ext_plugin(mayara_pi GLCOMPAT API 21 COMMON mayara
    EXTRA_SRC ${_ix_src}
    INCLUDES "${_mpi}/third_party" "${_mpi}/third_party/IXWebSocket"
             "${_mpi}/third_party/mdns"
    FIXUPS
      # std::min neemt de constante als referentie; zonder definitie buiten de klasse
      # ontbreekt het symbool bij een bouw zonder optimalisatie. Als waarde doorgeven.
      "src/mayara_pi.cpp@@static_cast<int>(names.size()), kMaxMenuRadars)%SEMI%@@static_cast<int>(names.size()), int{kMaxMenuRadars})%SEMI%"
      # Radarvenster: minimummaat paste niet op een iPhone (480 pt breed, scherm 402).
      "src/PpiWindow.cpp@@  SetMinSize(FromDIP(wxSize(480, 320)))%SEMI%@@  SetMinSize(FromDIP(wxSize(200, 200)))%SEMI%"
      "src/mayara_pi.cpp@@      frame->SetMinSize(frame->FromDIP(wxSize(480, 320)))%SEMI%@@      frame->SetMinSize(frame->FromDIP(wxSize(200, 200)))%SEMI%"
      # iOS: OpenCPN niet verkleinen; radar naast de werkbalk, boven de kaart (staand) of rechts (liggend).
      "src/mayara_pi.cpp@@  const int radar_w = std::max(360, area.width * 38 / 100)%SEMI%@@#ifdef __OCPN__IOS__\n  {\n    wxRect ocpnios_ToolbarScreenRect()%SEMI%  // app/ios/frame_ios.cpp\n    int x0 = area.x%SEMI%\n    const wxRect tb = ocpnios_ToolbarScreenRect()%SEMI%\n    if (!tb.IsEmpty() && tb.x < area.x + area.width / 2)\n      x0 = std::max(x0, tb.GetRight() + 4)%SEMI%\n    if (area.height > area.width)\n      TileInArea(m_windows, wxRect(x0, area.y, area.GetRight() + 1 - x0,\n                                   area.height * 55 / 100))%SEMI%\n    else {\n      x0 = std::max(x0, area.x + area.width / 2)%SEMI%\n      TileInArea(m_windows,\n                 wxRect(x0, area.y, area.GetRight() + 1 - x0, area.height))%SEMI%\n    }\n    return%SEMI%\n  }\n#endif\n  const int radar_w = std::max(360, area.width * 38 / 100)%SEMI%"
      # Zoekvenster: geen lokale mayara-server op iOS, dat deel verbergen.
      "src/mayara_pi.cpp@@  top->Add(local, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12)%SEMI%@@  local->Hide()%SEMI%\n  top->Add(local, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12)%SEMI%"
      # Instellingen: idem, alleen 'server op het netwerk'.
      "src/mayara_pi.cpp@@  sbox->Add(r_net, 0, wxALL, 8)%SEMI%@@  sbox->Hide(lbox)%SEMI%\n  r_local->Hide()%SEMI%\n  r_net->Hide()%SEMI%\n  sbox->Add(r_net, 0, wxALL, 8)%SEMI%"
      # Bedieningspaneel: op iOS niet breder dan het venster, en het venster niet laten groeien.
      "src/PpiWindow.cpp@@  return w%SEMI%\n}\n\nvoid MayaraPpiWindow::PositionControls@@#ifdef __OCPN__IOS__\n  w = std::min(w, GetClientSize().x)%SEMI%\n#endif\n  return w%SEMI%\n}\n\nvoid MayaraPpiWindow::PositionControls"
      "src/PpiWindow.cpp@@    if (allow_grow && !m_docked && !m_fs && x < kMinPicture) {@@#ifdef __OCPN__IOS__\n    allow_grow = false%SEMI%\n#endif\n    if (allow_grow && !m_docked && !m_fs && x < kMinPicture) {"
      # Draaien: radarvenster opnieuw indelen (staand boven, liggend rechts).
      "src/mayara_pi.cpp@@    // Follow OpenCPN in/out of full screen.\n    const bool fs = GetFullScreen()%SEMI%@@#ifdef __OCPN__IOS__\n    {\n      static bool s_landscape = false, s_known = false%SEMI%\n      const wxSize ds = wxDisplay(0u).GetClientArea().GetSize()%SEMI%\n      const bool landscape = ds.x > ds.y%SEMI%\n      if (s_known && landscape != s_landscape && m_windows_visible)\n        AutoLayoutWindows(/*reflow_ocpn=*/false)%SEMI%\n      s_landscape = landscape%SEMI%\n      s_known = true%SEMI%\n    }\n#endif\n    // Follow OpenCPN in/out of full screen.\n    const bool fs = GetFullScreen()%SEMI%"
      # Bij elk openen opnieuw indelen; de opgeslagen maat kan van de andere stand zijn.
      "src/mayara_pi.cpp@@        if (win) win->ShowWindow(true)%SEMI%\n  } else {@@        if (win) win->ShowWindow(true)%SEMI%\n#ifdef __OCPN__IOS__\n    AutoLayoutWindows(/*reflow_ocpn=*/false)%SEMI%\n#endif\n  } else {"
      # Radarvenster als vrij paneel voor de iOS-laag (window_fit.cpp): eigen plek, geen blad.
      "src/mayara_pi.cpp@@      win->SetFloatingHost(frame)%SEMI%@@      win->SetFloatingHost(frame)%SEMI%\n#ifdef __OCPN__IOS__\n      if (QWidget* q = frame->GetHandle()) q->setProperty(\"ocpnios_floating\", true)%SEMI%\n#endif"
      "src/mayara_pi.cpp@@#include <wx/utils.h>\n@@#include <wx/utils.h>\n#ifdef __OCPN__IOS__\n#include <QWidget>\n#endif\n"
      # Kaartoverlay: projectie zetten en OpenCPN's vertex-buffers losmaken, zoals bij weather_routing_pi.
      "src/mayara_pi.cpp@@  std::vector<OverlayItem> items = OverlayItems(canvasIndex)%SEMI%\n  if (items.empty()) return false%SEMI%\n\n  glEnable(GL_BLEND)%SEMI%@@  std::vector<OverlayItem> items = OverlayItems(canvasIndex)%SEMI%\n  if (items.empty()) return false%SEMI%\n\n#ifdef __OCPN__IOS__\n  ocpnios_glcompat_begin_overlay()%SEMI%\n  glBindBuffer(GL_ARRAY_BUFFER, 0)%SEMI%\n  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0)%SEMI%\n#endif\n  glEnable(GL_BLEND)%SEMI%"
      # Pictogram in de pluginlijst: lichte lijnen vielen weg op de witte lijst; grijs zoals iOS.
      "src/mayara_pi.cpp@@  m_panel_bitmap = RadarIcon(48)%SEMI%\n@@#ifdef __OCPN__IOS__\n  {\n    std::string svg(kRadarSvg)%SEMI%\n    for (size_t p%SEMI% (p = svg.find(\"#e8e8e8\")) != std::string::npos%SEMI%)\n      svg.replace(p, 7, \"#636366\")%SEMI%\n    wxBitmapBundle bb = wxBitmapBundle::FromSVG(svg.c_str(), wxSize(48, 48))%SEMI%\n    m_panel_bitmap = bb.IsOk() ? bb.GetBitmap(wxSize(48, 48)) : RadarIcon(48)%SEMI%\n  }\n#else\n  m_panel_bitmap = RadarIcon(48)%SEMI%\n#endif\n"
      # Geen mayara-server downloaden of starten op iOS (geen uitvoerbare bestanden).
      "src/MayaraServer.cpp@@#if defined(__APPLE__)\n  return \"universal-apple-darwin.tar.gz\"%SEMI%@@#if defined(__APPLE__) && !defined(__OCPN__IOS__)\n  return \"universal-apple-darwin.tar.gz\"%SEMI%"
    DEFINES PLUGIN_USE_SVG IXWEBSOCKET_USE_ZLIB
            "PLUGIN_VERSION_COMMIT=\"ios\"")
endif()

# o-charts_pi met stub voor de ontsleuteling (eigen bestand, zie daar).
include("${OCPNIOS_ROOT}/app/cmake/ios-ocharts.cmake")
