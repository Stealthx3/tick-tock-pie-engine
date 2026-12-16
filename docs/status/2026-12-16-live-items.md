<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The music control's type, one slice changed in place, an action that stays, room for a control (2026-12-16, branch live-items)

For the home pie's Music slice, asked by the integration session. All additive; `docs/menu-model.md` describes each.

- **Control type `music`**, opened in the pie's place as a dial is. It needs no binding.
- **An unknown control type** dims its slice; it no longer refuses the whole menu. Such a slice can never be chosen.
- **`setItem(path, json)`** replaces one slice of the open pie, which keeps its place, aim and zoom and plays no opening. A slice in use (open, or being pulled) waits.
- **`"stays": true`** on an action leaves the pie open until `done()` or `done(error)`; `pendingPath` and `actionError` say where it is.
- **`controlRoom`**: how much room the open control needs round its centre, so its orbits stay on screen (`docs/zoom.md`). Before, 21 px past the rim was kept for any control; the music control's pills reach 57.
- A control without a binding remembers its zoom under its type (`control/music`).

**A pull never runs what came in its place.** tick-tock-controls calls `endPull()` and `confirmPull()` one after the other, so a waiting slice takes its place only once that event is over.

**The morph** (`controlState`) is untouched: a slice changed while its control opens waits, and an action that stays is no control.

Tests: `core.liveitems`, `renderer.live-pie` (with a drawn look: the same items, no fade, every step of the morph).

## Interface needs

- **tick-tock-themes:** undo `_selected` when the pie is still open after `activated` (else a later Esc waits for a selection flash); put `actionError` in what is announced; optionally a pressed look for `pending` (a chosen slice's fill shows until then).
- **tick-tock-controls:** open the music control for the type `music`, and set `controlRoom` from it. The reel can do the same for Back and More.
- **tick-tock-home-search:** uses all three for its Music slice.
