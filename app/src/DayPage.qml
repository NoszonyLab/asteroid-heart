// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.heart
import "format.js" as Format

// The chart of a day. The bezel, or two taps, zoom; then the chart can be dragged.
Item {
    id: page

    property bool shown
    property date day
    property var reason
    readonly property bool today: Format.iso(day) === Format.iso(new Date())

    property var summary: ({})
    // What is seen, in ms
    readonly property var spans: [0, 12 * 3600000, 4 * 3600000, 3600000, 15 * 60000]
    property int zoom: 0
    property real from: 0
    property real to: 1
    property var picked: ({})

    function load() {
        Heart.call("Day", [Format.iso(day)], function (d) {
            if (!d || !d.from)
                return
            summary = d
            show(zoom, 1)
        })
    }
    // anchor: the part of the chart that stays where it is
    function show(z, anchor, at) {
        if (!summary.from)
            return
        zoom = Math.max(0, Math.min(spans.length - 1, z))
        var length = zoom === 0 ? summary.to - summary.from : spans[zoom]
        var end
        if (zoom === 0)
            end = summary.to
        else if (at !== undefined)
            end = at + (1 - anchor) * length
        else
            end = today ? Math.min(summary.to, Date.now()) : summary.to
        end = Math.min(summary.to, Math.max(summary.from + length, end))
        from = end - length
        to = end
        picked = {}
        reload.restart()
    }
    function step(by) {
        // towards the middle of what is seen, the end of today first
        if (zoom === 0 && by > 0)
            show(zoom + by, 1)
        else
            show(zoom + by, 0.5, (from + to) / 2)
    }

    onShownChanged: if (shown) load()
    onDayChanged: { zoom = 0; summary = {}; if (shown) load() }
    Component.onCompleted: if (shown) load()
    Connections {
        target: Heart
        function onConnectedChanged() { if (Heart.connected && page.shown) page.load() }
    }
    Timer {
        interval: 60000
        repeat: true
        running: page.shown && page.today && Qt.application.active
        onTriggered: page.load()
    }
    Timer {
        id: reload
        interval: 60
        onTriggered: {
            var f = page.from, t = page.to
            Heart.call("Range", [f, t, Math.round(chart.width / 2)], function (r) {
                if (r && f === page.from && t === page.to)
                    chart.range = r
            })
        }
    }

    WheelHandler {
        property real turned: 0
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: function (e) {
            turned += e.angleDelta.y
            if (Math.abs(turned) < 100)
                return
            page.step(turned > 0 ? 1 : -1)
            turned = 0
        }
    }

    Text {
        id: title
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(7)
        color: "white"
        font.pixelSize: Dims.l(6.5)
        text: {
            if (page.today) {
                //% "Today"
                return qsTrId("id-today")
            }
            return page.day.toLocaleDateString(Qt.locale(), "ddd d MMM")
        }
    }
    Text {
        id: now
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(15)
        font.pixelSize: Dims.l(8)
        color: page.picked.x !== undefined ? "white" : "#FF4F6B"
        text: {
            var p = page.picked
            if (p.gap !== undefined)
                return Format.clock(p.from) + " – " + Format.clock(p.to)
            if (p.time !== undefined)
                return (page.zoom >= 3 ? Format.clockSeconds(p.time) : Format.clock(p.time)) + "  " + Format.bpm(p.avg)
            return page.today ? "♥ " + Format.bpm(Heart.state.bpm) : ""
        }
    }
    Note {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(25)
        width: Dims.w(72)
        maximumLineCount: 1
        elide: Text.ElideRight
        font.pixelSize: Dims.l(4.8)
        text: {
            var p = page.picked
            if (p.gap !== undefined)
                return page.reason(p.gap)
            if (p.time !== undefined)
                return p.max - p.min > 1 ? Format.bpm(p.min) + " – " + Format.bpm(p.max) : ""
            if (!page.today)
                return ""
            if (Heart.state.problem === "storage") {
                //% "Readings cannot be stored"
                return qsTrId("id-no-storage")
            }
            var r = page.reason(Heart.state.state)
            if (r !== "" || !(Heart.state.age >= 0))
                return r
            var minutes = Math.floor(Heart.state.age / 60000)
            if (minutes < 1) {
                //% "just now"
                return qsTrId("id-just-now")
            }
            if (minutes < 60) {
                //% "%1 min ago"
                return qsTrId("id-minutes-ago").arg(minutes)
            }
            return ""
        }
    }

    Item {
        id: frame
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(34)
        width: Dims.w(80)
        height: Dims.h(31)

        Repeater {
            model: 3
            Item {
                y: frame.height * index / 2
                width: frame.width
                Rectangle {
                    width: parent.width
                    height: 1
                    color: "#33FFFFFF"
                }
                Text {
                    anchors.right: parent.left
                    anchors.rightMargin: Dims.w(1)
                    anchors.verticalCenter: parent.top
                    color: "#8A949E"
                    font.pixelSize: Dims.l(4)
                    text: Math.round(chart.high - (chart.high - chart.low) * index / 2)
                }
            }
        }
        Chart {
            id: chart
            anchors.fill: parent
            color: "#FF4F6B"
            gapColor: "#2A3138"
            lineWidth: Dims.l(0.7)
        }
        Rectangle {
            visible: page.picked.x !== undefined
            x: (page.picked.x || 0) - width / 2
            width: Dims.l(0.4)
            height: parent.height
            color: "white"
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: page.zoom > 0
            property real startX
            property real startFrom
            property bool moved
            onPressed: function (e) {
                startX = e.x
                startFrom = page.from
                moved = false
            }
            onPositionChanged: function (e) {
                if (page.zoom === 0)
                    return
                if (!moved && Math.abs(e.x - startX) < Dims.l(3))
                    return
                moved = true
                var length = page.to - page.from
                var f = startFrom - (e.x - startX) / width * length
                f = Math.max(page.summary.from, Math.min(page.summary.to - length, f))
                page.from = f
                page.to = f + length
                page.picked = {}
                if (!reload.running)
                    reload.start()
            }
            onClicked: function (e) { if (!moved) page.picked = chart.at(e.x, Dims.l(3)) }
            onDoubleClicked: function (e) {
                var at = page.from + e.x / width * (page.to - page.from)
                if (page.zoom === page.spans.length - 1)
                    page.show(0, 1)
                else
                    page.show(page.zoom + 1, 0.5, at)
            }
        }
        Text {
            anchors.centerIn: parent
            visible: chart.count === 0 && chart.range.from !== undefined
            color: "#B8C2CC"
            font.pixelSize: Dims.l(5.5)
            //% "No readings"
            text: qsTrId("id-no-readings")
        }
        Repeater {
            model: 5
            Text {
                // In 24 h: 0 6 12 18 24, whatever the clock does that day
                readonly property real when: page.from + (page.to - page.from) * index / 4
                x: frame.width * index / 4 - width / 2
                y: frame.height + Dims.h(1)
                color: "#8A949E"
                font.pixelSize: Dims.l(4.2)
                text: !page.summary.from ? "" : page.zoom === 0 ? new Date(index === 4 ? page.to - 1 : when).getHours() + (index === 4 ? 1 : 0)
                                                                : Format.clock(when)
                visible: page.zoom === 0 || index % 2 === 0
            }
        }
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(73)
        spacing: Dims.w(6)
        Repeater {
            //% "min"
            model: [{ t: qsTrId("id-min"), k: "min" },
                    //% "avg"
                    { t: qsTrId("id-avg"), k: "avg" },
                    //% "max"
                    { t: qsTrId("id-max"), k: "max" }]
            Column {
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: "#8A949E"
                    font.pixelSize: Dims.l(4.2)
                    text: modelData.t
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: "white"
                    font.pixelSize: Dims.l(7)
                    text: Format.bpm(page.summary[modelData.k])
                }
            }
        }
    }
    Note {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(88)
        width: Dims.w(64)
        font.pixelSize: Dims.l(4.2)
        //% "Lowest at rest"
        text: qsTrId("id-resting") + "  " + Format.bpm(page.summary.resting)
    }
}
