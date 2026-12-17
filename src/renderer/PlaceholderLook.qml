// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PLACEHOLDER LOOK (milestone M1). Plain wedges, labels and a hub, in the
// system palette, so the engine can be seen and tested without a theme. It is
// not the default look (a glass disc with clock ticks, a hub and one accent,
// rule 1.17), which tick-tock-themes provides through PieView's `look`; do
// not design here. It follows the look contract in docs/looks.md.
//
// Timings are the motion studies' shown values at the default half-speed look:
// bloom 280 ms from 55% (ease-out), aimed fill 120 ms and drain 180 ms; a flip
// slice turns over in 360 ms, swapping its state halfway, and aiming only
// outlines it (120 ms) so its on or off color stays readable (guesses).
// Reels and controls opened in the pie's place (forms Reel and Control) are
// drawn by tick-tock-controls; the levels they replaced are hidden.
// Drawing never gates selection: the engine has already chosen by the time
// anything animates.
//
// Screen readers: the slice convention in docs/accessibility.md (decided
// 2026-12-01). Levels are popup menus, slices menu items (flip slices
// checkable, the Back slice a button), and what is aimed is announced.

import QtQuick
import QtQuick.Shapes

Item {
    id: view
    /// Draws the rotating pull as a transform (PieController.ringTurnTransform):
    /// PieView turns transform mode on for this look.
    readonly property bool turnsRingByTransform: true

    required property PieController controller
    /// Effects speed for every effect: 1 is Standard (the half-speed look of
    /// 29 November), 0 turns animation off (PieView: the setting or an override).
    property real motionScale: 1
    /// Per pie effect (PieView.speed, docs/animation-speed.md); without it,
    /// every effect follows motionScale.
    property QtObject speed: null
    /// PieView.slicesContentHidden: the slices' icons, labels (with their
    /// chevrons), badges, spinners and the preview pill are not drawn, nor
    /// the hub's text and icon (or the plate's); the wedges, their borders
    /// and the hub's disc are (docs/looks.md).
    property bool slicesContentHidden: false
    function factor(effect) { return speed ? speed[effect] : motionScale }

    readonly property int bloomMs: 280 * factor("opening")
    // Back from a control: the pie regrows after the control has begun its
    // fold (looks spec, effects.submenuBloom: parentRegrowDelayMs 200,
    // parentRegrowMs 280; approved 2026-11-30).
    readonly property int regrowDelayMs: 200 * factor("submenu")
    readonly property int regrowMs: 280 * factor("submenu")
    readonly property int fillMs: 120 * factor("aimHighlight")
    readonly property int drainMs: 180 * factor("aimHighlight")
    readonly property int flipMs: 360 * factor("controls")
    readonly property int outlineMs: 120 * factor("aimHighlight")
    // A change of form while open (full pie, edge fan, corner fan; a zoom
    // step at an edge, decided 2026-12-01) swings every slice to its new
    // place the short way round. PLACEHOLDER: the looks spec has no entry
    // for it; this borrows effects.zoomStep (240 ms, ease-out), since a zoom
    // step is what changes the form.
    readonly property int morphMs: 240 * factor("zoom")
    // A busy slice (still loading, decision 46) turns a spinner in place of
    // its icon. PLACEHOLDER: one turn a second; a theme sets its own motion,
    // and the speed follows [Animation] AllEffects through motionScale (0:
    // a still spinner).
    readonly property int spinMs: 1000 * motionScale

    component Spinner: Item {
        id: spinner
        // It turns about its centre (the default transformOrigin).
        antialiasing: true
        property color color: palette.buttonText
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: spinner.color
                strokeWidth: Math.max(1.5, spinner.width / 8)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: spinner.width / 2; centerY: spinner.height / 2
                    radiusX: spinner.width / 2 - 2; radiusY: spinner.height / 2 - 2
                    startAngle: 0; sweepAngle: 270
                }
            }
        }
        NumberAnimation on rotation {
            from: 0; to: 360
            duration: Math.max(1, view.spinMs)
            loops: Animation.Infinite
            running: spinner.visible && view.spinMs > 0
        }
    }

    SystemPalette { id: palette; colorGroup: SystemPalette.Active }

    // Screen readers (docs/accessibility.md): the pie takes no keyboard focus
    // from its host, so what is aimed is announced as it changes: the aimed
    // slice's name and its line of metadata, or the level's at rest.
    // The words are the engine's, translated with its catalogue (audit PE-07).
    Accessible.role: Accessible.Pane
    Accessible.name: view.controller.accessibleName
    // What is aimed is announced once, when the aim moves; a live line that
    // changes under it ("56%", "57%") is only described, so a screen reader
    // is not cut off every second (audit PE-08).
    Accessible.description: view.controller.open ? (view.controller.hubAccessibleDescription ?? view.controller.hubDescription) : ""
    // All of it from the controller, so one change gives one new key: with
    // `levelsNow`, this look's own copy set while it handles that change, the
    // key could change twice, and Qt 6.11 said an opening pie, a submenu and
    // Back twice.
    readonly property string aimKey: {
        const c = view.controller
        return c.open ? [c.levels.length, c.aimedIndex, c.backAimed, c.hubAimed, c.hubLabel, c.actionError].join("|") : ""
    }
    /// The text of every announcement (for tests).
    signal announced(string text)
    onAimKeyChanged: {
        const c = view.controller
        if (aimKey === "" || c.rehearsed) // a rehearsal is not heard either
            return
        const name = c.backAimed ? c.backTo(c.hubLabel) : c.hubLabel
        const spoken = c.hubAccessibleDescription ?? c.hubDescription
        const text = spoken ? name + ", " + spoken : name
        Accessible.announce(text)
        announced(text)
    }

    function rad(deg) { return (deg - 90) * Math.PI / 180 }
    // Whole device pixels, for crisp icons, the hub's border and plates
    // (audit PE-14). At a fractional scale (1.25, 1.5, 1.75) a whole logical
    // pixel is not a whole device pixel: rounding to logical pixels moved the
    // hub up to half a pixel off the wedges' centre (the workstation's mixed
    // scaling, 2026-12-13).
    // Qt 6.8 has no QML property for a window's devicePixelRatio (it reads
    // undefined there, and every snap() was NaN: Debian 13's CI leg); the
    // screen's, attached, exists in every Qt 6 and is the window's own.
    readonly property real dpr: {
        const w = Window.window
        const d = w && w.devicePixelRatio > 0 ? w.devicePixelRatio : Screen.devicePixelRatio
        return d > 0 ? d : 1
    }
    function snap(v) { return Math.round(v * dpr) / dpr }

    // Links between the nodes of a chain.
    Repeater {
        model: view.controller.mode === PieController.NodeChain ? Math.max(0, view.levelsNow.length - 1) : 0
        delegate: Shape {
            required property int index
            readonly property var from: view.levelsNow[index] ?? view.noLevel
            readonly property var to: view.levelsNow[index + 1] ?? view.noLevel
            visible: !from.hidden && !to.hidden && !to.inPlace
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: palette.mid
                strokeWidth: 2
                fillColor: "transparent"
                startX: from.x; startY: from.y
                PathLine { x: to.x; y: to.y }
            }
        }
    }

    // One slot per open level, added and removed at the end only, so a
    // delegate lives as long as its level and blooms once. (A plain count as
    // the model would not do: Qt resets an integer model on every change and
    // rebuilds, and re-blooms, every level whenever a submenu opens or closes.)
    // The levels the delegates draw: changed together with the slots, and a
    // delegate on its way out reads noLevel (hidden) rather than undefined.
    property var levelsNow: []
    readonly property var noLevel: ({ x: 0, y: 0, form: -1, hidden: true, newest: false, slices: [], radius: 0, innerRadius: 0, hubRadius: 0, nodeRadius: 0, spanStart: 0, span: 0, rowHeight: 0, width: 0 })
    ListModel { id: levelSlots }
    function syncLevelSlots() {
        const levels = view.controller ? view.controller.levels : [];
        while (levelSlots.count > levels.length)
            levelSlots.remove(levelSlots.count - 1);
        view.levelsNow = levels;
        while (levelSlots.count < levels.length)
            levelSlots.append({});
    }
    Connections {
        target: view.controller
        function onChanged() { view.syncLevelSlots() }
    }
    Component.onCompleted: syncLevelSlots()

    Repeater {
        model: levelSlots
        delegate: Item {
            id: level
            required property int index
            readonly property var modelData: view.levelsNow[index] ?? view.noLevel
            readonly property bool isList: modelData.form === PieController.List
            // Drawn by tick-tock-controls, or replaced by a control in its place.
            readonly property bool drawnElsewhere: modelData.hidden || modelData.form === PieController.Reel || modelData.form === PieController.Control
            visible: !drawnElsewhere
            // In a chain, earlier levels shrink to a small node (artbook p. 19).
            readonly property bool asNode: !modelData.newest && view.controller.mode === PieController.NodeChain
            anchors.fill: parent
            // Screen readers: a level is a popup menu named by the item that
            // opened it; parent nodes in a chain are left out.
            Accessible.role: Accessible.PopupMenu
            Accessible.name: modelData.label ?? ""
            Accessible.description: [modelData.accessibleDescription ?? modelData.description ?? "", modelData.badge ?? ""].filter(t => t !== "").join(", ")
            Accessible.ignored: drawnElsewhere || asNode

            // Bloom out of the hub.
            transform: Scale {
                id: bloom
                origin.x: level.modelData.x
                origin.y: level.modelData.y
                xScale: 0.55; yScale: 0.55
            }
            opacity: 0
            objectName: "level" + index
            Component.onCompleted: {
                // A pie swapped in for another (PieController.swappedIn,
                // audit F-04): no bloom, the disc is already there; its slices
                // unfold from the hub's size at full opacity. Set once, not
                // bound: a binding would undo the bloom on the next change.
                if (view.controller.swappedIn && index === 0 && modelData.radius > 0) {
                    bloom.xScale = bloom.yScale = Math.min(1, modelData.hubRadius / modelData.radius);
                    level.opacity = 1;
                }
                bloomIn.start();
            }
            ParallelAnimation {
                id: bloomIn
                NumberAnimation { target: bloom; properties: "xScale,yScale"; to: 1; duration: view.bloomMs; easing.type: Easing.OutCubic }
                NumberAnimation { target: level; property: "opacity"; to: 1; duration: view.bloomMs; easing.type: Easing.OutCubic }
            }
            // The restored pie re-blooms when a control in its place closes.
            SequentialAnimation {
                id: regrow
                PropertyAction { target: bloom; properties: "xScale,yScale"; value: 0.55 }
                PropertyAction { target: level; property: "opacity"; value: 0 }
                PauseAnimation { duration: view.regrowDelayMs }
                ParallelAnimation {
                    NumberAnimation { target: bloom; properties: "xScale,yScale"; to: 1; duration: view.regrowMs; easing.type: Easing.OutCubic }
                    NumberAnimation { target: level; property: "opacity"; to: 1; duration: view.regrowMs; easing.type: Easing.OutCubic }
                }
            }
            Connections {
                target: view.controller
                function onRestored() {
                    if (level.modelData.newest) {
                        bloomIn.stop();
                        regrow.restart();
                    }
                }
            }

            // A parent node of a chain; none over a host's widget (nodeOnHost).
            Rectangle {
                objectName: "node"
                visible: level.asNode && !level.isList && level.modelData.nodeOnHost !== true
                x: level.modelData.x - width / 2
                y: level.modelData.y - height / 2
                width: level.modelData.nodeRadius * 2
                height: width
                radius: width / 2
                antialiasing: true
                color: palette.button
                border.color: palette.highlight
                border.width: 2
            }
            // Its name, on the side the engine keeps clear of the chain's
            // links (nodeLabelAngle; audit LW-08), on screen.
            Text {
                objectName: "nodeLabel"
                visible: level.asNode && !level.isList && !view.slicesContentHidden && text !== ""
                text: level.modelData.label ?? ""
                color: palette.text
                readonly property real angle: level.modelData.nodeLabelAngle ?? 180
                // The near edge at the point: top centre below, bottom centre
                // above, the side facing the node to the left or right.
                readonly property real alignX: angle > 30 && angle < 150 ? 0 : (angle > 210 && angle < 330 ? 1 : 0.5)
                readonly property real alignY: angle >= 330 || angle <= 30 ? 1 : (angle >= 150 && angle <= 210 ? 0 : 0.5)
                x: view.snap(Math.max(0, Math.min(view.width - width, (level.modelData.nodeLabelX ?? 0) - width * alignX)))
                y: view.snap(Math.max(0, Math.min(view.height - height, (level.modelData.nodeLabelY ?? 0) - height * alignY)))
            }

            // Slices of a pie, ring or fan.
            Repeater {
                model: level.isList || level.asNode ? 0 : level.modelData.slices.length
                delegate: Item {
                    id: slice
                    objectName: "slice" + index
                    required property int index
                    readonly property var modelData: level.modelData.slices[index]
                    readonly property var lv: level.modelData
                    // A gap (an empty slot, rule 2.30) keeps its sector but
                    // draws nothing and is not exposed to screen readers.
                    visible: slice.modelData.gap !== true
                    // The aimed slice above its neighbours, for its preview pill.
                    z: slice.modelData.aimed === true ? 1 : 0
                    Accessible.ignored: slice.modelData.gap === true
                    // Screen readers (docs/accessibility.md).
                    Accessible.role: modelData.back ? Accessible.Button : Accessible.MenuItem
                    Accessible.name: modelData.back ? view.controller.backTo(modelData.label) : modelData.label
                    Accessible.description: [modelData.accessibleDescription ?? modelData.description ?? "", modelData.badge ?? ""].filter(t => t !== "").join(", ")
                    // A plain slice marked checked is a radio group's current choice (LW-38).
                    Accessible.checkable: modelData.flip === true || modelData.checked === true
                    Accessible.checked: modelData.checked === true
                    Accessible.selected: modelData.aimed === true
                    Accessible.focused: modelData.aimed === true
                    enabled: modelData.enabled
                    anchors.fill: parent
                    // Turned over in 3D by a flip (turn, below).
                    antialiasing: true
                    opacity: modelData.enabled ? 1 : 0.35 // dimmed in place (rule 2.30)

                    // Where the slice is drawn: its direction and width, which
                    // follow the engine's through the morph (morphMs).
                    // A rotating pull turns the ring by the level's `rotation`
                    // every move (decision 17 refined, 2026-12-10): drawn at
                    // once, not morphed, so only the slice's own angle morphs.
                    readonly property real ringTurn: slice.lv.rotation || 0
                    readonly property real targetCenter: modelData.center - ringTurn
                    readonly property real targetWidth: modelData.to - modelData.from
                    property real ownCenter
                    property real shownWidth
                    readonly property real shownCenter: ownCenter + ringTurn
                    readonly property real shownFrom: shownCenter - shownWidth / 2
                    readonly property real shownTo: shownCenter + shownWidth / 2
                    Component.onCompleted: { ownCenter = targetCenter; shownWidth = targetWidth }
                    onTargetCenterChanged: morph()
                    onTargetWidthChanged: morph()
                    function morph() {
                        // The short way round: never more than half a turn.
                        const turn = ((targetCenter - ownCenter) % 360 + 540) % 360 - 180
                        if (Math.abs(turn) < 1e-6 && Math.abs(targetWidth - shownWidth) < 1e-6)
                            return // a rotation alone: nothing of its own changed
                        if (view.morphMs <= 0) {
                            ownCenter = targetCenter
                            shownWidth = targetWidth
                            return
                        }
                        morphing.stop()
                        centerMorph.from = ownCenter
                        centerMorph.to = ownCenter + turn
                        widthMorph.from = shownWidth
                        widthMorph.to = targetWidth
                        morphing.start()
                    }
                    ParallelAnimation {
                        id: morphing
                        NumberAnimation { id: centerMorph; target: slice; property: "ownCenter"; duration: view.morphMs; easing.type: Easing.OutCubic }
                        NumberAnimation { id: widthMorph; target: slice; property: "shownWidth"; duration: view.morphMs; easing.type: Easing.OutCubic }
                    }

                    // A flip slice shows its state, swapped halfway through the turn.
                    property bool shownChecked: modelData.checked
                    readonly property bool checkedNow: modelData.checked
                    onCheckedNowChanged: {
                        if (view.flipMs > 0) {
                            flipTurn.restart()
                        } else {
                            shownChecked = checkedNow
                        }
                    }
                    // The rotating pull in transform mode (turnsRingByTransform):
                    // the controller's turn of this level, one rotation about the
                    // hub per frame; labels and icons turn back to stay upright.
                    readonly property real liveTurn: view.controller.ringTurnTransform && view.controller.ringTurnLevel === level.index ? view.controller.ringTurn : 0
                    transform: [
                        Rotation {
                            id: turn
                            origin.x: slice.lv.x; origin.y: slice.lv.y
                            axis {
                                x: Math.sin(slice.shownCenter * Math.PI / 180)
                                y: -Math.cos(slice.shownCenter * Math.PI / 180)
                                z: 0
                            }
                            angle: 0
                        },
                        Rotation {
                            origin.x: slice.lv.x; origin.y: slice.lv.y
                            angle: slice.liveTurn
                        }
                    ]
                    SequentialAnimation {
                        id: flipTurn
                        NumberAnimation { target: turn; property: "angle"; from: 0; to: 90; duration: view.flipMs / 2; easing.type: Easing.InQuad }
                        ScriptAction { script: slice.shownChecked = slice.checkedNow }
                        NumberAnimation { target: turn; property: "angle"; from: 90; to: 180; duration: view.flipMs / 2; easing.type: Easing.OutQuad }
                        PropertyAction { target: turn; property: "angle"; value: 0 }
                    }

                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            id: wedge
                            // A flip slice, or a radio choice (LW-38), is lit by its
                            // state; aiming only outlines it.
                            readonly property bool marked: slice.modelData.flip === true || slice.modelData.checked === true
                            readonly property bool lit: slice.modelData.flip ? slice.shownChecked : slice.modelData.checked === true
                            strokeColor: marked && slice.modelData.aimed ? palette.highlight : palette.mid
                            strokeWidth: marked && slice.modelData.aimed ? 4 : 1
                            Behavior on strokeWidth { NumberAnimation { duration: view.outlineMs } }
                            fillColor: marked ? (lit ? palette.highlight : palette.button)
                                     : slice.modelData.aimed ? palette.highlight : (slice.modelData.chosen ? palette.midlight : palette.button)
                            Behavior on fillColor { enabled: !slice.modelData.flip; ColorAnimation { duration: slice.modelData.aimed ? view.fillMs : view.drainMs } }
                            startX: slice.lv.x + slice.lv.innerRadius * Math.cos(view.rad(slice.shownFrom))
                            startY: slice.lv.y + slice.lv.innerRadius * Math.sin(view.rad(slice.shownFrom))
                            PathLine {
                                x: slice.lv.x + slice.lv.radius * Math.cos(view.rad(slice.shownFrom))
                                y: slice.lv.y + slice.lv.radius * Math.sin(view.rad(slice.shownFrom))
                            }
                            PathArc {
                                x: slice.lv.x + slice.lv.radius * Math.cos(view.rad(slice.shownTo))
                                y: slice.lv.y + slice.lv.radius * Math.sin(view.rad(slice.shownTo))
                                radiusX: slice.lv.radius; radiusY: slice.lv.radius
                                useLargeArc: slice.shownTo - slice.shownFrom > 180
                            }
                            PathLine {
                                x: slice.lv.x + slice.lv.innerRadius * Math.cos(view.rad(slice.shownTo))
                                y: slice.lv.y + slice.lv.innerRadius * Math.sin(view.rad(slice.shownTo))
                            }
                            PathArc {
                                x: wedge.startX; y: wedge.startY
                                radiusX: slice.lv.innerRadius; radiusY: slice.lv.innerRadius
                                direction: PathArc.Counterclockwise
                                useLargeArc: slice.shownTo - slice.shownFrom > 180
                            }
                        }
                    }
                    // The icon first (rule 1.13), fitted to the slice's sector
                    // so it is never clipped in a narrow fan or a child-ring arc
                    // (iconSize from the engine); the label only as the fallback
                    // (rule 1.14). No name under an aimed icon: the hub names
                    // it (decided 2026-12-04).
                    PieIcon {
                        rotation: -slice.liveTurn // upright in a turned ring
                        id: sliceIcon
                        objectName: "sliceIcon"
                        name: slice.modelData.icon ?? ""
                        visible: valid && !view.slicesContentHidden
                        readonly property real r: slice.modelData.iconRadius ?? 0
                        width: Math.min(slice.modelData.iconSize ?? 0, 32 * view.controller.zoom)
                        height: width
                        // Whole pixels: a painted icon at a fractional offset is
                        // resampled soft (audit PE-14).
                        x: view.snap(slice.lv.x + r * Math.cos(view.rad(slice.shownCenter)) - width / 2)
                        y: view.snap(slice.lv.y + r * Math.sin(view.rad(slice.shownCenter)) - height / 2)
                    }
                    // An icon too small to read (iconSmall) shows magnified on a
                    // pill past the rim while its slice is aimed, with the aim
                    // fill's timing (decided 2026-12-04).
                    Rectangle {
                        rotation: -slice.liveTurn // upright in a turned ring
                        id: iconPreview
                        objectName: "iconPreview"
                        readonly property bool shown: slice.modelData.aimed === true && slice.modelData.iconSmall === true && sliceIcon.valid && !view.slicesContentHidden
                        readonly property real margin: view.controller.previewMargin
                        width: (slice.modelData.previewSize ?? 0) + 2 * margin
                        height: width
                        radius: width / 2
                        antialiasing: true
                        x: view.snap((slice.modelData.previewX ?? 0) - width / 2)
                        y: view.snap((slice.modelData.previewY ?? 0) - height / 2)
                        color: palette.base
                        border.color: palette.highlight
                        border.width: 2
                        visible: opacity > 0
                        opacity: shown ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: iconPreview.shown ? view.fillMs : view.drainMs } }
                        PieIcon {
                            anchors.centerIn: parent
                            width: slice.modelData.previewSize ?? 0
                            height: width
                            name: sliceIcon.name
                        }
                    }
                    Text {
                        rotation: -slice.liveTurn // upright in a turned ring
                        objectName: "sliceLabel"
                        visible: !sliceIcon.valid && !view.slicesContentHidden
                        readonly property real r: (Math.max(slice.lv.innerRadius, slice.lv.hubRadius) + slice.lv.radius) / 2
                        x: view.snap(slice.lv.x + r * Math.cos(view.rad(slice.shownCenter)) - width / 2)
                        y: view.snap(slice.lv.y + r * Math.sin(view.rad(slice.shownCenter)) - height / 2)
                        // No wider than the sector's chord at the label's radius,
                        // so neighbours in a narrow fan never overlap (audit PE-16).
                        readonly property real chord: 2 * r * Math.sin(Math.min(90, slice.shownWidth / 2) * Math.PI / 180)
                        width: Math.max(16, Math.min((slice.lv.radius - Math.max(slice.lv.innerRadius, slice.lv.hubRadius)) * 1.1, chord * 0.9))
                        horizontalAlignment: Text.AlignHCenter
                        // Break only between words; a word too long for the
                        // slice shrinks, then elides, never splits.
                        wrapMode: Text.WordWrap
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 8
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: (slice.modelData.back ? "‹ " : "") + slice.modelData.label + (slice.modelData.submenu ? " ›" : "")
                        color: (slice.modelData.flip ? slice.shownChecked : (slice.modelData.aimed || slice.modelData.checked === true)) ? palette.highlightedText : palette.buttonText
                        font.pixelSize: Math.max(10, 13 * view.controller.zoom)
                    }
                    // A badge on the slice's rim (plate nt-history): a small count.
                    Rectangle {
                        rotation: -slice.liveTurn // upright in a turned ring
                        objectName: "badge"
                        visible: (slice.modelData.badge ?? "") !== "" && !view.slicesContentHidden
                        readonly property real r: slice.lv.radius - height * 0.7
                        height: Math.max(14, 18 * view.controller.zoom)
                        width: Math.max(height, badgeText.implicitWidth + 8)
                        radius: height / 2
                        antialiasing: true
                        color: palette.highlight
                        x: slice.lv.x + r * Math.cos(view.rad(slice.shownCenter)) - width / 2
                        y: slice.lv.y + r * Math.sin(view.rad(slice.shownCenter)) - height / 2
                        Text {
                            id: badgeText
                            anchors.centerIn: parent
                            text: slice.modelData.badge ?? ""
                            color: palette.highlightedText
                            font.pixelSize: parent.height * 0.65
                        }
                    }
                    // Still loading: a spinner where the icon would be, above the label.
                    Spinner {
                        rotation: -slice.liveTurn // upright in a turned ring
                        objectName: "spinner"
                        visible: slice.modelData.busy === true && !view.slicesContentHidden
                        readonly property real r: (Math.max(slice.lv.innerRadius, slice.lv.hubRadius) + slice.lv.radius) / 2
                        width: Math.max(12, 18 * view.controller.zoom)
                        height: width
                        x: slice.lv.x + r * Math.cos(view.rad(slice.shownCenter)) - width / 2
                        y: slice.lv.y + r * Math.sin(view.rad(slice.shownCenter)) - height / 2 - Math.max(12, 16 * view.controller.zoom)
                    }
                }
            }

            // A list: below the third level (rule 2.23), and the stand-in for
            // the A to Z reel (rule 2.21) when no controls are available.
            Item {
                visible: level.isList && !level.asNode
                x: level.modelData.x
                y: level.modelData.y
                width: level.modelData.width
                height: level.modelData.height ?? 0
                // The plate behind the header and the separator rows (rule
                // 2.42), so the window behind never shows between rows.
                Rectangle {
                    anchors.fill: parent
                    color: palette.base
                    border.color: palette.mid
                }
                // The themed list's header names the target (rule 2.42).
                Text {
                    objectName: "listHeader"
                    visible: (level.modelData.headerHeight ?? 0) > 0 && !view.slicesContentHidden
                    width: parent.width
                    height: level.modelData.headerHeight ?? 0
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.bold: true
                    text: level.modelData.label ?? ""
                    color: palette.text
                }
                Repeater {
                    model: level.isList ? level.modelData.slices.length : 0
                    delegate: Rectangle {
                        required property int index
                        readonly property var modelData: level.modelData.slices[index]
                        // A gap keeps its row, empty and silent: the plate
                        // stays whole (live walk shift-list-2, 2026-12-10).
                        readonly property bool gap: modelData.gap === true
                        Accessible.ignored: gap
                        // Screen readers: list rows follow the slice convention.
                        Accessible.role: Accessible.MenuItem
                        Accessible.name: modelData.label
                        Accessible.description: [modelData.accessibleDescription ?? modelData.description ?? "", modelData.badge ?? ""].filter(t => t !== "").join(", ")
                        // As a slice: a plain row marked checked is a radio
                        // group's current choice (LW-38).
                        Accessible.checkable: modelData.flip === true || modelData.checked === true || modelData.radio === true
                        Accessible.checked: modelData.checked === true
                        Accessible.selected: modelData.aimed === true
                        Accessible.focused: modelData.aimed === true
                        enabled: modelData.enabled
                        y: modelData.rowY ?? index * level.modelData.rowHeight
                        width: level.modelData.width
                        height: level.modelData.rowHeight
                        antialiasing: true
                        color: modelData.aimed ? palette.highlight : palette.base
                        border.color: palette.mid
                        // A disabled row dims its text, not its plate: the
                        // window behind never shows through the list.
                        Text {
                            visible: !view.slicesContentHidden && !parent.gap
                            opacity: parent.modelData.enabled ? 1 : 0.35
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            text: parent.modelData.label + (parent.modelData.submenu ? " ›" : "")
                            color: parent.modelData.aimed ? palette.highlightedText : palette.text
                        }
                        Spinner {
                            objectName: "spinner"
                            visible: parent.modelData.busy === true && !view.slicesContentHidden && !parent.gap
                            color: palette.text
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            height: parent.height * 0.5
                            width: height
                        }
                    }
                }
            }
        }
    }

    // The hub of the newest pie: what the pie was summoned on, or the aimed
    // slice's name and its line of metadata (rule 1.3).
    Rectangle {
        id: hub
        // The levels already read for the delegates (audit PE-12: each read
        // of controller.levels builds the whole list again).
        readonly property var lv: view.levelsNow.length > 0 ? view.levelsNow[view.levelsNow.length - 1] : null
        visible: lv !== null && lv.form !== PieController.List && lv.form !== PieController.Reel && lv.form !== PieController.Control && (!lv.hubless || lv.hollow)
        // Whole pixels, so the hollow ring's 1 px border stays crisp (PE-14).
        x: lv ? view.snap(lv.x - width / 2) : 0
        y: lv ? view.snap(lv.y - height / 2) : 0
        width: lv ? view.snap(lv.hubRadius * 2) : 0
        height: width
        radius: width / 2
        antialiasing: true
        // A hollow ring (rule 2.32): the opening is a viewport onto the
        // content, so no disc is drawn; only the dot that leads home.
        color: lv && lv.hollow ? "transparent" : palette.window
        border.color: palette.highlight
        border.width: lv && lv.hollow ? 1 : 2
        Rectangle {
            objectName: "homeDot"
            visible: hub.lv !== null && hub.lv.hollow === true
            anchors.centerIn: parent
            width: hub.lv ? hub.lv.homeDotRadius * 2 : 0
            height: width
            radius: width / 2
            antialiasing: true
            color: palette.highlight
        }
        // In a hollow ring the text sits over the content: on a small plate
        // of its own so it stays readable (audit PE-16).
        Rectangle {
            objectName: "hubBacking"
            visible: hubContent.visible && hub.lv !== null && hub.lv.hollow === true
            x: hubContent.x - 4
            y: hubContent.y - 2
            width: hubContent.width + 8
            height: hubContent.height + 4
            radius: 4
            antialiasing: true
            color: Qt.alpha(palette.window, 0.85)
        }
        Column {
            id: hubContent
            objectName: "hubContent"
            // PLACEHOLDER: a hollow ring's hub text sits low in the opening;
            // with a plate (hubless) it is on the plate instead.
            visible: !(hub.lv && hub.lv.hubless) && !view.slicesContentHidden
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            // A fan's text sits in the visible half of its hub (hubTextX/Y).
            anchors.horizontalCenterOffset: hub.lv ? (hub.lv.hubTextX ?? hub.lv.x) - hub.lv.x : 0
            anchors.verticalCenterOffset: hub.lv && hub.lv.hollow ? parent.height * 0.3 : (hub.lv ? (hub.lv.hubTextY ?? hub.lv.y) - hub.lv.y : 0)
            // In a fan only part of the hub shows (a half at an edge, a
            // quarter in a corner): the text keeps to the box the engine
            // gives (XC-1, hubTextWidth).
            readonly property bool inCorner: hub.lv !== null && (hub.lv.form === PieController.CornerFan || hub.lv.form === PieController.EdgeFan)
            width: inCorner ? (hub.lv.hubTextWidth ?? parent.width * 0.8) : parent.width * 0.8
            // An aimed app previews its icon above its name (rule 1.3).
            PieIcon {
                objectName: "hubIcon"
                anchors.horizontalCenter: parent.horizontalCenter
                name: view.controller.hubIcon
                visible: view.controller.hubIsApp && valid && !hubContent.inCorner
                width: Math.max(16, 24 * view.controller.zoom)
                height: visible ? width : 0
            }
            Text {
                objectName: "hubLabel"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: view.controller.hubLabel
                color: palette.windowText
                font.bold: true
                font.pixelSize: Math.max(10, 12 * view.controller.zoom)
            }
            Text {
                objectName: "hubDescription"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                // Up to three lines before it elides: "Release early to
                // cancel" fits a hub at 1x in any font (controls' audit note).
                wrapMode: Text.WordWrap
                maximumLineCount: hubContent.inCorner ? 1 : 3
                elide: Text.ElideRight
                visible: text.length > 0
                text: view.controller.hubDescription
                color: palette.placeholderText
                font.pixelSize: Math.max(9, 10 * view.controller.zoom)
            }
        }
    }

    // A hubless fan (opened from The Timepiece): the host's widget takes the
    // hub's place, so the aimed name and its metadata sit on a small plate just
    // past the fan's apex, outside the rim on the fan's center line (rule 4.2).
    // The gap is the approved one (looks spec, edition 5.13, "apex plate":
    // 14 px outside the rim at 1080p); the plate's look is the theme's, and
    // this plain one is the placeholder.
    Rectangle {
        id: plate
        readonly property var lv: view.levelsNow.length > 0 ? view.levelsNow[view.levelsNow.length - 1] : null
        readonly property real gap: 14 * view.controller.zoom
        // The hub stays upright in a rotating pull: so does its plate.
        readonly property real dir: lv ? view.rad(lv.spanStart - (lv.rotation || 0) + lv.span / 2) : 0
        readonly property real cx: lv ? lv.x + (lv.radius + gap + height / 2) * Math.cos(dir) : 0
        readonly property real cy: lv ? lv.y + (lv.radius + gap + height / 2) * Math.sin(dir) : 0
        objectName: "plate"
        visible: lv !== null && lv.hubless === true && lv.form !== PieController.Reel && lv.form !== PieController.Control && view.controller.hubLabel.length > 0
        x: view.snap(cx - width / 2)
        y: view.snap(cy - height / 2)
        width: Math.max(plateText.implicitWidth, plateDescription.implicitWidth) + 16
        height: plateColumn.implicitHeight + 8
        radius: 6
        antialiasing: true
        color: palette.window
        border.color: palette.highlight
        border.width: 1
        Column {
            id: plateColumn
            visible: !view.slicesContentHidden
            anchors.centerIn: parent
            PieIcon {
                objectName: "plateIcon"
                anchors.horizontalCenter: parent.horizontalCenter
                name: view.controller.hubIcon
                visible: view.controller.hubIsApp && valid
                width: 20
                height: visible ? width : 0
            }
            Text {
                id: plateText
                anchors.horizontalCenter: parent.horizontalCenter
                text: view.controller.hubLabel
                color: palette.windowText
                font.bold: true
                font.pixelSize: Math.max(10, 12 * view.controller.zoom)
            }
            Text {
                id: plateDescription
                anchors.horizontalCenter: parent.horizontalCenter
                visible: text.length > 0
                text: view.controller.hubDescription
                color: palette.placeholderText
                font.pixelSize: Math.max(9, 10 * view.controller.zoom)
            }
        }
    }
}
