// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.asteroid.controls
import org.asteroid.heart
import "format.js" as Format

Item {
    id: page

    property var stack
    property var choice
    property var time
    property var confirm
    readonly property var v: Heart.settings

    function modes() {
        var m = [
            //% "Off"
            { id: "off", label: qsTrId("id-mode-off") },
            //% "Rides only"
            { id: "ride", label: qsTrId("id-mode-ride") },
            //% "Every 10 minutes"
            { id: "10min", label: qsTrId("id-mode-10") },
            //% "Every 5 minutes"
            { id: "5min", label: qsTrId("id-mode-5") },
            //% "Every minute"
            { id: "1min", label: qsTrId("id-mode-1") }
        ]
        if (v.offerAlways || v.mode === "always") {
            //% "Always"
            m.push({ id: "always", label: qsTrId("id-mode-always") })
        }
        if (v.mode === "active") {
            //% "While active"
            m.push({ id: "active", label: qsTrId("id-mode-active") })
        }
        return m
    }
    function nights() {
        return [
            //% "As by day"
            { id: "same", label: qsTrId("id-night-same") },
            { id: "10min", label: qsTrId("id-mode-10") },
            { id: "off", label: qsTrId("id-mode-off") }
        ]
    }
    function keeps() {
        return [7, 30, 90].map(function (n) {
            //% "%1 days"
            return { id: n, label: qsTrId("id-n-days").arg(n) }
        })
    }
    function label(list, id) {
        for (var i = 0; i < list.length; i++)
            if (list[i].id === id)
                return list[i].label
        return ""
    }
    function pick(title, list, key) {
        stack.push(choice, { "title": title, "list": list, "value": v[key],
                             "done": function (id) { Heart.set(key, id) } })
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.height
        Column {
            id: column
            width: parent.width

            Item { width: 1; height: Dims.h(22) }
            SettingItem {
                //% "Measure"
                title: qsTrId("id-measure")
                value: page.label(page.modes(), page.v.mode)
                onClicked: page.pick(title, page.modes(), "mode")
            }
            SettingItem {
                //% "Night"
                title: qsTrId("id-state-night")
                value: page.v.nightFrom >= 0 && page.v.nightTo >= 0
                       ? Format.minutes(page.v.nightFrom) + " – " + Format.minutes(page.v.nightTo)
                       //% "Not set"
                       : qsTrId("id-night-none")
                onClicked: page.stack.push(page.time, { "from": page.v.nightFrom, "to": page.v.nightTo })
            }
            SettingItem {
                visible: page.v.nightFrom >= 0 && page.v.nightTo >= 0
                //% "At night"
                title: qsTrId("id-at-night")
                value: page.label(page.nights(), page.v.night)
                onClicked: page.pick(title, page.nights(), "night")
            }
            SettingItem {
                //% "Keep on the watch"
                title: qsTrId("id-keep")
                value: page.label(page.keeps(), page.v.days)
                onClicked: page.pick(title, page.keeps(), "days")
            }
            SettingItem {
                //% "Delete all readings"
                title: qsTrId("id-delete-all")
                value: "›"
                onClicked: page.stack.push(page.confirm, {
                    "title": title,
                    //% "They cannot be brought back."
                    "detail": qsTrId("id-delete-detail"),
                    "done": function (then) { Heart.call("DeleteAll", [], then) }
                })
            }
            Item { width: 1; height: Dims.h(26) }
        }
    }
    PageHeader {
        //% "Settings"
        text: qsTrId("id-settings")
    }
}
