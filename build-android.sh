#!/usr/bin/env bash
# Build Zero Hour Reforged for Android (arm64-v8a) into a debug-signed APK, in one command. Runs on Linux,
# macOS, or Windows in Git Bash, with the Android SDK, its NDK and a JDK 17 or later installed:
#
#   ./build-android.sh                  fetch, configure, build libmain.so (Release), stage the overlay, make the APK
#   ./build-android.sh Debug            another configuration (Release|RelWithDebInfo|Debug)
#   ./build-android.sh clean            delete the build tree and start again
#
# Where things are found (each an override, empty is the default):
#   ANDROID_HOME (or ANDROID_SDK_ROOT)  the SDK; else the usual places of Android Studio's
#   ANDROID_NDK_HOME                    the NDK; else the newest in <SDK>/ndk
#   JAVA_HOME                           the JDK; else java on PATH
#   ZH_ANDROID_BUILD_DIR                the build tree; default build-android/ beside this file
#   ZH_ANDROID_APP_ID                   the package name; default io.github.olcayseygan.zerohourreforged
#   ZH_ANDROID_API                      the oldest Android it runs on; default 33 (Android 13: Bionic's
#                                       backtrace(), which the crash handler takes, arrived there)
#   ZH_HOST_BUILD_FINGERPRINT           the build machine's own build_fingerprint; else a native build's
#
# The result is <build>/ZeroHourReforged.apk, and <build>/overlay is the fork's data, which goes on the
# phone beside the game's own files (GeneralsMD/Android/app/src/main/java/.../ZeroHourActivity.java has
# the folders). No game data is in the APK. A match plays with the twin-thumb touch controls
# (GameClient/TouchControls.cpp), or a mouse and keyboard (Bluetooth, USB or DeX).

set -euo pipefail

ROOT=$(cd "$(dirname "$0")" && pwd)
SRC="$ROOT/GeneralsMD/Code"
fail() { echo "[android] ERROR: $1" >&2; exit 1; }
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }
# Windows' own programs (cmake, the NDK's clang, java) want C:/ paths, not Git Bash's /c/.
native() { if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }
exe=; case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) exe=.exe ;; esac
# and the other way: C:\ paths from the environment as Git Bash's own, so a ':' cannot split PATH
posix() { if [ -n "$1" ] && command -v cygpath >/dev/null 2>&1; then cygpath -u "$1"; else printf '%s\n' "$1"; fi; }
for var in ANDROID_HOME ANDROID_SDK_ROOT ANDROID_NDK_HOME JAVA_HOME ZH_ANDROID_BUILD_DIR ZH_HOST_BUILD_FINGERPRINT; do
  if [ -n "${!var:-}" ]; then export "$var=$(posix "${!var}")"; fi
done

if [ -e "$ROOT/build.local.sh" ]; then . "$ROOT/build.local.sh"; fi

BUILD="${ZH_ANDROID_BUILD_DIR:-$ROOT/build-android}"
APP_ID="${ZH_ANDROID_APP_ID:-io.github.olcayseygan.zerohourreforged}"
API="${ZH_ANDROID_API:-33}"
COMPILE_SDK=35
CONFIG="${1:-Release}"
if [ "$(lower "$CONFIG")" = clean ]; then
  echo "[android] removing $BUILD"
  rm -rf "$BUILD"
  CONFIG="${2:-Release}"
fi

# --- the SDK, the NDK, a JDK, cmake and ninja ---
SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
for try in "${LOCALAPPDATA:-}/Android/Sdk" "$HOME/Android/Sdk" "$HOME/Library/Android/sdk" /c/Android/Sdk; do
  if [ -z "$SDK" ] && [ -d "$try/platforms" ]; then SDK="$try"; fi
