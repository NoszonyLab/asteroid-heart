// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.heart
import "format.js" as Format

// The sensor runs while this is looked at
Item {
    id: page

    property bool shown
    property var reason
    readonly property bool looking: shown && Qt.application.active
    onLookingChanged: Heart.live = looking
    Component.onCompleted: if (looking) Heart.live = true
    Component.onDestruction: Heart.live = false

    readonly property var s: Heart.state
    readonly property bool contact: s.liveQuality > 0
    property var trace: []

    Connections {
        target: Heart
        enabled: page.looking
        function onStateChanged() {
            var t = page.trace
            if (!(Heart.state.liveQuality > 1) || !(Heart.state.liveBpm > 0))
                return
            var now = Date.now()
            if (t.length > 0 && now - t[t.length - 1].t < 900)
                return
            t.push({ t: now, v: Heart.state.liveBpm })
            while (t.length > 0 && now - t[0].t > 120000)
                t.shift()
            var points = []
            var begin = now - 120000
            for (var i = 0; i < t.length; i++)
                points.push([Math.floor((t[i].t - begin) / 1000), t[i].v, t[i].v, t[i].v,
                             i > 0 && t[i].t - t[i - 1].t < 5000 ? 1 : 0])
            chart.range = { "from": begin, "to": now, "size": 1000, "points": points, "gaps": [] }
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(12)
        color: "#FF4F6B"
        font.pixelSize: Dims.l(8)
        text: "♥"
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(18)
        color: "white"
        font.pixelSize: Dims.l(28)
        text: page.contact && page.s.liveBpm > 0 ? page.s.liveBpm : "--"
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(48)
        color: "#8A949E"
        font.pixelSize: Dims.l(5)
        //% "bpm"
        text: qsTrId("id-bpm")
    }
    Chart {
        id: chart
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(57)
        width: Dims.w(76)
        height: Dims.h(18)
        color: "#FF4F6B"
        lineWidth: Dims.l(0.8)
    }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(79)
        spacing: Dims.l(2)
        visible: page.contact
        Repeater {
            model: 4
            Rectangle {
                width: Dims.l(2.2)
                height: width
                radius: width / 2
                color: index < page.s.liveQuality ? "#3BD67F" : "#333B42"
            }
        }
    }
    Note {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(84)
        width: Dims.w(56)
        font.pixelSize: Dims.l(4.4)
        text: {
            if (!Heart.connected)
                return ""
            if (page.s.liveQuality === 0) {
                //% "No contact. Is the watch on the wrist?"
                return qsTrId("id-no-contact")
            }
            if (page.s.state === "error")
                return page.reason("error")
            if (!(page.s.liveBpm > 0)) {
                //% "Measuring…"
                return qsTrId("id-measuring")
            }
            if (!page.s.recording) {
                //% "Not stored"
                return qsTrId("id-not-stored")
            }
            return ""
        }
    }
}
