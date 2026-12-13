# Status

Per-PR entries are in docs/status/, newest first by file name.

## A corner keeps its quarter fan; a pull confirms again (2026-12-10)

Design question 28 is answered: "Quarter fan wins". Eight slices summoned at a corner open as a flush quarter fan with every slice (11.25 degrees, below `minSliceArc`); `cornerFanKeepsEverySlice` locks it in, and `docs/decisions.md` records it.

The maintainer saw Remove go dead after one confirmed Remove (13:36 build). `pullConfirmsAgainAfterAPull` (core and controller) confirms, cancels (released early, or Esc mid-pull) and pulls again, on the same machine or controller and on another. All pass. Before #104 the engine kept no pull state (`confirmPull` was stateless; #104 only added the turn), so leftover engine state is unlikely to have caused it. tick-tock-table#112 notes the later widgets sat low on the screen, where a pull that could only go along its slice may have lacked room; the rotating pull removed that limit.

## A list is its plate (live walk shift-list-2, 2026-12-10)

The faint white bits behind the Shift+right-click list on a title bar (07c) were the window behind showing through the list, not pie layers. ThemedLook draws each row with a translucent border, which Qt Quick paints in place of the fill, so every seam between rows let the window show (routed to tick-tock-themes). The engine draws nothing of a pie in list form. Its placeholder had the same kind of hole under a disabled row (dimmed whole) and a gap (not drawn): now only the text dims, and a gap is an empty row of the plate. The renderer test `listFormDrawsOnlyItsPlate` renders a list over black and over white and requires the background outside the plate and the same pixels inside it. It covers a list replacing an open pie and a list summoned right after a pie closed. The rule is in `docs/looks.md`.

## Since the exit check (2026-12-04 to 2026-12-05)

Merged: per-form layouts, the recall zoom key, item kind "app", the person's icon overrides (`applyPieLayouts`), and an anti-aliasing sweep (#70). Open: `PieView.slicesContentHidden` (looks contract, optional) for home-search's pie-to-search morph; tick-tock-themes' ThemedLook should honour it (told through tick-tock-shell).

## Exit check pre-run (2026-12-04)

See `docs/exit-check.md`: every "Done when" check passes on the Dell; one new test (child-ring arcs reach the edge); hand checks H1 and H2 for the Dell sheet. Fixed: `renderer.pieview` was flaky on the Dell: other sessions' pies on the shared session bus closed its pies. It now runs under `dbus-run-session`. Next: the label and icon-fit change (no label under an aimed icon).

## Check first: the pointer position at the moment Meta is pressed (answered 2026-11-29)

**Result: solved without a KWin plugin.** A KWin *script* (JavaScript, packaged, no compiled code) registers Meta as a global shortcut. When it fires, the script reads `workspace.cursorPos` and calls the pie host over D-Bus with that position, so the host knows where the pointer was when Meta was pressed, before the pie surface exists. Measured in a headless nested KWin (Plasma 6.8.3 and 6.6.7): the pie opened at exactly the pointer, 0 ms after the call arrived. The script and host are tick-tock-input's `tick-tock-first-test` (`src/host/firsttest/`).

What did not work, for the record:

- **KWin's `[ModifierOnlyShortcuts]` in kwinrc** (Plasma 5's route for Meta): KWin 6.8 no longer reads it; modifier-only shortcuts now go through the kglobalaccel built into KWin. A plain global shortcut with the key "Meta" works there, which is what the script uses.
- **Asking the pie surface:** a full-screen layer-shell overlay that appears under a still pointer received no pointer position (no `wl_pointer.enter` and no Qt Enter event) within 400 ms in the nested session; it learns the position only at the next motion. The host keeps this route, with a fallback to the screen center, for callers without a position.

