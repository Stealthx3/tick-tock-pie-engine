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

import QtQuick
import QtQuick.Shapes

Item {
    id: view

    required property PieController controller
    /// Effects speed: 1 is the default half-speed look; 0 turns animation off.
    property real motionScale: 1

    readonly property int bloomMs: 280 * motionScale
    readonly property int fillMs: 120 * motionScale
    readonly property int drainMs: 180 * motionScale
    readonly property int flipMs: 360 * motionScale
    readonly property int outlineMs: 120 * motionScale

    SystemPalette { id: palette; colorGroup: SystemPalette.Active }

    function rad(deg) { return (deg - 90) * Math.PI / 180 }

    // Links between the nodes of a chain.
    Repeater {
        model: view.controller.mode === PieController.NodeChain ? Math.max(0, view.controller.levels.length - 1) : 0
        delegate: Shape {
            required property int index
            readonly property var from: view.controller.levels[index]
            readonly property var to: view.controller.levels[index + 1]
            visible: !from.hidden && !to.hidden && !to.inPlace
            anchors.fill: parent
            ShapePath {
                strokeColor: palette.mid
                strokeWidth: 2
                fillColor: "transparent"
                startX: from.x; startY: from.y
                PathLine { x: to.x; y: to.y }
            }
        }
    }

    // Count models, so a delegate lives as long as its level and blooms once.
    Repeater {
        model: view.controller.levels.length
        delegate: Item {
            id: level
            required property int index
            readonly property var modelData: view.controller.levels[index]
            readonly property bool isList: modelData.form === PieController.List
            // Drawn by tick-tock-controls, or replaced by a control in its place.
            readonly property bool drawnElsewhere: modelData.hidden || modelData.form === PieController.Reel || modelData.form === PieController.Control
            visible: !drawnElsewhere
            // In a chain, earlier levels shrink to a small node (artbook p. 19).
            readonly property bool asNode: !modelData.newest && view.controller.mode === PieController.NodeChain
            anchors.fill: parent

            // Bloom out of the hub.
            transform: Scale {
                id: bloom
                origin.x: level.modelData.x
                origin.y: level.modelData.y
                xScale: 0.55; yScale: 0.55
            }
            opacity: 0
            Component.onCompleted: bloomIn.start()
            ParallelAnimation {
                id: bloomIn
                NumberAnimation { target: bloom; properties: "xScale,yScale"; to: 1; duration: view.bloomMs; easing.type: Easing.OutCubic }
                NumberAnimation { target: level; property: "opacity"; to: 1; duration: view.bloomMs; easing.type: Easing.OutCubic }
            }

            // A parent node of a chain.
            Rectangle {
                visible: level.asNode && !level.isList
                x: level.modelData.x - width / 2
                y: level.modelData.y - height / 2
                width: level.modelData.nodeRadius * 2
                height: width
                radius: width / 2
                color: palette.button
                border.color: palette.highlight
                border.width: 2
            }

            // Slices of a pie, ring or fan.
            Repeater {
                model: level.isList || level.asNode ? 0 : level.modelData.slices.length
                delegate: Item {
                    id: slice
                    required property int index
                    readonly property var modelData: level.modelData.slices[index]
                    readonly property var lv: level.modelData
                    anchors.fill: parent
                    opacity: modelData.enabled ? 1 : 0.35 // dimmed in place (rule 2.30)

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
                    transform: Rotation {
                        id: turn
                        origin.x: slice.lv.x; origin.y: slice.lv.y
                        axis {
                            x: Math.sin(slice.modelData.center * Math.PI / 180)
                            y: -Math.cos(slice.modelData.center * Math.PI / 180)
                            z: 0
                        }
                        angle: 0
                    }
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
                            strokeColor: slice.modelData.flip && slice.modelData.aimed ? palette.highlight : palette.mid
                            strokeWidth: slice.modelData.flip && slice.modelData.aimed ? 4 : 1
                            Behavior on strokeWidth { NumberAnimation { duration: view.outlineMs } }
                            fillColor: slice.modelData.flip ? (slice.shownChecked ? palette.highlight : palette.button)
                                     : slice.modelData.aimed ? palette.highlight : (slice.modelData.chosen ? palette.midlight : palette.button)
                            Behavior on fillColor { enabled: !slice.modelData.flip; ColorAnimation { duration: slice.modelData.aimed ? view.fillMs : view.drainMs } }
                            startX: slice.lv.x + slice.lv.innerRadius * Math.cos(view.rad(slice.modelData.from))
                            startY: slice.lv.y + slice.lv.innerRadius * Math.sin(view.rad(slice.modelData.from))
                            PathLine {
                                x: slice.lv.x + slice.lv.radius * Math.cos(view.rad(slice.modelData.from))
                                y: slice.lv.y + slice.lv.radius * Math.sin(view.rad(slice.modelData.from))
                            }
                            PathArc {
                                x: slice.lv.x + slice.lv.radius * Math.cos(view.rad(slice.modelData.to))
                                y: slice.lv.y + slice.lv.radius * Math.sin(view.rad(slice.modelData.to))
                                radiusX: slice.lv.radius; radiusY: slice.lv.radius
                                useLargeArc: slice.modelData.to - slice.modelData.from > 180
                            }
                            PathLine {
                                x: slice.lv.x + slice.lv.innerRadius * Math.cos(view.rad(slice.modelData.to))
                                y: slice.lv.y + slice.lv.innerRadius * Math.sin(view.rad(slice.modelData.to))
                            }
                            PathArc {
                                x: wedge.startX; y: wedge.startY
                                radiusX: slice.lv.innerRadius; radiusY: slice.lv.innerRadius
                                direction: PathArc.Counterclockwise
                                useLargeArc: slice.modelData.to - slice.modelData.from > 180
                            }
                        }
                    }
                    Text {
                        readonly property real r: (slice.lv.innerRadius + slice.lv.radius) / 2
                        x: slice.lv.x + r * Math.cos(view.rad(slice.modelData.center)) - width / 2
                        y: slice.lv.y + r * Math.sin(view.rad(slice.modelData.center)) - height / 2
                        width: Math.max(40, (slice.lv.radius - slice.lv.innerRadius) * 1.1)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: slice.modelData.label + (slice.modelData.submenu ? " ›" : "")
                        color: (slice.modelData.flip ? slice.shownChecked : slice.modelData.aimed) ? palette.highlightedText : palette.buttonText
                        font.pixelSize: Math.max(10, 13 * view.controller.zoom)
                    }
                }
            }

            // A list: below the third level (rule 2.23), and the stand-in for
            // the A to Z reel (rule 2.21) when no controls are available.
            Column {
                visible: level.isList && !level.asNode
                x: level.modelData.x
                y: level.modelData.y
                Repeater {
                    model: level.isList ? level.modelData.slices.length : 0
                    delegate: Rectangle {
                        required property int index
                        readonly property var modelData: level.modelData.slices[index]
                        width: level.modelData.width
                        height: level.modelData.rowHeight
                        color: modelData.aimed ? palette.highlight : palette.base
                        border.color: palette.mid
                        opacity: modelData.enabled ? 1 : 0.35
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            text: parent.modelData.label + (parent.modelData.submenu ? " ›" : "")
                            color: parent.modelData.aimed ? palette.highlightedText : palette.text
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
        readonly property var lv: view.controller.levels.length > 0 ? view.controller.levels[view.controller.levels.length - 1] : null
        visible: lv !== null && lv.form !== PieController.List && lv.form !== PieController.Reel && lv.form !== PieController.Control && (!lv.hubless || lv.hollow)
        x: lv ? lv.x - width / 2 : 0
        y: lv ? lv.y - height / 2 : 0
        width: lv ? lv.hubRadius * 2 : 0
        height: width
        radius: width / 2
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
            color: palette.highlight
        }
        Column {
            // PLACEHOLDER: a hollow ring's hub text sits low in the opening;
            // with a plate (hubless) it is on the plate instead.
            visible: !(hub.lv && hub.lv.hubless)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: hub.lv && hub.lv.hollow ? parent.height * 0.3 : 0
            width: parent.width * 0.8
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: view.controller.hubLabel
                color: palette.windowText
                font.bold: true
                font.pixelSize: Math.max(10, 12 * view.controller.zoom)
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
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
        readonly property var lv: view.controller.levels.length > 0 ? view.controller.levels[view.controller.levels.length - 1] : null
        readonly property real gap: 14 * view.controller.zoom
        readonly property real dir: lv ? view.rad(lv.spanStart + lv.span / 2) : 0
        readonly property real cx: lv ? lv.x + (lv.radius + gap + height / 2) * Math.cos(dir) : 0
        readonly property real cy: lv ? lv.y + (lv.radius + gap + height / 2) * Math.sin(dir) : 0
        objectName: "plate"
        visible: lv !== null && lv.hubless === true && lv.form !== PieController.Reel && lv.form !== PieController.Control && view.controller.hubLabel.length > 0
        x: cx - width / 2
        y: cy - height / 2
        width: Math.max(plateText.implicitWidth, plateDescription.implicitWidth) + 16
        height: plateColumn.implicitHeight + 8
        radius: 6
        color: palette.window
        border.color: palette.highlight
        border.width: 1
        Column {
            id: plateColumn
            anchors.centerIn: parent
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
