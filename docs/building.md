# Building from Source

Each platform builds from a fresh clone with one command. It fetches what EA stripped and what GitHub
will not hold, configures, builds Release and leaves a game you can start.

```console
build.bat                    :: Release
build.bat Debug              :: another configuration (Release, RelWithDebInfo, Debug)
build.bat Release test       :: and run ctest
build.bat Release generals   :: just the game
build.bat clean              :: throw the build tree away first
```

All four build scripts take the same arguments. The codebase is 64-bit only (`-A Win32` is a configure error).

## Windows

Double-click `build.bat` (or run it from a terminal). On a fresh clone it finds CMake, fetches what EA
stripped, configures, builds, and copies the executable, the five FFmpeg DLLs and the fork's own data
(`Data/INI`, `Data/Cursors`, the translations and the rest) into `GeneralsMD/Run/`. Start the game
there: `GeneralsMD\Run\generals.exe`.

The game files are your own Zero Hour's, and the exe finds them as the Mac and Linux versions do
(`Main/InstallRoot.h`): in every Steam library, the folder Zero Hour registered (retail, First Decade,
the EA app), and the EA, Origin and GOG folders under Program Files. Found nowhere, it asks for the
folder once and remembers it in the registry (`HKEY_CURRENT_USER`). `-root "<Zero Hour folder>"` names
it outright. Every file `GeneralsMD/Run/` has wins over the install's: the two are the roots every relative
read searches, `Run/` first (`WWLib/fileroots.h`), and neither is ever written.

**Prerequisites:**
- Visual Studio 2022 with the **Desktop development with C++** workload (includes ATL, which `PreRTS.h` needs; Build Tools installs need `Microsoft.VisualStudio.Component.VC.ATL`).
- For Windows ARM64 cross-builds from x64: add the ARM64 build tools and run `windows-ci.ps1 -Platform ARM64` (outputs to `build-arm64`).
- To run the game and its tests: the DirectX End-User Runtime (June 2010) for `d3dx9_43.dll` (`directx_Jun2010_redist.exe`; winget's `Microsoft.DirectX` does not install it).
- A Zero Hour install: Steam's, the EA app's, retail or First Decade. Its base Generals goes where the game always looked for it (its `ZH_Generals` folder, a `Command & Conquer Generals` folder beside it, or the registered Generals folder). Copying the `*.big` files into `GeneralsMD/Run/` still works, and then that copy is used.

**Vendored dependencies:** `build.bat` fetches zlib 1.1.4, LZH-Light 1.0, a minimal DirectX 8 SDK, the
GameSpy SDK, and this fork's upscaled art from the `art-latest` release (verified against `art.json`
sha256). STLport, the 3ds Max 4 SDK, NVASM, SafeDisc, Miles and Bink SDKs are not needed — sound and
video are compiled in over XAudio2 and FFmpeg.

**Local overrides and CI:** Put machine-specific `set` lines in `build.local.bat` beside `build.bat`
(git-ignored). `windows-ci.ps1` runs the full Windows check: build, ctest, GPU tests in the desktop
session, and replay CRCs.

**Manual CMake steps:**

```console
cmake -S GeneralsMD/Code -B build64 -G "Visual Studio 17 2022" -A x64
cmake --build build64 --config Release
ctest --test-dir build64 -C Release --output-on-failure
```

## macOS and Linux

`build-macos.sh` and `build-linux.sh` both run `GeneralsMD/Code/Tools/build-posix.sh`, which checks
the toolchain and names what to install, runs `vendor.sh`, configures with Ninja, builds, runs `ctest`
when asked, and stages the game. Put machine-specific overrides in `build.local.sh` (git-ignored).

- **macOS:** Install Xcode Command Line Tools, then `brew install cmake ninja`. Run `./build-macos.sh`.
- **Linux (Ubuntu 24.04 packages):**

```sh
sudo apt-get install cmake ninja-build g++ git curl unzip xz-utils make pkg-config python3 libx11-dev \
  libxext-dev libxcursor-dev libxi-dev libxfixes-dev libxrandr-dev libxss-dev libxtst-dev libwayland-dev \
  libxkbcommon-dev wayland-protocols libegl-dev libdrm-dev libgbm-dev libvulkan-dev libfontconfig-dev lld unifdef
```

Run `./build-linux.sh`. `add-to-menu.sh` in the staged output adds the game to your desktop app menu.

**Portable Linux packages:**
- `GeneralsMD/Code/Tools/linux-portable.sh` builds inside Valve's Steam Runtime 3 "sniper" SDK for SteamOS and desktop Linux.
- `GeneralsMD/Code/Tools/linux-packages.sh` wraps that folder as an AppImage, `.deb`, `.rpm`, Arch `.pkg.tar.zst` and `.flatpak` (checked for glibc 2.31 max).

See [PORTING.md](../PORTING.md) for all CMake options and platform-specific notes, and
[configuration.md](configuration.md) for how the game finds your Zero Hour data files.
