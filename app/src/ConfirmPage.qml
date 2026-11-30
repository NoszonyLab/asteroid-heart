// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

Item {
    id: page

    property string title
    property string detail
    property var done // gets a function, for "true" or not
    property bool failed: false
    property var pop
    property int depth

    function remove() {
        done(function (ok) {
            if (ok === "true")
                page.pop()
            else
                page.failed = true
        })
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Dims.h(9)
        width: Dims.w(74)
        spacing: Dims.h(3)
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: "white"
            font.pixelSize: Dims.l(8)
            text: page.title
        }
        Note {
            width: parent.width
            font.pixelSize: Dims.l(5.4)
            color: page.failed ? "#FF922B" : "#B8C2CC"
            text: page.failed
                  //% "Could not be deleted"
                  ? qsTrId("id-delete-failed") : page.detail
        }
    }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Dims.h(66)
        spacing: Dims.w(10)
        IconButton {
            width: Dims.l(20)
            iconName: "ios-close-circle-outline"
            onClicked: page.pop()
        }
        IconButton {
            width: Dims.l(20)
            iconName: "ios-trash-outline"
            onClicked: page.remove()
        }
    }
}
