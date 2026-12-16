# A dimmed slice that is chosen says why (2026-12-16, branch `dimmed-slice-says-why`)

The maintainer's decision of 2026-12-16 and the approved motion study "A slice that can't be used says why". Until now only a dimmed slice's shortcut was answered (audit LW-51); a click, a tap or a stroke that ends on it did nothing at all.

- **Core:** choosing a dimmed slice in any way sets `refused()`, and `Callbacks::refused` tells of it, each time anew. Nothing runs and the pie stays open. Not for a gap, inside an open control, or while an action that stays is under way.
- It stays while the pointer stays on the same slice or in the hub: no hand holds a mouse still, and any movement used to wipe it away. Another aim, a press elsewhere, a step or Back ends it, as before. `forgetRefused()` ends it.
- **Renderer:** `PieController.refusedIndex` and the signal `sliceRefused(index)` (`docs/looks.md`). The hub reads the slice's name and its description, or "Not available right now"; a screen reader "Not available: …". After 2.4 s the hub reads the pie again.
- **Tests:** `core.statemachine` (click, second click, stroke, a resting hand, leaving, a gap, its shortcut), `renderer.live-pie` (words, time, tried again, made usable meanwhile). The whole suite passes, 20 of 20.

## Open points

- PLACEHOLDER: the 2.4 s and the general words, both from the study.
- A component whose dimmed slices carry no description reads "Not available right now". Better reasons are each component's own.

## Interface

- New and optional for looks. tick-tock-themes draws the sign (its branch of the same name) and works with both engines.