done
[ -n "$SDK" ] && [ -d "$SDK" ] || fail "no Android SDK: set ANDROID_HOME (tools/android-setup.ps1 in the workspace installs one)."
SDK=$(cd "$SDK" && pwd)
NDK="${ANDROID_NDK_HOME:-}"
if [ -z "$NDK" ] && [ -d "$SDK/ndk" ]; then
  NDK=$(ls -d "$SDK"/ndk/*/ 2>/dev/null | sort -V | tail -n 1)
fi
NDK="${NDK%/}"
[ -n "$NDK" ] && [ -e "$NDK/build/cmake/android.toolchain.cmake" ] || fail "no NDK in $SDK/ndk: sdkmanager \"ndk;27.2.12479018\"."
NDK_VERSION=$(sed -n 's/^Pkg.Revision *= *//p' "$NDK/source.properties" | tr -d '\r')
[ -d "$SDK/platforms/android-$COMPILE_SDK" ] || fail "no platforms;android-$COMPILE_SDK in $SDK: sdkmanager \"platforms;android-$COMPILE_SDK\"."
if [ -n "${JAVA_HOME:-}" ]; then export PATH="$JAVA_HOME/bin:$PATH"; fi
command -v "java$exe" >/dev/null 2>&1 || fail "no java: install a JDK 17 or later and set JAVA_HOME."

CMAKE=$(command -v cmake 2>/dev/null || true)
NINJA=$(command -v ninja 2>/dev/null || true)
for dir in $(ls -d "$SDK"/cmake/*/bin 2>/dev/null | sort -V -r) \
    "/c/Program Files/Microsoft Visual Studio/2022/"{Community,Professional,Enterprise,BuildTools}"/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin"; do
  if [ -z "$CMAKE" ] && [ -x "$dir/cmake$exe" ]; then CMAKE="$dir/cmake$exe"; fi
  if [ -z "$NINJA" ] && [ -x "$dir/ninja$exe" ]; then NINJA="$dir/ninja$exe"; fi
  if [ -z "$NINJA" ] && [ -x "$dir/../../Ninja/ninja$exe" ]; then NINJA="$dir/../../Ninja/ninja$exe"; fi
done
[ -n "$CMAKE" ] || fail "no cmake on PATH, in $SDK/cmake or under Visual Studio 2022."
[ -n "$NINJA" ] || fail "no ninja on PATH, in $SDK/cmake or under Visual Studio 2022."

echo "[android] sdk:    $SDK"
echo "[android] ndk:    $NDK ($NDK_VERSION)"
echo "[android] cmake:  $CMAKE"
echo "[android] config: $CONFIG, arm64-v8a, android-$API, package $APP_ID"
echo "[android] tree:   $BUILD"

# --- third-party sources, as for Linux; a phone takes no upscaled art ---
"$SRC/Tools/vendor.sh" --no-art || fail "fetching the third-party sources failed."

# --- build_fingerprint for the build machine: a cross build cannot run its own ---
FINGERPRINT="${ZH_HOST_BUILD_FINGERPRINT:-}"
for try in "$ROOT/build64/Release/build_fingerprint.exe" "$ROOT/build64/RelWithDebInfo/build_fingerprint.exe" \
    "$ROOT/build64/Debug/build_fingerprint.exe" "$ROOT/build-linux/build_fingerprint" "$ROOT/build-mac/build_fingerprint" \
    "$BUILD/host/build_fingerprint"; do
  if [ -z "$FINGERPRINT" ] && [ -x "$try" ]; then FINGERPRINT="$try"; fi
done
if [ -z "$FINGERPRINT" ] && [ -z "$exe" ] && command -v c++ >/dev/null 2>&1; then
  mkdir -p "$BUILD/host"
  c++ -O2 -std=c++17 "$SRC/Tools/fingerprint/build_fingerprint.cpp" -o "$BUILD/host/build_fingerprint" \
    || fail "cannot build build_fingerprint for this machine."
  FINGERPRINT="$BUILD/host/build_fingerprint"
fi
[ -n "$FINGERPRINT" ] || fail "no build_fingerprint for this machine: run build.bat once (it makes build64/Release/build_fingerprint.exe), or set ZH_HOST_BUILD_FINGERPRINT."

# --- configure and build libmain.so ---
mkdir -p "$BUILD"
cached=
if [ -e "$BUILD/cmake/CMakeCache.txt" ]; then
  cached=$(sed -n 's/^CMAKE_BUILD_TYPE:[^=]*=\(.*\)$/\1/p' "$BUILD/cmake/CMakeCache.txt" | tr -d '\r' | head -n 1)
fi
if [ ! -e "$BUILD/cmake/build.ninja" ] || [ "$cached" != "$CONFIG" ]; then
  echo "[android] configuring"
  "$CMAKE" -S "$(native "$SRC")" -B "$(native "$BUILD/cmake")" -G Ninja \
    -DCMAKE_MAKE_PROGRAM="$(native "$NINJA")" \
    -DCMAKE_TOOLCHAIN_FILE="$(native "$NDK/build/cmake/android.toolchain.cmake")" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM="android-$API" -DANDROID_STL=c++_static \
    -DCMAKE_BUILD_TYPE="$CONFIG" \
    -DZH_HOST_BUILD_FINGERPRINT="$(native "$FINGERPRINT")" || fail "configure failed."
fi
echo "[android] building libmain.so"
if ! "$CMAKE" --build "$(native "$BUILD/cmake")" --target generals 2>&1 | tee "$BUILD/build.log"; then
  echo "[android] first errors (whole log: $BUILD/build.log):" >&2
  grep -m 25 -E "error:|undefined (reference|symbol)|FAILED:" "$BUILD/build.log" >&2 || true
  fail "build failed."
fi
[ -e "$BUILD/cmake/libmain.so" ] || fail "the build made no libmain.so."

# --- the fork's data, as a Linux package carries it, without the art ---
"$SRC/Tools/stage-overlay.sh" "$SRC/Data" "" "$BUILD/overlay" || fail "staging the overlay failed."

# --- the APK: SDL3's own android-project (its Java, Gradle wrapper and icons) with our app module over it ---
project="$BUILD/android-project"
rm -rf "$project"
cp -R "$SRC/Libraries/Source/SDL3/android-project" "$project"
[ -e "$project/app/src/main/java/org/libsdl/app/SDLActivity.java" ] && [ -e "$project/gradlew" ] \
  || fail "SDL3's android-project has no SDLActivity.java or gradlew: is Libraries/Source/SDL3 the whole repository?"
rm -rf "$project/app/jni" "$project/app/build.gradle" "$project/app/src/main/AndroidManifest.xml"
cp -R "$ROOT/GeneralsMD/Android/app/." "$project/app/"
mkdir -p "$project/app/src/main/jniLibs/arm64-v8a"
# Stripped for the APK; the unstripped one stays in the build tree for reading a crash's addresses.
strip_tool=$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/llvm-strip"$exe" 2>/dev/null | head -n 1)
[ -n "$strip_tool" ] || fail "no llvm-strip in $NDK."
"$strip_tool" --strip-debug -o "$project/app/src/main/jniLibs/arm64-v8a/libmain.so" "$BUILD/cmake/libmain.so"
printf 'sdk.dir=%s\n' "$(native "$SDK")" > "$project/local.properties"
chmod +x "$project/gradlew"
echo "[android] packing the APK (Gradle; its first run downloads Gradle and the Android plugin)"
( cd "$project" && ./gradlew --no-daemon assembleDebug \
    -PzhApplicationId="$APP_ID" -PzhMinSdk="$API" -PzhCompileSdk="$COMPILE_SDK" -PzhNdkVersion="$NDK_VERSION" ) \
  || fail "Gradle failed."
apk=$(ls "$project"/app/build/outputs/apk/debug/*.apk 2>/dev/null | head -n 1)
[ -n "$apk" ] || fail "Gradle made no APK."
cp -f "$apk" "$BUILD/ZeroHourReforged.apk"
echo "[android] done: $BUILD/ZeroHourReforged.apk ($(du -h "$BUILD/ZeroHourReforged.apk" | cut -f1))"
echo "[android] On the phone, in /sdcard/Android/data/$APP_ID/files/: Zero Hour's *.big, the original Generals'"
echo "[android] *.big in ZH_Generals/, and $BUILD/overlay as overlay/."
