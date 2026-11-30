// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library

function two(n) {
    return (n < 10 ? "0" : "") + n
}

function clock(ms) {
    var d = new Date(ms)
    return two(d.getHours()) + ":" + two(d.getMinutes())
}

function clockSeconds(ms) {
    return clock(ms) + ":" + two(new Date(ms).getSeconds())
}

function minutes(m) {
    return m < 0 ? "--:--" : two(Math.floor(m / 60)) + ":" + two(m % 60)
}

function iso(d) {
    return d.getFullYear() + "-" + two(d.getMonth() + 1) + "-" + two(d.getDate())
}

// n days later, at noon: no change of the clock is near
function addDays(d, n) {
    return new Date(d.getFullYear(), d.getMonth(), d.getDate() + n, 12)
}

function bpm(v) {
    return v > 0 ? Math.round(v) : "--"
}
