// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls

// One of a list
Item {
    id: page

    property string title
    property var list: []
    property var value
    property var done
    property var pop
    property int depth

    ListView {
        anchors.fill: parent
        model: page.list
        header: Item { width: 1; height: Dims.h(24) }
        footer: Item { width: 1; height: Dims.h(30) }
        delegate: MouseArea {
            width: ListView.view.width
            height: Dims.h(16)
            onClicked: {
                page.done(modelData.id)
                page.pop()
            }
            Rectangle {
                id: ring
                x: Dims.w(16)
                anchors.verticalCenter: parent.verticalCenter
                width: Dims.l(6)
                height: width
                radius: width / 2
                color: "transparent"
                border.width: Dims.l(0.6)
                border.color: "#B8C2CC"
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width * 0.5
                    height: width
                    radius: width / 2
                    color: "#FF4F6B"
                    visible: modelData.id === page.value
                }
            }
            Text {
                anchors.left: ring.right
                anchors.leftMargin: Dims.w(4)
                anchors.right: parent.right
                anchors.rightMargin: Dims.w(8)
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: Dims.l(6.4)
                text: modelData.label
            }
        }
    }
    PageHeader { text: page.title }
}
