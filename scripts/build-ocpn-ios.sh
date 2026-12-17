#!/usr/bin/env bash
# Bouwt OpenCPN voor iOS met app/CMakeLists.txt.
#
# Gebruik: scripts/build-ocpn-ios.sh [sim|device|device-release] [configure|build|all] [-- extra ninja-args]
#
# device-release: Release-bouw voor verspreiding (TestFlight) in build/device-release; gebruikt
# de afhankelijkheden van build/device/deps-install (die zijn al Release).
#
# Maakt build/<doel>/ocpn-src: symlinks naar alles in upstream/OpenCPN, behalve
# CMakeLists.txt (dat wijst naar app/CMakeLists.txt). Bouwmap: build/<doel>/ocpn.
# Vereist: scripts/build-wxqt-ios.sh <doel> en scripts/build-deps-ios.sh <doel>.
# Omgeving: QT_ROOT (standaard ~/Qt/6.12.0).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TARGET="${1:-sim}"
STEP="${2:-all}"
shift $(( $# >= 2 ? 2 : $# ))
[ "${1:-}" = "--" ] && shift
QT_ROOT="${QT_ROOT:-$HOME/Qt/6.12.0}"
BUILD_TYPE=Debug
DEPS_TARGET="$TARGET"
case "$TARGET" in
  sim) QT_KIT="$QT_ROOT/ios_simulator_arm64" ;;
  device) QT_KIT="$QT_ROOT/ios_device" ;;
  device-release) QT_KIT="$QT_ROOT/ios_device"; BUILD_TYPE=Release; DEPS_TARGET=device ;;
  *) echo "onbekend doel: $TARGET" >&2; exit 1 ;;
esac
# Eigen bundel-ID-voorvoegsel (iedere ontwikkelaar heeft een eigen ID nodig), bijv.
# OCPNIOS_BUNDLE_PREFIX=nl.voorbeeld.opencpnios. Standaard: local.opencpnios.
BUNDLE_ARG=()
[ -n "${OCPNIOS_BUNDLE_PREFIX:-}" ] && BUNDLE_ARG=(-DOCPNIOS_BUNDLE_PREFIX="$OCPNIOS_BUNDLE_PREFIX")
# OCPNIOS_APP_ID / OCPNIOS_APP_NAME: laatste deel van de bundel-ID en naam op het beginscherm
# (standaard opencpn / OpenCPN). Met een andere ID staat een tweede app naast de gewone, bijv.
# OCPNIOS_APP_ID=opencpnmaster OCPNIOS_APP_NAME="OpenCPN master" voor de hoofdreeks.
[ -n "${OCPNIOS_APP_ID:-}" ] && BUNDLE_ARG+=(-DOCPNIOS_APP_ID="$OCPNIOS_APP_ID")
[ -n "${OCPNIOS_APP_NAME:-}" ] && BUNDLE_ARG+=(-DOCPNIOS_APP_NAME="$OCPNIOS_APP_NAME")
# OCPNIOS_BUILD_NUMBER: CFBundleVersion, per TestFlight-upload hoger (standaard 1).
[ -n "${OCPNIOS_BUILD_NUMBER:-}" ] && BUNDLE_ARG+=(-DOCPNIOS_BUILD_NUMBER="$OCPNIOS_BUILD_NUMBER")
# OCPNIOS_CRASH_CONTAINER: iCloud-container voor automatische crashrapporten (docs/crashrapporten.md),
# of "geen" om hem weer leeg te maken. De handtekening moet dan het iCloud-recht hebben.
[ -n "${OCPNIOS_CRASH_CONTAINER:-}" ] && BUNDLE_ARG+=(-DOCPNIOS_CRASH_CONTAINER="${OCPNIOS_CRASH_CONTAINER/#geen/}")