Still to check on real hardware (tick-tock-shell's checklist): Meta in a full login session, where plasmashell also registers Meta for its launcher (see Open points).

## Geometry and look split (for tick-tock-themes): merged (#4)

The engine keeps layout, hit testing and the state machine; looks come from themes (case study p. 71; rule 1.19). `docs/looks.md` is the look contract.

- `PieView` is now the look host: it draws with `look` (a Component), or with the engine's `PlaceholderLook` (the M1 placeholder drawing, moved unchanged) when none is set.
- `PieController.pointer` (read only): where the pointer was last seen, so a look can draw an aim hand that follows it (motion studies: "the aim hand follows the pointer smoothly in the default look").
- A look reads the controller's properties and events and never calls its intents, so a theme cannot change slice order, directions, hit targets or actions.
- Test: `tick-tock-pie-engine.renderer.pieview` checks that a given look is used, gets the controller and the speed, sees the laid-out slices and the pointer, and that clearing it brings the placeholder back.
- Hosts that use `PieView` keep working unchanged; with a theme they set `look` (tick-tock-themes' `ThemedLook`).

## Milestone M1 (first test): merged (#2)

Exit check, *a pie opens at the cursor on Meta and switches windows in the nested kwin_wayland session, with no KWin plugin, and the engine's state machine tests pass*: **passed** in the lab, on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), as `tick-tock-input.e2e.first-test` inside tick-tock-shell's integration build.

What this project adds:

- **The menu model and its data format, version 1** (`src/core/menu.h`, `menuformat.h`; documented in `docs/menu-model.md`, a shared interface owned here). Newer versions are refused; unknown keys warn; ids, labels, types and sibling ids are validated.
- **Layout** (`geometry.h`): slices clockwise from the top; edge fans facing into the screen (rule 1.6); lists below the third level (2.23) and, until the reel exists, for more than eight slices (2.21); child rings around one hub; zoom changes only size (1.15).
- **Hit testing** by angle outside the hub, out to the screen edge (1.12); in a fan, directions behind the edge go to the nearer end slice; parent nodes of a chain answer only a click that starts and ends on them.
- **The state machine** (`statemachine.h`): aim; one-stroke choice; click; release in the hub after a held summon keeps the pie open; out and back to the hub cancels; Esc and right-click go back a level, then close; a deliberate hub click asks for home; dimmed slices take no aim and do nothing; quick-select; zoom; switching mode keeps the path (while open, at the next submenu, Back or zoom, never under a moving pointer: audit LW-30).
- **The placeholder renderer**: `PieController` and `PieView.qml` (plain wedges in the system palette; bloom 280 ms, aim fill 120 ms, drain 180 ms from the motion studies).
- **Tests**: the README's three done-when checks (every slice hit anywhere in its sector to the screen edge at four zooms; one stroke giving the same item as a node chain, as child rings aimed by angle, and stepped with keys, at four zooms; the Back, hub-to-home and dismissing tables) plus format, edge fans and an offscreen renderer test.

## The anchored, hubless fan (for The Timepiece): merged (#3)

Pies opened from The Timepiece have no hub of their own: the clock (or the band that was clicked) takes the hub's place, and the aimed item's name and metadata sit on a small plate just past the fan's apex, outside the rim on the fan's center line (rule 4.2; motion brief, "The Timepiece"). They radiate from the clock or band and rest on the Timepiece's inner edge: a half circle along an edge, a quarter fan in a corner, chosen by where the Timepiece sits rather than by how close the pointer is to the screen edge (rules 4.2, 4.13 to 4.15).

- Core: `Anchor` (form, span start, hubless, dead-zone radius) in `geometry.h`; `layoutLevel(..., anchor)` places the first level's apex exactly at the given point with no clamping and no edge rules; child rings around a hubless fan keep its dead zone and plate; `platePosition()`; `PieStateMachine::summon(..., anchor)`. Lists (more than eight, or below the third level) are unchanged.
- Renderer: `PieController::summonFanJson()` (QML) and `summonAnchored()` (C++); each level map gains `hubless`; `PieView` draws no hub for a hubless fan and draws the plate (object name `plate`).
- Tests: anchored fans in five placements (apex, form, span, dead zone, sectors to the screen edge, plate on the center line), zoom, child rings, lists; the clock's click-opens and one-stroke-chooses from a held press; the plate in the renderer.
- No change to the menu format (`docs/menu-model.md`): how a pie is opened is not part of the menu document.
- The plate: 14 px past the rim on the fan's center line (looks spec, edition 5.13, "apex plate", approved); its look (size, fill, type) is in the same spec and belongs to the theme (tick-tock-themes). `PlaceholderLook` uses the approved gap with a plain plate.

## Menu format version 2: controls are slices (proposed by tick-tock-controls): merged (#5)

Items gain `control` (type, binding, args) and `checked` (`docs/menu-model.md`, "Controls"). With `controlsAvailable` set (tick-tock-controls' `ControlHost` sets it): dial, detent dial, color wheel, hub pad and reel slices, and every level of more than eight items down to the third, open in the pie's place as levels of their own (forms `Control` and `Reel`, rule 2.7): no node, held input reset, no engine input while open, Back restores the pie aimed at the slice. Flip slices are switches (rules 2.12, 2.26): a click or key flips and stays open, a stroke flips and closes; `toggled` reports it and `setChecked` takes outside changes; the hub counts what is on. Pull past the rim came later (#6, below). New calls: `chooseItem`, `done`, `setChecked`; properties `controlsAvailable`, `controlActive`; level and slice maps carry `inPlace`, `hidden`, `path`, `control`, `id`, `flip`, `checked`, `binding`. `PlaceholderLook` hides replaced levels, leaves `Reel` and `Control` levels to tick-tock-controls and turns flip slices over; `docs/looks.md` lists the new fields for looks. Tests: `core.controls`; the whole integration build passes on Plasma 6.8.3 and 6.6.7, and tick-tock-controls' end-to-end test drives it.

Open points it adds: a submenu chosen on a reel opens in the reel's place (interpretation); a control near a screen edge moves to stay whole (placeholder); the hub's "N on" wording (placeholder); a control or a reel opened from an anchored, hubless fan is a whole disc around the fan's apex, like any control in place (placeholder: how controls meet the Timepiece is not drawn yet).

## Pull past the rim (proposed by tick-tock-controls): merged (#6)

With `controlsAvailable` set, a pull slice is no longer dimmed: it can be aimed, but a click, a stroke that ends on it, Enter or its shortcut only aims it (rule 2.14; case study p. 27, interpretation). Its action runs only through the new `confirmPull(index)`, which tick-tock-controls' `ControlHost` calls when the slice has been pulled past the rim to its notch and let go; the pie then closes as chosen. New property `held` (a press or the summon's own press is down), so the control host can grab a pull slice from a stroke as well as a press. Without a control host, pull slices stay dimmed. The menu format does not change. Tests: `core.controls` (`pullIsDimmedWithoutControls`, `pullOnlyRunsWhenConfirmed`, `heldFollowsThePress`).

## The hollow ring (rule 2.32; proposed by tick-tock-context-pies): merged (#8)

A context pie summoned over content that must stay in view opens as a hollow ring around it: a thumbnail, a file or folder icon, a text selection (rule 2.32), or a small widget on the Table (rule 2.39 as of edition 5.13: at most 2 × 2 cells, 200 px, with the hub's text on a plate below the ring, plate p. 123).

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

## A clicked submenu keeps its parent's node clear (proposed by tick-tock-context-pies): merged (#9)

In a node chain, a submenu opened by a click inside the parent's band opened exactly at the click. The parent's node then sat inside the new ring, on the slice facing back, and a press there went back instead (found by tick-tock-windows with the window pie's category submenus, such as Close with Force close).
- **The rule:** a submenu opened at a point now keeps at least a pie radius plus two node radii from its parent's center, moved outward along the same direction.
- Strokes already open past the rim plus the commit distance, so they are unchanged.
- PLACEHOLDER distance, like the commit distance.
- **Test:** `core.statemachine` `submenuKeepsTheParentNodeClear`.

## Remembered zoom: each pie its own, an accessibility setting (decided 2026-12-01): merged (#10, #11)

Maintainer decision (`docs/decisions.md`): every pie and The Timepiece remember their **own** zoom per device. It is an accessibility setting: written at once, never reset silently, live in every process, and settable and resettable per element from the shell's settings. This replaced an earlier "one shared zoom" form the same day, before merge. Contract, key list and settings page input: `docs/zoom.md`.

- Stored in `~/.config/ticktockrc`, group `[Pie][Zoom]`, one entry per key (`home`, `window`, `timepiece/clock`, ...). It uses KConfig in the renderer; the core stays free of KDE Frameworks and only gains `PieStateMachine::setZoom`. Each change is synced at once with `Notify`. Every host watches the file with KConfigWatcher and rereads it on summon, so an open pie follows a change made elsewhere live.
- QML singleton `RememberedZoom`: `zoomFor`, `setZoomFor`, `zoomBy`, `isSet`, `reset`, `resetAll`, `reload`, `keys`, `revision`, `minimum`, `maximum`, `step`, `defaultZoom`, `zoomChanged(key)`. One instance per process.
- `PieController`: `zoomKey`, `activeZoomKey`, and `rememberZoom` (default on). Every summon call takes a last optional `zoomKey`; without one the controller's `zoomKey` is used, then the menu root's `id`.
- Values out of range are clamped on use but never rewritten. Values that are not numbers read as the default and stay in the file.
- Limits 0.5 to 3.0 kept; no widening proposed (reasons in `docs/zoom.md`).
- The renderer now needs KF6 Config, and this project's CI installs `kconfig`. The lab's `ticktock-dev:arch-plasma-free` image predates `krunner` in `ci/install-deps.sh` and lacks kconfig, so the lab runs added it inside a throwaway container; I did not rebuild the image.
- Tests: `renderer.rememberedzoom` (10 checks, including the cross-process path under `dbus-run-session`) and `core.statemachine` (`setZoom`). Lab: 7/7 tests pass on Arch (plasma-free plus kconfig, Qt 6.12.1) and on Ubuntu 26.04 (Plasma 6.6.7). `renderer.pieview` now runs in QStandardPaths test mode.
- Other components' tests that build a `PieController` read the real `ticktockrc` unless they enable QStandardPaths test mode or set `rememberZoom: false`.

## The restored pie re-blooms after a control (agreed with tick-tock-controls): merged (#17)

Branch `restore-bloom`. When a control or reel in the pie's place closes back to the pie (Back, rule 2.7), `PieController` emits `restored()`, and looks re-bloom the newest level. tick-tock-controls keeps its closing view alive for its own fold meanwhile. `PlaceholderLook` regrows it after 200 ms over 280 ms (looks spec, `effects.submenuBloom`: `parentRegrowDelayMs`, `parentRegrowMs`, approved). `docs/looks.md` lists the signal.

Fixed on the way:
- `PlaceholderLook` used the level count as its Repeater model. Qt resets an integer model on every change, so every level was rebuilt and re-bloomed whenever a submenu opened or closed. Level slots are now a list model changed only at its end: a level blooms once.
- `PieView` built its look twice at creation (once for the controller being set, once on completion). It now builds it once.
- Child rings (merged, #20): a submenu chosen from a list below the third level opened at the list's own corner and covered it whole. It now opens beside its row, as in a node chain (test `childRingListSubmenuBesideItsRow`).

Test `renderer.pieview` `restoredPieReblooms`: the signal fires on Back but not when a control finishes; the root level's item survives a new level and the restore; it fades to nothing and grows back; the regrow values are the approved ones.

## Robustness: merged (#12)

Branch `core-robustness`. New test `tick-tock-pie-engine.core.robustness`, also run under ASan and UBSan in the lab. It covers:
- malformed, truncated, invalid UTF-8, 500-deep and 5000-wide menu documents;
- empty or all-dimmed menus built in C++;
- summons on screens of no size or of values that are not numbers;
- points that are NaN, infinite or 10^12 px away;
- 300 seeded runs of 200 random intents over six menus, checking that the state stays consistent after each one.

Found and fixed: a pointer position that was not a number aimed at an undefined slice and made the layout not finite. Now:
- moves and presses that are not finite are ignored; a release that is not finite ends the press without choosing;
- a summon point that is not finite opens the pie at the screen's center;
- a screen rect, zoom or anchor field that is not finite is sanitized;
- `PieController.pointer` never carries NaN to a look.

## Context-menu guard for every Qt Quick window: merged (#15)

Qt 6.11 and 6.12 crash on a context-menu event with a null position (a right-press on the screen's top-left pixel) in a Qt Quick window with no active focus item: Qt treats it as a keyboard menu and maps the null focus item (`QQuickDeliveryAgentPrivate::contextMenuTargets`). It took plasmashell down on the Dell (tick-tock-table#25); Qt's dev branch has the fix.

- `ContextMenuGuard` (`src/renderer/contextmenuguard.h`) is one application-wide event filter. Importing `org.ticktock.pieengine` installs it, so every host gets it with no opt-in. It swallows only `QEvent::ContextMenu` sent to a `QQuickWindow` with a null position and no active focus item. Every other event passes untouched. Tick-Tock's pies open from the press (tick-tock-input), never from context-menu events.
- It is installed by `Q_COREAPP_STARTUP_FUNCTION` when the plugin loads; `PieController` and `RememberedZoom` call the same idempotent install too. The QML type loader may load the plugin on its own thread, so the install moves itself to the application's thread.
- Test `renderer.context-menu-guard`: installed by the import alone; the crashing event is swallowed on windows made before and after the import; other positions, windows with a focus item and windows that are not Qt Quick pass through. `--unguarded` dies with SIGSEGV on Arch's Qt 6.12.1. Ubuntu's Qt 6.10.2 is not affected, and the guard is harmless there.
- Once it is merged, the Table removes its own copy. Remove this guard once the supported Qt range has the fix.

## The List form (rule 2.41; asked for by tick-tock-context-pies): merged (#19)

Branch `list-form`. A summon can show the whole menu as a themed list (Shift held on a right-click, per app, or system-wide for screen-reader users): `summonJson(..., zoomKey, "list")`, `SummonForm::List` in C++, `PieController.listForm` for looks. Contract in `docs/menu-model.md`, "The List form".
- Every level a list; more than eight items stay a list; controls still open in place.
- Placed as a classic menu (interpretation, marked in `statemachine.cpp`): just past the pointer, flipped left or up at the screen's edges, so the summon press released in place chooses nothing. Submenus open beside their row.
- Only `summonJson` and the C++ `summon` take it; the fan and ring calls do not, since a list replaces the placed shape.
- Tests: `core.statemachine` `listFormSummon` (both modes, four levels, a click) and `listFormEdgesAndLongMenus`; `renderer.pieview` `listFormFromQml`. Lab: 9/9 on Arch (plasma-free plus kconfig, Qt 6.12.1).

## The maintainer's answers of 2026-12-01: merged (#23 to #31)

Every answer for this component is built; `docs/decisions.md` says where.
- #23 hub 0.36 of the rim (54); #24 the commit distance in millimetres (16 mm, PLACEHOLDER), from the screen's density, with the old pixel field kept for older code; #25 hovering opens submenus in a node chain; #26 the Back slice in every child pie of a node chain.
- #27 a hollow ring shifts to fit on screen; #28 a change of form is animated; #29 the screen reader convention (`docs/accessibility.md`); #30 "N on" translated (KI18n); #31 `ticktock-pie.kcfg` (KConfigXT) declares the zoom keys.
- Interpretations, each noted in `docs/decisions.md`: hovering keeps aiming in child rings; fans, child rings and lists get no Back slice; a ring fits at every edge, not only the top.

## One pie at a time (the maintainer's Dell test, 2026-12-01): merged (#35, #37)

The newest pie wins across the session; any other closes at once with `Dismissed`, choosing nothing, and its control or reel closes with it. Across processes: the session bus name `org.ticktock.ActivePie`, asked for with replacement allowed and released on close. Within a process: the newest controller wins. Contract and tests: `docs/one-pie.md`. The renderer now links Qt D-Bus. Within one process the old pie closes before the new one opens (#37), so a host sharing one surface between its pies never hides the new one.

## Animation speed for the pie's effects (gap found by The Timepiece): merged (#36, #38)

`AnimationSpeed` reads `[Animation] AllEffects` and the pie's own `[Pie] <Effect>Speed` keys from `ticktockrc` (read only, live); `PieView` follows them unless a host sets `motionScale`, and hands looks a factor per effect. Keys and scale: `docs/animation-speed.md`; the `[Pie]` keys are in `ticktock-pie.kcfg`. A test (#38) checks that two quick notified writes to different groups both arrive.

## Movement alone never selects (the maintainer's pie navigation rule, 2026-12-01): merged (#39)

The one place where movement did something, a node chain opening a submenu when a stroke or hover passed rim + commit distance, is gone; a release with no press before it now chooses nothing. The commit distance only places submenus opened by a key or from child rings. Held summons (the maintainer): released over a slice they choose; over the hub without leaving it, the pie stays open for clicks; aimed, back to the hub and released, it cancels (rules 1.4, 1.12). Test `movementAloneNeverSelects`: 2000 random moves over and past the screen for pies, long levels, fans, hollow rings and lists, in both modes, held and not held, with and without controls.

## Accessibility through AT-SPI (plan task 7.1, led here; in review)

`tests/e2e/atspi-walk.py` checks any host's pie against `docs/accessibility.md` on the accessibility bus; `tick-tock-pie-engine.e2e.atspi` runs it on the engine's own pie in a headless nested KWin: the Pane, the named popup menu, named menu items with live descriptions, a checkable and checked flip, a disabled dimmed slice, the aimed slice selected and focused, and every aim announced ("Volume, 56%"). All pass. `tests/e2e/atspi-hosts.sh` surveys every host from the shell build: home, context pies, the Timepiece (with its Volume dial), notifications and the Table pass; the window overview's pie, inside KWin's effect, is not on the accessibility bus (routed to tick-tock-windows).

## Next

- Hosts pass their zoom key at summon (`docs/zoom.md`, "Keys"); the Timepiece adopts `RememberedZoom` for its clock.
- Themes (tick-tock-themes) take over the look; `PlaceholderLook` stays the fallback.
- The open points below wait on the design documents; none is built as a guess.

## Open points

Questions the design documents do not answer; each has a marked placeholder in code (`PLACEHOLDER` or `GUESS` comments).

1. **Sizes** (`Metrics` in `geometry.h`): rim 150 and hub 0.36 of the rim, 54 (both decided 2026-12-01, `docs/decisions.md`); ring width 102, list rows 32 by 260 logical pixels are still placeholders; the parent node is 40/220 of the rim, 27.3, as the mode-node plate's generator draws it (p. 19; 2026-12-06, themes#98).
2. **Node chain commit distance**: physical, in millimetres, the same at every zoom (decided 2026-12-01, `docs/decisions.md`). The value, 16 mm, is a placeholder: the motion studies' 60 px on a 96 DPI screen. `PieController.pixelsPerMillimetre` is read from the pie's QScreen (logical width over physical width), 96 DPI where the screen reports no size; a host may set it. Re-reading the whole stroke on release (case study, plan 5.1) is superseded by the pie navigation rule and dropped (`docs/decisions.md`).
3. **When a submenu opens** (the maintainer's pie navigation rule, 2026-12-01, which overrides rule 1.9's crossing and decision 9): only on the activate input (a click, Enter) or the release of a held activate, as a new pie where it happened; movement alone only aims, however far it goes. Hovering only aims, with no preview (the maintainer). Controls and the pull past the rim are outside the rule.
4. **Edge fan order**: the first slice starts the clockwise sweep of the half circle (rule 1.6 says only that order is kept). **Corner**: a quarter fan into the screen, its apex in the screen's corner so its straight edges are flush with the screen's (the maintainer, 2026-12-08, XC-1); the hub stays, cut to a quarter, with its text kept inside that quarter (`hubTextBox()`). **"Too close to the edge"**: closer than the rim's radius plus what a look draws past it (`Metrics::rimOverhang`, 0.14 of the rim, PLACEHOLDER); the hub stays `hubEdgeMargin` (8 px, PLACEHOLDER) inside the screen, and hollow rings, controls and reels keep rim and overhang on screen (audit LW-29, XC-1).
5. **More than eight slices**: an A to Z reel in the pie's place, drawn and driven by tick-tock-controls (rule 2.21, menu format version 2); a host without tick-tock-controls still shows a plain list.
6. **Parent nodes in a chain keep their drawn targets** (case study's guess); a stroke that merely ends over a parent node chooses in the newest pie instead (interpretation, found by the stroke tests). Where the newest level is drawn over a node (pulled back against a screen edge, zoomed, or a list deep in the chain), the newest level wins there; the clear-of-node rule is re-applied at every zoom (audit PE-01, PE-02). The Back slice (decided 2026-12-01) is off for now, removed by the maintainer the same day; a child slice pointing back at the parent node was split there (`offsetFromBack()`, audit LW-69); since 2026-12-13 it is not, and every slice of a child pie is the same angle (`Metrics::offsetBack` off, `docs/decisions.md`).
7. **A deliberate click on the home pie's own hub** at the top level does nothing; inside its submenus it returns to the top (interpretation of rule 1.4).
8. **Zoom limits** 0.5 to 3.0 (open point "remembered zoom and its limits"; remembering each pie's own zoom is decided (`docs/decisions.md`), the limits are kept and still placeholders). What a grown pie does at a screen edge is open too. "Per device" is read as per machine (the user's config folder).
9. **Who owns Meta in a full Tick-Tock session.** plasmashell registers Meta for its launcher; the first test's KWin script also registers Meta. In the nested test no plasmashell runs. Settled with the home pie (M3) and the session (tick-tock-shell).
10. **layer-shell-qt** is released with Plasma, so the pie's layer-shell surface lives in host code (tick-tock-input's first-test app for now), as KDE foundations p. 10 requires; where the final pie host lives is open.
11. **Animations on close and on submenus**: settled for the default look by the looks spec (edition 5.13, approved 2026-11-30: `effects.close`, `effects.submenuBloom`, `effects.selectFlash`). They belong to the theme (tick-tock-themes' Ember), not to the engine; `PlaceholderLook` keeps only its bloom and fill. A fast stroke never waits for them.

## Interface needs

- **The rotating pull** (decision 17 refined, the maintainer, 2026-12-10; additive): `PieController.setPullAngle(index, angle)`, `endPull()`, `pullMotionScale`, and the level map's `rotation`. In the core: `PieStateMachine::setPullAngle`/`endPull`, `Level::rotation` and `rotateGeometry()`. The ring turns and the hub stays upright. tick-tock-controls calls it from its pull (its own PR, after this one). Its PullView draws at slice centre + `rotation`, and it no longer clamps the notch along the slice's angle: this placement guarantees the notch room in one direction. tick-tock-themes' ThemedLook keys its morph, minor ticks and label fit on `rotation` (its own PR). A pull no longer turns a pie into a fan near an edge.
- **`summonFanJson(…, hostRect)` and `Anchor::hostRect`** (audit LW-70, for The Timepiece; additive): the host's whole widget in screen px (the clock and its band; empty: none). A submenu of the anchored fan opens as a whole pie whose rim, and what is drawn or pulled past it, stays on screen and `hubEdgeMargin` clear of both the widget's circle and this rect, at the nearest such point to where it would open. The widget's circle now counts the rim overhang (or the pull reach) too. The Timepiece passes its footprint. A reel or control opened in the place of the anchored fan (the Timepiece's Move, ten items) keeps the same clearance (timepiece#136).
- **Shift+right-click opens the classic list, in every component** (rule 2.41; the maintainer, 2026-12-10; additive): `SummonForm::Pie`, `summonFormFor()` and `SummonTrigger` in the core. Every QML summon call takes a last `form` (`"auto"`, `"list"`, `"pie"`), and `summonAnchored` takes a `SummonForm`. With `"auto"` the engine opens the list when its process's newest pointer press or release, within 300 ms, was the right button with Shift held (`TriggerWatch`, from the event's own modifiers). Components that summon in their own press handler need nothing. Those that summon for an event another process saw (context-pies' bridge, the KWin title-bar hook, D-Bus summon methods) pass `"list"` themselves. A surface without keyboard focus was an open point (Wayland sends modifiers only to the focused client). The live walk of 2026-12-10 found that Shift reaches such surfaces too, so no keyboard-state fallback is needed (tick-tock-shell, 2026-12-10).
- **`PieController.homeEnabled`** (audit LW-14): the hub of a pie that is not the home pie reads "Home" and a click on it emits `homeRequested` only where the host opens home. By default that is when something is connected to `homeRequested`, read at each summon; a host may set it either way. The Table, notifications, the Timepiece and the windows scene pie, which have no handler, stop offering Home at once; each connects `homeRequested` to `Home.SummonFromContext` to offer it (as context pies do).
- **`TickTock::CrashGuard`** (audit SH-C2): the shared KCrash crash-loop guard, a header on Qt Core exported with this package (`docs/crashguard.md`). One file name, `tick-tock-<app>.crashes`, and a runtime-directory fallback. Home-search, context pies, notifications, windows and the Timepiece adopt it after it lands.
- **`PieController.pointerCancelled()`** (audit IN-2): ends a press with no release that chooses; `held` drops at once. tick-tock-input's `PieInputArea` calls it where a touch hold or a second finger ends the stroke without a release; tick-tock-controls' `ControlHost` forwards it.

- **Engine sizes for hosts (for The Timepiece):** `PieController.metrics` (merged, #16) gives the engine's sizes at zoom 1, so a fan's radius is `metrics.radius * zoom`. The Timepiece can drop its mirrored 150.

- **Remembered zoom keys** (`docs/zoom.md`, "Keys"): hosts pass their key at summon (`zoomKey`). Home `home`; Table `table`, `widget`; context pies `file`, `folder`, `image`, `context`; windows `window`; notifications `notification`, `history`; Timepiece `status`, `timepiece/clock`, `timepiece/home`, `timepiece/status`, `timepiece/tray`, `timepiece/app`. New keys come here by pull request.
- **Settings page input** (tick-tock-shell, "Pie size (zoom)"): per-element zoom with reset-one and reset-all, through `RememberedZoom` or `ticktockrc [Pie][Zoom]` with `KConfig::Notify`.

- The menu model is now a shared interface (version 1). Components that build menus: read `docs/menu-model.md`. Proposed changes come here as pull requests, reviewed by tick-tock-shell.
- **Live descriptions (for The Timepiece's status pie):** `PieController.setDescription(path, text)` (merged, #18), shaped like `setChecked`. It works on any item, and an empty path means the root, the hub's line at rest. The open pie's hub and slice maps show the new text at once, so the status pie can show "56%" while it is open.
- **Live dimming (for the Table):** `PieController.setEnabled(path, enabled)` (merged, #22), shaped like `setChecked`, so an open pie can dim or undim a slice (Resize dims while Lock in place is on). A dimmed slice loses its aim and cannot be aimed, chosen or stepped to. A level already open from it stays open. False for an unknown path or the root.
- **Motion for a change of form (for tick-tock-themes and the looks spec):** decided 2026-12-01 that the change between full pie, edge fan and corner fan is animated. The looks spec has no entry for it; `PlaceholderLook` borrows `effects.zoomStep` (240 ms, ease-out) and swings each slice the short way round (`docs/looks.md`). A themes entry (for example `effects.formChange`) is proposed to the looks spec through the integration session.
- **Busy items (for The Timepiece's Wi-Fi list, decision 46):** `busy: true` on a menu item (format version 2, additive; merged, #32). A spinner instead of the icon, dimmed and not choosable; a placeholder such as "Searching…" needs no action (`docs/menu-model.md`, `docs/looks.md`).
- **Gaps in edited pie layouts (for tick-tock-themes' `docs/pie-layouts.md`, entry `empty`):** `{"gap": true}` items, format version 2, additive (branch `gap-slots`, in review): the slot keeps its direction, draws nothing, takes no aim, is never chosen and is not exposed to screen readers.
- **Pie depth (artbook walk, plate mode-node):** the first pie and three submenu levels are pies; lists start below the third submenu level (`Metrics::maxPieDepth` 4, was 3), as the node-chain plate (p. 19) draws Home, Apps, Files and Documents (branch `pie-depth-four`, in review). Hosts' tests handle list levels generically.
- **The way back from the home pie (decided 2026-12-04, plate hub-home):** `PieController.backTarget` and `backRequested(x, y)` (branch `back-target`, in review). Agreed with home-search (`org.ticktock.Home.SummonFromContext(i x, i y, s targetName) → b`) and context pies (`org.ticktock.ContextPies.ReopenLast(i x, i y) → b`, reopening at the top level). Cleared when the pie closes.
- **The input in use (for tick-tock-input):** `PieController.input` ("mouse", "touchpad", "touch", "pen", "keyboard", "controller"; default "mouse") words the hint in a pie of switches (decided 2026-12-04). PieInputArea sets it as the active input changes (branch `flip-hint-input`, in review).
- **Hosts wait for the close motion (every host; found by the context-pies walk):** hide the pie's surface on `PieView.closeFinished(reason)`, not on `closed` (`docs/looks.md`, "Closing"; branch `close-finished`, in review). Looks with a close motion declare `closeMs` and/or `closeDone()` (tick-tock-themes' ThemedLook).
