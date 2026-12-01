// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The pie on screen: geometry from the engine, look from a theme. PieView
// hosts one look (docs/looks.md): a component that draws what the controller
// has laid out and nothing else. With no look set it shows the engine's
// PlaceholderLook. Themes (tick-tock-themes) pass their own look here; a look
// never reaches the controller's intents, so it cannot change slice order,
// directions, hit testing or what a slice does (rules 1.15 and 1.19).

import QtQuick

Item {
    id: view

    required property PieController controller
    /// Effects speed. Negative (the default): follow the user's animation
    /// speed setting ([Animation] AllEffects and the pie's own keys in
    /// ticktockrc, docs/animation-speed.md). 0 or more: this factor for every
    /// effect, overriding the setting (tests use 0). 1 is Standard, today's
    /// feel; 0 turns animation off.
    property real motionScale: -1
    /// The factor for every effect now: the override, or AllEffects.
    readonly property real effectiveMotionScale: motionScale >= 0 ? motionScale : AnimationSpeed.allEffects
    /// One factor per pie effect (shell settings list): `opening`, `closing`,
    /// `aimHighlight`, `hubLabel`, `swap`, `submenu`, `zoom`, and `controls` (flip switches,
    /// [Controls] ControlsSpeed). Each is the
    /// override, or the setting for that effect, or AllEffects.
    readonly property QtObject speed: QtObject {
        readonly property bool overridden: view.motionScale >= 0
        readonly property real opening: overridden ? view.motionScale : AnimationSpeed.opening
        readonly property real closing: overridden ? view.motionScale : AnimationSpeed.closing
        readonly property real aimHighlight: overridden ? view.motionScale : AnimationSpeed.aimHighlight
        readonly property real hubLabel: overridden ? view.motionScale : AnimationSpeed.hubLabel
        readonly property real swap: overridden ? view.motionScale : AnimationSpeed.swap
        readonly property real submenu: overridden ? view.motionScale : AnimationSpeed.submenu
        readonly property real zoom: overridden ? view.motionScale : AnimationSpeed.zoom
        readonly property real controls: overridden ? view.motionScale : AnimationSpeed.controls
    }
    /// The look to draw with: a Component whose root item declares
    /// `required property PieController controller` and, optionally,
    /// `property real motionScale` and `property QtObject speed`. Null means
    /// PlaceholderLook.
    property Component look: null
    /// The look item drawn now (for tests and hosts that inspect it).
    readonly property Item lookItem: _item

    property Item _item: null

    function _reload() {
        if (_item)
            _item.destroy();
        _item = null;
        if (!view.controller)
            return;
        const component = view.look ? view.look : placeholder;
        const item = component.createObject(view, {
            controller: view.controller,
            width: view.width,
            height: view.height,
        });
        if (!item) {
            console.warn("PieView: the look could not be created:", component.errorString());
            return;
        }
        item.width = Qt.binding(() => view.width);
        item.height = Qt.binding(() => view.height);
        if ("motionScale" in item)
            item.motionScale = Qt.binding(() => view.effectiveMotionScale);
        if ("speed" in item)
            item.speed = view.speed;
        _item = item;
    }

    // Built once when the view is complete (the controller and look set at
    // creation would otherwise each build one), then again on every change.
    property bool _complete: false
    onLookChanged: if (_complete) _reload()
    onControllerChanged: if (_complete) _reload()
    Component.onCompleted: {
        _complete = true;
        _reload();
    }

    Component {
        id: placeholder
        PlaceholderLook {}
    }
}
