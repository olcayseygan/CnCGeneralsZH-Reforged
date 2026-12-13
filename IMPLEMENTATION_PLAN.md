# Implementation Plan - Reforged Mobile Classic

**Base:** this fork of `CnCGeneralsZH-Reforged` (main at `f9ad4372`)
**UI/control reference:** `MYSOREZ/GeneralsZH-Android-Port` (main at `aeaaf337`, v1.4.3)
**Companion documents:** `MOBILE_UI_REDESIGN.md`, `MYSOREZ_SOURCE_AUDIT.md`,
`UI_COMPATIBILITY_MATRIX.md`, `VALIDATION_PLAN.md`

The plan is ordered so that every milestone leaves a runnable build and a rollback. The
twin-thumb interface stays available until the classic touch path has passed a full
match on a device. No milestone deletes working functionality early.

---

## Dependency graph

```text
M0 audit
  |
M1 Android baseline
  |
M2 input foundation ........ M6 menus/options/scaling
  |                                |
M3 battlefield semantics           |
  |                                |
M4 classic bar touch               |
  |                                |
M5 HUD / army / minimap            |
  |                                |
  +--------------------------------+
  |
M7 default switch + retire twin thumbs
  |
M8 parity / regression
  |
M9 release hardening
```

M2 is the critical path. M6 can run in parallel with M3-M5 once M1 is green, provided
only one branch owns scaling changes at a time.

---

## M0 - Audit baseline

**Status:** done for this snapshot (2026-12-13).

- Fork `olcayseygan/CnCGeneralsZH-Reforged` to `shietgrupe-cpu13/CnCGeneralsZH-Reforged`.
- Clone the fork into the project workspace.
- Sparse-checkout the MYSOREZ reference outside version control.
- Write `MYSOREZ_SOURCE_AUDIT.md`, `UI_COMPATIBILITY_MATRIX.md`,
  `MOBILE_UI_REDESIGN.md`, `IMPLEMENTATION_PLAN.md`, `VALIDATION_PLAN.md`.

**Gate:** documents committed; no game source changed.

---

## M1 - Android baseline

**Goal:** know exactly what the unmodified fork does on a device before changing it.

Work:

1. Install the Android toolchain (SDK 35, NDK, JDK 17+) and run `build-android.sh`.
2. Install the APK on at least one phone and one tablet.
3. Record: boot, menus, skirmish, twin-thumb match, classic-layout match, mouse and
   keyboard, LAN match, replay playback, save/load.
4. Run the existing `GeneralsMD/Code/Tests` suite and the desktop build tests that CI
   already covers.
5. Capture logs, screenshots and the exact commit for the baseline.

**Files:** `build-android.sh`, `GeneralsMD/Android/`, `GeneralsMD/Code/Tests/`.

**Gate:** a baseline APK exists, is installable, and its behavior is recorded. Any
pre-existing failure is documented rather than fixed here.

**Rollback:** none needed; nothing changed.

---

## M2 - Input foundation

**Goal:** bring the MYSOREZ gesture model in beside the twin-thumb HUD, behind a switch.

Work:

1. Add a `TouchInput` module in the Reforged client (port of MYSOREZ
   `TouchInput.{h,cpp}` with Reforged includes and order APIs).
2. Add a gesture state machine (port of `TouchState` from `SDL3GameEngine.cpp`) as a
   standalone unit with no rendering dependencies.
3. Rewire `SdlInput.cpp` so finger events can be routed either to the existing
   `TouchControls_pointer*` or to the new state machine, selected by an option/debug
   flag.
4. Explicitly disable SDL touch-to-mouse synthesis and keep the physical mouse path.
5. Port the touch diagnostics overlay and `[gxtouch]` logging.
6. Verify the camera entry points (`userScrollBy`, `userZoom`) against Reforged's
   `View`/`TacticalView`.
7. Unit-test the classifier: tap, drag, long press, two-finger, two-finger tap,
   canceled finger, momentum, double tap.

**Files:** `GeneralsMD/Code/GameEngineDevice/Source/SdlDevice/GameClient/SdlInput.cpp`,
new `.../GameClient/TouchInput.cpp` and `.h`, new gesture unit,
`GeneralsMD/Code/Tests/test_sdl_input.cpp` (extend),
`GeneralsMD/Code/GameEngine/Include/GameClient/View.h` (read only).

**Gate:** with the flag on, a finger can pan, zoom and select on the map; with the flag
off, the twin-thumb HUD is unchanged. No synthetic mouse messages are produced by the
new path. Existing input tests pass.

**Rollback:** the flag; the new module is inert when off.

---

## M3 - Battlefield semantics

