<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# A child pie's slices are even (2026-12-13, branch even-submenu-slices)

From the maintainer's workstation on 0.1.0~20261213: "The slices in the app submenu pie are weirdly uneven. They should be even slices."

- **Cause: this engine, not home-search's data.** In a node chain, `offsetFromBack()` (decision 32, audit LW-69) split the child slice pointing back at the parent node and kept its larger part. With the floor `minSliceArc` (30 degrees), an eight-item submenu opened upward (Apps → Office, recent) had slices of 30, 37.5 and 67.5 degrees beside five of 45.
- **Fix:** `Metrics::offsetBack`, off. Every slice of a child pie is the same angle and keeps its direction (the category's default stays straight ahead). Since audit PE-01, a slice drawn over the parent node wins there, so the one pointing back is not harder to hit. `docs/decisions.md` has the entry: it supersedes decision 32's offset, for the maintainer to confirm.
- **No relationship to the parent's direction** (the maintainer, 2026-12-13: "It seems to be based off the direction of the previous node. Lets remove that relationship."). With both the offset and the Back slice off (`Metrics::offsetBack`, `Metrics::backSlice`), a submenu pie gets exactly the angles of any pie of its item count; only its position follows the node chain (connector and placement unchanged). Back takes no slice: it stays the hub or right-click, as documented. Turning `backSlice` on again would bring back a slice toward the parent.
- More than eight items (Internet 12, media 25, games 98, tools 62) is never a pie: a reel with tick-tock-controls, else a list (rule 2.21). Fans near an edge divide their arc evenly (they always did).
- Tests: `childSlicesStayEvenAndInLine` (replaces `childSlicePointingBackIsOffset`) and `submenuSlicesAreEven`: 3 to 12 items, with and without controls, opened from each of eight slices, summoned in the middle, at x 408 and near the bottom, top-right and bottom-right corner. Every slice is `span / n` within 1e-9, and a whole submenu pie's angles equal a plain pie's of that count, whichever slice opened it.

Interface needs: none.
