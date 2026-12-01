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
    /// Effects speed: 1 is the default half-speed look; 0 turns animation off.
    /// Passed to the look, which scales whatever timings it has.
    property real motionScale: 1
    /// The look to draw with: a Component whose root item declares
    /// `required property PieController controller` and
    /// `property real motionScale`. Null means PlaceholderLook.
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
            item.motionScale = Qt.binding(() => view.motionScale);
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
