<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Screen readers: the slice convention

Decided 2026-12-01 (`docs/decisions.md`, 12): the engine sets the convention for slices first, and tick-tock-controls and the themes follow it. The design documents give no names or roles, so this is the convention every look implements. `PlaceholderLook` does, and the renderer test checks it.

## Levels and slices

| What | Role | Name | Description | States |
|---|---|---|---|---|
| The look's root | `Pane` | "Pie menu" (translated) | | |
| A level on screen (pie, fan, ring or list) | `PopupMenu` | the label of the item that opened it (the root's label for the first level) | its description | Parent nodes in a chain and levels drawn by tick-tock-controls are `ignored`. |
| A slice or list row | `MenuItem` | the item's `label` | the item's spoken description: its `accessibleDescription` when it has one (empty says nothing), else its `description`, the live line ("56%", `setDescription`). The slice map's `accessibleDescription` is that text. | `selected` and `focused` while aimed; disabled while dimmed (`enabled: false`, rule 2.30); `checkable` and `checked` for flip slices (rule 2.26), and for a plain slice marked `checked` (a radio group's current choice, LW-38). |
| The Back slice of a child pie (off for now, `docs/decisions.md`) | `Button` | "Back to *level*" (translated), *level* being where it goes | | `selected` and `focused` while aimed. |

The classic list (rule 2.41, Shift+right-click) is the same tree: its level is a popup menu and its rows are menu items with the same states, a radio group's current choice included. A rotating pull (decision 17 refined) turns the ring under the pulled slice but changes no role, name or state: the pulled slice stays the aimed one, and the turn announces nothing. A slice the live pie dims, which the settings preview now dims too (`dimmedSlices()`, LW-40), is disabled wherever it is drawn.

A pie its host fades out with the view's opacity (home-search under its search overlay) keeps running, but at opacity 0 `PieView` hides its look, so nothing of it reads as visible or showing and a screen reader cannot land on slices nobody can see. Qt's accessibility reads only an item's own opacity, never its parents'.

A rehearsal (`PieController.rehearsed`, `docs/one-pie.md`) is drawn unseen at login: a look announces nothing for it.

Submenu slices are plain menu items; the level they open is announced when it opens. A slice's badge (`badge`, plate nt-history) is said after its description, after a comma: "Sam: Dinner at 7?, 3". A gap (an empty slot, `gap: true`) is not exposed at all (`Accessible.ignored`), and it is never aimed, so never announced.

## Announcing the aim

A pie never takes keyboard focus from its host: the host's input layer feeds the engine its intents. A screen reader therefore cannot follow focus. Instead the look announces what is aimed whenever it changes (`Accessible.announce`, Qt 6.8 and later):

- the aimed slice's name, then a comma and its spoken description (`PieController.hubAccessibleDescription`), if it has one; a value drawn as "…" with an empty `accessibleDescription` is not read as "ellipsis";
- with nothing aimed, the level's name and description (what the hub reads at rest, rule 1.3);
- the Back slice as "Back to *level*".