# OCPNIOS_OCPN_SRC: andere OpenCPN-bron (bijv. upstream/OpenCPN-master voor de hoofdreeks);
# OCPNIOS_BUILD_SUFFIX: achtervoegsel voor bron- en bouwmap (bijv. "-master"), zodat die
# build de gewone niet raakt.
UPSRC="${OCPNIOS_OCPN_SRC:-$ROOT/upstream/OpenCPN}"
FARM="$ROOT/build/$TARGET/ocpn-src${OCPNIOS_BUILD_SUFFIX:-}"
BLD="$ROOT/build/$TARGET/ocpn${OCPNIOS_BUILD_SUFFIX:-}"
[ -d "$UPSRC/gui" ] || { echo "$UPSRC ontbreekt" >&2; exit 1; }

# Teksten van de iOS-laag zonder vertaling (B-26): melden, de bouw gaat door.
if ! python3 "$ROOT/scripts/ios-po.py" --check >"$ROOT/build/logs/ios-po-check.log" 2>&1; then
  echo "LET OP: vertalingen van de iOS-laag ontbreken of zijn niet bij, zie build/logs/ios-po-check.log" >&2
  echo "        (python3 scripts/ios-po.py, vertalingen in app/i18n/terms.tsv)" >&2
fi

# ccache (optioneel): cache in build/ccache, niet in de repo. Max. grootte staat in
# build/ccache/ccache.conf (ccache -M 20G). Geldt pas na een nieuwe configure (stap all).
LAUNCHER_ARG=()
if command -v ccache >/dev/null 2>&1 && [ "${OCPNIOS_NO_CCACHE:-}" != 1 ]; then
  export CCACHE_DIR="${CCACHE_DIR:-$ROOT/build/ccache}"
  export CCACHE_BASEDIR="${CCACHE_BASEDIR:-$ROOT}"
  LAUNCHER_ARG=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

