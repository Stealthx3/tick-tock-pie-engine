# Status

## Check first: the pointer position at the moment Meta is pressed (answered 2026-11-29)

**Result: solved without a KWin plugin.** A KWin *script* (JavaScript, packaged, no compiled code) registers Meta as a global shortcut. When it fires, the script reads `workspace.cursorPos` and calls the pie host over D-Bus with that position, so the host knows where the pointer was when Meta was pressed, before the pie surface exists. Measured in a headless nested KWin (Plasma 6.8.3 and 6.6.7): the pie opened at exactly the pointer, 0 ms after the call arrived. The script and host are tick-tock-input's `tick-tock-first-test` (`src/host/firsttest/`).

What did not work, for the record:

- **KWin's `[ModifierOnlyShortcuts]` in kwinrc** (Plasma 5's route for Meta): KWin 6.8 no longer reads it; modifier-only shortcuts now go through the kglobalaccel built into KWin. A plain global shortcut with the key "Meta" works there, which is what the script uses.
- **Asking the pie surface:** a full-screen layer-shell overlay that appears under a still pointer received no pointer position (no `wl_pointer.enter` and no Qt Enter event) within 400 ms in the nested session; it learns the position only at the next motion. The host keeps this route, with a fallback to the screen center, for callers without a position.

