// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

MouseArea {
    property string title
    property string value

    width: parent ? parent.width : 0
    height: Dims.h(20)

    Column {
        anchors.centerIn: parent
        width: Dims.w(76)
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            color: "#B8C2CC"
            font.pixelSize: Dims.l(5.8)
            text: title
        }
        Text {
            width: parent.width
            visible: value !== ""
            horizontalAlignment: Text.AlignHCenter
            color: "white"
            font.pixelSize: Dims.l(8)
            text: value
        }
    }
}