make_farm() {
  mkdir -p "$FARM"
  local e name
  for e in "$UPSRC"/* "$UPSRC"/.[!.]*; do
    [ -e "$e" ] || continue
    name="$(basename "$e")"
    [ "$name" = "CMakeLists.txt" ] && continue
    [ "$name" = ".git" ] && continue
    ln -sfn "$e" "$FARM/$name"
  done
  ln -sfn "$ROOT/app/CMakeLists.txt" "$FARM/CMakeLists.txt"
}

copy_fetched() {
  # OpenCPN haalt shapelib en rapidjson anders zelf op (FetchContent) en patcht ze daarna.
  # We geven verse kopieën uit upstream/ mee, zodat de patches upstream/ niet raken.
  local SRCS="$ROOT/build/$TARGET/fetched-src" n
  mkdir -p "$SRCS"
  for n in shapelib rapidjson; do
    [ -d "$ROOT/upstream/$n" ] || { echo "upstream/$n ontbreekt (fetch-upstream.sh $n)" >&2; exit 1; }
    rm -rf "${SRCS:?}/$n"
    rsync -a --exclude .git "$ROOT/upstream/$n/" "$SRCS/$n/"
  done
}

# device-release: met regelinformatie (-g), zodat na het bouwen een dSYM gemaakt kan worden.
# Zonder dSYM bleven de crashlogs van TestFlight onleesbaar in Xcode Organizer (crashes van
# 2 dec 2026, build 13.1.1). De optimalisatie blijft -O3.
DEBUGINFO_ARG=()
[ "$TARGET" = device-release ] && DEBUGINFO_ARG=(
  -DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG -g"
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG -g"
  -DCMAKE_OBJC_FLAGS_RELEASE="-O3 -DNDEBUG -g"
  -DCMAKE_OBJCXX_FLAGS_RELEASE="-O3 -DNDEBUG -g")

# dSYM naast de app (build/device-release/ocpn/opencpn.app.dSYM), daarna de debugverwijzingen
# uit de binary (strip -S: geen paden van de bouwmachine in de app; de UUID blijft gelijk).
# Alleen als de binary nog debugverwijzingen (OSO) heeft: na een build zonder nieuwe link is hij
# al gestript, en dsymutil zou dan een lege dSYM met dezelfde UUID maken. De bestaande blijft dan.
# package-testflight.sh neemt de dSYM mee in het archief en de upload.
make_dsym() {
  local app="$BLD/opencpn.app" dsym="$BLD/opencpn.app.dSYM" oso
  [ -f "$app/opencpn" ] || return 0
  oso=$(xcrun nm -ap "$app/opencpn" | awk '/ OSO /{n++} END{print n+0}')
  if [ "$oso" -eq 0 ]; then
    echo "dSYM: binary zonder debugverwijzingen (al gestript of zonder -g); $dsym niet vernieuwd" >&2
    return 0
  fi
  rm -rf "$dsym"
  xcrun dsymutil "$app/opencpn" -o "$dsym" || return 1
  xcrun strip -S "$app/opencpn" || return 1
  echo "dSYM: $dsym ($(xcrun dwarfdump --uuid "$dsym" | awk '{print $2}'))" >&2
}

configure() {
  make_farm
  copy_fetched
  # gpatch-vervanger (git apply) voor OpenCPN's PatchFile.cmake, zie scripts/tools/gpatch
  export PATH="$ROOT/scripts/tools:$PATH"
  "$QT_KIT/bin/qt-cmake" -S "$FARM" -B "$BLD" -G Ninja \
    -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
    -DFETCHCONTENT_SOURCE_DIR_SHAPELIB_SRC="$ROOT/build/$TARGET/fetched-src/shapelib" \
    -DFETCHCONTENT_SOURCE_DIR_RAPIDJSON_SRC="$ROOT/build/$TARGET/fetched-src/rapidjson" \
    ${OCPNIOS_JSON_SRC:+-DFETCHCONTENT_SOURCE_DIR_JSON="$OCPNIOS_JSON_SRC"} \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    ${DEBUGINFO_ARG[@]+"${DEBUGINFO_ARG[@]}"} \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
    -DOCPNIOS_ROOT="$ROOT" \
    -DOCPNIOS_DEPS="$ROOT/build/$DEPS_TARGET/deps-install" \
    -DwxWidgets_DIR="$ROOT/build/$TARGET/wxqt-install/lib/cmake/wxWidgets-3.3" \
    ${BUNDLE_ARG[@]+"${BUNDLE_ARG[@]}"} \
    ${LAUNCHER_ARG[@]+"${LAUNCHER_ARG[@]}"}
}

build() {
  # De Mac wordt door meerdere sessies gedeeld (CLAUDE.md, "De Mac delen"): zoveel taken als er
  # kernen vrij zijn (kernen min de load van de laatste minuut), tussen 4 en kernen min 2, en de
  # laagste prioriteit. Een eigen -jN na "--" gaat voor; nice op nice blijft 19.
  local cores load n a
  cores=$(sysctl -n hw.ncpu 2>/dev/null || echo 8)
  load=$(sysctl -n vm.loadavg 2>/dev/null | awk '{printf "%d", $2}' || echo 0)
  n=$((cores - ${load:-0}))
  [ "$n" -gt $((cores - 2)) ] && n=$((cores - 2))
  [ "$n" -lt 4 ] && n=4
  echo "bouwen met -j$n (kernen $cores, load ${load:-?})" >&2
  local jobs=("-j$n")
  for a in "$@"; do case "$a" in -j*) jobs=() ;; esac; done
  nice -n 19 cmake --build "$BLD" -- -k 0 ${jobs[@]+"${jobs[@]}"} "$@" || return 1
  if [ "$TARGET" = device-release ]; then
    make_dsym || return 1
  fi
}

case "$STEP" in
  configure) configure ;;
  build) build "$@" ;;
  all) configure; build "$@" ;;
  *) echo "onbekende stap: $STEP" >&2; exit 1 ;;
esac
