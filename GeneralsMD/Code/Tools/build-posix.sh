#!/usr/bin/env bash
#	Copyright 2026 İlyas Akın
#	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
#
#	This program is free software: you can redistribute it and/or modify
#	it under the terms of the GNU General Public License as published by
#	the Free Software Foundation, either version 3 of the License, or
#	(at your option) any later version.
#
#	This program is distributed in the hope that it will be useful,
#	but WITHOUT ANY WARRANTY; without even the implied warranty of
#	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#	GNU General Public License for more details.
#
#	You should have received a copy of the GNU General Public License
#	along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
# The build behind build-macos.sh and build-linux.sh at the repository root, which are the commands to
# run; this is the POSIX half of build.bat, with the same arguments after the platform:
#
#   build-posix.sh <macos|linux> [clean] [Release|RelWithDebInfo|Debug] [test|<target>]
#
# From a fresh clone it checks the toolchain and names what to install when something is missing,
# fetches the third-party sources EA stripped and the fork's own art (vendor.sh), configures, builds,
# runs ctest when asked, and stages a game that runs:
#
#   macOS   build-mac/Zero Hour Reforged.app (the macos_app target)
#   Linux   build-linux/ZeroHourReforged/, the layout of the Linux package: bin/generals, and the staged
#           overlay at share/zero-hour-reforged/overlay, a link into the build tree
#
# Either one finds the player's Zero Hour by itself, or asks for its folder on the first start. The
# *.big stay where the install has them.
#
# The knobs below are overrides and every one of them empty is the supported path. A machine that
# does need one puts its own lines in build.local.sh at the repository root, which is git-ignored and
# read right after these defaults, rather than editing a tracked file.

set -euo pipefail

CMAKE=
GENERATOR=Ninja
DEFAULT_CONFIG=Release
BUILD=

PLATFORM="${1:-}"
[ $# -eq 0 ] || shift
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)

fail() { echo "[build] ERROR: $1" >&2; exit 1; }
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }
# cmake --build, its output kept in $BUILD/build.log. On failure the first compiler errors are printed
# again right above "build failed.", where a pasted report's last lines will catch them: issue 298 came
# in with only ninja's "subcommand failed" and nothing to go on.
build() {
  if "$CMAKE" --build "$BUILD" "$@" 2>&1 | tee "$BUILD/build.log"; then return 0; fi
  echo "[build] first errors (whole log: $BUILD/build.log):" >&2
  grep -m 25 -E "error:|error [A-Z]+[0-9]+|undefined reference|FAILED:" "$BUILD/build.log" >&2 || true
  fail "build failed."
}

case "$PLATFORM" in
  macos) [ "$(uname -s)" = Darwin ] || fail "build-macos.sh builds on macOS; on Linux run build-linux.sh." ;;
  linux) [ "$(uname -s)" = Linux ] || fail "build-linux.sh builds on Linux; on macOS run build-macos.sh." ;;
  *) fail "usage: $0 <macos|linux> [clean] [Release|RelWithDebInfo|Debug] [test|<target>]" ;;
esac

if [ -e "$ROOT/build.local.sh" ]; then
  echo "[build] reading build.local.sh"
  # shellcheck source=/dev/null
  . "$ROOT/build.local.sh"
fi

SRC="$ROOT/GeneralsMD/Code"
if [ "$PLATFORM" = macos ]; then : "${BUILD:=$ROOT/build-mac}"; else : "${BUILD:=$ROOT/build-linux}"; fi

CONFIG="${1:-}"
ARG2="${2:-}"
if [ "$(lower "$CONFIG")" = clean ]; then
  echo "[build] removing $BUILD"
  rm -rf "$BUILD"
  CONFIG="$ARG2"
  ARG2="${3:-}"
fi
[ -n "$CONFIG" ] || CONFIG="$DEFAULT_CONFIG"

# Use a bounded automatic worker count unless the caller selects one. ctest stays serial unless the
# caller asks for more (a number, or auto): it has always run one test at a time.
. "$SRC/Tools/build-jobs.sh"
BUILD_JOBS=$(zh_resolve_build_jobs "${ZH_BUILD_JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-auto}}") || exit 2
TEST_JOBS=$(zh_resolve_test_jobs "${ZH_TEST_JOBS:-${CTEST_PARALLEL_LEVEL:-1}}" "$BUILD_JOBS") || exit 2
export ZH_BUILD_JOBS="$BUILD_JOBS" CMAKE_BUILD_PARALLEL_LEVEL="$BUILD_JOBS"
export ZH_TEST_JOBS="$TEST_JOBS" CTEST_PARALLEL_LEVEL="$TEST_JOBS"

