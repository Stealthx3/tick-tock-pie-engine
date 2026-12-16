<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# A rehearsed pie (2026-12-15, branch pie-rehearsal)

For home-search (HS-13: the first Meta after login is as quick as the rest): it creates and draws its ring once, unseen, at login. Any summon claimed `org.ticktock.ActivePie`, so doing that could swallow the first Meta or close another component's pie.

- **`PieController.rehearsal`** (default false), read at each summon. A rehearsal never owns the name and never closes another pie, in this process or another; no other pie closes it, so its host does.
- **Switched while a pie is open:** nothing changes for that pie. A rehearsal's close never releases a name it did not claim; a real pie's close always does. Summoning an open pie again takes the new value.
- **`PieController.rehearsed`** (read only): the open pie, or the last one, was a rehearsal. Set before it opens, kept until the next summon, so it still holds in `onClosed`.
- **Signals:** a rehearsal still emits `changed`, `pointerChanged`, `closed(Dismissed)` and PieView's `closeFinished`. PieView needs the close, so they are not suppressed; a host checks `rehearsed`. Listed in `docs/one-pie.md`, "Exceptions".
- **Not heard, not recorded:** PieView mutes the look while `rehearsed` (ThemedLook plays "open" on a summon and "cancel" on a close). PlaceholderLook announces nothing. The dims record for the settings preview (LW-40) is left alone.
- Tests: one-pie `aRehearsalClosesNoPie`, `rehearsedCoversTheWholePie`, `aRehearsalNeverOwnsTheName`, `aRehearsalLeavesOtherProcessesAlone`; pieview `aRehearsalIsNotHeard`; dimmed-slices `aRehearsalIsNotRecorded`.

## Interface needs

- **tick-tock-themes:** ThemedLook's `onAimKeyChanged` should return early while `controller.rehearsed`. Until then a screen reader says the home pie's name at login. Its sounds need nothing.
- **tick-tock-home-search:** set `rehearsal` true, summon, let a frame draw, dismiss, and set it false before the first real summon. The view needs an opacity above 0.001 to draw at all: at 0 Qt Quick draws nothing and PieView hides its look. Its `onClosed` sets `lastClose`; check `pie.rehearsed` there.
