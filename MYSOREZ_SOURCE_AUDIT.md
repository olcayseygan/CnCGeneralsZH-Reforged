# MYSOREZ Source Audit

**Audit date:** 2026-12-13
**Subject:** [`MYSOREZ/GeneralsZH-Android-Port`](https://github.com/MYSOREZ/GeneralsZH-Android-Port), `main`
**Snapshot audited:** `aeaaf33727eef5e4ba4ab11ccc9a3f7a75867a7e` - release v1.4.3, 2026-11-26
**Compared against:** this fork of `CnCGeneralsZH-Reforged`, `main` at `f9ad43727f4ce8f1e42acd743b4bb776bc169528` (2026-12-12)
**Method:** source-level reading of a partial checkout (see 1.2)

---

## 1. Scope and method

### 1.1 Why this document exists

The project direction is to keep the Reforged engine and adopt the MYSOREZ Classic UI
and touch controls. That requires knowing what MYSOREZ actually does in code, not what
its screenshots look like. This document records the implementation that was found, the
files that carry it, and what can and cannot be lifted into Reforged.

### 1.2 How the source was obtained

The MYSOREZ repository is about 21 GB (most of it assets). It was cloned shallow and
blob-filtered, then sparsely checked out:

```text
git clone --depth 1 --filter=blob:none --sparse https://github.com/MYSOREZ/GeneralsZH-Android-Port.git _reference/GeneralsZH-Android-Port
git sparse-checkout set Core/GameEngineDevice/Source/SDL3Device Core/GameEngine/Source/GameClient \
  Core/GameEngine/Include/GameClient Core/GameEngine/Source/Common Core/GameEngine/Include/Common \
  GeneralsMD/Code/GameEngine/Source/GameClient GeneralsMD/Code/GameEngine/Include/GameClient \
  GeneralsMD/Code/GameEngine/Source/Common GeneralsMD/Code/GameEngine/Include/Common \
  Generals/Code/GameEngine/Source/GameClient Generals/Code/GameEngine/Include/GameClient docs android
```

The reference tree is ignored by this fork (`.git/info/exclude`) and is read-only
reference material. Retail data archives and assets are not present.

### 1.3 What was inspected

| Evidence | Where |
|:--|:--|
| Touch gesture state machine | `Core/GameEngineDevice/Source/SDL3GameEngine.cpp` (3,399 lines) |
| Native touch semantics | `Core/GameEngineDevice/Source/SDL3Device/GameClient/TouchInput.cpp` (561 lines) and its header |
| Mouse device path | `Core/GameEngineDevice/Source/SDL3Device/GameClient/SDL3Mouse.cpp` (1,161 lines), `Core/GameEngine/Source/GameClient/Input/Mouse.cpp` (1,390 lines) |
| Classic command bar | `Core/GameEngine/Source/GameClient/GUI/ControlBar/*.cpp` (12 files) and `GUICallbacks/ControlBarCallback.cpp` |
| Interface scaling | `Core/GameEngine/Source/GameClient/GUI/GXUiScale.cpp`, `Include/GameClient/GXUiScale.h` |
| Army/group panel | `Core/GameEngine/Source/GameClient/GUI/GUICallbacks/GroupPanel.cpp`, `android/.../Window/GroupPanel.wnd` |
| List scrolling | `Core/GameEngine/Source/GameClient/GUI/Gadget/GadgetListBox.cpp` (`GadgetListBoxTouchScroll*`) |
| Build/platform | `android/app/build.gradle`, `docs/port/ANDROID_PORT.md`, `README.md` |
| Design intent | `docs/port/TOUCH_CONTROLS.md`, `docs/WORKDIR/lessons/LESSON-touch-input-is-not-a-mouse.md`, `AGENTS.md` |

This is a targeted audit of the input, UI and build surface. It is not a line-by-line
review of all ~500k lines of the engine. Claims below are tied to the files that were
read; where a statement comes from a code comment rather than a file that was read, it
says so.

---

## 2. Repository identity

| Item | Finding |
|:--|:--|
| Project | GeneralsX - cross-platform port of Zero Hour, Android focus |
| Lineage | Fork of a macOS/iOS port, itself built on TheSuperHackers/EA open-source code |
| Licence | GPL-3.0-or-later with Electronic Arts additional terms (`LICENSE.md`) |
| Android | `minSdk 28`, `targetSdk 35`, `compileSdk 35`, `arm64-v8a` |
| Graphics | DXVK to Vulkan, or native GLES; SDL3 windowing |
| UI | The original retail `.wnd` interface, scaled and touched up |
| Touch story | Native touch resolution on the battlefield, ordinary clicks for widgets, classic command bar with touch affordances |

MYSOREZ is not a "new mobile HUD" project. It keeps the 2003 interface and teaches it
about fingers.

---

## 3. Architecture

### 3.1 The layering

The project's own lesson document states the layering, and the source matches it:

```text
  SDL touch events
        |
        v
  SDL3GameEngine.cpp   gesture state machine (IDLE/PENDING/PANNING/TARGETING/...)
        |                       |
        |                       +-- camera pan & zoom -> TheTacticalView directly
        v
  TouchInput.cpp       what the gesture MEANS, resolved by the engine's own rules
        |
        v
  MSG_DO_MOVETO, MSG_DO_ATTACK_OBJECT, MSG_DO_SPECIAL_POWER_AT_LOCATION, ...
```

The important boundary: everything in
`MSG_BEGIN_NETWORK_MESSAGES` (1000) to `MSG_END_NETWORK_MESSAGES` (1999) is the
multiplayer and replay protocol. Touch input may only produce the same `MSG_DO_*`
messages the mouse path already produces. Nothing new is invented below that line.

### 3.2 Gesture state machine

`TouchState` in `SDL3GameEngine.cpp` has ten phases:

| Phase | Meaning |
|:--|:--|
| `IDLE` | No fingers tracked |
| `PENDING` | Finger down, intent not yet known; nothing sent |
| `PANNING` | Finger dragged past the dead zone; direct camera pan |
| `TWOFINGER` | Two fingers; pan by centroid delta and zoom by spread delta |
| `MOMENTUM` | Fast pan released; camera coasts with decaying velocity |
| `PLACING` | Building placement pending; drag rotates the ghost |
| `SELECTING` | Held past `SELECT_HOLD_MS`, then dragged; area selection |
| `TARGETING` | Armed ability or power; the finger is the aiming reticle |
| `LIST_SCROLL` | Finger on a list box, dragged; the list follows |
| `UI_PRESS` | Finger landed on a `GameWindow`; press is routed to the window manager |

Thresholds read from the source:

| Constant | Value | Purpose |
|:--|:--|:--|
| `LONG_PRESS_MS` | 600 ms | Right-click / cancel / read-description timing |
| `SELECT_HOLD_MS` | 250 ms | Hold before a selection box may start |
| `TAP_DEAD_ZONE_PX` | 16 px | Tap versus drag |
| `DOUBLE_TAP_MS` | 350 ms | Double-tap window |
| `DOUBLE_TAP_DIST_PX` | 40 px | Double-tap slop |
| `TWO_FINGER_TAP_MAX_PX` | 24 px | Two-finger tap versus pan/zoom |
| `MOMENTUM_MIN_START_PX_PER_SEC` | 120 | Below this, no coasting |
| `MOMENTUM_STOP_PX_PER_SEC` | 30 | Coasting stop threshold |
| `MOMENTUM_FRICTION_PER_60TH` | 0.92 | Per-1/60 s friction |
| `PAN_VELOCITY_WINDOW_NS` | 80 ms | Release-velocity sample window |
| `PAN_REST_BEFORE_LIFT_NS` | 100 ms | Finger considered stopped |
| `ZOOM_PX_PER_TICK` | 40 | Calibration constant |

The state machine resolves gestures only when intent is unambiguous. That is why an
ordinary tap does not misfire into a selection box and why pan never flickers into zoom.

### 3.3 Native touch semantics

`TouchInput.cpp` is the semantic layer. Its public surface, from `TouchInput.h`:

| Function | Behavior |
|:--|:--|
| `tap(x, y)` | Resolve a battlefield tap in this order: armed command owns it; force-attack mode owns it; something of yours under the finger selects (unless the engine says the current selection has a specific interaction - enter, repair); otherwise issue the context order; otherwise clear selection |
| `doubleTap(x, y)` | Select every unit of that type on screen; falls back to a normal tap for anything not mass-selectable; honors the "Double Click Guard" option on bare ground |
| `beginAiming(x, y)` | Finger starts aiming an armed command: creates the radius decal and records the first aim point |
| `armedTargetValid(x, y)` | Asks `evaluateContextCommand(..., EVALUATE_ONLY)` whether the point is legal, without issuing anything |
| `reportUiHold(x, y, held)` | Tells the control bar where a finger is held so the button description can be kept alive |
| `isDescriptionShown()` | Whether the description popup is up (a lift then means "was reading", not "choose") |
| `withdrawReadButtonPress()` | Takes back a held button press the way a mouse leaving the button does |
| `cancelOrDeselect()` | Back out of an armed command or pending placement, otherwise deselect |
| `lookAtRadarPoint(x, y)` | A held finger on the minimap just moves the camera, even with an army selected |

Two engine facts make this possible and are worth carrying into Reforged:

- The order path does not need a pointer. It needs a screen point, a world position,
  and the current selection. The radar minimap already issues orders this way.
- `evaluateContextCommand` has an `EVALUATE_ONLY` mode that answers "what would this
  order be" without issuing it. This replaces reading target validity back out of the
  cursor bitmap.

The tap function's helper `selectionInteractsWith()` is the resolution of the one
genuinely ambiguous tap: tapping something you own while something else is selected
(select it, or enter/repair it?). It asks `EVALUATE_ONLY`; a plain move means "select",
anything else means the engine already decided the two objects interact.

### 3.4 UI press path

A finger landing on a widget is not ambiguous and does not go through `PENDING`:

1. `TheWindowManager->getWindowUnderCursor()` hit-tests the point, descending into a
   disabled button if necessary (the default hit test stops at disabled windows).
2. If it is a real UI hit, the phase becomes `UI_PRESS`, a mouse position is published,
   and a `MSG_RAW_MOUSE_LEFT_BUTTON_DOWN` is sent - except for `WIN_STATUS_ON_MOUSE_DOWN`
   push buttons, whose press is deferred until release. That is what makes
   "hold to read the description" possible without buying the upgrade.
3. `TouchInput::reportUiHold()` records the hold point; `ControlBar::update()`
   re-hit-tests it every frame and keeps the description popup alive.
4. On release, a held press whose description was shown is withdrawn; otherwise the
   matching up is sent.

This is the only place the touch path uses mouse messages, deliberately: a tap on a
button *is* a click, and the window manager's handling of it is correct.

### 3.5 Mouse device path

On mobile, `SDL3Mouse::createStreamMessages()` is a no-op (guarded by
`__ANDROID__`/iOS): the hardware mouse path does not inject a synthetic pointer. The
base `Mouse::createStreamMessages()` in `Core/GameEngine/Source/GameClient/Input/Mouse.cpp`
still creates the ordinary raw-mouse messages for a real mouse or trackpad, and it is
the reference for the engine's message vocabulary. A physical mouse and keyboard remain
first-class on Android.

### 3.6 Camera

Camera motion is applied directly to `TheTacticalView`, not through mouse messages:

- `applyCameraPan(fromPx, toPx)` - direct pan from finger deltas.
- `applyCameraZoom(distDeltaPx)` - direct zoom from pinch spread.
- `applyCameraRotate(deltaRad)` - optional two-finger twist.
- Momentum coasts the release velocity and stops on a new touch.

Screen-edge scrolling is deliberately disabled on touch. It is defined by a pointer
resting near an edge and only ends when a later pointer event reports a position back
inside the safe zone - a condition that cannot occur without a pointer. The code has an
explicit `enforceNoPointerScrollWithoutFinger()` guard for this.

---

## 4. Classic UI

### 4.1 The interface is the retail interface

MYSOREZ loads the original `.wnd` layouts and uses the original `ControlBar` classes.
Its repository contains only three `.wnd` files in git because the rest come from the
player's game data. On Android it ships a few loose layouts in
`android/app/src/main/assets/gamedata/Window/`, including `GroupPanel.wnd`.

The command bar implementation lives in twelve files under
`Core/GameEngine/Source/GameClient/GUI/ControlBar/`:
`ControlBar.cpp`, `ControlBarBeacon.cpp`, `ControlBarCommand.cpp`,
`ControlBarCommandProcessing.cpp`, `ControlBarMultiSelect.cpp`,
`ControlBarObserver.cpp`, `ControlBarOCLTimer.cpp`, `ControlBarPrintPositions.cpp`,
`ControlBarResizer.cpp`, `ControlBarScheme.cpp`, `ControlBarStructureInventory.cpp`,
`ControlBarUnderConstruction.cpp`.

### 4.2 Touch-specific additions to the classic bar

These are the parts that make the 2003 interface usable with a finger, and they are the
core of what this project adopts:

| Addition | Location | Behavior |
|:--|:--|:--|
| Held-button description | `ControlBar::update()` + `TouchInput::reportUiHold` | A finger held on a command button shows its description; releasing while it is shown cancels the press instead of building/buying |
| Force-attack mode button | `ControlBar::initTouchModeButtons()` (`GX_Command_TouchForceAttack`) | Arms the engine's own `isInForceAttackMode()`; next tap is `evaluateForceAttack()` like Ctrl+click |
| Waypoint mode button | `GX_Command_TouchWaypoints` | Toggles `isInWaypointMode()`; every order becomes `MSG_ADD_WAYPOINT` like Alt+click |
| Scatter / formation buttons | `GX_Command_TouchScatter`, `GX_Command_TouchFormation` | Multi-unit order extras |
| Builder page arrows | `addBuilderPageButtons` / `GX_Command_TouchBuilderPage` | Second page of structures on a builder's bar |
| Unit-group touch panel | `ControlBar.cpp` + `GroupPanel.cpp` + `GroupPanel.wnd` | Army column / control-group add, clear and select with a hold gesture and radial feedback |
| Touch order buttons | `ControlBarCommand.cpp` (`collectTouchOrderButtons`, `addTouchOrderButtons`) | Puts the modifier buttons on whichever command set is shown |
| List-box drag scrolling | `GadgetListBoxTouchScrollBegin/Move/End` | Lists follow the finger; release selects nothing |
| Interface scale | `GXUiScale` | Scales the classic layouts (control bar, powers, group panel) as they are parsed and maps scheme coordinates |

The modifier buttons are important design evidence: Ctrl and Alt are not gestures, they
are engine flags. A finger cannot hold a key, so the buttons flip the same flags the key
would. Nothing new is invented below the message boundary.

### 4.3 Control schemes

MYSOREZ carries a launcher-selected "Classic" (retail) or "Tactical" control scheme in
`Core/GameEngine/Include/Common/GXControlScheme.h`. The Tactical scheme comes from
realkot's GeneralsX fork and each behavior can be switched on its own:

| Option | Effect |
|:--|:--|
| `attack_move` | A plain move order for a combat group becomes an attack-move (dozers, harvesters, structures still just move) |
| `army_buttons` | The army column starts with Army (screen/map), Planes, Helicopters and Ground buttons |
| `camera_high` | The camera may zoom out to four times the map's height (3,600 maximum) |

The scheme is read once per process from a `control_scheme` key=value file the launcher
writes; a missing file or key is the retail behavior. The army column's placement under
the Tactical scheme is a pure screen-space policy in
`Core/GameEngine/Include/GameClient/GXArmyPanelLayout.h`.

### 4.4 Interface scaling

`GXUiScale` (`Core/GameEngine/Include/GameClient/GXUiScale.h`,
`Core/GameEngine/Source/GameClient/GUI/GXUiScale.cpp`) provides a per-layout transform
(scale, offset, clamp) driven by the launcher's interface-size setting. The control bar,
the powers tray and the group panel all map through it, including hand-placed scheme
coordinates. The project's own lesson (`LESSON-interface-scale-layouts.md`) records the
rule: every `.wnd` is stretched to the screen, so "make the button bigger" is a scaling
transform, not a resolution trick, and overlaps must be tested against the real retail
windows.

---

## 5. Verified touch behavior inventory

From the project README's gesture table, cross-checked against the state machine and
`TouchInput.cpp`:

| Gesture | Result | Code path |
|:--|:--|:--|
| Tap on the map | Select under finger, or give the implied order | `TouchInput::tap` |
| Tap a unit you own | Select it; a specific interaction (enter, repair) wins | `selectionInteractsWith` + `tap` |
| Double-tap | Select all of that type on screen | `TouchInput::doubleTap` |
| Press and hold, then drag | Selection box | `SELECTING` |
| Drag | Pan camera (direct) | `PANNING` + `applyCameraPan` |
| Two fingers | Pan and zoom together | `TWOFINGER` + `applyCameraPan/Zoom` |
| Long press on map (~0.6 s, no movement) | Cancel armed ability/placement, else clear selection | `PENDING` release + `cancelOrDeselect` |
| Two-finger tap | Same cancel | `TWOFINGER` release |
| Tap minimap | Left-click behavior: order army there, or move camera if nothing selected | window manager / radar callback |
| Hold minimap (~0.6 s), release | Move camera even with an army selected (right-click) | `TouchInput::lookAtRadarPoint` |
| Tap UI button | Press it | `UI_PRESS` |
| Hold UI button | Read description without pressing | deferred press + `reportUiHold` |
| Ability armed: touch, drag, release | Aim with radius circle, fire on release; second finger cancels | `TARGETING` + `beginAiming`/`armedTargetValid` |
| Building picked: tap | Place it; ghost appears under the finger | `PLACING` |
| Drag inside a list | Scroll it | `LIST_SCROLL` |
| Builder bar arrow | Second page of structures | `GX_Command_TouchBuilderPage` |
| Force-attack / waypoint buttons | Ctrl-click / Alt-click equivalents | engine flags |

---

## 6. What MYSOREZ does not provide

These are gaps this project must fill from Reforged or from new work:

- **No twin-thumb/radial HUD.** MYSOREZ never built a separate mobile command interface;
  that is the thing being replaced.
- **No `TouchLayout` option.** There is no ANDROID/PC mode switch. The classic bar is
  the touch interface, full stop.
- **No Reforged HUD layouts.** No Red Alert sidebar, no Key Grid, no Reforged bar.
- **No Reforged renderer or launcher.** Those stay Reforged's.
- **No touch-specific automated tests found.** The checkout has none matching input/UI;
  Reforged's `GeneralsMD/Code/Tests` harness is the better starting point.
- **Retail assets are not in the repository.** Any validation of the real interface needs
  a legal game-data install.

---

## 7. Reuse assessment

### 7.1 Directly portable in substance

- The `TouchInput` semantic layer (`tap`, `doubleTap`, `beginAiming`, `armedTargetValid`,
  `cancelOrDeselect`, `lookAtRadarPoint`, `reportUiHold`, `isDescriptionShown`,
  `withdrawReadButtonPress`).
- The gesture phase model and its thresholds (as a state machine, adapted to Reforged's
  SDL dispatch).
- The "engine flags, not new gestures" approach for force attack and waypoints.
- The UI-press rules: window manager first, deferred press for on-mouse-down buttons,
  hold-to-read.
- Hold-point re-hit-testing instead of storing widget pointers.
- The aim-point pattern (`setTouchAimPoint` / `m_touchAimKnown`) for previews.

### 7.2 Needs adaptation

- SDL event entry points: MYSOREZ owns finger events in `SDL3GameEngine.cpp`; Reforged
  owns them in `SdlInput.cpp` and forwards them to `TouchControls_pointer*`.
- Camera calls: MYSOREZ uses `TheTacticalView->userScrollBy()/userZoom()`; Reforged's
  `TacticalView`/`View` API must be checked for matching entry points.
- Interface scale: MYSOREZ uses `GXUiScale`; Reforged uses `TouchUI` dp helpers and its
  own layout fitting. One framework must own scaling to avoid double transforms.
- Group panel: MYSOREZ drives `GroupPanel.wnd`; Reforged draws its group panel in code
  (`GroupPanel.cpp`) with a different data model.
- Simulation rate: MYSOREZ targets the port's frame pacing; Reforged runs 60 logic Hz.
  Gesture timing must be re-tuned and tested at Reforged's rates.
- Android floor: MYSOREZ supports API 28; Reforged's build is API 33. The higher floor
  is acceptable and stays.

### 7.3 Not portable / not wanted

- The twin-thumb HUD, radial fans and crosshair-order model in Reforged's
  `TouchControls.cpp` - retired after the MYSOREZ path validates.
- The ANDROID/PC touch-layout split as the primary choice.
- MYSOREZ's launcher, renderer, online backend, and build system.

---

## 8. Risks and open questions

| Risk | Why it matters | Mitigation |
|:--|:--|:--|
| Engine divergence | MYSOREZ and Reforged are different forks of the same base with different changes | Port behavior, not files; compile each piece against Reforged headers |
| 60 Hz timing | Gesture thresholds were tuned on a different frame pacing | Centralize thresholds, test at both rates, measure on device |
| Double UI systems | Reforged's classic bar plus MYSOREZ's touch hooks plus remaining TouchUI code | Gate one path at a time; remove dead paths after validation |
| Scaling conflict | `GXUiScale` and `TouchUI` both transform layouts | One owner per layout; assert no double transform |
| Data dependence | Classic UI needs retail `.wnd`/`.big` data | Use a legal local install for device tests; never commit assets |
| Multiplayer regressions | Touch must only emit existing `MSG_DO_*` orders | Message-stream equivalence tests and replay checksum runs |
| Attribution | Large amounts of ported code | Keep headers and annotations; record source commit per port |

Open questions to resolve during implementation:

1. Does Reforged's `View` expose `userScrollBy`/`userZoom` equivalents with the same
   semantics?
2. Which scaling framework survives - `GXUiScale`, `TouchUI`, or a merged one?
3. Does the MYSOREZ group panel replace Reforged's code-drawn one, or does its touch
   behavior get grafted onto the Reforged panel?
4. Which TouchUI-only screens (promotion, communicator, chat) are retired in favor of
   the classic windows?
5. How much of Reforged's `TouchControls.cpp` can be deleted at once without losing
   unrelated game-mode support (Direct Strike, Art of Defense, Apocalypse)?

---

## 9. Evidence index

| Path | Lines (physical) | Role |
|:--|--:|:--|
| `Core/GameEngineDevice/Source/SDL3GameEngine.cpp` | 3,399 | Gesture state machine, camera application, UI press routing |
| `Core/GameEngineDevice/Source/SDL3Device/GameClient/TouchInput.cpp` | 561 | Native battlefield semantics |
| `Core/GameEngineDevice/Source/SDL3Device/GameClient/SDL3Mouse.cpp` | 1,161 | Hardware mouse path; no-op on mobile |
| `Core/GameEngine/Source/GameClient/Input/Mouse.cpp` | 1,390 | Base mouse message vocabulary |
| `Core/GameEngine/Source/GameClient/GUI/ControlBar/*.cpp` | 12 files | Classic command bar and touch affordances |
| `Core/GameEngine/Source/GameClient/GUI/GXUiScale.cpp` | - | Interface scaling |
| `Core/GameEngine/Source/GameClient/GUI/GUICallbacks/GroupPanel.cpp` | - | Army/group touch panel |
| `docs/WORKDIR/lessons/LESSON-touch-input-is-not-a-mouse.md` | - | Design rationale, verified against code |
| `docs/port/TOUCH_CONTROLS.md` | - | Gesture overview and diagnostics |
| `docs/port/ANDROID_PORT.md` | - | Android build and device notes |
