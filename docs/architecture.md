# Architecture & Testing

## Under the hood

`Main/WinMain.cpp` builds a `Win32GameEngine` (`Main/PosixMain.cpp` its SDL3 twin) and calls
`GameMain`. That class is the whole device binding: a dozen factories pick the concrete class behind
every abstract interface the engine names, and nothing under `GameEngine/` names a device type.

The logic and client split is the determinism boundary. `GameLogic` owns every `Object` and everything
that has to checksum identically on every machine in a network game; `GameClient` owns drawables and
input. Input never reaches logic directly. It becomes a message on a stream, and whatever survives the
translators lands on the command list for the next logic frame. On Windows, that frame is worked out
on a thread of its own while the client draws the last one.

Objects are composed from modules declared in INI, so a new behaviour is a module class and an INI
block rather than an edit to `Object`.

| Path | What lives there |
|:--|:--|
| `GeneralsMD/Code/GameEngine/` | The game itself: logic, client, network, INI parsing |
| `GeneralsMD/Code/GameEngineDevice/` | Devices: W3D and Direct3D 11, SDL3 and POSIX, Win32, audio, video |
| `GeneralsMD/Code/Libraries/Source/WWVegas/` | Westwood's own libraries, older than the game and unaware of it |
| `GeneralsMD/Code/Data/` | The fork's INI, strings, interface pages and translations |
| `GeneralsMD/Code/Tests/` | Test harnesses, `FFReference` among them |
| `GeneralsMD/Code/Tools/` | Vendor scripts, packaging and the build fingerprint |
| `GeneralsMD/Run/` | Where the exe lands, where your `*.big` go, and the only place the game starts |
| `Generals/` | The base game's tree as EA released it; nothing here builds it |
| `Tools/` | Side tools in Python (movement prototyping, balance harness) |

A network join no longer compares the exe's bytes. It hashes a CRC-32 over the sources listed in
`GeneralsMD/Code/BuildFingerprint.manifest`, so two builds of the same source agree whatever compiled
them, and any source change separates them.

## How it is tested

Code changes are made with AI assistance, one person directs them, and replays and measurements test them.

- `ctest` runs automated suites covering engine systems, libraries, devices, shader generators, file systems, input, audio, LAN and packaging.
- Headless mode runs full skirmishes between computer players with no window and no sound, deterministically on every run.
- Logic changes are checked with replay CRCs across builds and platforms.
- AI changes are measured with headless batches on fixed seeds (win rate, economy, match length).
- Graphics changes are checked in pixels: the same frame of the same match from two builds, diffed.
- The SDL3 renderer is verified against `FFReference`, Direct3D 9's fixed-function pipeline computed in double precision from Microsoft's documentation.
- Every fix is proved by reproducing the bug first and watching its test fail.
