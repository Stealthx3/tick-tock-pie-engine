// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What a live pie draws dimmed, recorded per pie id, so the Pies settings
// preview can dim the same slices (audit LW-40). PieController records it
// each time it shows a pie System Settings edits (one with a descriptor),
// under its pieId or else its menu's root id, and when a slice is dimmed
// or undimmed live; previews read it with PieController::dimmedSlices().
// The record is the engine's own state (ticktockstaterc in the XDG state
// folder): read it only through the engine.

#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <statemachine.h>

#include <vector>

namespace DimmedSlices
{
/// Replaces the record of `pieId` with `levels`, after the event loop runs
/// (a summon never waits on the disk), and only where it changed.
/// Only a pie with a descriptor (tick-tock/pies/<pieId>.json) is recorded.
void record(const QString &pieId, const std::vector<ticktock::pieengine::PieStateMachine::DimmedLevel> &levels);
/// The slices of `pieId`'s level at `submenuPath` (submenu ids from the root
/// down; empty: the root) that were drawn dimmed when it was last shown: id
/// to why (its description). Empty when that pie was never shown.
QVariantMap read(const QString &pieId, const QStringList &submenuPath);
}