It announces when the aim moves (another slice, Back, the hub, a level opened or closed, the hub's name changed), not when only the aimed item's live line changes: a download's "56%" ticking every second would otherwise cut the screen reader off each time. The look's pane carries the current line as its accessible description, where a screen reader reads it on demand (audit PE-08). The translated words ("Pie menu", "Back to %1") come from `PieController.accessibleName` and `backTo()`, in the engine's catalogue (audit PE-07).

This matches the hub's own text, so what is shown and what is spoken never differ.

## For tick-tock-controls

As proposed with decision 12:

- dials (`dial`, `detentDial`) are `Accessible.Dial`, named by the slice's label, with `valueText` as the value;
- the reel is a `List`, with the marked item `selected`;
- the colour wheel and the hub pad are two values each;
- Back and Mute are `Button`s.

Controls also announce value changes the same way.

## Checking it end to end (plan task 7.1)

`tests/e2e/atspi-walk.py` walks a program's AT-SPI tree and checks it against this convention:
- the look's root is a Pane named "Pie menu";
- every open level is a named popup menu;
- every slice is a named menu item;
- an aimed slice is selected and focused;
- with `--listen` and `--announce`, the aim is announced as it changes;
- with `--faded`, no level or slice reads as visible or showing (a pie its host faded out);
- with `--pull NAME`, the pull slice NAME stays aimed while the ring turns under it, nothing more is announced, and every slice is still a named menu item afterwards.

It works on any host: `atspi-walk.py --app <application name> [--listen 6 --announce]`, run on the same session bus while the host shows a pie.

`tick-tock-pie-engine.e2e.atspi` runs it on the engine's own test pie (`tests/e2e/atspi_app.cpp`) in a headless nested KWin with its own accessibility bus, four times: as a pie, as the classic list (`atspi_app list`), with a rotating pull on its fifth slice (`atspi_app pull`, walked with `--pull Erase`), and in a view faded to opacity 0 (`atspi_app faded`, walked with `--faded`: no level or slice may read as visible or showing). It needs `kwin_wayland`, at-spi2-core and python-gobject, and is opt-in: configure with `-DTICKTOCK_NESTED_SESSION=<tick-tock-shell>/scripts/nested-session.sh`. In a container, KWin needs `--cap-add SYS_NICE` and the render node (as `tick-tock-shell/scripts/in-container.sh` gives it).

`tests/e2e/atspi-hosts.sh` surveys every pie host from a tick-tock-shell integration build. For each host it runs a nested KWin, opens one of its pies by the host's own test D-Bus methods (or a fake-input right-click for the Table), sweeps the pointer round it so the aim moves, and runs the walker. Usage: `atspi-hosts.sh <nested-session.sh> <shell build dir> <atspi-walk.py> [home context timepiece timepiece-dial notifications table windows]`. `timepiece-dial` clicks the status fan's Volume slice and checks the dial (`--expect dial:Volume`).

Survey of 2026-12-02 (shell main d262b51, lab):
- **Pass:** home, context pies, the Timepiece (and its Volume dial with the Mute and Back buttons), notifications (the history pie), the Table (in plasmashell).
- **Short:** the window overview's pie runs inside KWin's overview effect, and KWin is not on the accessibility bus, so a screen reader cannot reach it.

Survey of 2026-12-06 (plan 7.1; the Dell's integration build of shell b8470ad, headless nested KWin):
- **Pass:** home, context pies, the Timepiece, its Volume dial, notifications, the Table (in plasmashell). Each passed every check, including the aim being announced and the aimed slice selected and focused.
- **Short, unchanged:** the window overview (KWin is not on the accessibility bus).
- The build came from local checkouts, which have no `_deps` input matrix or input test driver, so the script now takes `TICKTOCK_INPUT_MATRIX` and `TICKTOCK_FAKE_INPUT`. A first run without them failed every aim check: the pies never saw the pointer.
- That build lags today's mains of home-search, notifications, the Table, themes and the Timepiece by a few commits; the integration session rebuilds it.

Second pass of 2026-12-11 (plan 7.1, after the audit; the Dell, headless nested KWin): `tick-tock-pie-engine.e2e.atspi` passes all three passes (pie, classic list, rotating pull), and 13/13 other tests pass. The surfaces added to the engine since 12-06 follow the convention: the classic list's rows (one fix: a plain row marked `checked` was not checkable, unlike a slice; LW-38), the rotating pull, and dimmed slices (also `renderer.pieview`'s `newSurfacesFollowTheAccessibilityConvention`). The hosts' own new surfaces (the Table's hold-drag lift, the A–Z reel's press-and-hold, the Pies preview) are checked by their threads; this pass ran no host survey, since the Dell's live build is installed rather than a shell build directory.
