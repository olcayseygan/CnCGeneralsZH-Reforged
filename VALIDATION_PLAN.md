# Validation Plan - Reforged Mobile Classic

**Applies to:** this fork of `CnCGeneralsZH-Reforged`
**Reference behavior:** `MYSOREZ/GeneralsZH-Android-Port` at `aeaaf337` (v1.4.3)

Validation has two jobs: prove that the MYSOREZ interaction model works in Reforged,
and prove that adopting it did not regress the game. Every milestone in
`IMPLEMENTATION_PLAN.md` has a gate; no gate is passed on "it looked fine once".

---

## 1. Principles

1. **Determinism first.** Touch must only produce the orders the mouse path already
   produces. Any new `MSG_*` in the 1000-1999 network range is a failure, not a feature.
2. **Automate the classifier and the message stream; hand-test the feel.** Gesture
   classification, coordinate mapping, hit-testing and command resolution are unit
   testable. Camera inertia, touch latency and readability need a device.
3. **Test the real interface.** Classic UI tests run against the real `.wnd` layouts
   and a legal game-data install, not a mock rectangle.
4. **One variable at a time.** The twin-thumb path stays available as a control until
   M7, so a failure can be attributed.
5. **A bug report carries evidence.** The touch overlay log (`[gxtouch]`), device,
   resolution, build commit and steps are part of the report.

---

## 2. Test layers

| Layer | What it proves | Where |
|:--|:--|:--|
| Unit | Pure functions: phase classification, thresholds, region math, group-panel layout | `GeneralsMD/Code/Tests` C++ harness |
| Input integration | Synthetic SDL events through `SdlInput_dispatch` reach the right state | `GeneralsMD/Code/Tests/test_sdl_input.cpp` |
| Command equivalence | The same screen point and game state produce the same `MSG_DO_*` as the mouse path | New test cases beside `test_minimap_input.inc` / `test_production_input.inc` |
| Replay | Recorded replays still verify to the same checksum | `run_replay_check.sh`, existing replay tooling |
| Network | Touch and mouse clients exchange identical orders | LAN match, existing net checks |
| UI golden | Classic bar, radar and powers render at expected positions on a resolution sweep | Screenshot comparison, manual until a golden harness exists |
| Device | Feel, latency, insets, cutouts, real GPU drivers | Phone and tablet matrix |
| Desktop regression | Windows/macOS/Linux builds unchanged | Existing CI and manual smoke |

---

## 3. Device matrix

Minimum before M7 sign-off:

