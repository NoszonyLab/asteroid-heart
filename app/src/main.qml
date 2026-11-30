// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.heart
import "format.js" as Format

Application {
    id: app

    centerColor: "#B3203A"
    outerColor: "#1A0307"
    topIndicVisible: false
    bottomIndicVisible: false
    leftIndicVisible: false
    rightIndicVisible: pages.currentIndex < pages.count - 1 && layers.layers.length === 0

    property date day: new Date()
    property alias page: pages.currentIndex

    // Black, and the mesh behind it does not move
    Rectangle {
        anchors.fill: parent
        color: "black"
    }
    Component.onCompleted: {
        for (var i = 0; i < children.length; i++)
            if (children[i].animated !== undefined) {
                children[i].animated = false
                children[i].visible = false
            }
    }

    // Why there is nothing
    function reason(state) {
        switch (state) {
        case "off":
            //% "Measuring is off"
            return qsTrId("id-state-off")
        case "offWrist":
            //% "Not on the wrist"
            return qsTrId("id-state-off-wrist")
        case "charging":
            //% "Charging"
            return qsTrId("id-state-charging")
        case "night":
            //% "Night"
            return qsTrId("id-state-night")
        case "error":
            //% "The sensor does not answer"
            return qsTrId("id-state-error")
        case "notRunning":
            //% "Not running"
            return qsTrId("id-state-not-running")
        case "noReading":
            //% "No reading"
            return qsTrId("id-state-no-reading")
        case "noSpace":
            //% "No room"
            return qsTrId("id-state-no-space")
        }
        return ""
    }

    Component { id: choicePage; ChoicePage {} }
    Component { id: timePage; TimePage {} }
    Component { id: confirmPage; ConfirmPage {} }

    LayerStack {
        id: layers
        win: app
        firstPage: Component {
            Item {
                property alias list: list
                ListView {
                    id: list
                    anchors.fill: parent
                    orientation: ListView.Horizontal
                    snapMode: ListView.SnapOneItem
                    highlightRangeMode: ListView.StrictlyEnforceRange
                    preferredHighlightBegin: 0
                    preferredHighlightEnd: width
                    highlightMoveDuration: 200
                    boundsBehavior: Flickable.StopAtBounds
                    cacheBuffer: width * 4
                    model: [dayPage, livePage, daysPage, settingsPage]
                    delegate: Loader {
                        width: ListView.view.width
                        height: ListView.view.height
                        sourceComponent: modelData
                        property bool shown: ListView.isCurrentItem && layers.layers.length === 0
                    }
                }
            }
        }
    }
    QtObject {
        id: pages
        property var list: layers.firstPageItem ? layers.firstPageItem.list : null
        property int count: list ? list.count : 0
        property int currentIndex: 0
        onCurrentIndexChanged: if (list && list.currentIndex !== currentIndex) list.currentIndex = currentIndex
    }
    Connections {
        target: pages.list
        function onCurrentIndexChanged() { pages.currentIndex = pages.list.currentIndex }
    }

    Component {
        id: dayPage
        DayPage {
            shown: parent.shown
            day: app.day
            reason: app.reason
        }
    }
    Component {
        id: livePage
        LivePage { shown: parent.shown; reason: app.reason }
    }
    Component {
        id: daysPage
        DaysPage {
            shown: parent.shown
            onHeld: function (date, d) {
                layers.push(confirmPage, {
                    "title": date.toLocaleDateString(Qt.locale(), "ddd d MMM"),
                    //% "Delete the readings of this day? They cannot be brought back."
                    "detail": qsTrId("id-delete-day"),
                    "done": function (then) { Heart.call("Delete", [d.from, d.to], then) }
                })
            }
            onPicked: function (date) {
                app.day = date
                pages.currentIndex = 0
            }
        }
    }
    Component {
        id: settingsPage
        SettingsPage {
            stack: layers
            choice: choicePage
            time: timePage
            confirm: confirmPage
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !Heart.connected
        width: Dims.w(70)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: "white"
        font.pixelSize: Dims.l(7)
        //% "Connecting"
        text: qsTrId("id-connecting")
    }
}
