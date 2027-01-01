<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Decisions

Decisions for this component taken by the maintainer (relayed by the integration session, tick-tock-shell), newest first. The design documents stay the source of truth. A decision here answers a question they left open, and it goes back to the owning document (the decision log) through the integration session.

## 2026-12-31: child rings stay on the screen

**Question:** on a PC handheld the touch screen's submenus are child rings (tick-tock-shell `docs/design/device-input-matrix.md`), and The Timepiece sits at a screen edge. There a ring often ran off the screen: the arc was turned until it fitted, and when no turn did, it stayed where it was. On 1280x800, over a grid of places, 11% of the second levels, 32% of the third and 60% of the fourth were partly outside, by up to 365 px.

**Built as** (`PieStateMachine::setRingsKeepOnScreen()`, `layoutUnspaced()`; interpretation, the design documents do not say):

1. The arc turns, as before.
2. When no turn fits, its slices get narrower, down to `Metrics::minChildArcSliceAngle` (12 degrees, PLACEHOLDER: 46 px in the first ring, about a fingertip), in the directions that lie on the screen.
3. With no room even then, the level is a list beside its slice, and what is below it lists too.
4. The level too deep for a ring is a list beside its slice. Before, it opened over the hub and covered the slices round it.
5. Round a fan, the ring's name in the hub goes where the fan's own does, in the part of the hub that shows.

**For whom:** a finger, a touchpad and a controller (`PieController.input`). **Open:** rings opened by the keyboard on a desktop keep the size and place they had, off-screen parts included, because that change was to leave the desktop alone. The same fix is one line in `PieController::setInput()`.

## 2026-12-25: a pie moved to fit on screen aims nothing until the pointer moves

The maintainer, relayed by the integration session, on what tick-tock-table#142 saw: a right-click on a desktop icon by the screen's top corner opens the file pie as a hollow ring pushed down off the icon to fit on screen, and the pie at once aimed the slice under the resting pointer. "When a pie has to shift to fit on screen, nothing is aimed until the pointer moves."

