# UI Compatibility Matrix - MYSOREZ versus Reforged

**MYSOREZ reference:** `MYSOREZ/GeneralsZH-Android-Port` at `aeaaf337` (v1.4.3, 2026-11-26)
**Reforged base:** `olcayseygan/CnCGeneralsZH-Reforged` at `f9ad4372` (2026-12-12)

This matrix records, component by component, what exists on each side and what this
project does with it. It is a living document: update the decision and the milestone
when a row is implemented or retired.

## Status legend

| Code | Meaning |
|:--|:--|
| **PORT** | Bring the MYSOREZ implementation/behavior over, keeping its design |
| **ADAPT** | Bring the behavior over into Reforged's existing structure or APIs |
| **KEEP** | Reforged's implementation stays as it is |
| **RECONCILE** | Both sides have a real implementation; decide during the named milestone |
| **RETIRE** | Remove the Reforged implementation after its replacement is validated |
| **NEW** | Nothing exists on either side; write it |

Milestone codes (M0-M9) refer to `IMPLEMENTATION_PLAN.md`.

---

## A. Event capture and gesture recognition

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| A1 | SDL finger event ownership | `SDL3GameEngine::handleTouchEvent` (`SDL_EVENT_FINGER_*`) | `SdlInput.cpp::touchFinger` forwards non-mouse fingers to `TouchControls_pointerDown/Move/Up` | **ADAPT** | Keep Reforged's SDL dispatch; replace what it calls. M2 |
| A2 | Touch-to-mouse synthesis | Disabled (`SDL_HINT_TOUCH_MOUSE_EVENTS=0`, documented in `SDL3GameEngine.cpp`) | Not explicitly set in `SdlInput`/`SdlMouse`; relies on SDL default | **PORT** | Own all fingers explicitly; do not let SDL synthesize a pointer. M2 |
| A3 | Gesture phase machine | `TouchState` with 10 phases (`SDL3GameEngine.cpp`) | Gesture logic embedded in `TouchControls.cpp` (`startGesture`, `followGesture`, grabs) | **PORT** | Reimplement phases over Reforged dispatch; twin-thumb stays default until M7. M2 |
| A4 | Tap versus drag | `TAP_DEAD_ZONE_PX` 16 | Own thresholds in `TouchControls.cpp` | **PORT** | Centralize thresholds. M2 |
| A5 | Long press / hold | `LONG_PRESS_MS` 600; UI hold to read | Back/cancel handling; PC layout long press is a right click | **ADAPT** | One long-press policy for map, bar and lists. M3 |
| A6 | Double tap | `DOUBLE_TAP_MS` 350, `DOUBLE_TAP_DIST_PX` 40 | Own selection logic | **PORT** | Includes the Double Click Guard behavior. M3 |
| A7 | One-finger camera pan | `PANNING` + `applyCameraPan` | Camera stick and two-finger gestures | **PORT** | Direct `TheTacticalView` calls, no mouse messages. M2 |
| A8 | Two-finger pan and zoom | `TWOFINGER` + `applyCameraPan/Zoom/Rotate` | Two fingers plus stick/sliders | **PORT** | Keep pan and zoom live together, no classifier. M2 |
| A9 | Momentum / inertia | `MOMENTUM` phase, friction constants | Not identified as a named feature | **PORT** | Optional setting; stop on new touch. M2 |
| A10 | Two-finger tap cancel | `TWO_FINGER_TAP_MAX_PX` 24 | Not identified | **PORT** | Same cancel precedence as long press. M3 |
| A11 | Finger canceled by OS | Explicit `SDL_EVENT_FINGER_CANCELED` handling | Treated as finger up in `SdlInput` | **ADAPT** | Safe answer is commit nothing. M2 |
| A12 | Screen-edge scroll suppression | `enforceNoPointerScrollWithoutFinger` | Twin-thumb hides the bar; behavior unclear | **PORT** | Needed once the classic bar is back. M3 |
| A13 | Touch diagnostics overlay | `touchDebugEnabled`, `[gxtouch]` logs | Not identified | **PORT** | Required for device validation. M2 |
| A14 | Physical mouse/keyboard | `SDL3Mouse` hardware path | `SdlMouse` hardware path | **KEEP** | Must remain first-class. All milestones |

