<picture><source media="(prefers-color-scheme: dark)" srcset=".github/media/banner-dark.png"><img alt="Zero Hour Reforged" src=".github/media/banner-light.png" width="800"></picture>

EA published the source of Command & Conquer: Generals and Zero Hour in February 2025. **Zero Hour Reforged** is a 64-bit, 60 Hz modernization of that engine: around sixty original 2003 bugs fixed, Direct3D 11 / Metal / Vulkan renderers, built-in online multiplayer and co-op, new game modes, a fair skirmish AI with personalities, and a redesigned interface for PC and Android.

[![release](https://img.shields.io/github/v/release/olcayseygan/CnCGeneralsZH-Reforged?style=for-the-badge&label=release&labelColor=0c1220&color=4459b6)](https://github.com/olcayseygan/CnCGeneralsZH-Reforged/releases/latest)
[![last commit](https://img.shields.io/github/last-commit/olcayseygan/CnCGeneralsZH-Reforged/main?style=for-the-badge&label=last%20commit&labelColor=0c1220&color=4459b6)](https://github.com/olcayseygan/CnCGeneralsZH-Reforged/commits/main)
[![license](https://img.shields.io/badge/license-GPL--3.0%20%2B%20EA%20terms-4459b6?style=for-the-badge&labelColor=0c1220)](LICENSE.md)

[zerohour.gg](https://zerohour.gg) · [Play it](#play-it) · [Highlights](#highlights) · [Platforms](#platforms) · [Build it](#build-it) · [Changelog](CHANGELOG.md) · [Discussions](https://github.com/olcayseygan/CnCGeneralsZH-Reforged/discussions)

<img src=".github/media/hero.jpg" alt="A beach battle around two oil derricks: American tanks and Humvees on the left, Chinese tanks and GLA infantry on the right, a Chinese Helix and a MiG overhead" width="100%">

<sub>A three-army fight over oil derricks on a beach, interface hidden.</sub>

## Play it

No EA game data is included in this repository — you need an existing Zero Hour installation (Steam or EA App).

- **Windows:** Download the free launcher from [zerohour.gg](https://zerohour.gg). It locates your Zero Hour install, backs up replaced files, verifies downloads against a signed manifest, and keeps both the game and itself up to date. *(Unsigned installer: Windows SmartScreen will ask once.)*
- **macOS & Linux:** Ready-to-run builds (Mac `.app` and Linux AppImage, Steam Deck compatible) are on [zerohour.gg](https://zerohour.gg) and [GitHub Releases](https://github.com/olcayseygan/CnCGeneralsZH-Reforged/releases/latest). They find your Zero Hour install automatically without modifying it. See [docs/configuration.md](docs/configuration.md) for install discovery and disc/ISO extraction.
  - If the [Linux launcher](https://zerohour.gg/download#linux) says `AppImages require FUSE to run`, drag the AppImage into a terminal, add a space followed by `--appimage-extract-and-run`, then press Enter. This starts the launcher without installing FUSE 2.
- **Android:** Features a dedicated two-thumb touch UI, built-in updater, and wireless data transfer straight from the PC launcher.

## Highlights

- **64-bit, 60 Hz engine:** Logic runs on its own thread alongside rendering, with revamped pathfinding, smoother vehicle turning and formation movement, balanced supply income across all three factions, and support for up to 32 players. Replays and LAN/online matches stay bit-deterministic across Windows, macOS, and Linux.
- **Classic or Reforged graphics:** Draws through Direct3D 11 on Windows (`-d3d9` still available), Metal on macOS, and Vulkan on Linux and Android. Switch freely between the 2003 Classic look and Reforged: sun and tree-crown shadows, modern water with wakes and foam, volumetric hazard clouds, firelight, ambient occlusion, HDR tone mapping, MSAA, Smooth Motion above 60 Hz, and GPU-drawn smoke past the particle cap.
- **Online multiplayer, Co-op & game modes:** Built-in online hub with custom and ranked rooms, friends, invites, and **Co-op Campaign & Generals' Challenge** missions. Beyond Classic Skirmish, play **Direct Strike**, **Art of Defense**, **Apocalypse**, **King of the Hill**, **Deathmatch**, **Nomad**, and **One Flag** (team shares a single country).
- **Fair Skirmish AI & Random Maps:** Computer opponents build full bases, expand, capture oil derricks, and play 13 personalities (Attacker, Turtle, Economist, Air Force, Rusher, Raider, Tech, and more) on equal income by default, with an optional *AI Bonus Income* toggle. Generate fresh skirmish maps across 6 biomes and 9 layouts.
- **Modern Interface & Replays:** Per-faction HUDs, 16 player colors, build cards with unit stats, idle-unit buttons, in-game hotkeys and options, observer drawer, timeline replay scrubber (0.5x–8x), post-match charts and build-order timeline, and 6 languages (English, Turkish, German, Ukrainian, Russian, French).

![Night battle with firelight illuminating trees while an A-10 and Comanches cross overhead](.github/media/night-fire.jpg)

<sub>Night fight: ground fire lights the surrounding trees while an A-10 and Comanches cross overhead.</sub>

![Modern water with two PT boats leaving foam wakes up a channel](.github/media/water.jpg)

<sub>Modern water: two PT boats leave foam wakes up a channel between cliffs.</sub>

![In-match interface in Turkish with the Ranger build card open](.github/media/hud-tr.jpg)

<sub>In-match interface (Turkish) with the Ranger build card open.</sub>

## Platforms

| Platform | Renderer | Status |
|:--|:--|:--|
| Windows x64 | Direct3D 11 (`-d3d9` optional) | Primary build, installed via launcher |
| Windows ARM64 | Direct3D 11 / 9 | Builds; not yet tested on ARM64 hardware |
| macOS (Apple silicon & Intel) | Metal via SDL3 | Playable; `.app` on releases (ad-hoc signed) |
| Linux x86_64 & Steam Deck | Vulkan via SDL3 | Playable; AppImage on releases, `.deb`/`.rpm`/Arch/Flatpak scripts |
| Linux arm64 | Vulkan via SDL3 | Builds and passes `ctest` |
| Android | Vulkan via SDL3 | Playable with native touch controls |

None of these run under Wine or Proton — every platform runs natively.

## Build it

Every desktop platform builds from a fresh clone with one command (64-bit only). It fetches stripped dependencies automatically, configures, and builds Release. Append `Release test` to run `ctest`.

| Platform | Command | Prerequisites |
|:--|:--|:--|
| Windows x64 | `build.bat` | Visual Studio 2022 (Desktop C++ workload + ATL) & DirectX June 2010 Runtime |
| macOS | `./build-macos.sh` | Xcode Command Line Tools, `brew install cmake ninja` |
| Linux | `./build-linux.sh` | C++ compiler, CMake, Ninja, X11/Wayland/EGL/Vulkan headers (script prints exact packages) |

For manual CMake steps, ARM64 cross-builds, local overrides, and portable Linux packaging, see [docs/building.md](docs/building.md).

## Documentation

- [CHANGELOG.md](CHANGELOG.md) — full release history and before/after measurements
- [docs/configuration.md](docs/configuration.md) — command-line switches, hidden `Options.ini` / `Hotkeys.ini` settings, and POSIX install discovery
- [docs/building.md](docs/building.md) — detailed Windows, macOS, and Linux build instructions
- [docs/architecture.md](docs/architecture.md) — engine layout, determinism boundary, and how changes are tested
- [PORTING.md](PORTING.md) — macOS/Linux porting options and known issues
- [CONTRIBUTING.md](CONTRIBUTING.md) — commit conventions and pull request checks

## Credits & License

Electronic Arts released the source in 2025 (see [EA's original README](docs/EA-README.md)). İlyas Akın (`ilyasakin`) wrote the macOS, Linux, and Windows ARM64 port, and Andreas Berger tracked down post-3.0 POSIX build breaks. Community fixes from [TheSuperHackers/GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode) are credited in commits and source. Third-party library licenses are listed in [NOTICE.md](NOTICE.md).

Pull requests and bug reports are welcome via [Issues](https://github.com/olcayseygan/CnCGeneralsZH-Reforged/issues) and [Discussions](https://github.com/olcayseygan/CnCGeneralsZH-Reforged/discussions).

<sub>GPL v3 with additional terms — see [LICENSE.md](LICENSE.md). Preservation release © Electronic Arts. Not affiliated with or endorsed by Electronic Arts.</sub>
