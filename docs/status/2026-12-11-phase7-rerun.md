<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Phase 7, second pass (2026-12-11, branch phase7-rerun)

Plan Phase 7 re-proved on main at 3d948ba after the 2026-12-06 audit (brief: `Planning phase/Phase-7-rerun-brief-2026-12-11.md`).

- **7.6, the exit check** (`docs/exit-check.md`): rows 1 to 9 pass again on the Dell; rows 2, 3, 6, 7, 8 and 9 now name the tests the audit's fixes added (corner fans flush, arcs on screen, PE-03's list, LW-14, F-04, the list form and the rotating pull). Rows 10 and 11 stay hand checks H1 and H2.
- **7.1, accessibility** (`docs/accessibility.md`): the AT-SPI e2e now walks three passes, the pie, the classic list and a rotating pull, and all pass. One small fail fixed: a classic-list row marked `checked` (a radio group's current choice, LW-38) was not checkable, unlike the same slice in a pie. The new renderer test `newSurfacesFollowTheAccessibilityConvention` checks list rows and the pull in process. Dimmed slices stay disabled (fixture, unchanged).
- **7.2, crash recovery:** n/a here. The engine is a library with no process of its own; its shared `TickTock::CrashGuard` passes `core.crashguard`, and each program's crash e2e is its own.
- **7.5, the artbook walk** (`docs/artbook-walk.md`, "Second pass"): every row the audit touched matches, is fixed or is decided; none differs.

## Interface needs

None. The walker's new `--pull NAME` option is additive; other threads' use of `atspi-walk.py` is unchanged.
