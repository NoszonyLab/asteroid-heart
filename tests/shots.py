#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pictures of every page in both languages, with made up readings, and checks
that the pages work.  xvfb-run -s "-screen 0 450x450x24" shots.py BUILD_DIR OUT_DIR"""
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
import time

build, out = map(os.path.abspath, sys.argv[1:3])
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(out, exist_ok=True)
# The chart is triangles: it needs OpenGL, which Qt's platform without a screen does not have
env = dict(os.environ, QT_QPA_PLATFORM="xcb", QT_XCB_GL_INTEGRATION="xcb_egl", QSG_RHI_BACKEND="opengl",
           LIBGL_ALWAYS_SOFTWARE="1", TZ="UTC", QT_FORCE_STDERR_LOGGING="1", ASAN_OPTIONS="detect_leaks=0")
failures = []


def check(what, ok):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures.append(what)


class App:
    def __init__(self, lang, fill):
        self.dir = tempfile.mkdtemp()
        self.alone = False
        self.db = f"{self.dir}/heart.db"
        if fill:
            subprocess.run([f"{build}/tests/heart-fill", self.db, "another", fill, "3"], check=True, env=env)
        self.bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"], stdout=subprocess.PIPE,
                                    text=True)
        self.env = dict(env, DBUS_SESSION_BUS_ADDRESS=self.bus.stdout.readline().strip(),
                        HEART_QM=f"{self.dir}/app.qm", LC_ALL={"en": "en_GB.UTF-8", "pl": "pl_PL.UTF-8"}[lang])
        ts = {"en": "en_GB", "pl": "pl"}[lang]
        subprocess.run(["lrelease-qt6", "-silent", f"{here}/../app/i18n/asteroid-heart.{ts}.ts", "-qm",
                        self.env["HEART_QM"]], check=True)
        os.mkfifo(f"{self.dir}/pipe")
        self.pipe = os.open(f"{self.dir}/pipe", os.O_RDWR)
        for once in (True, False):
            self.start()
            if not once:
                break
            # The made up days overlap with the boot of this computer
            self.heartd.terminate()
            self.heartd.wait()
            with sqlite3.connect(self.db) as c:
                c.execute("UPDATE span SET state = 2 WHERE state = 7")
        self.log = open(f"{self.dir}/app.log", "w+")
        self.app = subprocess.Popen([f"{build}/app/src/asteroid-heart"], env=self.env, stdin=subprocess.PIPE,
                                    stdout=subprocess.PIPE, stderr=self.log, text=True)
        time.sleep(2)

    def start(self):
        self.heartd = subprocess.Popen([f"{build}/daemon/heartd", "--database", self.db, "--settings",
                                        f"{self.dir}/s.ini", "--fake", f"{self.dir}/pipe", "--fake-log",
                                        f"{self.dir}/log", "--session"], env=self.env, stderr=subprocess.DEVNULL)
        time.sleep(1)

    def js(self, text):
        self.app.stdin.write(text + "\n")
        self.app.stdin.flush()
        return self.app.stdout.readline().strip()

    def grab(self, name, wait=0.8):
        time.sleep(wait)
        self.js(f"grab {out}/{name}.png")

    def send(self, *lines):
        os.write(self.pipe, "".join(x + "\n" for x in lines).encode())

    def end(self):
        self.app.kill()
        self.heartd.terminate()
        self.heartd.wait()
        self.bus.kill()
        self.log.seek(0)
        noise = [x for x in self.log.read().split("\n")
                 if x and not (self.alone and x.startswith("heart: ")) and not any(k in x for k in ("propagateSizeHints", "libEGL", "MESA", "QStandardPaths",
                                                   "XDG_RUNTIME_DIR", "locale", "for more information", "wl_display", "Could not find the Qt platform", "QRhi"))]
        check("no warnings of QML: " + "; ".join(noise[:5]), not noise)


def page(app, n):
    app.js(f"page = {n}")
    time.sleep(0.7)


# Finds an item of the page that has a property
FIND = ("(function f(i, p) { if (i[p] !== undefined) return i; for (var k = 0; k < i.children.length; k++) {"
        " var r = f(i.children[k], p); if (r) return r } return null })(this, '%s')")

for lang in ("en", "pl"):
    a = App(lang, "always")
    a.grab(f"day-always-{lang}", 1.5)
    day = FIND % "spans"
    check("chart has columns", int(a.js(f"{FIND % 'low'}.count") or 0) > 100)
    for z in range(1, 5):
        a.js(f"{day}.step(1)")
        time.sleep(0.6)
        check(f"zoom {z}", a.js(f"{day}.zoom") == str(z) and int(a.js(f"{FIND % 'low'}.count") or 0) > 20)
        if z in (2, 4):
            a.grab(f"day-zoom{z}-{lang}", 0.3)
    a.js(f"{day}.step(-9)")
    time.sleep(0.6)
    a.js(f"{day}.picked = {FIND % 'low'}.at(40, 10)")
    a.grab(f"day-picked-{lang}")
    a.js(f"day = new Date(Date.now() - 86400000)")
    time.sleep(1)
    a.js(f"{day}.picked = {FIND % 'low'}.at(width * 0.8 * 6.5 / 24, 1)")
    check("a gap has a reason", a.js(f"{day}.picked.gap") == "offWrist")
    a.grab(f"day-gap-{lang}")
    page(a, 1)
    for i in range(12):
        a.send(f"hr 0 {70 + i % 4} 4")
        time.sleep(1)
    check("live", a.js("Heart.state.liveBpm") in ("70", "71", "72", "73"))
    a.grab(f"live-{lang}", 0.2)
    a.send("hr 0 0 0")
    a.grab(f"live-no-contact-{lang}")
    page(a, 2)
    check("the sensor is off when nobody looks", open(f"{a.dir}/log").read().split("\n")[-3].startswith(("heart off", "alarm"))
          and a.js("Heart.live") == "false")
    a.grab(f"days-{lang}", 2)
    page(a, 3)
    a.grab(f"settings-{lang}")
    s = FIND % "modes"
    a.js(f"{s}.pick(qsTrId('id-measure'), {s}.modes(), 'mode')")
    a.grab(f"mode-{lang}", 1.5)
    check("always is not offered", a.js(f"{s}.modes().map(function(m){{return m.id}}).join()") == "off,ride,10min,5min,1min")
    a.end()

    a = App(lang, "10min")
    a.grab(f"day-10min-{lang}", 1.5)
    page(a, 3)
    a.js("layers.push(timePage, {'from': -1, 'to': -1})")
    a.grab(f"night-{lang}", 1.5)
    a.end()

    a = App(lang, None)
    a.js("Heart.set('mode', 'off')")
    a.grab(f"day-empty-{lang}", 1.5)
    page(a, 3)
    a.js("layers.push(confirmPage, {'title': qsTrId('id-delete-all'), 'detail': qsTrId('id-delete-detail')})")
    a.grab(f"delete-{lang}", 1.5)
    c = FIND % "failed"
    a.js(f"{c}.done = function (then) {{ Heart.call('Delete', [5, 5], then) }}")
    a.js(f"{c}.remove()")
    a.grab(f"delete-failed-{lang}", 1)
    check("a failure to delete is told", a.js(f"{c}.failed") == "true")
    # without the daemon: every page, and no errors but that it is not there
    a.heartd.kill()
    time.sleep(0.5)
    for n in (0, 1, 2, 3, 2, 0):
        page(a, n)
    a.alone = True
    a.end()

sys.exit(bool(failures))