**Built as:** `PieStateMachine::aimWaitsForMotion()`. A pie summoned at a point whose first level is placed elsewhere (a corner's quarter fan, a hub kept clear of an edge, a list pushed back on screen) remembers the summon point. A hollow ring moved off its content (decision 36) takes the pointer's first report on that content as the point, since the engine does not know where on the content the pointer rests; that report aims nothing. Until the pointer moves, a pointer report within `restSlop()` (1.5 px) of the point aims nothing. Such a report comes when the pie's new surface appears under a still pointer. The release of a held summon there chooses nothing and leaves the pie open. The first report farther away aims as always, and any press ends the wait. The keys step and choose at once. Unchanged: a pie that opens centred on the pointer, a ring around its content, a fan the host places (Anchor), the List form beside the pointer, and a touch summon (`setPointerRests(false)`; `PieController` sets it from its `input` at each summon), since a finger rests nowhere. A hovering pen counts as a resting pointer, like a mouse.

## 2026-12-18: a submenu opens where it was clicked

The maintainer, on the file pie proposal (change 1, "The next pie opens where you clicked"), approved with the pictures and relayed by the integration session. It holds for every pie with submenus.

Before, the engine moved a submenu away from its parent until the parent's node was clear of it: 204 px from a whole pie's middle, 290 px from a hollow ring's, where the rule meant for the Timepiece's clock applied too. The action straight on was then the farthest one (Copy in the file pie: 231 px after the click on Edit; now 60 px, as every slice).

**Built as:** the submenu's hub is at the click or the release. The parent's node makes room instead (`PieStateMachine::nodePosition()`): beside the new ring, on the side it came from, on screen and clear of the other nodes. The parent itself does not move, so Back finds it where it was. From the keys, and from child rings, a submenu still opens past the rim in the slice's direction. A pie anchored on a host's widget (The Timepiece's clock) keeps its submenus clear of the widget, at every level now; a hollow ring's content is no such widget. A reel or a control opened from a hollow ring takes the ring's place, instead of jumping 375 px to its side.

A double-click on a slice lands its second press on the new hub. That is no click on the hub: home opens only once the pointer has left the hub.

Near an edge the edge rule still decides (rule 1.6): a submenu clicked too close to one opens as a fan there.

## 2026-12-16: a control has its own zoom

The maintainer, on round 30, relayed by the integration session: "Zoom values for controls should only affect the control that's been zoomed, not the pie." And: "A-Z reel zoom is still incredibly laggy".

**Built as:** `docs/zoom.md`, "Controls have their own zoom". Zooming while a control is open changes that control only, remembered by what it is (`control/a-z-reel`, `control/output-volume`), the same wherever it is opened from. A control never zoomed takes the zoom of the pie it is opened from, which is not stored. `PieController.separateControlZoom` turns it on, set by whatever draws the controls; the control's place and size come in four properties with a notice of their own, `controlGeometryChanged()`, so a notch no longer rebuilds and converts every level.

**Changes the decision of 2026-12-01 a little** ("each value is persisted reliably and at once"): a zoom made with notches applies at once, and is written 250 ms after the last notch (PLACEHOLDER) or when the program quits, not on every notch. A value set from the settings page is still written at once.

## 2026-12-13: a child pie's slices are even (supersedes decision 32's offset)

The maintainer, on the release candidate's Apps submenus, relayed by the integration session: "The slices in the app submenu pie are weirdly uneven. They should be even slices."

Then: "It seems to be based off the direction of the previous node. Lets remove that relationship." A submenu pie's slices no longer depend on the direction it was opened from.

The unevenness was this engine's: `offsetFromBack()` (decision 32, audit LW-69) split the child slice that pointed back at the parent node and kept its larger part, at least `minSliceArc`, taking the rest from a neighbour. An Office submenu of eight opened upward got slices of 30, 37.5 and 67.5 degrees beside five of 45.

**Built as:** `Metrics::offsetBack`, off. Every slice of a child pie is the same angle and keeps its direction, so the category's default stays one straight stroke away. Turning the ring to put the back direction on a boundary was ruled out: with an even count it puts the straight-ahead direction on a boundary too. A slice drawn over the parent node wins there (audit PE-01), so the one pointing back is no harder to hit. `offsetFromBack()` and its test stay, behind the flag. Locked in by `childSlicesStayEvenAndInLine` and `submenuSlicesAreEven` (statemachine test: 3 to 12 items, from every slice, in the middle and near each edge).

## 2026-12-10: a quarter fan at a corner keeps every slice (design question 28)

The maintainer, relayed by the integration session, quoted: "Quarter fan wins, narrower is ok, that's what the icon bubble is designed to workaround."

**Built as:** nothing new. A pie summoned at a corner opens as XC-1's flush quarter fan with all its slices, even when they are narrower than `Metrics::minSliceArc` (eight slices: 11.25 degrees each). The magnified preview for small icons (2026-12-04, evening) makes up for the width. The floor still holds everywhere else: `fanFormFor()` for hosts that place their own fans, and `offsetFromBack()`. Locked in by `cornerFanKeepsEverySlice` (statemachine test).

## 2026-12-04, evening: a magnified preview for small icons

The maintainer, relayed by the integration session, quoted: "Accept small icons, but if the icons get too small to see clearly a magnified preview pill should appear on the outside edge of the slice, large enough to understand what it is." Details from the integration session: the aimed slice only, with the aim highlight's timing; threshold 16 px × zoom, preview 28 px × zoom, both theme-tunable; the pill stays on screen. Corrected the same day by the integration session after the maintainer saw the pill on a large pie and not on a small one: both sizes are fixed on-screen px, not scaled by zoom; `iconSmall` compares the icon's on-screen side with 16 px.

**Built as:** slice map fields `iconSmall`, `previewX`, `previewY`, `previewSize`; `PieController.minIconSize` and `previewIconSize`; PlaceholderLook draws the pill (`docs/looks.md`).

## 2026-12-04, evening: icons, not labels, in slices

**Replaced in part on 2026-12-18** (the maintainer, the file pie proposal, change 5, approved with the pictures): in a hollow ring, whose hub's text is on a plate below it, the aimed slice's name stands beside the slice, in the pill with its icon; the plate names the target until then. Slices still carry icons only, and a pie with its hub in the middle names its slice there. Drawn by tick-tock-themes (its `docs/status/2026-12-18-name-at-slice.md`).

The maintainer, relayed by the integration session, quoted: "Remove the text labels that show up under icons when highlighting them in the pie slices. Leave them present in the hub when highlighted, and as the fallback. Ensure that icon scaling is such so that they dynamically scale so that they are not cut off within skinnier slices."

**Built as:** each slice map carries its icon box (`iconX`, `iconY`, `iconRadius`, `iconSize`; core `iconBox()`), the largest upright square inside the slice's annular sector; `PieIcon` draws an icon name or file; PlaceholderLook shows the icon at no more than `iconSize` and the label only when there is no icon (`docs/looks.md`). ThemedLook is changed by tick-tock-themes.

## 2026-12-04, night: slices reach under the clock

The maintainer, relayed by the integration session, quoted: "I was seeing an empty space where the hub used to be. For a clock-launched home pie, the slices should always extend all the way behind the clock, no matter what zoom the pie is set to."

**Built as:** `Anchor::anchorRadius` (px, not scaled by pie zoom) and `slicesUnderAnchor` (default true); `summonFanJson(…, anchorRadius, slicesUnderAnchor)`. The clock's area is the dead zone, so aiming starts at its edge. The fill starts at the apex (`innerRadius` 0). The rim stays at least half a band past the clock (PLACEHOLDER). Levels carry `anchorRadius`.

## 2026-12-04, later: answers to the forwarded walk items

- **A notification's Dismiss is destructive:** it becomes a pull past the rim, tinted like Delete (plate nt-pie, with decision 17). *Built as:* nothing new in the engine; notifications gives it `control: {"type": "pull"}`.
- **The hint under "3 on" follows the input in use** (plate ctl-toggles): "Click to flip" with a mouse or touchpad, "Tap to flip" on a touch screen or with a pen, "Press Enter to flip" with the keyboard, "Press A to flip" with a controller. *Built as:* `PieController.input`, which the input layer sets; the hub's line in a pie of switches at rest reads the hint, translated.

## 2026-12-04: hub sideways stroke dropped

Hub sideways stroke (plate dk-desktops): dropped by the maintainer, 2026-12-04. No hub-stroke gesture; desktops are changed by choosing a slice.

## 2026-12-04: three answers from the artbook walk

The engine's artbook walk (`docs/artbook-walk.md`) raised three questions; the maintainer answered:

- **Child rings are a short arc outside the chosen slice,** as plates p. 20 and desktop-1 draw them, not full concentric rings. This supersedes the artbook text's "the same slices in the same directions" for child rings. *Built as:* `shapeAsArc()` (`geometry.h`), form `Arc`: a child ring keeps its radius band, and its slices take `Metrics::childArcSliceAngle` each (PLACEHOLDER 24°, measured on the plates), centred on the slice it came from, inside a fan's span. Directions outside the arc aim its nearer end (rule 1.12). A ring with as many slices as a whole circle holds stays whole.
- **The way back from the home pie:** the home pie opened from a context pie's hub shows "← <target>" in its hub and returns to that context pie. It's in release 1. *Built as:* `PieController.backTarget` and `backRequested(x, y)` (#52): at the home pie's top level with a back target the hub reads "← <target>" (spoken "Back to <target>"), lights under the pointer and a click asks the host to go back, choosing nothing; cleared on close. Hosts: `org.ticktock.Home.SummonFromContext(i x, i y, s targetName)` and `org.ticktock.ContextPies.ReopenLast(i x, i y)`.
- **The hub's second line** stays empty when the aimed slice has no description (today's behaviour).

## 2026-12-01, night: the pie navigation rule

**Decision:** in the maintainer's words, "There should be two primary control paths for navigating pies: summon -> move to slice -> activate input (left click on a mouse, or the input equivalent) or (summon -> hold activate -> move to slice -> release). With the exception of the destructive slices, a movement on its own should NEVER activate a slice, no matter where the mouse is on the screen." It overrides anything conflicting: rule 1.9's crossing (a stroke opening a submenu past the rim), the motion studies' "chain" commit, decision 9 (hover opens submenus), and the one-straight-stroke default of decision 3.

**Built as:** `PieStateMachine::pointerMoved` only aims. A submenu opens, as a new pie where it happened, on a click, Enter or the release of a held activate. A release with no press before it selects nothing. Pull slices keep their pull. `Metrics::commitDistanceMm` only places submenus opened by a key or from child rings. Hovering only aims, with no preview (the maintainer, answering the question this raised). The plan's proposal to re-read the whole stroke on release (plan section 5.1, from the marking-menu paper) is superseded by this rule and dropped: movement never commits, so there is no live corner detection to correct (the integration session, 2026-12-01).

**Scope** (the maintainer): "this rule only applies to navigating the pies themselves, and does not apply to the controls or the destructive slice, which counts as a control". Dials, reels, the colour wheel, the hub pad and the pull past the rim keep their movement-driven behaviour, momentum and `confirmPull` included.

**Overridden, each by this rule:**
- rule 1.9's crossing: a stroke past the rim opening the submenu where it is (and the motion studies' "chain" commit at rim + 60 px);
- decision 9 (hovering opens submenus; built in #25): hovering now only aims;
- decision 3 (context pies: a category's default is one straight stroke away): opening the category takes a release or a click, and its default a second one;
- README's done check 2 ("a stroke gives the same result as a node chain and as child rings"), restated with the two activations.

## 2026-12-01, evening: one pie at a time

**Question:** in the Dell test a context pie and the home pie were open together. Every host runs its own engine in its own process, so nothing stopped it.

**Decision:** in the maintainer's words, "Only one pie should be able to be opened at a time." The design documents state no exception (rule 1.11 implies the rule).

**Built as:** `docs/one-pie.md`. The newest pie wins and any other closes at once with `Dismissed`, choosing nothing. A control or reel in its place closes with it. Across processes this uses the session bus name `org.ticktock.ActivePie`, with replacement allowed; within a process, the newest controller wins.

## 2026-12-01, later: the Back slice removed for now

**Question:** tick-tock-context-pies found that the Back slice (31) broke its rule that a category's default sits in line with the category, one straight stroke away: one sector more moved every item, by 36 to 60 degrees with odd counts.

**Decision:** in the maintainer's words, "Remove the back option for now. The rules may be adjusted after human testing." Decision 32's rotate-away is kept.

**Built as:** `Metrics::backSlice`, off. `addBackSlice()` and the Back slice's handling stay behind it, for after human testing. With it off, `offsetFromBack()` (`geometry.h`): only a child slice whose direction lies within a quarter of a sector of the back direction is split there and keeps its larger part: it ends at the back direction when that lies clockwise of its direction, else starts there, and its neighbour on the back side runs up to it. No slice ends up narrower than `Metrics::minSliceArc`; a kept part under it takes the rest from the far neighbour (audit LW-69: with the parent off the grid, the Timepiece's Detailed was left 27 degrees wide when the slice always gave up its counterclockwise part). Every other slice keeps its direction, so a default in line stays straight; when the back direction already falls between two slices (an odd count with the parent on the grid) nothing moves. This reads 32's recommendation ("offset that child slice") without moving the others (interpretation).

## 2026-12-01: Answers to the morning list

The maintainer's answers for this component (numbers as in the integration session's morning list). Each is built in its own pull request; "Built as" says where.

- **5. Hub size:** the hub is 0.36 of the rim, 54 at rim 150; the rim stays 150. *Built as:* `Metrics::hubRadius` (`geometry.h`, #23).
- **6. Node-chain commit distance:** a physical distance in millimetres, from the screen's DPI, instead of 60 px × zoom. *Built as:* `Metrics::commitDistanceMm`, 16 mm (a placeholder value: 60 px at 96 DPI), the same at every zoom; `PieController.pixelsPerMillimetre` from the pie's screen.
- **7, 8, 11. Corner quarter fans, edge fans for zoomed pies (zoom 0.5 to 3.0), controls and reels staying on screen:** all three kept, and the transitions between full pie, edge fan and corner fan are animated. *Built as:* slices keep their index across a change of form; `PlaceholderLook` swings each one to its new angle the short way round (240 ms, PLACEHOLDER borrowed from `effects.zoomStep`), and `docs/looks.md` asks every look to (#28). Controls and reels are drawn by tick-tock-controls.
- **9. Hover and submenus:** hovering opens submenus. The selection gesture (left click, or release in single-stroke mode) opens a submenu as a new pie: as nodes where the node form is selected for the form factor, in place where child rings are selected. *Built as:* `PieStateMachine::pointerMoved`: in a node chain, hovering past the rim and the commit distance opens the submenu as a stroke does; the selection gesture already opened submenus as nodes, or as child rings. Child rings keep hovering as aiming (interpretation).
- **10. "N on" hub wording:** kept, and translated. *Built as:* KI18n in the renderer, domain `tick-tock-pie-engine`, with a plural form; `Messages.sh` extracts it (#30).
- **12. Screen readers:** approved as proposed. The engine sets the slice convention first; tick-tock-controls follows it. *Built as:* `docs/accessibility.md` (roles, names and states; the aim announced as it changes), followed by `PlaceholderLook` (#29).
- **16. Plasma theme mode:** metrics Plasma has no slot for (hub ratio, ring width, motion timings) use Tick-Tock's built-in defaults, Ember's values; colours and frames come from the Plasma theme. For tick-tock-themes; the engine's `Metrics` are those defaults.
- **17. Destructive slices:** every destructive slice uses the pull gesture, for now (to be refined). For the menus' authors: `control: {"type": "pull"}` (`docs/menu-model.md`).
  - **Refined, 2026-12-10 (the maintainer):** "For the duration of a destructive pull, make the slice always aim towards the gesture movement, having the pie rotate, aiming the slice with the active hold location. The pie should rotate back to its original state after a destruction is confirmed or canceled." And: the hub does not rotate and stays upright. *Built as:* `PieStateMachine::setPullAngle(index, angle)` turns the newest level's ring (`rotateGeometry()`: slices, Back slice, `spanStart`; not the hub) so the pull slice points at `angle`, and `endPull()` turns it back (idempotent; Back and close call it too). `PieController.setPullAngle`/`endPull` expose them, and the level map's `rotation` carries the turn. The renderer eases it back over a PLACEHOLDER 360 ms (controls' spring-back) times `pullMotionScale` (default `AnimationSpeed.controls`), and snaps when that is 0. tick-tock-controls owns the gesture: it measures the pull radially, calls `setPullAngle` on every move once the pull engages and `endPull` on every end, and owns the resistance, snap, shake and haptic hook. *Placement:* a level with a pull slice no longer keeps `pullReach` toward every edge, so a pull no longer turns a pie into a fan. The notch needs room in one direction, and the screen corner farthest from the centre always gives that (at least half the diagonal; it holds at every zoom on 1366 x 768 and up, also for the deeper notch of 2026-12-16, 110 px). Hollow rings, child-ring arcs and anchored submenus kept the pull's room all round until 2026-12-16; now they don't either (the integration session's answer to a proposal made here): it pushed a ring far off its content, 250 px for an icon in the desktop's corner at zoom 1, and 143 px without it.
- **18. Settings storage:** hybrid. KConfigXT-generated classes in every repository, each writing its own group in one `~/.config/ticktockrc`. `[Pie][Zoom]` moves to a `.kcfg`. *Built as:* `src/renderer/ticktock-pie.kcfg` declares one entry per documented key on the same file and group, so nothing was migrated; `PieSettings` is generated from it, and `RememberedZoom` keeps undeclared keys and lists the declared ones (#31).
- **31, 32. Back direction:** a child slice that points back at its parent is rotated away from the back direction, and every child pie adds a Back slice, in the back direction, to the previous node. *Built as:* `addBackSlice()` (`geometry.h`): a whole child pie in a node chain gets one sector more, the Back slice centred on the direction of the previous node; the items keep their order and take the other sectors where they move least, so the one that pointed back rotates away. Aiming, a click, a stroke's end or Enter on it goes back one level; `PieController.backAimed`, and the Back slice ends the level's `slices` (`docs/looks.md`). Fans, child rings and lists get none (interpretation). *Since removed for now:* see the entry above.
- **34. File pie near an edge:** the edge fan wins (rule 1.6); categories keep their order, not their fixed angles. *Built as:* nothing new: a pie near an edge already opens as an edge fan and keeps the slice order (`geometry.cpp`, `placeOnScreen`).
- **36. Ring at the top edge:** a ring (or zoomed pie) that would run off the top shifts to fit on screen, even though it no longer centres on the item. *Built as:* `layoutLevel()`: a hollow ring is clamped whole onto the screen, at every edge alike (interpretation: the question named the top). Regular pies at an edge become edge or corner fans instead (decisions 7, 8 and 34).

## 2026-12-01: Each pie remembers its own zoom, as an accessibility setting

**Question:** decision log, "Zoom": whether a pie remembers its zoom per device, per app or not at all (plan section 5, open point "Remembered zoom and its limits").

**Decision:** every pie and The Timepiece remember their **own** zoom, per device, and keep it across summons and sessions. It is an accessibility setting, in the maintainer's words: "This preference is an accessibility feature, and user preference for each element is liable to change." So:

- each value is persisted reliably and at once, and is never reset silently (a version bump or a menu change keeps it);
- a change made by zooming takes effect live, in every process;
- it can be set outside the gesture: a documented per-key API and config, so the shell's settings can show each element's zoom with a reset for one element and a reset for all;
- it stays reachable without a pointer (keyboard zoom, device and input matrix);
- the 0.5 to 3.0 limits stay, unless accessibility reasons argue for wider ones; such a change is proposed, not made.

The same day, an earlier form of this decision ("Remember everywhere": one zoom shared by every pie) was replaced by this one before it was merged.

**Built as:** `docs/zoom.md` (store `ticktockrc [Pie][Zoom]`, key list, API, settings page input). Pull request: [Stealthx3/tick-tock-pie-engine#10](https://github.com/Stealthx3/tick-tock-pie-engine/pull/10).
