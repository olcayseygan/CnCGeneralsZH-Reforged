# Touch parity - MYSOREZ architecture in this fork

Last updated: 2026-12-14
Reference: `_reference/GeneralsZH-Android-Port` (MYSOREZ/GeneralsZH-Android-Port, commit `aeaaf337`, v1.4.3)
Sources compared: `Core/GameEngineDevice/Source/SDL3GameEngine.cpp` (gesture machine) and
`Core/GameEngineDevice/Source/SDL3Device/GameClient/TouchInput.cpp` (what a gesture means)
against `GeneralsMD/Code/GameEngine/Source/GameClient/ClassicTouch.cpp` and
`GeneralsMD/Code/GameEngine/Source/GameClient/TouchInput.cpp`.

The rule this port follows is MYSOREZ's: **touch input is not a mouse**
(`_reference/.../docs/WORKDIR/lessons/LESSON-touch-input-is-not-a-mouse.md`). Buttons and menus
are driven through the window manager (a tap on a button *is* a click); battlefield gestures are
resolved natively through `pickDrawable` / `screenToTerrain` / `evaluateContextCommand` /
`selectDrawable`, never by synthesizing `MSG_RAW_MOUSE_*`.

## Architecture mapping

| MYSOREZ | Here | Notes |
|---|---|---|
| `SDL3GameEngine.cpp` `TouchState` machine | `ClassicTouch.cpp` | phases, thresholds and reasons kept; SDL plumbing mapped onto SdlInput |
| `TouchInput.cpp` | `TouchInput.cpp` | the four engine calls, unchanged |
| `SDL3Device` event pump | `GameEngineDevice/Source/SdlDevice/GameClient/SdlInput.cpp` | routes each finger to ClassicTouch when the PC/classic layout is on |
| Touch input overlay (Setup -> Diagnostics) | not ported | the `[gxtouch]` logcat trace replaces it for diagnosis |

## Required behaviors

Status is what the code does; a behavior is only *validated* after it was exercised on the device.

| Behavior | Status | Where |
|---|---|---|
| UI tap: activate the button exactly once | Implemented | `ClassicTouch.cpp` UI_PRESS; deferred press for fire-on-down buttons |
| UI long press: show its description, activate nothing | **Partial**: the press is suppressed on release while a description is up, but the description itself cannot appear yet - `ControlBar::setTouchHoldPoint` / `isBuildTooltipLayoutVisible` are stubs in `TouchInput.cpp` | `TouchInput.cpp` `reportUiHold`, `isDescriptionShown` |
| Battlefield tap: native selection or contextual order | Implemented | `TouchInput::tap` |
| Double tap: select visible units of the same type | Implemented | `TouchInput::doubleTap` -> `selectMatchingAcrossScreen` |
| One-finger drag: camera movement | Implemented | `ClassicTouch.cpp` PANNING (+ momentum) |
| Long press followed by drag: selection rectangle | Implemented | `ClassicTouch.cpp` SELECTING (hold 250 ms, then drag) |
| Stationary long press: cancel or deselect | Implemented | `ClassicTouch.cpp` PENDING release -> `cancelOrDeselect` |
| Two-finger tap: cancel or deselect | Implemented | `ClassicTouch.cpp` TWOFINGER release when neither finger moved |
| Two-finger movement: pan and zoom | Implemented | `ClassicTouch.cpp` TWOFINGER per frame |
| Second finger during ability targeting: cancel the ability | Implemented, as MYSOREZ: the two-finger tap calls `cancelOrDeselect` (a moving second finger pans instead) | `ClassicTouch.cpp` TWOFINGER release |
| Minimap tap: contextual order or camera | Implemented: left click replay (orders / camera when nothing is selected) | WM replay in `ClassicTouch.cpp` |
| Minimap long press: camera without orders | Implemented | `TouchInput::lookAtRadarPoint` from the PENDING release |

## Remaining discrepancies against MYSOREZ

1. **UI long press description.** MYSOREZ's `ControlBar::setTouchHoldPoint(x, y, held)` lets
   `ControlBar::update()` re-hit-test the held point every frame (widget pointers do not survive
   a bar rebuild) and keep the description popup alive; `isBuildTooltipLayoutVisible()` reports it
   so the release can withdraw the press. Here both are no-op stubs. Consequence: a long hold on
   a command button currently activates it on release instead of reading its description.
2. **Double-tap guard hint.** MYSOREZ calls `InGameUI::triggerTouchAttackMoveGuardHint(&pos)`
   after a double tap on bare ground in guard mode; this engine has only the mouse-position
   reading version, so the guard order is given without its ground decal.
3. **Shell long-press right-click.** MYSOREZ replays a right-click on shell UI after a 600 ms
   hold (the lobby's player menu). Here it was deliberately removed at the owner's request: a
   tap is always a left click, however long the finger rests. A right-click gesture can return
   as an explicit gesture if a menu needs it.
- **Touch input overlay.** MYSOREZ ships an on-screen overlay (gesture phase, pointer, camera
  anchor). Not ported; the `[gxtouch]` logcat trace covers the same values for diagnosis.
- **`getWindowForInputAt` vs `getWindowUnderCursor`.** Same semantics (skip
  `WIN_STATUS_NO_INPUT`); the name differs because the engines differ.

## The lifecycle trace (diagnosing a button)

Added in `89d259896`; see `GameClient/TouchTrace.h` for the field list. Read a tap's chain as:

```
map / px        SDL window coordinate -> game pixel    (SdlInput.cpp)
down            finger down
hit             window pointer, status (WIN_STATUS_ENABLED bit), style
ui_down         a real UI press began
wmi             each input message a window got, and its handled/ignored answer
gbm             a push button sent GBM_SELECTED (1 = on down, 2 = on up, -1 = up ignored)
cb              the control bar callback received it (window, control id, message)
ui_up           release: deferred press, description held, canceled
```

A tap that never reaches `gbm`/`cb` failed before activation (hit test, enabled state,
or dispatch); one that reaches `cb` failed in the command itself. `pending_up` / `wm` /
`tap*` cover the battlefield path instead.
