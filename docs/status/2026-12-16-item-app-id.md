<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The app an item starts (2026-12-16, branch item-app-id)

Round 32, item 36: a context pie's entry that starts an app, such as Printers, showed no icon or a generic one. A look can find the theme's own icon for an app by its desktop file id (tick-tock-themes' `ThemeIcon.app`), but a menu item had no field for it, and an app that borrows a common icon name (`printer`) or has none cannot be found from `icon`.

- **Menu format 2, additive: `appId` on items** (and the root), the desktop file id of the app the item starts or stands for. Independent of `kind`: "Open with Kate" is an app slice and has both; "Configure Printers…" starts an app and has only `appId`. The owner still puts the icon to draw in `icon`.
- **To looks:** each slice's `appId`, each level's `appId` (its own item), and `PieController.hubAppId` (the aimed item's; empty while `hubAimed`). `docs/looks.md` lists them.
- An engine before this warns about `appId` and skips it, so owners can send it before this merges.
- The placeholder look does not use it: the engine has no app icons of its own.

Tests: `core.menu-format` `appIdRoundTrip` (read, written back, refused when not a string), `renderer.pieview` `hubPreviewsAnAimedApp` (slices, level, `hubAppId` for an app slice, an ordinary slice and an item that only starts an app).

## Interface needs

- **tick-tock-themes:** give `ThemeIcon.app` the slice's, level's and hub's `appId` (its own PR, same round).
- **tick-tock-context-pies:** fill `appId` for entries that start an app (its own PR, same round).
- Others that draw apps (tick-tock-home-search's app slices, the Timepiece's tray apps, tick-tock-windows' window pie) can fill it too; not done here.
