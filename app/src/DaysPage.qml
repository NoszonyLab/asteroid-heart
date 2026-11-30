// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.heart
import "format.js" as Format

Item {
    id: page

    property bool shown
    property int version: 0
    signal picked(date date)
    signal held(date date, var day)

    readonly property int days: Heart.settings.days || 30
    onShownChanged: if (shown) version++

    ListView {
        anchors.fill: parent
        model: page.days
        header: Item { width: 1; height: Dims.h(22) }
        footer: Item { width: 1; height: Dims.h(30) }
        delegate: MouseArea {
            id: row
            width: ListView.view.width
            height: Dims.h(17)
            readonly property date date: Format.addDays(new Date(), -index)
            property var d: ({})
            readonly property int version: page.version
            function load() { Heart.call("Day", [Format.iso(date)], function (x) { if (x) row.d = x }) }
            Component.onCompleted: if (page.shown) load()
            onVersionChanged: load()
            onClicked: page.picked(date)
            onPressAndHold: if (d.count > 0) page.held(date, d)

            Text {
                x: Dims.w(14)
                anchors.verticalCenter: parent.verticalCenter
                color: row.d.count > 0 ? "white" : "#6A747E"
                font.pixelSize: Dims.l(5.6)
                text: index === 0 ? qsTrId("id-today") : row.date.toLocaleDateString(Qt.locale(), "ddd d MMM")
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: Dims.w(14)
                anchors.verticalCenter: parent.verticalCenter
                color: "#FF4F6B"
                font.pixelSize: Dims.l(5.6)
                text: row.d.count > 0 ? row.d.min + " – " + row.d.max : "--"
            }
        }
    }
    PageHeader {
        //% "Days"
        text: qsTrId("id-days")
    }
}