**Goal:** make a finger mean what it means in MYSOREZ: select, order, target, place,
cancel.

Work:

1. Port `tap`, `doubleTap`, `beginAiming`, `armedTargetValid`, `cancelOrDeselect`,
   `skipMovieIfPlaying`.
2. Port the selection helpers (`selectOnly`, `pickForSelection`, `pickForOrder`,
   `selectionInteractsWith`) and the sound distinction between
   `MSG_CREATE_SELECTED_GROUP` and `..._NO_SOUND`.
3. Wire `PLACING` to `PlaceEventTranslator` and `TARGETING` to the armed-command path,
   including `setTouchAimPoint`/`m_touchAimKnown` for previews.
4. Suppress screen-edge scrolling while no finger is present.
5. Add message-stream equivalence tests: the same tap on the same state produces the
   same `MSG_DO_*` as the mouse path.

**Files:** `TouchInput.cpp/h`, the gesture unit, `InGameUI.cpp/h` (aim point),
`CommandXlat.cpp` (read only), `GeneralsMD/Code/Tests/`.

**Gate:** in a skirmish with the flag on:
- tap selects, tap again on ground orders, double tap selects the type;
- an ability can be aimed, dragged and fired; a second finger cancels;
- a building can be placed and rotated;
- long press cancels/deselects;
- replays recorded with mouse input still play to the same checksum.

**Rollback:** flag off restores the twin-thumb path.

---

## M4 - Classic command bar touch affordances

**Goal:** the classic bar is fully usable with a finger, including the things a finger
cannot hover for.

Work:

1. Port deferred press for `WIN_STATUS_ON_MOUSE_DOWN` push buttons.
2. Port the hold-point report and the per-frame description re-assertion
   (`ControlBar::setTouchHoldPoint`, `TouchInput::reportUiHold`, `isDescriptionShown`,
   `withdrawReadButtonPress`).
3. Port the force-attack, waypoint, scatter and formation touch buttons onto the
   classic command set, driven by the engine flags.
4. Port builder page arrows and their generated art/fallbacks.
5. Port list-box drag scrolling to the classic lists.
6. Keep disabled-button hit-testing and descriptions working.

**Files:** `GeneralsMD/Code/GameEngine/Source/GameClient/GUI/ControlBar/*.cpp`,
`GeneralsMD/Code/GameEngine/Include/GameClient/ControlBar.h`,
`GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DTouchButtonImages.cpp`
(or its Reforged equivalent), `GadgetListBox.cpp`.

**Gate:** a complete skirmish can be played on the classic bar with touch only:
produce, queue, sell, repair, upgrade, use a power, read a description, flip a builder
page, scroll a list. Desktop mouse on the same bar is unchanged.

**Rollback:** flag off; the classic bar remains as it was for desktop.

---

## M5 - HUD, army column and minimap

**Goal:** no twin-thumb HUD is needed for a normal match.

Work:

1. Under touch, force the Classic/retail HUD layout and hide the Reforged, sidebar and
   Key Grid layouts; keep them for desktop.
2. Reconcile the group panel: choose the MYSOREZ `GroupPanel.wnd` interaction or graft
   its hold-gesture behavior onto Reforged's code-drawn panel. One data model.
3. Port control-group add/clear/select gestures and their feedback.
4. Port minimap tap-to-order and hold-to-look; keep camera navigation.
5. Verify money, power bar, general points, powers tray and message readability at
   phone and tablet sizes.
6. Ensure the classic bar and radar do not overlap the touch focus area.

**Files:** `ControlBar.cpp`, `GroupPanel.cpp/h`,
`android assets .../Window/GroupPanel.wnd` (if adopted),
`Radar.cpp`, `ControlBarCallback.cpp`, `TouchUI.cpp/h`.

**Gate:** a full skirmish on a phone and a tablet with the twin-thumb HUD disabled:
build, group, order, use powers, see messages, navigate the minimap.

**Rollback:** the HUD layout option still allows the old path.

---

## M6 - Menus, options, scaling and schemes

**Goal:** every screen the classic interface owns works with touch, and the settings are
coherent.

Work:

1. Decide the scaling owner: `GXUiScale`, `TouchUI`, or a single merged transform.
   Remove the loser from the classic layouts; assert no double transform.
2. Port the Classic/Tactical scheme (`GXControlScheme`) behind one option, default
   Classic.
3. Bring the powers/promotion screen, communicator/chat and diplomacy to classic-window
   parity; retire the custom touch sheets only when parity is proven.
4. Reconcile options: hide `HudLayout`/`HudWidth` under touch, retire `TouchLayout`,
   wire `TouchDragSpeed` into the gesture thresholds, expose interface size.
