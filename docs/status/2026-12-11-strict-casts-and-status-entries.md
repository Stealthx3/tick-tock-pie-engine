<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Strict Qt casts, missed config notices, per-PR status files (2026-12-11)

Three follow-ups from the integration session, for every component.

- **Strict Qt string casts.** The top-level `CMakeLists.txt` defines `QT_NO_CAST_FROM_ASCII`, `QT_NO_CAST_TO_ASCII` and `QT_NO_URL_CAST_FROM_STRING` for every target, tests included, and the consumer check builds the installed headers under them too. Before, only Debian 13's ECM set them, so only that CI leg caught #100.
- **Missed config notices** (tick-tock-table#117: `kwriteconfig6 --notify` exits before KConfig sends the change). The engine was already safe: each summon rereads ticktockrc for the remembered zoom (`RememberedZoom::reload`) and the `[Pie]`, `[Animation]` and `[Controls]` speeds (`AnimationSpeed::reload`), and the zoom also watches the file. `aMissedNoticeIsReadAtTheNextSummon` now locks it in: it writes both without Notify and summons before any event runs. The e2e scripts write no config.
- **Status files.** From now on each PR adds its own file in `docs/status/` (this is the first); `docs/status.md` keeps what it has and points here.

Open points and interface needs: none new.