RUNTESTS=
TARGET=
if [ "$(lower "$ARG2")" = test ]; then
  RUNTESTS=1
elif [ -n "$ARG2" ]; then
  TARGET="$ARG2"
fi

# --- the toolchain. cmake's own failure ("No CMAKE_CXX_COMPILER could be found", "could not find X11
# or Wayland development libraries") sends people looking in the wrong place, so what is missing is
# named here, with the command that installs it. ---
missing=
need() { for tool in "$@"; do command -v "$tool" >/dev/null 2>&1 || missing="$missing $tool"; done; }

if [ "$PLATFORM" = macos ]; then
  xcode-select -p >/dev/null 2>&1 || fail "the Xcode command line tools are not installed. Run: xcode-select --install"
  need git curl unzip tar make ninja
  [ -n "$CMAKE" ] || command -v cmake >/dev/null 2>&1 || [ -x /Applications/CMake.app/Contents/bin/cmake ] \
    || missing="$missing cmake"
  [ -z "$missing" ] || fail "missing:$missing
[build]        Install them with Homebrew (https://brew.sh): brew install cmake ninja"
  # Xcode 26's command line tools can leave an old usr/include/c++/v1 that hides the SDK's, and every
  # file then stops on "'string' file not found" 90% into the build. Caught here in a second instead.
  printf '#include <string>\nint main() {}\n' | c++ -x c++ -fsyntax-only - >/dev/null 2>&1 \
    || fail "the C++ compiler cannot find <string>, a known Xcode 26 command line tools fault.
[build]        Move the stale headers aside and run this again:
[build]          sudo mv /Library/Developer/CommandLineTools/usr/include/c++/v1 ~/clt-c++-v1.backup
[build]        If that folder is not there, reinstall the tools: sudo rm -rf /Library/Developer/CommandLineTools && xcode-select --install"
else
  need cc c++ git curl unzip tar xz make ninja pkg-config
  [ -n "$CMAKE" ] || need cmake
  # GNU ld cannot link the engine's cyclic static libraries; CMakeLists.txt picks LLD, else mold.
  command -v ld.lld >/dev/null 2>&1 || command -v ld.mold >/dev/null 2>&1 || command -v mold >/dev/null 2>&1 \
    || missing="$missing lld"
  # Tools/widechar_check.py reads the engine as POSIX compiles it through unifdef.
  [ -z "$RUNTESTS" ] || need unifdef
  # The X11, Wayland, EGL, DRM and Vulkan headers are SDL3's (the list Tools/linux-check.sh builds with);
  # fontconfig is the glyph rasteriser's.
  if command -v pkg-config >/dev/null 2>&1; then
    for module in x11 xext xcursor xi xfixes xrandr xscrnsaver xtst wayland-client xkbcommon egl libdrm gbm vulkan fontconfig; do
      pkg-config --exists "$module" || missing="$missing $module"
    done
  fi
  if [ -n "$missing" ]; then
    apt="sudo apt-get install cmake ninja-build g++ git curl unzip xz-utils make pkg-config python3 libx11-dev libxext-dev libxcursor-dev libxi-dev libxfixes-dev libxrandr-dev libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev wayland-protocols libegl-dev libdrm-dev libgbm-dev libvulkan-dev libfontconfig-dev lld unifdef"
    dnf="sudo dnf install cmake ninja-build gcc-c++ git curl unzip xz make pkgconf-pkg-config python3 libX11-devel libXext-devel libXcursor-devel libXi-devel libXfixes-devel libXrandr-devel libXScrnSaver-devel libXtst-devel wayland-devel libxkbcommon-devel wayland-protocols-devel mesa-libEGL-devel libdrm-devel mesa-libgbm-devel vulkan-loader-devel fontconfig-devel lld unifdef"
    pacman="sudo pacman -S --needed cmake ninja gcc git curl unzip xz make pkgconf python libx11 libxext libxcursor libxi libxfixes libxrandr libxss libxtst wayland libxkbcommon wayland-protocols mesa libdrm vulkan-icd-loader vulkan-headers fontconfig lld unifdef"
    distro=$( (. /etc/os-release 2>/dev/null && echo "${ID:-} ${ID_LIKE:-}") || true)
    case " $distro " in
      *" debian "*|*" ubuntu "*) how="$apt" ;;
      *" fedora "*|*" rhel "*) how="$dnf" ;;
      *" arch "*) how="$pacman" ;;
      *) how="Debian or Ubuntu: $apt
[build]        Fedora: $dnf
[build]        Arch: $pacman" ;;
    esac
    fail "missing:$missing
