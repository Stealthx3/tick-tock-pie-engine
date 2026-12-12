<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Artbook walk: the pie engine (plan task 7.5, 2026-12-04)

The engine's states rendered with the active theme (Ember, tick-tock-themes' `ThemedLook`) next to the artbook's plates (`Planning phase/Artbook/assets/mockups-v2/`). Rendered on the Dell with `qmltestrunner` (offscreen) against the installed modules, then compared at 1200 px. The engine owns geometry, state and what the hub says; the look (shape, colour, icons, glyphs, most motion) is tick-tock-themes'.

## Plates

| Plate | Verdict | What differs | Where |
|---|---|---|---|
| mode-node (p. 19) | differs, **fixed** | The fourth level (Home, Apps, Files, Documents) is a pie on the plate; the engine opened it as a list (rule 2.23 counted the first pie as a level). | #48 |
| mode-node | differs, **fixed** (2026-12-06; in review) | Parent nodes: the plate draws each as a small badge with its letter or icon, a label below, and a dot for the direction taken; the look drew plain circles. Their size is now the plate's, 40/220 of the rim (`Metrics::nodeRadius`). | themes#98 (badges, plate values; in review), #73 (size; in review) |
| mode-ring (p. 20) | differs, **fixed** (decided 2026-12-04: arcs) | The plate draws the child ring as a short arc of four slices outside the chosen slice. The text says "concentric rings around the same hub" showing "the same slices in the same directions" as a node chain, which the engine builds (a full ring). | maintainer |
| hub-home (p. 16) | differs, **fixed** | Over a context pie's hub the plate reads "Home" (icon and label, hub lit). The engine kept the file name. | #47 (engine), themes (lit hub) |
| hub-home | differs, **fixed** (decided 2026-12-04: build it) | The home pie opened from the hub shows "← trip-photos.zip" in its hub and "offers the way back to the file". Built: `PieController.backTarget` and `backRequested`, with home-search's `SummonFromContext` and context pies' `ReopenLast`. | #55 (engine), home-search#63, context-pies#37 |
| desktop-1 | differs, **closed** (decided) | While Apps is aimed, the plate shows its submenu as an arc preview; hover only aims since 2026-12-01 (pie navigation rule, no preview). | none |
| desktop-1, mode-node, mode-ring, zoom-desk | decided 2026-12-04: stays empty | The hub's second line when the aimed slice has no description shows the level's name on some plates ("Tick-Tock / Documents") and the root's on others ("Tick-Tock / Files", "Table / Home"). The engine shows nothing there. | maintainer |
| all | differs, **fixed** | Slices draw the artbook's icons; the look drew labels only. Now the engine fits each icon to its sector and shows the label only without an icon (no name under an icon, decided 2026-12-04; #61, #63), and Ember draws the artbook's icon set. The submenu chevron sits beside the icon on its outward side (rule 2.23, amended 2026-12-05). PlaceholderLook still puts "›" in a label-only slice; it is not the default look. | #61, #63; themes#75, #90, #92 |
| zoom-desk (p. 24) | matches (engine) | The size changes and the order and directions stay (rule 1.15). The dashed guide circle, rim ticks and readout are the look's and the host's. | themes |
| zoom-xr | n/a | XR, after release 1. | |
| desktop-2, desktop-3 | matches (engine) | A full pie at the pointer, the aimed name in the hub with its line of metadata, sectors to the screen edge. Contents and icons belong to context pies and windows. | |

Geometry against the plates: the hub is 0.36 of the rim (decided 2026-12-01) and matches; the parent node is the mode-node plate's 40/220 of the rim (2026-12-06). The rim and ring width are still placeholders (status open point 1) and look close. Edge and corner fans, hollow rings and lists aren't drawn on these plates.

## Motion (motion studies, desktop)

Standard is the half-speed look: twice the studies' times.