5. Add first-run defaults: touch on Android, classic layout, touch input enabled, no
   twin-thumb question.

**Files:** `OptionsCatalog.cpp/h`, `GlobalData.cpp/h`, `GXUiScale` (if adopted),
`GeneralsExpPoints.cpp`, `Diplomacy.cpp`, `InGameChat.cpp`, `OptionsMenu*.cpp`.

**Gate:** a new install starts on a phone, reads the menus, changes the interface size,
switches the scheme, plays a match, opens powers and chat, and returns to the menu.

**Rollback:** options keep their previous defaults until the switch milestone.

---

## M7 - Default switch and twin-thumb retirement

**Goal:** the MYSOREZ Classic experience becomes the Android default; the radial HUD is
removed or archived.

Work:

1. Flip the default to classic touch on Android; keep `-touch` for desktop testing.
2. Decide the fate of game modes that currently depend on the twin-thumb HUD (Direct
   Strike, Art of Defense, Apocalypse). Either port their controls to the classic bar or
   explicitly scope them out with a product decision.
3. Delete `TouchLayout` (Android/PC) as a user choice; PC play means mouse and keyboard.
4. Remove or archive `TouchControls.cpp/h` and the radial-only assets after parity is
   signed off.
5. Remove the HUD-layout switch under touch.

**Gate:** an Android match starts in the classic interface with touch controls, and no
radial HUD is reachable in normal play. Retired modes are documented with a decision,
not silently broken.

**Rollback:** the previous release tag; the code removal is one merge.

---

## M8 - Parity and regression

**Goal:** prove the integration did not damage the game.

Work:

1. Replay checksum regression: mouse-recorded replays from M1 still verify.
2. Multiplayer: LAN match between an Android device and a desktop build; the same
   orders from touch and mouse.
3. Save/load and continue.
4. Desktop Windows/macOS/Linux builds, keyboard and mouse, all HUD layouts.
5. Physical mouse and keyboard on Android, and DeX-style multi-window if supported.
6. Resolution and aspect sweep: 16:9, 19.5:9, 20:9, 4:3 tablet, 16:10, with and without
   display cutouts and gesture insets.
7. Performance: frame time and touch latency recorded before and after.

**Gate:** all checks in `VALIDATION_PLAN.md` section 6 pass. Any failure has an owner
and a decision.

**Rollback:** per-feature flags remain until this gate.

---

## M9 - Release hardening

**Goal:** a maintainable, distributable build.

Work:

1. Update `CHANGELOG.md`, `README.md` platform table, and build documentation.
2. Rewrite the imported MYSOREZ lesson for this fork's paths.
3. Set up the rolling nightly per the repository policy; publish only verified
   artifacts.
4. Record symbol tables and the source revision with every APK.
5. Confirm licences and attribution in the APK and repository.

**Gate:** a signed APK from a clean checkout, verified against its source revision and
checksum, installed and played on a fresh device.

---

## Work policy

- One milestone per branch; merge only after its gate.
- Keep the twin-thumb path compiling until M7.
- Annotate ported code with both the original MYSOREZ annotation and this fork's
  integration annotation (source commit, date, purpose).
- Never commit game data or APKs to `main` unless the release policy says so.
- Update `UI_COMPATIBILITY_MATRIX.md` when a row changes state.
- If a milestone's port turns out to need a redesign, stop and record the finding
  rather than forcing the MYSOREZ code into a shape it never had.

## Risk register

| Risk | Milestone | Response |
|:--|:--|:--|
| Reforged `View` lacks MYSOREZ's camera entry points | M2 | Map to the closest API or add a thin adapter with tests |
| 60 Hz changes gesture feel | M2-M3 | Central thresholds, device tuning, option for drag speed |
| Classic bar too small on phones | M5-M6 | Scaling owner, hit-target audit, safe-area tests |
| Group panel data models diverge | M5 | Pick one model; port behavior, not windows |
| Game modes depend on the radial HUD | M7 | Port or explicitly scope out with a product decision |
| Touch path accidentally emits new messages | M3+ | Message-stream equivalence tests and replay checks every milestone |
| Two scaling systems double-transform | M6 | Single owner, assertions, golden screenshots |
| Reference code assumes API 28 / 30 Hz / different renderer | All | Port behavior into Reforged; never copy build assumptions |

## Definition of done

- The classic interface is the Android match UI.
- Touch-only play covers selection, orders, groups, production, placement, powers,
  minimap, lists and menus.
- The twin-thumb HUD is gone from normal play.
- Desktop and multiplayer behavior are verified unchanged.
- The five project documents match the shipped code.
