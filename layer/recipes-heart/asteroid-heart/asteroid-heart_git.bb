SUMMARY = "Heart rate over the day for AsteroidOS"
DESCRIPTION = "Measures the heart rate in intervals or all the time, keeps it \
on the watch and shows it: a daemon for the user and a QML application."
LICENSE = "GPL-3.0-or-later"
LIC_FILES_CHKSUM = "file://COPYING;md5=84dcc94da3adb52b53ae4fa38fe49e5d"

SRC_URI = "${HEART_SRC_URI}"
SRCREV = "${AUTOREV}"
PV = "0.1.0+git"

require recipes-asteroid/asteroid-apps/asteroid-app.inc

DEPENDS += "qtbase qtdeclarative sensorfw nemo-keepalive sqlite3"

EXTRA_OECMAKE += "-DBUILD_TESTING=OFF -DUSER_UNIT_DIR=${systemd_user_unitdir}"

do_install:append() {
    install -d ${D}${systemd_user_unitdir}/default.target.wants
    ln -s ../heartd.service ${D}${systemd_user_unitdir}/default.target.wants/heartd.service
}

FILES:${PN} += "${systemd_user_unitdir} ${datadir}/dbus-1"