| Motion | Study | Engine | Verdict |
|---|---|---|---|
| Aim fill / drain | 60 / 90 ms → 120 / 180 | placeholder 120 / 180, factor `aimHighlight` | matches |
| Bloom (Ember) | 140 → 280 ms, 55% to 100%, ease-out | placeholder 280, factor `opening` | matches |
| Close | 110 → 220 ms | the look's (themes) | themes |
| Home and context swap | slices fold into the hub, 90 ms; hub sinks to 95%; amber ring tightens 160 ms | summon in the same spot; the hub's state is `hubAimed` (#47) | look: themes |
| Chain: commit on crossing | rim + 60 px | gone by the pie navigation rule (2026-12-01) | decided |
| Chain: back to a node | later pies fold 200 ms, node regrows 140 ms | the look's; the engine gives the levels | themes |
| Esc back a level | parent regrows 140 ms | `restored()` after a control; levels after Back | themes |
| Edge fan | blooms with its arc opening from straight up to a half circle | engine gives `spanStart`/`span`; form morph while open 240 ms (placeholder) | look: themes |
| Pie zoom | 12% per notch, 120 → 240 ms, notches add up | factor 1.12 (approved), `ZoomSpeed` | matches; easing the look's |
| Re-bloom after a control | parent regrow 200 ms delay, 280 ms | 200 / 280 (approved) | matches |

## Routed

- **themes:** parent-node badges (earlier themes walk; plate values in themes#98); the lit hub while `hubAimed` (themes#68); the artbook icon set (themes#75) and chevrons beside the icon (themes#90, #92); the binding loop with child rings (fixed, themes walk); close 220 ms (matches, themes walk). Swap, chain-back and edge-arc motions are the look's and checked in the themes walk by duration only.
- **Decided by the maintainer, 2026-12-04:** child rings are arcs (built); the way back from the home pie is built for release 1 (interface with home-search and context pies); the hub's second line stays empty.

## Close-out (plan 7.5, 2026-12-06)

Every "differs" row above is fixed or decided; none is open in the engine. Left with their owners: the look's motions frame by frame (themes), and list rows, which have no plate.

## Second pass (plan 7.5, 2026-12-11, after the 2026-12-06 audit)

The rows the audit and its fix pass touched, re-checked on main at 3d948ba against the same plates. Each fix below is covered by the tests named in `docs/exit-check.md` and `docs/accessibility.md`; the Dell's suite passed on this branch.

| Plate (row) | Audit item | Verdict |
|---|---|---|
| mode-node, parent nodes | the node size and badges (#73, themes#98, "in review" above) | **fixed**: both merged; the node is 40/220 of the rim, as the plate draws it |
| mode-node, parent nodes | LW-08: the name under a node ran under the next pie's rim | **fixed** (#87): the engine gives `nodeLabelAngle`/`nodeLabelX`/`nodeLabelY`, straight down as on the plate whenever that is 60° clear of the chain, else the clearest direction; ThemedLook draws it there (themes) |
| mode-node | PE-01, PE-02: a new submenu landing on a parent node, which then took the clicks | **fixed** (#76): the newest level wins where it is drawn over a node; the plate never shows them overlapping |
| mode-ring | PE-03: more than eight items without controls became an arc of radius 0; arcs near an edge left the screen | **fixed** (#81, #94): such a submenu is a list beside its slice (rule 2.23's list, no plate); an arc near an edge turns to stay on screen. The plate's arc of four outside the chosen slice is unchanged |
| hub-home | LW-14: "Home" was offered by hosts that cannot open it | **fixed** (#80): `homeEnabled`. The plate's case, a context pie's hub reading "Home", still matches: context pies connect `homeRequested` |
| hub-home (way back) | F-04: a swap between the home pie and a context pie | **fixed** (#78, #91): one close with `CloseReason::Swap`; "← trip-photos.zip" unchanged |
| all (icons) | LW-11: slivers in crowded fans; XC-1 (design question 2) | **decided** (2026-12-10, design question 28): a corner's quarter fan keeps every slice; the magnified preview carries small icons. The 30° floor holds for host-placed fans (#99) |
| desktop-2, desktop-3 | LW-29, XC-1: corner fans and what a look draws past the rim | **fixed** (#85, #95, #109): the hub stays 8 px inside the screen (PLACEHOLDER), and a corner fan's apex sits in the corner, hub cut to a quarter with its text inside. Not on these plates, which show a full pie |
| (new) destructive slices | decision 17 refined, the rotating pull | **decided** (the maintainer, 2026-12-10; #104): the ring turns the pulled slice toward the pointer, the hub stays upright, and it eases back over a PLACEHOLDER 360 ms. No plate shows a pull; the gesture is tick-tock-controls' |
| (new) classic list | rule 2.41, Shift+right-click | **fixed** (#103, #107, #108): any pie opens as its list, which moves up only as far as it must and draws only its plate. No plate in the artbook's mockups; the motion studies don't cover it |

Still with their owners: the look's motions frame by frame (themes), and NT-27's half hub (tick-tock-notifications' edge fan on an item; answered 2026-12-08, not an engine row). No engine row is left at "differs".
