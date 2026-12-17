# The themed list's header and separator rows (2026-12-17, branch `list-header-separators`)

Round 33, fault 2 from the maintainer's use of the installed build: the Shift+right-click list works but lacks its look. Rule 2.42 and plate p. 60 (artbook ed. 5.17) draw it with a header naming the target, separators as rows of ticks (a section's name on its row), check boxes, radio dots, icons, shortcuts on the right and the aimed row in the accent. tick-tock-themes' look could draw only rows, because the list's layout had no room for a header or separators and the model did not carry them.

- **The model (format version 2, additive):** items take `separator` (a separator comes before this item), `section` (this item starts a named section; implies a separator) and `radio` (a radio option as an item of its own: a radio dot, filled when `checked`; a plain slice only). An engine before this warns about the keys and skips them. `MenuItem::startsSeparator()`.
- **The layout:**
  - The List form's first level gets a header above its first row when its root has a label: `Metrics::listHeaderHeight`, 58, as plate p. 60's generator draws it.
  - Any list gets a short row for each separator before an item other than the first: `Metrics::listSeparatorHeight`, 13, from the same plate.
  - Neither aims anything. `PieGeometry::headerHeight` and `rowTops`, and `rowTop()` and `listHeight()` in `geometry.h`, give where each row is.
  - Hit tests, the plate's cover, submenu origins (beside their own row) and the bottom edge all use them. The whole plate, header included, opens below the pointer and stays on screen.
- **For looks:** list levels carry `headerHeight` and `height` (the whole plate); slices carry `rowY` (the row's top from the level's `y`), `separator`, `section` and `radio`; `metrics` has both sizes. `PlaceholderLook` draws rows at `rowY` on one plate with the root's name in the header. Documented in `docs/looks.md` and `docs/menu-model.md`.
- **Tests:**
  - `core.statemachine` `listHeaderAndSeparators`: row tops, hit tests, header and separator rows aiming nothing, a submenu beside its row with its own separator, a choice after a separator, at zoom 1 and 2, no header for a pie's long list or an unnamed root, and the plate on screen at the bottom.
  - `core.menu_format` `separatorsSectionsAndRadios`.
  - `renderer.pieview` `listFormDrawsOnlyItsPlate`, now with a separator and the header, over the whole `height`.
  - Three anchored-pie tests held a reference to the first level across a submenu's opening, and the levels' storage can move then. They now copy it. Their checks are unchanged.
  - All 20 tests pass on Arch (Qt 6.12).

## Open points

- The sizes are the plate's: the header is 58 and a separator row 13, but the plate's rows are 38 high, against the engine's PLACEHOLDER 32 (`listRowHeight`, unchanged here).
- Rule 2.25's separators in a pie (a heavy tick on the rim) and sections (a short amber arc) can now be carried, but no look draws them yet. tick-tock-context-pies sends separators only in the classic list, where the app's order is kept.

## Interface needs

- **Merge before** tick-tock-themes' themed list (it reads `rowY`, `headerHeight`, `separator`, `section` and `radio`) and tick-tock-context-pies' list separators and radio rows (its core tests require documents the engine reads without warnings).
- Shared interface (menu model): for tick-tock-shell's review.
