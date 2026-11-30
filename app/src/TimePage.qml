// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.heart
import "format.js" as Format

// From when to when it is night, in half hours
Item {
    id: page

    property int from: -1
    property int to: -1
    property var pop
    property int depth
    Component.onCompleted: {
        if (from < 0 || to < 0) {
            from = 23 * 60
            to = 7 * 60
        }
    }

    function moved(m, by) { return (m + by + 1440) % 1440 }

    Repeater {
        model: 2
        Item {
            y: Dims.h(index === 0 ? 21 : 46)
            width: page.width
            height: Dims.h(22)
            readonly property int value: index === 0 ? page.from : page.to
            function change(by) {
                if (index === 0)
                    page.from = page.moved(page.from, by)
                else
                    page.to = page.moved(page.to, by)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#B8C2CC"
                font.pixelSize: Dims.l(5)
                text: index === 0
                      //% "From"
                      ? qsTrId("id-from")
                      //% "To"
                      : qsTrId("id-to")
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Dims.h(6)
                color: "white"
                font.pixelSize: Dims.l(12)
                text: Format.minutes(parent.value)
            }
            IconButton {
                x: Dims.w(10)
                y: Dims.h(6)
                width: Dims.l(15)
                iconName: "ios-remove-circle-outline"
                onClicked: parent.change(-30)
            }
            IconButton {
                x: Dims.w(75)
                y: Dims.h(6)
                width: Dims.l(15)
                iconName: "ios-add-circle-outline"
                onClicked: parent.change(30)
            }
        }
    }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(72)
        spacing: Dims.w(8)
        IconButton {
            width: Dims.l(17)
            iconName: "ios-trash-outline"
            onClicked: {
                Heart.set("nightFrom", -1)
                Heart.set("nightTo", -1)
                page.pop()
            }
        }
        IconButton {
            width: Dims.l(17)
            iconName: "ios-checkmark-circle-outline"
            onClicked: {
                Heart.set("nightFrom", page.from)
                Heart.set("nightTo", page.to)
                page.pop()
            }
        }
    }
    PageHeader { text: qsTrId("id-state-night") }
}