Still to check on real hardware (tick-tock-shell's checklist): Meta in a full login session, where plasmashell also registers Meta for its launcher (see Open points).

## Geometry and look split (for tick-tock-themes): in review

Branch `look-split`. The engine keeps layout, hit testing and the state machine; looks come from themes (case study p. 71; rule 1.19). `docs/looks.md` is the look contract.

- `PieView` is now the look host: it draws with `look` (a Component), or with the engine's `PlaceholderLook` (the M1 placeholder drawing, moved unchanged) when none is set.
- `PieController.pointer` (read only): where the pointer was last seen, so a look can draw an aim hand that follows it (motion studies: "the aim hand follows the pointer smoothly in the default look").
- A look reads the controller's properties and events and never calls its intents, so a theme cannot change slice order, directions, hit targets or actions.
- Test: `tick-tock-pie-engine.renderer.pieview` checks that a given look is used, gets the controller and the speed, sees the laid-out slices and the pointer, and that clearing it brings the placeholder back.
- Hosts that use `PieView` keep working unchanged; with a theme they set `look` (tick-tock-themes' `ThemedLook`).

## Milestone M1 (first test): built, in review

Branch `m1-first-test`. Exit check, *a pie opens at the cursor on Meta and switches windows in the nested kwin_wayland session, with no KWin plugin, and the engine's state machine tests pass*: **passed** in the lab, on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), as `tick-tock-input.e2e.first-test` inside tick-tock-shell's integration build.

What this project adds:

- **The menu model and its data format, version 1** (`src/core/menu.h`, `menuformat.h`; documented in `docs/menu-model.md`, a shared interface owned here). Newer versions are refused; unknown keys warn; ids, labels, types and sibling ids are validated.
- **Layout** (`geometry.h`): slices clockwise from the top; edge fans facing into the screen (rule 1.6); lists below the third level (2.23) and, until the reel exists, for more than eight slices (2.21); child rings around one hub; zoom changes only size (1.15).
- **Hit testing** by angle outside the hub, out to the screen edge (1.12); in a fan, directions behind the edge go to the nearer end slice; parent nodes of a chain answer only a click that starts and ends on them.
- **The state machine** (`statemachine.h`): aim; one-stroke choice; click; release in the hub after a held summon keeps the pie open; out and back to the hub cancels; Esc and right-click go back a level, then close; a deliberate hub click asks for home; dimmed slices take no aim and do nothing; quick-select; zoom; switching mode keeps the path.
- **The placeholder renderer**: `PieController` and `PieView.qml` (plain wedges in the system palette; bloom 280 ms, aim fill 120 ms, drain 180 ms from the motion studies).
- **Tests**: the README's three done-when checks (every slice hit anywhere in its sector to the screen edge at four zooms; one stroke giving the same item as a node chain, as child rings aimed by angle, and stepped with keys, at four zooms; the Back, hub-to-home and dismissing tables) plus format, edge fans and an offscreen renderer test.

## Proposed: the anchored, hubless fan (for The Timepiece)

Branch `hubless-fan`, from the Timepiece session. Pies opened from The Timepiece have no hub of their own: the clock (or the band that was clicked) takes the hub's place, and the aimed item's name and metadata sit on a small plate just past the fan's apex, outside the rim on the fan's center line (rule 4.2; motion brief, "The Timepiece"). They radiate from the clock or band and rest on the Timepiece's inner edge: a half circle along an edge, a quarter fan in a corner, chosen by where the Timepiece sits rather than by how close the pointer is to the screen edge (rules 4.2, 4.13 to 4.15).

- Core: `Anchor` (form, span start, hubless, dead-zone radius) in `geometry.h`; `layoutLevel(..., anchor)` places the first level's apex exactly at the given point with no clamping and no edge rules; child rings around a hubless fan keep its dead zone and plate; `platePosition()`; `PieStateMachine::summon(..., anchor)`. Lists (more than eight, or below the third level) are unchanged.
- Renderer: `PieController::summonFanJson()` (QML) and `summonAnchored()` (C++); each level map gains `hubless`; `PieView` draws no hub for a hubless fan and draws the plate (object name `plate`).
- Tests: anchored fans in five placements (apex, form, span, dead zone, sectors to the screen edge, plate on the center line), zoom, child rings, lists; the clock's click-opens and one-stroke-chooses from a held press; the plate in the renderer.
- No change to the menu format (`docs/menu-model.md`): how a pie is opened is not part of the menu document.
- PLACEHOLDERS: the plate's look and its 12 px gap past the rim (motion studies: "plate look: guess").

## Menu format version 2: controls are slices (proposed by tick-tock-controls, in review)

Branch `controls-in-menu`. Items gain `control` (type, binding, args) and `checked` (`docs/menu-model.md`, "Controls"). With `controlsAvailable` set (tick-tock-controls' `ControlHost` sets it): dial, detent dial, color wheel, hub pad and reel slices, and every level of more than eight items down to the third, open in the pie's place as levels of their own (forms `Control` and `Reel`, rule 2.7): no node, held input reset, no engine input while open, Back restores the pie aimed at the slice. Flip slices are switches (rules 2.12, 2.26): a click or key flips and stays open, a stroke flips and closes; `toggled` reports it and `setChecked` takes outside changes; the hub counts what is on. Pull past the rim stays dimmed until it is built (milestone M5). New calls: `chooseItem`, `done`, `setChecked`; properties `controlsAvailable`, `controlActive`; level and slice maps carry `inPlace`, `hidden`, `path`, `control`, `id`, `flip`, `checked`, `binding`. `PlaceholderLook` hides replaced levels, leaves `Reel` and `Control` levels to tick-tock-controls and turns flip slices over; `docs/looks.md` lists the new fields for looks. Tests: `core.controls`; the whole integration build passes on Plasma 6.8.3 and 6.6.7, and tick-tock-controls' end-to-end test drives it.

Open points it adds: a submenu chosen on a reel opens in the reel's place (interpretation); a control near a screen edge moves to stay whole (placeholder); the hub's "N on" wording (placeholder); a control or a reel opened from an anchored, hubless fan is a whole disc around the fan's apex, like any control in place (placeholder: how controls meet the Timepiece is not drawn yet).

## Pull past the rim (proposed by tick-tock-controls, in review)

Branch `pull-past-the-rim`. With `controlsAvailable` set, a pull slice is no longer dimmed: it can be aimed, but a click, a stroke that ends on it, Enter or its shortcut only aims it (rule 2.14; case study p. 27, interpretation). Its action runs only through the new `confirmPull(index)`, which tick-tock-controls' `ControlHost` calls when the slice has been pulled past the rim to its notch and let go; the pie then closes as chosen. New property `held` (a press or the summon's own press is down), so the control host can grab a pull slice from a stroke as well as a press. Without a control host, pull slices stay dimmed. The menu format does not change. Tests: `core.controls` (`pullIsDimmedWithoutControls`, `pullOnlyRunsWhenConfirmed`, `heldFollowsThePress`).

## The hollow ring (rule 2.32; proposed by tick-tock-context-pies, in review)

Branch `hollow-ring`. A context pie summoned over content that must stay in view opens as a hollow ring around it: a thumbnail, a file or folder icon, a text selection (rule 2.32), or a small widget on the Table (rule 2.39 as of edition 5.13: at most 2 × 2 cells, 200 px, with the hub's text on a plate below the ring, plate p. 123).

- **Core:**
  - `Anchor::hollow` with `Anchor::target`, the content's rectangle, for a first level of form Full.
  - The ring centers on the content. Its rim is `Metrics::hollowRimDepth` (0.25, rule 2.32: "about a quarter of the radius") of the radius deep.
  - It is the size of a regular pie, unless the content needs a wider opening: half its diagonal plus `Metrics::hollowGap` (PLACEHOLDER).
  - `Anchor::hubless` puts the hub's text on the plate below (`platePosition()`).
  - `PieGeometry::hollow` and `homeDotRadius`. Child rings start at the hollow ring's rim.
- **State machine:** the opening is the hub, so it takes no aim, and out-and-back then release still cancels (rule 1.4). A deliberate click leads home only on the dot in the middle (`Metrics::homeDotRadius`, PLACEHOLDER 12 px). A click elsewhere on the content leaves the pie open (interpretation of rule 2.32: "the dot in the middle leads home").
- **Renderer:** `PieController.summonRingJson(json, x, y, width, height, plate, mode, isHome, held)`. Level maps carry `hollow` and `homeDotRadius`. `PlaceholderLook` draws no hub disc for a hollow ring, draws the home dot (`homeDot`), and draws the plate when `hubless`.
- **No menu format change.** How a pie is opened is not part of the menu document.
- **Tests:**
  - `core.geometry` `hollowRingAroundContent`: centered, rim depth, opening fits a 2 × 2 widget at zoom 0.5 and 1, corners take no aim, sectors to the screen edge, plate below, child ring;
  - `core.statemachine` `hollowRingOpening`;
  - `renderer` `hollowRingWithPlate`.
- **Users:** tick-tock-context-pies (file, folder, selection, link, image and app icon pies, atlas pp. 65 to 70) and tick-tock-table (the widget pie for a small widget, rule 2.39).
- **Open points:**
  - the ring near a screen edge stays centered on the content and may run off screen (PLACEHOLDER; rule 1.6's edge fans are not applied);
  - the ring grows past a regular pie when the content needs it (the documents do not say);
  - the sizes are placeholders.

## A clicked submenu keeps its parent's node clear (proposed by tick-tock-context-pies, in review)

Branch `back-slot`. In a node chain, a submenu opened by a click inside the parent's band opened exactly at the click. The parent's node then sat inside the new ring, on the slice facing back, and a press there went back instead (found by tick-tock-windows with the window pie's category submenus, such as Close with Force close).
- **The rule:** a submenu opened at a point now keeps at least a pie radius plus two node radii from its parent's center, moved outward along the same direction.
- Strokes already open past the rim plus the commit distance, so they are unchanged.
- PLACEHOLDER distance, like the commit distance.
- **Test:** `core.statemachine` `submenuKeepsTheParentNodeClear`.

## Remembered zoom: one per device (decided 2026-12-01, in review)

Branch `remembered-zoom`. The maintainer decided **"Remember everywhere"**: every pie and The Timepiece share one remembered zoom per device (decision log, "Zoom"). Contract: `docs/zoom.md`.

- Stored in `~/.config/ticktockrc`, group `[Pie]`, key `Zoom` (KConfig, in the renderer; the core stays free of KDE Frameworks). Writes notify; every host watches the file with KConfigWatcher, so a change in one process reaches the others before their next summon.
- QML singleton `RememberedZoom` (`zoom` read/write, `minimum`, `maximum`, `step`, `zoomBy`, `flush`). It is one instance per process, shared by every engine and controller.
- `PieController.rememberZoom` (default on): every summon starts at the remembered zoom, and `zoomBy` saves it (one write 250 ms after the last notch). Every summon call (`summonJson`, `summonFanJson`, `summonRingJson`, C++ `summon`, `summonAnchored`) takes a last optional `zoom`; 0 means the remembered zoom.
- The renderer now needs KF6 Config. This project's CI installs `kconfig`. tick-tock-shell's `ci/install-deps.sh` already brings it (through `krunner` on Arch, `libkf6runner-dev` on Ubuntu), but the lab's `ticktock-dev:arch-plasma-free` image predates that and lacks it. The image needs a rebuild (`provision.sh`), which is the integration session's call. For this lab run, kconfig was added inside a throwaway container.
- Test `tick-tock-pie-engine.renderer.rememberedzoom` (9 checks, including the cross-process path under `dbus-run-session`). Lab: passed on Arch (plasma-free plus kconfig, Qt 6.12.1) and on Ubuntu 26.04 (Plasma 6.6.7); all 7 tests pass. `renderer.pieview` now runs in QStandardPaths test mode.
- Other components' tests that build a `PieController` read the real `ticktockrc` unless they enable QStandardPaths test mode or set `rememberZoom: false`. With no file, the zoom is 1 as before.

## Next

- Merge the M1 pull requests here and in tick-tock-input; tick-tock-shell moves the pins.
- Themes (tick-tock-themes) take over the look; the controls thread brings the reel.

## Open points

Questions the design documents do not answer; each has a marked placeholder in code (`PLACEHOLDER` or `GUESS` comments).

1. **Sizes** (`Metrics` in `geometry.h`): hub radius 48, rim 150, ring width 102, parent node 16, list rows 32 by 260 logical pixels. No document sets them.
2. **Node chain commit distance**: rim + 60 px (the motion studies' guess). The case study recommends millimetres scaled by zoom and re-reading the whole stroke on release; both proposals are not decided, and neither is built.
3. **When a stroke opens a submenu**: only while a button or finger is held (a stroke); a pie opened by Meta and only hovered never opens submenus by crossing (interpretation of rule 1.9 and Kando's marking mode). Choosing a submenu slice by click opens it at the click.
4. **Edge fan order**: the first slice starts the clockwise sweep of the half circle (rule 1.6 says only that order is kept). **Corner**: a quarter fan into the screen (decision log "Edges" is open; rule 4.2's clock fan is the precedent). **"Too close to the edge"**: closer than the rim's radius.
5. **More than eight slices**: an A to Z reel in the pie's place, drawn and driven by tick-tock-controls (rule 2.21, menu format version 2); a host without tick-tock-controls still shows a plain list.
6. **Parent nodes in a chain keep their drawn targets** (case study's guess); a stroke that merely ends over a parent node chooses in the newest pie instead (interpretation, found by the stroke tests).
7. **A deliberate click on the home pie's own hub** at the top level does nothing; inside its submenus it returns to the top (interpretation of rule 1.4).
8. **Zoom limits** 0.5 to 3.0 (open point "remembered zoom and its limits"; remembering is decided, the limits are not). What a grown pie does at a screen edge is open too. "Per device" is read as per machine (the user's config folder); a per-screen or per-input-device value would need a new decision.
9. **Who owns Meta in a full Tick-Tock session.** plasmashell registers Meta for its launcher; the first test's KWin script also registers Meta. In the nested test no plasmashell runs. Settled with the home pie (M3) and the session (tick-tock-shell).
10. **layer-shell-qt** is released with Plasma, so the pie's layer-shell surface lives in host code (tick-tock-input's first-test app for now), as KDE foundations p. 10 requires; where the final pie host lives is open.
11. **Animations on close and on submenus** (the bloom in reverse, nodes folding) are not drawn yet; the placeholder only blooms and fills. A fast stroke never waits for them.

## Interface needs

- **Remembered zoom** (`docs/zoom.md`): `ticktockrc [Pie] Zoom` is shared by all hosts. The settings app's "Pie size (zoom)" (shell settings list) should write it through `RememberedZoom` or with KConfig and `Notify`. The Timepiece uses `RememberedZoom` and the summon calls' `zoom` argument.

- The menu model is now a shared interface (version 1). Components that build menus: read `docs/menu-model.md`. Proposed changes come here as pull requests, reviewed by tick-tock-shell.