## B. Battlefield command semantics

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| B1 | Tap resolution | `TouchInput::tap` (armed command, force attack, own object, context order, deselect) | Order logic inside `TouchControls.cpp` | **PORT** | The core of the adoption. M3 |
| B2 | Double-tap mass select | `TouchInput::doubleTap` + `selectMatchingAcrossScreen` | Own selection logic | **PORT** | Fall back to a normal tap. M3 |
| B3 | Armed-command targeting | `TARGETING`, `beginAiming`, `armedTargetValid` | Fan targeting with crosshair and radius | **ADAPT** | Keep drag-to-aim, fire on release. M3 |
| B4 | Force attack | Engine flag `isInForceAttackMode`, `evaluateForceAttack`, bar button | Twin-thumb attack/context keys; engine flag exists | **PORT** | Button on the classic bar. M4 |
| B5 | Waypoints | Engine flag `isInWaypointMode`, bar button | Not identified in the touch HUD | **PORT** | Button on the classic bar. M4 |
| B6 | Scatter / formation | Touch order buttons | Command keys in the fan | **PORT** | Only when multiple units selected. M4 |
| B7 | Selection interaction (enter/repair) | `selectionInteractsWith` via `EVALUATE_ONLY` | Garrison/repair logic in the fan | **ADAPT** | Do not guess; ask the engine. M3 |
| B8 | Selection messages | `MSG_CREATE_SELECTED_GROUP(_NO_SOUND)` | Engine selection APIs | **KEEP** | Same messages, same sounds. M3 |
| B9 | Minimap tap | Ordinary radar click path | Twin-thumb minimap box and map screen | **ADAPT** | Tap orders; hold looks. M5 |
| B10 | Minimap hold to look | `TouchInput::lookAtRadarPoint` | Open big map | **PORT** | Right-click equivalent. M5 |
| B11 | Cancel / deselect | `TouchInput::cancelOrDeselect` | Back key and cancel in `TouchControls` | **PORT** | Same precedence as right click. M3 |
| B12 | Building placement | `PLACING`, `PlaceEventTranslator` | Crosshair placement in `TouchControls` | **ADAPT** | Ghost follows finger; drag rotates. M3 |
| B13 | Movie skip on tap | `TouchInput::skipMovieIfPlaying` | Not identified | **PORT** | Small but user-visible. M3 |
| B14 | Modifier keys as modes | `isInForceAttackMode`, `isInWaypointMode` | Engine flags exist; touch UI differs | **PORT** | Never invent a parallel mode. M4 |

## C. Classic interface and HUD

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| C1 | Command bar | Retail `ControlBar` (12 files in `Core/.../GUI/ControlBar`) | `ControlBar` with four HUD layouts, including Classic/retail (`HUD_LAYOUT_RETAIL`) | **KEEP + FORCE CLASSIC** | Under touch, the classic layout is the interface. M5 |
| C2 | Production interface | Retail command bar | Classic layout | **KEEP** | Verify queue, tabs, cameo pages. M5 |
| C3 | Minimap | Retail radar | Classic layout radar | **KEEP** | Add touch behavior. M5 |
| C4 | Money and power display | Retail | Classic layout | **KEEP** | Readability at phone sizes. M6 |
| C5 | General powers tray | `GenPowersShortcutBar*.wnd` | Classic layout powers tray | **KEEP** | Touch target sizing. M6 |
| C6 | Command descriptions | Hold button, `ControlBar::update`, `reportUiHold` | Twin-thumb fan labels only | **PORT** | Hold-to-read; release cancels. M4 |
| C7 | Deferred press on on-mouse-down buttons | `UI_PRESS`, `deferredPress` | None identified | **PORT** | Prevents accidental purchase. M4 |
| C8 | Builder page arrows | `addBuilderPageButtons`, `GX_Command_TouchBuilderPage` | Classic bar page handling | **PORT** | Second page of structures. M4 |
| C9 | Touch button art | `W3DTouchButtonImages` | None | **PORT** | Draw fallbacks if art is missing. M4 |
| C10 | Twin-thumb HUD | Does not exist | `TouchControls.cpp` (6,742 lines), `TouchControls.h` | **RETIRE** | Only after M7 parity; game modes need a home first. M7 |
| C11 | Reforged / sidebar / Key Grid layouts | Does not exist | `HUD_LAYOUT_REFORGED`, `_SIDEBAR`, `_GRID` | **KEEP desktop** | Not offered under touch. M5 |
| C12 | Touch layout choice | Does not exist (always classic) | `TouchLayout`: `TOUCH_LAYOUT_ANDROID` or `_PC` | **RETIRE / REPLACE** | Keep one touch model; PC layout becomes "mouse and keyboard". M7 |
| C13 | Touch-specific full screens | Classic windows scaled | `TouchUI` promotion, communicator, chat sheets | **RECONCILE** | Retire only when the classic windows reach parity. M6 |
| C14 | Chat and messages | Classic message/chat windows | Twin-thumb message band and chat key | **RECONCILE** | Keep readability work if it can sit on classic windows. M6 |
| C15 | Promotion / science screen | `GeneralsExpPoints.wnd` with touch layout | `GeneralsExpPoints_touchLayout` | **RECONCILE** | Prefer the classic screen plus touch sizing. M6 |
| C16 | Diplomacy / Tab screen | `Diplomacy.wnd` | `Diplomacy_isShown`, `Diplomacy_showCommunicator` | **RECONCILE** | Same question as C13. M6 |

