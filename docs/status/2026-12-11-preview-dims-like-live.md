<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The Pies preview can dim what the live pie dims (LW-40, 2026-12-11)

The live walk found the Pies settings preview drawing Music enabled, though the live home pie dims it (LW-40). The engine now records, per pie id, which slices each live pie draws dimmed and why. The preview asks with `PieController.dimmedSlices(pieId, submenuPath)` and sets `recordDims: false` (`docs/menu-model.md`).

- Core: `PieStateMachine::dimmedLevels()` and `menuId()`.
- Renderer: `src/renderer/dimmedslices.{h,cpp}` keeps the record in `ticktockstaterc` (XDG state). It writes only when the record changed, and after the event loop runs, so a summon never waits on the disk. PieController records at each summon and on a live `setEnabled()`.
- Recorded under `PieController.pieId`, else the menu's root id, and only for pies with a descriptor, so context menus and other menus that are not edited pies never write a record.
- Test: `tick-tock-pie-engine.renderer.dimmed-slices` (`aPreviewDimsWhatTheLivePieDims`, `recordedUnderThePieIdAndOnlyForPies`).

Interface needs:
- tick-tock-timepiece: set `pieId` when it shows its `status` menu (`timepiece-status`) and its `tray` menu (`timepiece`). Its placeholder home menu (root id `home`, Timepiece.qml) should set `recordDims: false` if it is ever shown live, or it replaces the home pie's record.
- tick-tock-themes' PiePreview and PieEditor map their slots to the live ids and dim them (coordinated with the themes session).
