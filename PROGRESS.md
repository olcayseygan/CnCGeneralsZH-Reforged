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
- MYSOREZ native touch port (`24a1caf05`): `GameClient/ClassicTouch.{h,cpp}` (phase machine)
  and `GameClient/TouchInput.{h,cpp}` (native tap semantics). Wired in `SdlInput.cpp` for
  the PC/classic touch layout only; twin-thumb path untouched.
- Force Attack and Waypoints buttons on the classic command bar (`991e059fb`).
- **Touch trace now goes to logcat** (`db4afd700`): `trace()` uses `__android_log_print`
  with tag `gxtouch` on Android (the app's stderr is discarded there, and `DEBUG_LOG` only
  writes the engine log). Traced points: `down`, `ui_down`, `pending_up`, `wm`, `ui_up`,
  `tap`, and in TouchInput `tap_armed` / `tap_force` / `tap_select` / `tap_order` / `tap_clear`.
  Filter with `adb logcat -d | Select-String gxtouch`.
- **Play online**: the CI build now gets the channel address
  (`https://zerohour.gg/gzhr/`) through the repository variable `ZH_CHANNEL_URL`
  (`055683eb7`); `build-android.sh` passes the URL without the public key, so the server
  list loads while the update prompt stays off.
- **Data root** (`f0b9254c4`): with "All files access" (`MANAGE_EXTERNAL_STORAGE`) the
  game's folder is `Documents/ZhReforged` and the old `Android/data/<pkg>/files` folder is
  moved there once by rename (undone on failure). The home screen offers the Android
  settings switch (`YOUR FILES` block). Without the permission the game uses the old folder.
- Test app installed on the Xiaomi phone with 2.3 GB of game data restored; backup of that
  data is at `/sdcard/Download/zh-mobileclassic-backup`.

## In flight

- Actions run `49134615689` (`db4afd700`): the logcat trace build. When it passes: install,
  let the user tap, capture the `gxtouch` lines, and fix the tap behavior.

## Next / open

1. **The user's top complaint**: button taps behaving like right-clicks ("JUST 1 TAP").
   The `gxtouch` log decides it -- e.g. a `tap_order` where a `tap_select` was meant, or
   `wm ... 1` (a shell long-press replayed as a right click).
2. Verify Play online loads the server list in the next installed build.
3. Verify the `Documents/ZhReforged` move on device (grant All files access, restart, check
   the folder and that the game still finds its data).
4. Hold-to-read button descriptions and the double-tap guard ground hint are still
   stubbed: Reforged lacks `ControlBar::setTouchHoldPoint` /
   `isBuildTooltipLayoutVisible` and a touch-aware guard hint.

## Key facts

- App data on the phone: `/sdcard/Android/data/io.github.olcayseygan.zerohourreforged.mobileclassic/files/`
  until the user grants All files access; then `Documents/ZhReforged/`.
- `TouchLayout = 1` (PC/classic) in the app's `Options.ini`; default in code is still
  `TOUCH_LAYOUT_ANDROID` (twin thumbs) because the user wants others to keep it.
- The classic touch path only runs when `TheGlobalData->m_touchLayout == TOUCH_LAYOUT_PC`.
- The engine log (`Logs/DebugLogFile.txt` in the user data folder) IS written in release
  builds (`RELEASE_DEBUG_LOGGING` is ON), but `DEBUG_LOG_DEV` is not. The touch trace is not
  in it; use logcat.
- The installed release app (`io.github.olcayseygan.zerohourreforged`) is signed with a
  different key and cannot be updated by our test APK; the separate test app is the
  updatable one.
- Phone: Xiaomi `2412DPC0AG`, Android 17 (SDK 37), arm64-v8a, 1220x2712; wireless ADB
  comes and goes.

## Rules for the next context

- Never run builds on the user's PC. Push to `main`; GitHub Actions builds.
- A push to a path the workflow watches cancels the running build (concurrency
  cancel-in-progress): do not push code while a build you need is running.
- The phone's ADB comes and goes; check `adb devices` before device work.
- Keep MYSOREZ attribution and annotate integration points.
- Do not retire the twin-thumb path until the classic path is validated on device.
