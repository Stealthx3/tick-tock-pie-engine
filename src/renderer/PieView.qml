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
    /// speed setting (Plasma's AnimationDurationFactor, [Animation] AllEffects and the pie's own keys in
    /// ticktockrc, docs/animation-speed.md). 0 or more: this factor for every
    /// effect, overriding the setting (tests use 0). 1 is Standard, today's
    /// feel; 0 turns animation off.
    property real motionScale: -1
    /// The host hides what is on the slices (icons, labels, chevrons, badges,
    /// spinners, the preview pill) and the hub's text and icon while it draws
    /// copies of them elsewhere, e.g. home-search's pie-to-search morph flying
    /// the icons into its list as the hub becomes its search field. The disc,
    /// slice borders, rim, ticks and the hub's disc stay, so the host can
    /// fade them with the view's opacity. Passed to a look that declares it.
    property bool slicesContentHidden: false
    /// The host's word that the pie's sounds must stay silent now, on top of
    /// the rule 1.18 gate every theme sound already follows (tick-tock-themes'
    /// SoundGate: Do not disturb, playing media, a fullscreen app the host
    /// reports there). Passed to a look that declares it (ThemedLook's
    /// `soundMuted`; audit TH-02).
    property bool soundMuted: false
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
    /// `property real motionScale`, `property QtObject speed`,
    /// `property bool turnsRingByTransform` (it draws the rotating pull from
    /// PieController.ringTurn, docs/looks.md), `property real minIconSize`
    /// (its bar for the icon preview bubble), and for its
    /// close motion `property int closeMs` (the longest it takes) and/or
    /// `signal closeDone()` (emitted when it has played). Null means
    /// PlaceholderLook.
    property Component look: null
    /// The look item drawn now (for tests and hosts that inspect it).
    readonly property Item lookItem: _item

    property Item _item: null

    /// True from the controller's closed() until the look's close motion has
    /// played (Ember's close and selection flash, motion studies). Hosts keep
    /// the pie's surface up meanwhile and hide it on closeFinished. The
    /// session's one-pie rule is unaffected: the pie is already closed.
    readonly property bool closing: _closing
    /// The pie has closed and the look is done with it: hide or destroy the
    /// surface now. `reason` is the controller's CloseReason. Not emitted when
    /// the pie is summoned again before the motion ends.
    signal closeFinished(int reason)
    /// The longest a look may hold a closing pie on screen.
    readonly property int maxCloseMs: 2000

    property bool _closing: false
    property int _closeReason: 0
    function _finishClose() {
        if (!_closing)
            return;
        _closing = false;
        closeTimer.stop();
        closeFinished(_closeReason);
    }
    Timer {
        id: closeTimer
        onTriggered: view._finishClose()
    }
    Connections {
        target: view.controller
        function onClosed(reason) {
            view._closeReason = reason;
            view._closing = true;
            // The look says how long it may take (closeMs) and/or when it is
            // done (closeDone()); a look with neither closes at once.
            const look = view._item;
            const declared = look && ("closeMs" in look) ? Math.max(0, look.closeMs) : -1;
            const signals = look && typeof look.closeDone === "function";
            closeTimer.interval = Math.min(view.maxCloseMs, declared >= 0 ? declared : (signals ? view.maxCloseMs : 0));
            closeTimer.restart();
        }
        function onChanged() {
            // Summoned again before the motion ended: the surface stays.
            if (view._closing && view.controller.open) {
                view._closing = false;
                closeTimer.stop();
            }
        }
    }

    function _reload() {
        if (_item)
            _item.destroy();
        _item = null;
        if (!view.controller)
            return;
        const component = view.look ? view.look : placeholder;
        const item = component.createObject(stage, {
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
        if ("slicesContentHidden" in item)
            item.slicesContentHidden = Qt.binding(() => view.slicesContentHidden);
        if ("soundMuted" in item)
            item.soundMuted = Qt.binding(() => view.soundMuted || view.controller?.rehearsed === true);
        if ("speed" in item)
            item.speed = view.speed;
        if (typeof item.closeDone === "function")
            item.closeDone.connect(view._finishClose);
        // A look that turns the ring by a transform gets the rotating pull as
        // PieController.ringTurn, not as `levels` re-emitted on every move.
        view.controller.ringTurnTransform = ("turnsRingByTransform" in item) && item.turnsRingByTransform === true;
        // A look's own bar for the icon preview bubble (its normal icon size,
        // say), at the reference text size: PieController.minIconSize.
        if ("minIconSize" in item && item.minIconSize > 0)
            view.controller.minIconSize = item.minIconSize;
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

    // The look lives here. A host that fades the pie out with the view's
    // opacity (home-search under its search overlay) leaves it running its
    // motions; at opacity 0 it is not visible, so screen readers no longer
    // find slices nobody can see. Qt's accessibility reads only an item's own
    // opacity, not its parents', but visibility is inherited.
    Item {
        id: stage
        anchors.fill: parent
        visible: view.opacity > 0.001
    }

    Component {
        id: placeholder
        PlaceholderLook {}
    }
}
