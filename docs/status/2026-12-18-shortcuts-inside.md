# Shortcuts are shown and reach inside (2026-12-18, branch `feat/shortcuts-inside`)

The engine's part of change 7 of the file pie proposal, approved by the maintainer (rules 1.11, 2.34).

- **The hub teaches:** the aimed slice's `shortcut` shows on the hub's line, as the person's keyboard calls its keys, after the slice's own line if it has one ("In place · F2"); screen readers hear it too. At rest, and for a slice with none, nothing changes.
- **`quickSelect()`** looks further in when no slice of the open level has the combination: the nearest level first, slices in order, so what a More slice repeats comes last. It runs the leaf with its whole path and closes the pie, or flips the switch and leaves it open. What has to be pulled is never run: the slice it is in is aimed. Dimmed entries, and all in a dimmed slice, are passed over.
- **Tests:** `quickSelectReachesInside`, `theHubTeachesShortcuts`.

## Open points

- A control with a shortcut further in is not opened by it.

## Interface needs

- None to change. Menus that already carry shortcuts on submenus' items get both at once.