[build]        $how"
  fi
fi

# --- locate cmake: the override, then PATH, then where the macOS installers put it ---
if [ -n "$CMAKE" ] && [ ! -x "$CMAKE" ]; then
  fail "CMAKE is set to \"$CMAKE\" (build.local.sh, or the top of this file), but that file does not exist."
fi
[ -n "$CMAKE" ] || CMAKE=$(command -v cmake 2>/dev/null || true)
for try in /Applications/CMake.app/Contents/bin/cmake /opt/homebrew/bin/cmake /usr/local/bin/cmake; do
  if [ -z "$CMAKE" ] && [ -x "$try" ]; then CMAKE="$try"; fi
done
[ -n "$CMAKE" ] || fail "cmake not found."

echo "[build] cmake:  $CMAKE"
echo "[build] config: $CONFIG"
echo "[build] tree:   $BUILD ($GENERATOR)"

# --- third-party sources the repository does not carry and the upscaled art. Fetches whatever is
# missing and is a no-op once it is there. ---
"$SRC/Tools/vendor.sh" || fail "fetching the third-party sources failed."

# --- configure ---
# Ninja is single-config, so unlike build.bat the configuration is baked in at configure time and
# --config is ignored at build time. Switching from Release to Debug in an existing tree therefore has
# to configure again, or it silently rebuilds the configuration that is already there.
cached_config=
if [ -e "$BUILD/CMakeCache.txt" ]; then
  cached_config=$(sed -n 's/^CMAKE_BUILD_TYPE:[^=]*=\(.*\)$/\1/p' "$BUILD/CMakeCache.txt" | head -n 1)
fi
if [ ! -e "$BUILD/CMakeCache.txt" ] || [ ! -e "$BUILD/build.ninja" ] || [ "$cached_config" != "$CONFIG" ]; then
  echo "[build] configuring $SRC -> $BUILD"
  "$CMAKE" -S "$SRC" -B "$BUILD" -G "$GENERATOR" -DCMAKE_BUILD_TYPE="$CONFIG" || fail "configure failed."
fi

# --- build ---
if [ -n "$TARGET" ]; then
  echo "[build] building target $TARGET"
  build --target "$TARGET"
  echo "[build] done: $TARGET in $BUILD"
  exit 0
fi
# Without test, only what the staging below takes: the game and its overlay. A test binary that does
# not compile on somebody's toolchain then cannot stop them getting a game; test builds everything.
if [ -n "$RUNTESTS" ]; then
  build
else
  build --target generals zh_overlay
fi

# --- tests ---
if [ -n "$RUNTESTS" ]; then
  # ctest lives beside cmake, and the copy on PATH need not be the same one when cmake came from
  # the override or from CMake.app.
  CTEST="$(dirname "$CMAKE")/ctest"
  [ -x "$CTEST" ] || CTEST=$(command -v ctest 2>/dev/null || true)
  [ -n "$CTEST" ] || fail "ctest not found beside $CMAKE or on PATH."
  echo "[build] running $CTEST"
  "$CTEST" --test-dir "$BUILD" --output-on-failure || fail "tests failed."
fi

# --- the game, staged where it runs ---
if [ "$PLATFORM" = macos ]; then
  "$CMAKE" --build "$BUILD" --target macos_app || fail "the app bundle failed."
  echo "[build] done: open \"$BUILD/Zero Hour Reforged.app\""
else
  package="$BUILD/ZeroHourReforged"
  rm -rf "$package"
  mkdir -p "$package/bin" "$package/share/zero-hour-reforged"
  # Generals' icon and add-to-menu.sh, which puts the folder in the app menu with it
  for size in 48 128; do
    mkdir -p "$package/share/icons/hicolor/${size}x${size}/apps"
    python3 "$SRC/Tools/generals-icon.py" png "$SRC/Main/Generals.ico" \
      "$package/share/icons/hicolor/${size}x${size}/apps/zero-hour-reforged.png" $size || fail "cannot make the icon."
  done
  cp "$SRC/Tools/linux-menu-entry.sh" "$package/add-to-menu.sh"
  cp "$BUILD/generals" "$package/bin/generals"
  # a copy, not a link into the build tree, so the folder runs from wherever it is moved
  cp -R "$BUILD/overlay" "$package/share/zero-hour-reforged/overlay"
  echo "[build] done: run $package/bin/generals"
fi
echo "[build] It finds your Zero Hour in the usual places, or asks for its folder on the first start: the one"
echo "[build] holding INIZH.big, with the original Generals in ZH_Generals inside it or beside it."
echo "[build] Nothing is copied: the game reads the *.big where your install keeps them."
