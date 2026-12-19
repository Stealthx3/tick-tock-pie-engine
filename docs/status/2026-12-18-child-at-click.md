# A submenu opens where it was clicked (2026-12-18, branch `feat/child-at-click`)

Change 1 of the file pie proposal, approved by the maintainer. The decision, with what it was before, is in `docs/decisions.md`, 2026-12-18.

- **Core:** `openSubmenu()` no longer moves a submenu off its parent (`clearOfParent()` is gone). `nodePosition(level)` is where a parent's node is drawn and pressed. `besideAnchor()` is for pies anchored on a host's widget only, and for every level of their chains.
- **Renderer:** a parent's `x` and `y` in `PieController.levels` are its node's place, so looks need no change to draw and link it.
- **Tests:** `submenuOpensWhereItWasClicked` (every slice of a whole pie and of a hollow ring; the node clear, and back by a press on it), `doubleClickOnASubmenuDoesNotLeadHome`, `everyNodeKeepsClear` (three submenus deep, in the middle and near two corners). Changed with the decision: `submenuAtAnEdgeTakesItsClicksOverTheNode`, `zoomKeepsTheParentNodeClear`.

## Open points

- Near an edge a submenu is now more often a fan, since it is no longer pushed away from the click.

## Interface needs

- `levels[].x` and `levels[].y` of a parent in a chain change when a submenu opens or closes. tick-tock-themes' look may move the node there instead of setting it.