## D. Army column and control groups

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| D1 | Army column | `GroupPanel.wnd` + `GroupPanel.cpp` + `GXArmyPanelLayout` | Code-drawn `GroupPanel.cpp` + Key Grid squad tray | **RECONCILE** | Choose one data model; port MYSOREZ touch behavior. M5 |
| D2 | Control-group add/clear | Hold gesture with radial feedback on the group panel | Group panel press handling | **ADAPT** | Match desktop group keys 1-9, 0. M5 |
| D3 | Army panel show/hide | `ButtonHandle`, `ButtonArmyToggle` | Own panel controls | **ADAPT** | Preserve state across matches. M5 |
| D4 | Tactical army buttons | `GXControlScheme::ARMY_BUTTONS` (Army/Planes/Helicopters/Ground) | Not identified | **PORT** | Part of the Tactical scheme. M6 |
| D5 | Group panel placement | `GXArmyPanelLayout::calculate` | Own layout code | **ADAPT** | Pure function, good for unit tests. M6 |

## E. Control schemes and options

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| E1 | Classic / Tactical scheme | `GXControlScheme` (`attack_move`, `army_buttons`, `camera_high`) | Not identified as one scheme | **PORT** | Launcher or in-game option; default Classic. M6 |
| E2 | Interface size | `GXUiScale` (launcher setting) | `TouchUI` dp helpers, fitted menus | **RECONCILE** | One scaling owner per layout; no double transform. M6 |
| E3 | Touch drag speed | Thresholds are constants | `TouchDragSpeed` option exists | **KEEP + WIRE** | Feed the ported gesture code. M6 |
| E4 | Touch layout option | None | `TouchLayout` (Android/PC) | **RETIRE / REPLACE** | Removed once classic touch is the only touch model. M7 |
| E5 | HUD layout option | None | `HudLayout`, `HudWidth` | **KEEP desktop** | Hidden under touch. M5 |
| E6 | Alternate mouse / control preferences | `OptionPreferences::getAlternateMouseModeEnabled` | Existing engine option | **KEEP** | Must not conflict with touch modes. M4 |

## F. Platform, build and rendering

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| F1 | Android Gradle shell and launcher | `android/` (GeneralsX app) | `GeneralsMD/Android` (Reforged app) | **KEEP REFORGED** | This is Reforged's product identity. M1 |
| F2 | Android API floor | `minSdk 28` | `minSdk 33` | **KEEP REFORGED** | The higher floor is acceptable. M1 |
| F3 | Renderer | DXVK to Vulkan, or GLES | Reforged D3D11/D3D9/Metal/Vulkan/Android backend | **KEEP REFORGED** | Do not port MYSOREZ graphics. M1 |
| F4 | Simulation rate | Port's frame pacing | 60 logic Hz, multithreaded | **KEEP REFORGED** | Re-tune gesture timing and test. M2 |
| F5 | Camera API | `TheTacticalView->userScrollBy/userZoom` | Reforged `View`/`TacticalView` API | **ADAPT** | Verify matching entry points before porting camera code. M2 |
| F6 | Input device discovery | `SDL3Mouse` | `SdlMouse` | **KEEP REFORGED** | Hardware mouse stays. M1 |
| F7 | App lifecycle / render gate | `SAGE_MOBILE_PLATFORM` handling | Reforged Android activity | **KEEP REFORGED** | Do not duplicate. M1 |

## G. Tests, diagnostics and documentation

| # | Capability | MYSOREZ reference | Reforged today | Decision | Notes / milestone |
|--:|:--|:--|:--|:--|:--|
| G1 | Input test harness | None found | `GeneralsMD/Code/Tests/test_sdl_input.cpp`, `test_minimap_input.inc`, `test_production_input.inc` | **KEEP + EXTEND** | Add gesture and command-resolution cases. M2-M7 |
| G2 | Touch design documentation | `docs/port/TOUCH_CONTROLS.md`, `LESSON-touch-input-is-not-a-mouse.md` | No equivalent | **IMPORT / ADAPT** | Keep the lesson, rewrite paths for this fork. M0 |
| G3 | Touch debug overlay | `[gxtouch]` logging and overlay | Not identified | **PORT** | Runs on device and in desktop `-touch`. M2 |
| G4 | Replay / multiplayer equivalence | Engine message vocabulary | Existing replay and network tests | **KEEP + TEST** | Every milestone gate. M3-M8 |
| G5 | Device test matrix | Documented in `ANDROID_PORT.md` | Existing Android support | **KEEP + EXTEND** | See `VALIDATION_PLAN.md`. M1-M9 |

---

## Summary of decisions

| Decision | Rows | What it means |
|:--|:--|:--|
| **PORT** | A2, A3, A4, A6, A7, A8, A9, A10, A12, A13, B1, B2, B4, B5, B6, B10, B11, B13, B14, C6, C7, C8, C9, D4, E1, G3 | MYSOREZ behavior is the design |
| **ADAPT** | A1, A5, A11, B3, B7, B9, B12, D2, D3, D5, F5 | MYSOREZ behavior, Reforged structure |
| **RECONCILE** | C13, C14, C15, C16, D1, E2 | Both have real implementations; decide with evidence |
| **KEEP** | A14, B8, C1-C5, F1-F4, F6, F7, G1, G4, G5 | Reforged (or the shared engine) is the base |
| **RETIRE** | C10, C11 (touch only), C12, E4 | Remove only after the replacement validates |
