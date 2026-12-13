# Mobile UI Redesign - Reforged Mobile Classic

**Status:** project direction, adopted 2026-12-13
**Base project:** this fork of [`olcayseygan/CnCGeneralsZH-Reforged`](https://github.com/olcayseygan/CnCGeneralsZH-Reforged)
**UI and control reference:** [`MYSOREZ/GeneralsZH-Android-Port`](https://github.com/MYSOREZ/GeneralsZH-Android-Port)

This is the maintained Android fork of Zero Hour Reforged that adopts and preserves the
MYSOREZ Classic UI and touchscreen control experience. MYSOREZ is the UI and control
reference, not merely a source of gesture ideas: its classic interface and interaction
model are integrated into the Reforged codebase.

The source-level investigation behind this document is in
[`MYSOREZ_SOURCE_AUDIT.md`](MYSOREZ_SOURCE_AUDIT.md), the component mapping in
[`UI_COMPATIBILITY_MATRIX.md`](UI_COMPATIBILITY_MATRIX.md), the ordered work in
[`IMPLEMENTATION_PLAN.md`](IMPLEMENTATION_PLAN.md), and the test requirements in
[`VALIDATION_PLAN.md`](VALIDATION_PLAN.md).

---

## 1. Project goal

Combine two maintained codebases into one coherent Android Zero Hour experience:

- **Reforged engine.** The Reforged game engine and its improvements: 64-bit build,
  60 Hz simulation, multithreaded logic, reworked renderer, bug fixes, AI, and its
  existing Android build infrastructure.
- **MYSOREZ Classic UI.** The original Zero Hour command bar, production interface,
  minimap, army panel, control groups, and the touch interaction model built around
  them.

The target is not a new mobile HUD and not a mouse emulation layer. It is the classic
interface, made usable with a finger.

---

## 2. Source baseline

| Item | Value |
|:--|:--|
| Reforged base | `olcayseygan/CnCGeneralsZH-Reforged`, `main` at `f9ad43727f4ce8f1e42acd743b4bb776bc169528` (2026-12-12) |
| This fork | `shietgrupe-cpu13/CnCGeneralsZH-Reforged` |
| MYSOREZ reference | `MYSOREZ/GeneralsZH-Android-Port`, `main` at `aeaaf33727eef5e4ba4ab11ccc9a3f7a75867a7e` (v1.4.3, 2026-11-26) |
| Licences | Both projects are GPL-3.0-or-later with Electronic Arts additional terms (`LICENSE.md`) |
| Target platform | Android, arm64-v8a |

The MYSOREZ tree is kept outside version control in `_reference/GeneralsZH-Android-Port`
(ignored through `.git/info/exclude`) and is used read-only for study.

---

## 3. Source project responsibilities

### 3.1 CnCGeneralsZH-Reforged - base

Retain and maintain:

- the existing Reforged game engine;
- the existing Android build infrastructure (`build-android.sh`, `GeneralsMD/Android`);
- existing game functionality and improvements;
- existing mod compatibility where supported;
- existing engine optimizations;
- existing renderer and platform integration;
- existing desktop functionality (Windows, macOS, Linux).

### 3.2 MYSOREZ - UI and controls baseline

Study, adopt and maintain:

- the classic Zero Hour interface;
- the classic command bar and production interface;
- the original-style minimap and army panel;
- the army column and control groups;
- the Classic and Tactical control schemes where applicable;
- native touchscreen gestures;
- touch-aware command processing;
- minimap touch behavior;
- building placement and ability targeting;
- touch-aware UI interaction and scrolling.

Reforged's current twin-thumb/radial-menu interface is **not** substituted for the
MYSOREZ interaction model.

---

## 4. Required UI and control behavior

### 4.1 Preserve

- Classic command bar.
- Classic production interface.
- Classic building and unit commands.
- Minimap.
- Money and power display.
- General powers.
- Army column.
- Control groups.
- Contextual commands.
- Original-style interface proportions and artwork.

### 4.2 Adopt from MYSOREZ

- Single-tap selection and contextual orders.
- Double-tap same-unit selection.
- Long-press and drag selection.
- One-finger camera movement.
- Two-finger camera movement and zoom.
- Long-press cancellation.
- Minimap touch navigation.
- Touch-aware building placement.
- Ability targeting.
- Touch-aware command buttons.
- Army column and control-group gestures.
- Classic and Tactical control schemes where supported.

The exact behavior is verified against MYSOREZ source code, not reimplemented from
assumptions. The verified inventory is in `MYSOREZ_SOURCE_AUDIT.md` section 5.

### 4.3 Deliberately not wanted

- Reforged's twin-thumb interface as the primary mobile experience.
- Reforged's radial-menu interaction model.
- A completely new mobile HUD.
- A mouse-emulation-only implementation.
- A second competing command interface.
- Removal of working game functionality.
- Breaking desktop or multiplayer behavior.

---

## 5. Design rules

1. **One interface at a time.** The classic command bar is the mobile interface. There is
   no parallel radial HUD competing with it once the port is complete.
2. **Native touch, not a synthetic pointer.** Battlefield input resolves what the player
   meant through the engine's own rules (`pickDrawable`, `screenToTerrain`,
   `evaluateContextCommand`, selection APIs). A finger is not converted into a stream of
   `MSG_RAW_MOUSE_*` messages. Taps on buttons remain ordinary clicks, because a tap on a
   button *is* a click.
3. **The engine's vocabulary is the boundary.** Touch input produces the same
   `MSG_DO_*` orders the mouse path produces, issued by the same engine code, so
   multiplayer and replays stay compatible.
4. **The UI is the retail UI.** Layouts, command bar structure, powers tray and minimap
   follow the original interface, scaled for phone and tablet sizes.
5. **Desktop stays desktop.** Keyboard, mouse, existing HUD layouts and all non-touch
   behavior remain available and unregressed.
6. **No destructive rewrite before evidence.** Port, adapt, gate behind a switch, compare,
   and only then retire the old path.
7. **Attribution travels with the code.** Every ported file keeps its original copyright
   and GPL notice; new integration points are annotated with their source.

---

## 6. Integration strategy

1. Audit both repositories (done for this baseline; see `MYSOREZ_SOURCE_AUDIT.md`).
2. Identify MYSOREZ's actual UI, control and input implementation.
3. Map corresponding Reforged classes, interfaces and dependencies.
4. Decide which components port directly and which need adaptation.
5. Maintain the compatibility matrix (`UI_COMPATIBILITY_MATRIX.md`).
6. Follow the ordered integration plan (`IMPLEMENTATION_PLAN.md`).
7. Integrate the MYSOREZ Classic UI and touch architecture into the Reforged engine.
8. Remove or retire conflicting Reforged mobile controls only after their replacements
   are validated.
9. Preserve desktop controls and existing game behavior.
10. Build and validate the integrated Android version (`VALIDATION_PLAN.md`).

Do not blindly overwrite Reforged source files with MYSOREZ files. Engine-version
differences, SDL integration, UI interfaces, command processing, game-state dependencies
and platform-specific behavior are reconciled deliberately.

---

## 7. Deliverables

The audit phase produced:

1. `MOBILE_UI_REDESIGN.md` - this project direction.
2. `MYSOREZ_SOURCE_AUDIT.md` - actual source-code investigation.
3. `UI_COMPATIBILITY_MATRIX.md` - MYSOREZ versus Reforged implementation mapping.
4. `IMPLEMENTATION_PLAN.md` - ordered integration milestones.
5. `VALIDATION_PLAN.md` - automated and device-testing requirements.

Implementation deliverables follow the milestones in `IMPLEMENTATION_PLAN.md`.

---

## 8. Licensing and attribution

Both source projects descend from Electronic Arts' 2025 GPL release of the Generals and
Zero Hour source. Both carry GPL-3.0-or-later with EA additional terms in `LICENSE.md`.

- Keep the existing licence and copyright notices in every file.
- Keep MYSOREZ's `GeneralsX @...` annotations when porting its code, alongside the
  integration annotation for this fork.
- Do not remove attribution to Electronic Arts, TheSuperHackers, MYSOREZ/GeneralsX, or
  Reforged contributors.
- Do not bundle copyrighted retail game assets. The APK carries code, not game data.

---

## 9. Success criteria

The project succeeds when, on Android:

- the classic command bar, production interface, minimap, powers and army panel are the
  match interface;
- a player can select, group, command, build, place, aim, and cancel entirely by touch,
  using the MYSOREZ interaction model;
- the twin-thumb HUD is no longer required or shown;
- desktop input and HUD behavior are unchanged;
- multiplayer and replay compatibility are preserved (same order messages, same
  checksums on identical inputs);
- the Android build is reproducible from this repository.

---

## 10. What this project is not

- It is not a new mobile HUD.
- It is not a port of MYSOREZ's renderer, launcher or online backend over Reforged's.
- It is not a wholesale replacement of Reforged with MYSOREZ.
- It is not a reason to regress Reforged's desktop builds, mod support, or simulation.
