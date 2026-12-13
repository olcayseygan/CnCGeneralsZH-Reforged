# PROGRESS - Reforged Mobile Classic

Last updated: 2026-12-14
Workspace: `E:\CnCReforged` (fork of `olcayseygan/CnCGeneralsZH-Reforged`)
Our fork: `shietgrupe-cpu13/CnCGeneralsZH-Reforged`
MYSOREZ reference (read-only): `_reference\GeneralsZH-Android-Port`, commit `aeaaf337` (v1.4.3, 2026-11-26)

## What this project is

A maintained Android fork of Zero Hour Reforged that adopts the MYSOREZ Classic UI and
touchscreen control model. Reforged supplies the engine; MYSOREZ supplies the classic
interface and touch interaction baseline. The twin-thumb/radial HUD is not the target.

## Done

- Five project documents at the repo root: `MOBILE_UI_REDESIGN.md`,
  `MYSOREZ_SOURCE_AUDIT.md`, `UI_COMPATIBILITY_MATRIX.md`, `IMPLEMENTATION_PLAN.md`,
  `VALIDATION_PLAN.md`.
- Fork created and cloned here; MYSOREZ sparse-checked out under `_reference/`
  (ignored through `.git/info/exclude`).
- Android CI on GitHub Actions: `.github/workflows/android-build.yml` ("Android build").
  Artifact `zerohour-android-debug` carries `build-android/ZeroHourReforged.apk` and
  `build-android/overlay`. Test application id: `io.github.olcayseygan.zerohourreforged.mobileclassic`.
- **No builds on the user's PC.** The user's PC may choke; GitHub Actions only.
- Stable signing key for CI, so APKs update in place instead of clashing signatures:
  local keystore `C:\Users\justi\.android\zh-mobile-classic.jks` (password beside it in
  `.txt`, never committed); Actions secrets `ZH_KEYSTORE_B64`, `ZH_KEYSTORE_PASSWORD`,
  `ZH_KEY_ALIAS=zh-mobile-classic`, `ZH_KEY_PASSWORD`.
- Unique `versionCode` per CI run (`game version + github.run_number`), so the installer
  accepts an update; `build-android.sh` reads `ZH_ANDROID_VERSION_CODE`.
- MYSOREZ native touch port (`24a1caf05`, then traced in `815c213ba`):
  `GameClient/ClassicTouch.{h,cpp}` (phase machine: tap, double tap, long press, pan,
  two-finger pan/zoom/rotate, momentum, selection box, placement, targeting, list scroll,
  UI press) and `GameClient/TouchInput.{h,cpp}` (native tap semantics through
  `pickDrawable` / `screenToTerrain` / `evaluateContextCommand`).
  Wired in `SdlInput.cpp` for the PC/classic touch layout only; twin-thumb path untouched.
- Force Attack and Waypoints buttons on the classic command bar (`991e059fb`), with
  `CommandXlat` honoring force-attack mode on right-click.
- `[gxtouch]` tracing added to `ClassicTouch.cpp` (`ui_down`, `pending_up`, `wm`, `ui_up`)
  so device logs can name the path a tap took.
- Test app installed on the Xiaomi phone with 2.3 GB of game data restored; backup of that
  data is at `/sdcard/Download/zh-mobileclassic-backup`.
- Test APK published as a prerelease: tag `mobile-classic-test`, asset
  `ZeroHourReforged-mobileclassic.apk`.
- Fixed CI flakiness: vendor downloads retry and verify archives; zlib falls back to
  `github.com/madler/zlib` tag `v1.1.4` when `zlib.net` fails; vendor archives cached.

## In flight

- Actions run `49129824968` (rerun): trace build. The first attempt compiled the C++ but
  Gradle failed to resolve AGP dependencies from Maven Central (runner network hiccup).
- User reported button taps behaving like right-clicks. Trace build needed to diagnose;
  `[gxtouch]` lines will show whether taps take `ui_down`/`ui_up` or `pending_up`/`wm`.
- ADB to the phone is intermittent (wireless debugging drops). Device:
  Xiaomi `2412DPC0AG`, Android 17 (SDK 37), arm64-v8a, 1220x2712.

## Next / open

1. Install the trace APK, capture `[gxtouch]` while the user taps, fix the right-click
   behavior. This is the user's top complaint ("JUST 1 TAP").
2. Play online is dead in the test build: `Servers.load()` returns null without a channel
   URL. Real values recovered from the release APK:
   `zh_channel_url = https://zerohour.gg/gzhr/`,
   `zh_channel_pubkey = MCowBQYDK2VwAyEAULHWWUbMshERaxDBh4DdzketwRGNucenBxywRJ9OjBI=`.
   Plan: pass the URL (only) to the CI build so the server list works without the update
   nagger. `Channel.channelUrl()` reads the resource independently of the pubkey.
3. Data root should become `Documents/ZhReforged` (user request): all game data, imported
   files, mods, settings, saves, progress. Currently `context.getExternalFilesDir(null)`
   (`/sdcard/Android/data/<pkg>/files`, see `ZeroHourActivity.java:37`). Requires
   `MANAGE_EXTERNAL_STORAGE` ("All files access") plus a one-time migration.
4. Hold-to-read button descriptions and the double-tap guard ground hint are still
   stubbed: Reforged lacks `ControlBar::setTouchHoldPoint` /
   `isBuildTooltipLayoutVisible` and a touch-aware guard hint.

## Key facts

- App data on the phone: `/sdcard/Android/data/io.github.olcayseygan.zerohourreforged.mobileclassic/files/`
  (`.big` files, `ZH_Generals/`, `overlay/`, `Command and Conquer Generals Zero Hour Data/`).
- `TouchLayout = 1` (PC/classic) in the app's `Options.ini`; default in code is still
  `TOUCH_LAYOUT_ANDROID` (twin thumbs) because the user wants others to keep it.
- The classic touch path only runs when `TheGlobalData->m_touchLayout == TOUCH_LAYOUT_PC`.
- The installed release app (`io.github.olcayseygan.zerohourreforged`) is signed with a
  different key and cannot be updated by our debug/test APK; the separate test app is
  the updatable one.
- `build-android.sh` signs nothing itself; Gradle does, with the stable key when the
  env vars/secrets are present.

## Rules for the next context

- Never run builds on the user's PC. Push to `main`; GitHub Actions builds.
- The phone's ADB comes and goes; check `adb devices` before device work.
- Keep MYSOREZ attribution and annotate integration points.
- Do not retire the twin-thumb path until the classic path is validated on device.