| Axis | Required coverage |
|:--|:--|
| Android version | API 33 (floor), one current release (API 35/36) |
| Form factor | Phone (roughly 6"), tablet (roughly 10") |
| Resolution / aspect | 1920x1080, 2400x1080 (20:9), 2560x1600 (16:10 tablet), 4:3 tablet |
| Display features | Gesture navigation insets, a display cutout, and none |
| GPU path | Vulkan and GLES, at least one Adreno and one Mali device |
| Input hardware | Touch only; Bluetooth/USB mouse; keyboard; DeX or equivalent if the build supports it |
| Orientation | Landscape (supported play); portrait launch/menus as the launcher allows |
| Game data | A legal Zero Hour install with the classic `Window\` layouts |

Record the exact device, driver, build commit and settings with every run.

---

## 4. Automated tests

### 4.1 Gesture classifier (new)

Drive the classifier with synthetic event sequences and assert the resulting phase and
the emitted actions:

| Case | Expectation |
|:--|:--|
| Down, 5 px move, up inside tap window | Tap |
| Down, 5 px move, up after `DOUBLE_TAP_MS` | Two independent taps |
| Down, up, down within 350 ms and 40 px | Double tap |
| Down, 30 px move | Panning, no click |
| Down, hold 700 ms, up without moving | Long press / cancel, no click |
| Down, hold 300 ms, move 30 px | Selection box |
| Two fingers down, spread and move | Pan and zoom both applied |
| Two fingers down, both within 24 px, up | Two-finger tap cancel |
| Down, OS cancels | Nothing committed |
| Fast pan release | Momentum starts, stops at the threshold, stops on new touch |
| Down on a command button, hold past description delay, release | Description shown; no command fired |
| Down on a command button, quick tap | Command fired exactly once |
| Armed command, down on map, drag, up | Aim point follows; command fires at release |
| Armed command, down on dialog widget | Widget gets the press; no aiming |
| Pending building, down on map, drag | Placement anchor set; drag rotates |
| Down on a list box, drag | List scrolls; release selects nothing |

### 4.2 Input integration

Extend `test_sdl_input.cpp`'s synthetic-event harness:

- every finger type (`FINGER_DOWN/MOTION/UP/CANCELED`) reaches the expected consumer;
- the first finger turned into a mouse by SDL is still owned by the touch layer and
  does not produce a phantom pointer position;
- touch-to-mouse synthesis is off;
- `SdlInput_toGamePixels` maps window points to game pixels at odd aspect ratios and
  with insets;
- a physical mouse event and a touch event in the same frame do not corrupt each other.

### 4.3 Command equivalence

For a fixed scenario (map, units, selection, fog state), feed a screen point through the
mouse path and through the touch path and compare the resulting order message
(type and arguments):

- select own unit;
- select enemy unit;
- move to ground;
- attack enemy;
- enter own transport;
- repair own building;
- force attack own unit;
- force attack ground;
- waypoint chain;
- armed special power on valid and invalid ground;
- rally point on a factory;
- sell/repair from the bar;
- minimap left-click with and without a selection;
- minimap hold-to-look.

### 4.4 Replay and network

- Record a mouse-input replay at the M1 baseline; play it after every milestone and
  compare the final checksum.
- Record a touch-input replay in each touch milestone; play it back on a desktop build.
- LAN match Android (touch) versus desktop (mouse); verify no desync and identical
  command logs.
- Save, quit, relaunch, load, continue.

### 4.5 Build matrix

- Android debug and release (`build-android.sh`).
- Windows x64, Linux x86_64, macOS as the repository supports them.
- `ctest` on each platform that has it.
- A build with the classic-touch flag off and on.

---

## 5. Manual functional scripts

Each script is: preconditions, steps, expected result. Run on a phone and a tablet.

### 5.1 Classic UI rendering

1. Start a skirmish on the Classic HUD layout.
2. Expected: command bar, radar, money, power bar, tabs, powers tray and message area
   are all inside the safe area, readable, and not overlapped by each other or by
   insets/cutouts.
3. Rotate or change resolution, restart the match.
4. Expected: the layout refits; no double-scaled widgets; no control off-screen.

### 5.2 Unit and building selection

1. Tap a single unit. Expected: selected, voice response, portrait correct.
2. Tap a building. Expected: selected, production tabs correct.
3. Tap empty ground with something selected. Expected: deselect.
4. Tap your own transport with infantry selected. Expected: enter, not select.
5. Tap your own damaged tank with a dozer selected. Expected: repair order.

### 5.3 Group selection

1. Double-tap a unit type. Expected: all of that type on screen selected.
2. Press-hold-drag a box. Expected: box drawn, units inside selected on release.
3. Tap a group-panel button 1. Expected: group selected.
4. Hold a group-panel button, add units, release. Expected: group updated with feedback.
5. Hold again to clear. Expected: group cleared.

### 5.4 Camera gestures

1. Drag one finger. Expected: camera pans directly, no selection box, no click.
2. Flick and release. Expected: momentum coasts and stops.
3. Two fingers. Expected: pan and zoom together.
4. Touch during momentum. Expected: coast stops immediately.
5. Screen edge with no finger. Expected: no scrolling.
6. Camera at all zoom limits. Expected: clamped, no jitter.

### 5.5 Minimap

1. Tap minimap with nothing selected. Expected: camera moves there.
2. Tap minimap with an army selected. Expected: army ordered there (mouse left-click behavior).
3. Hold minimap with an army selected. Expected: camera moves there, army does not.
4. Drag on the minimap. Expected: matches the desktop drag behavior.
5. Open the big map if the classic UI keeps one. Expected: scrub, close, no stuck state.

### 5.6 Production

1. Select a factory, queue a unit, cancel it, queue again.
2. Queue multiple units by repeated taps; verify the hold-repeat behavior if enabled.
3. Select a builder, flip to the second structure page, build each structure.
4. Sell, repair, upgrade, and evacuate from the command bar.
5. Expected: every command fires once, never on a hold-to-read, and the queue matches
   the desktop behavior.

### 5.7 Building placement

1. Pick a building. Expected: no ghost before the finger touches the map.
2. Touch and drag. Expected: ghost follows the finger, orientation rotates.
3. Release on valid ground. Expected: placed.
4. Release on invalid ground. Expected: refusal message, no loss.
5. Long press / cancel. Expected: placement cancelled.

### 5.8 General powers

1. Open the powers tray, pick a targeted power.
2. Touch, drag, release. Expected: radius follows, validity feedback, fire on release.
3. Second finger. Expected: cancel, power preserved.
4. Pick a non-targeted power. Expected: fires immediately.

### 5.9 Force attack and waypoints

1. Select combat units, enable Force Attack, tap an own unit.
2. Expected: attack order, not selection; mode stays on until toggled or cancelled.
3. Enable Waypoints, issue three orders.
4. Expected: waypoint markers; the unit follows them.
5. Cancel. Expected: mode and selection clear per the MYSOREZ precedence.

### 5.10 Abilities and targeting

1. Arm an ability that needs a target. Expected: radius appears when aiming starts.
2. Drag around the map. Expected: radius follows, never freezes at the previous spot.
3. Release on a valid target. Expected: fires.
4. Release on invalid ground. Expected: rejected with feedback, mode cleaned up.
5. Open a dialog while armed. Expected: dialog taps are dialog taps.

### 5.11 Scrollable menus and lists

1. Open the map list, player list, chat log and a long options page.
2. Drag to scroll; flick.
3. Expected: list follows the finger, no accidental selection on release, no stuck
   scroll, no empty scrollbar when content fits.

### 5.12 Physical mouse and keyboard

1. Connect a mouse. Expected: cursor visible, hover and click normal, touch still works.
2. Connect a keyboard. Expected: hotkeys, Escape, chat, modifiers (Ctrl force attack,
   Alt waypoints) normal.
3. Use both in one match. Expected: no state corruption.

### 5.13 Multiplayer and simulation regression

1. Host a LAN match on desktop, join from Android.
2. Play 10 minutes with touch orders, abilities, powers and production.
3. Expected: no desync, no disconnect, identical player states.
4. Play a recorded replay from an older build.
5. Expected: same checksum as the recording platform.

---

## 6. Milestone gates

| Milestone | Automated | Device | Exit |
|:--|:--|:--|:--|
| M1 baseline | Existing suite green | Baseline scripts | Behavior recorded on phone and tablet |
| M2 input foundation | Classifier + SDL integration | Camera, tap, cancel with overlay on | Flag on works; flag off unchanged |
| M3 battlefield | Command equivalence, replay | 5.2, 5.4, 5.7, 5.8, 5.9, 5.10 | Full skirmish with touch orders; bar may still be the twin-thumb one |
| M4 classic bar | Bar input tests | 5.1, 5.5, 5.6, 5.11 | Full skirmish, touch only, no twin-thumb needed for bar |
| M5 HUD/army/minimap | Group-panel layout tests | 5.3, 5.5 | Full match without twin-thumb HUD |
| M6 menus/scaling | Golden layouts | 5.1, 5.11, first-run flow | New install usable end to end |
| M7 default switch | Suite + replay | Full matrix smoke | Classic is default; radial unreachable |
| M8 parity | Replay, network, build matrix | Full manual matrix | No regressions; failures triaged |
| M9 release | Clean build + checksum | Fresh-device install | Verified APK |

---

## 7. Diagnostics and bug reports

Required for any touch issue:

- Build commit and version.
- Device, Android version, GPU/driver, resolution, insets.
- Whether a mouse or keyboard was connected.
- Touch overlay on: gesture phase, finger position, engine pointer position, camera
  scroll anchor, written to the log as `[gxtouch]` lines.
- Steps, expected, actual, and a screenshot or video if possible.

The four values agreeing is the normal case. Every touch bug in the MYSOREZ history was
one of them disagreeing, so the overlay is the first diagnostic, not the last.

---

## 8. Acceptance criteria

The project is validated when:

- All automated suites pass on Android and desktop.
- The full manual matrix passes on at least one phone and one tablet.
- Mouse-recorded replays still verify; touch-recorded replays verify on desktop.
- A LAN match between touch and mouse clients completes without desync.
- No touch-only message type exists in the network range.
- The classic bar is usable touch-only, and the twin-thumb HUD is unreachable in normal
  play.
- Physical mouse and keyboard still work on Android and on every desktop platform.
- The five project documents match the shipped behavior.

A failure is either fixed or recorded as a known limitation with a product decision.
It is never silently waived.
