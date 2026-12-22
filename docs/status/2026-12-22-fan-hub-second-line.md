# 2026-12-22 · A second line in fan hubs (feat/fan-hub-second-line)

**Status:** draft. The maintainer, 2026-12-22: "A second line in fan hubs: yes, for every fan", using the round pie's second hub line (the description), sized and placed for a fan's hub.

## What changed

- `hubTextBox()` for an edge fan: the box is now 0.58 hub radii tall (was 0.5), room for the name and one line of the description at the look's sizes (Ember: 12 px name, 10 px line at zoom 1). It sits closer to the diameter (margin 0.03 hub radii, was 0.08) and reaches nearer the hub's edge (0.97, was 0.95), so it is no narrower than the one-line box was (about 1.51 hub radii in a fan facing up or down; 0.89, was 0.84, facing sideways). PLACEHOLDER factors.
- Nothing else: looks that fit their text to `hubTextWidth`/`hubTextHeight` (Ember's ThemedLook does, since #95) now have room for the second line; a long name still takes the box first.
- Corner fans keep their box (already two lines, #95).

## Tests

- `geometry`: the edge fan's box is at least 0.58 hub radii tall and no narrower than the one-line box was (1.49 hub radii facing up or down, 0.84 sideways), at four edges, three zooms, summoned and anchored, and still wholly inside the visible half.
- Pictures, from tick-tock-timepiece's e2e cases built against this branch on the Dell: the removable devices fan (`fan-second-line.png`) and the Volume fan (`fan-second-line-volume.png`), in the maintainer's Planning folder.

## Open points

- A name too long for one line still uses the box's two lines, and the second line then has no room (the look's choice, ThemedLook `boxLines`). Ember could prefer one smaller name line to keep the second line; that would be a tick-tock-themes change.
