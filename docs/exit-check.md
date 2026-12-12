<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Exit check (release 1 plan 7.6, pre-run 2026-12-04, re-runs 2026-12-06 and 2026-12-11)

The "Done when" in plan section 5.1 is: every slice can be hit anywhere in its sector out to the screen edge; a stroke gives the same result as a node chain and as child rings at every zoom; the state machine's tables for Back, hub-to-home and dismissing pass [CS p. 29]. "Check first" is the pointer position at the moment Meta is pressed.

Ran: the full suite on the Dell, main at f4e972d: 11/11 pass. Branch `exit-check` (main plus the new arc test): see row 9.

Re-run 2026-12-06 (plan 7.6), main at 8efb577: 11/11 pass on the Dell. Rows 1 to 9 pass, with the tests named below. Also passing on main since the pre-run: per-form layouts, icons fitted to their sectors, the preview pill, slices under the clock, and `slicesContentHidden`. Rows 10 and 11 stay hand checks H1 and H2.

Re-run 2026-12-11 (plan 7.6, second pass after the 2026-12-06 audit), branch `phase7-rerun` (main at 3d948ba plus this PR's tests): 13/13 pass on the Dell, and the e2e (1/1, three passes) passes. Rows 1 to 9 pass again. The audit's fixes changed what rows 2, 3, 6, 8 and 9 rest on, so those rows (and row 7, `homeEnabled`, LW-14) now name the tests that prove them as they are today: corner fans sit flush in the screen's corner (XC-1, #95) and keep their quarter fan (#109); child-ring arcs turn to stay on screen (#94), and a long submenu without controls is a list beside its slice (PE-03, #81); the Back offset keeps the larger part (LW-69, #101; the Back slice itself stays off); a swap closes once with its own reason (F-04, #78, #91). The rotating pull (decision 17 refined, #104) turns the ring only while a pull is held, and the classic list (rule 2.41, #103, #107, #108) has rows rather than sectors, so neither is a row of this table; both are covered by row 9 and by plan 7.1 (`docs/accessibility.md`). Rows 10 and 11 stay hand checks H1 and H2.

| # | Check | Proven by | Result |
|---|-------|-----------|--------|
| 1 | A full pie's slices are hit anywhere in their sector, from the hub's rim out to the screen edge, for 1 to 8 slices at zoom 0.5 to 3 | `core.geometry` `sectorsReachTheScreenEdge` (20 rows; samples each sector at 2 %, 50 %, 98 % of its width, every few px to the edge) | pass |
| 2 | The same for edge fans, corner fans and fans placed by a host (the Timepiece) | `core.geometry` `edgeFans`, `anchoredFans`, `fanDirectionsBehindTheEdgeGoToTheNearerEnd`, `cornerFanSitsFlush` (apex in the corner, zoom 0.5 to 2, XC-1); `core.statemachine` `cornerFanKeepsEverySlice` | pass (2026-12-11: corner fans flush since #95) |
| 3 | The same for child-ring arcs, around any slice, at every zoom; directions outside an arc aim its nearer end | `core.geometry` `childArcSectorsReachTheScreenEdge` (9 rows); `core.statemachine` `childRingsAreArcs`, `childArcStaysInsideAFan`, `childRingLongSubmenuWithoutControlsIsAList` (PE-03), `childRingListSubmenuBesideItsRow` | pass (2026-12-11: arcs turn to stay on screen since #94) |
| 4 | The hub is the only dead zone, and zoom changes only size | `core.geometry` `hubIsTheOnlyDeadZone`, `zoomChangesOnlySize`; `core.statemachine` `zoomKeepsDirections` | pass |
| 5 | A stroke gives the same result as a node chain, as child rings aimed by pointer, and as child rings stepped by keys, at zoom 0.5, 1, 1.6, 2.5 | `core.statemachine` `sameStrokeEveryModeEveryZoom` (12 rows), `modeSwitchKeepsThePath` | pass |
| 6 | Back table | `core.statemachine` `backTable` | pass (2026-12-11: unchanged by LW-69, #101, which moves only the Back slice that stays off) |
| 7 | Hub-to-home table (including the hub that leads back to its context pie) | `core.statemachine` `hubToHomeTable`, `hubAimedWhereItLeadsHome`, `homeHubLeadsBackToItsContextPie` | pass (2026-12-11: the hub offers Home only where the host opens it, LW-14 `homeEnabled`, #80; the table is the engine's, unchanged) |
| 8 | Dismiss table, and the held-summon release cases (slice chooses; hub without leaving stays open; out and back cancels) | `core.statemachine` `dismissTable`, `heldSummonReleaseCases`, `movementAloneNeverSelects` | pass (2026-12-11: a swap closes with `CloseReason::Swap`, F-04) |
| 9 | The same through the renderer (QML look, offscreen) | `renderer.pieview` | pass. Found and fixed here: `restoredPieReblooms` failed 2 in 6 Dell runs. The test's pies claimed the one-pie name on the Dell's shared session bus, so a pie from another session's tests closed them mid-test. The test now runs on a bus of its own (`dbus-run-session`, as `renderer.one-pie` already did). 2026-12-11: also the classic list (`listFormFromQml`, `listFormDrawsOnlyItsPlate`), the rotating pull (`rotatingPullTurnsTheRingNotTheHub`) and their screen-reader roles (`newSurfacesFollowTheAccessibilityConvention`, new) |
| 10 | Targets reach the screen edge with a real mouse (motion studies "Targets reach the screen edge", "Flick far out and let go") | Hand check, steps below | Hand check |
| 11 | Check first: pointer position at the moment Meta is pressed, before the pie surface exists | Answered 2026-11-29 (`docs/status.md`): a KWin script reads `workspace.cursorPos` on Meta and passes it over D-Bus; measured in headless nested KWin (6.8.3, 6.6.7), the pie opened exactly at the pointer. Still open on real hardware: Meta in a full login session, where plasmashell also takes Meta | pass (nested); hand check H2 |

## Hand checks for the Dell test sheet

H1. Edge targets. Plasma session with Tick-Tock running, mouse.
1. Press Meta with the pointer near the screen centre. Move the pointer fast past each slice to the screen edge, along the middle of the slice and close to each of its borders. The slice under that direction stays aimed all the way to the edge; nothing else lights up.
2. Repeat with the pointer about 40 px from the bottom edge (edge fan) and from the bottom-left corner (corner fan).
3. Open a submenu in child-ring mode. Move the pointer to the edge in directions inside and outside the arc. Inside, the slice in that direction is aimed; outside, the arc's nearer end slice is aimed.
4. Flick far out over a slice and let go (held Meta): that slice is chosen.

H2. Opens where Meta was pressed. Rest the pointer on a recognisable spot (a desktop icon), press Meta: the hub is centred on that spot, not where the pointer moves afterwards. Repeat while moving the pointer quickly as you press Meta.
