<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The fallback look announces each change once (2026-12-15, branch announce-once)

Found while testing the rehearsal (#121): on Qt 6.11 PlaceholderLook told a screen reader an opening pie, an opening submenu and Back twice each ("Home", "Home"). On Qt 6.8 each was said once.

- **Cause:** its `aimKey` mixed the controller's properties with `levelsNow`, the look's own copy of the levels, set while it handles the same change. The key could change twice for one change, depending on the order Qt runs the two.
- **Fix:** `aimKey` reads the number of levels from the controller, so all of it changes on one signal.
- **Test:** pieview `eachChangeIsAnnouncedOnce` compares the exact announcements for opening, aiming, a submenu, Back and closing, twice round. On Qt 6.11 it fails with the old look.
- **ThemedLook is not affected.** Counted with the same steps on Qt 6.8.2 (themes main, in the Debian 13 image) and Qt 6.11.2 (the Dell's installed build): one announcement for each change. It already reads `controller.levels`.

Interface needs: none.
