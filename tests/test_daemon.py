#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""heartd on a bus of its own, with sensors, mce and rided made up.
test_daemon.py BUILD_DIR [unittest arguments]"""
import datetime
import json
import os
import shutil
import signal
import sqlite3
import subprocess
import sys
import tempfile
import time
import unittest

import dbus
import dbus.lowlevel
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

BUILD = os.path.abspath(sys.argv.pop(1))
HEARTD = f"{BUILD}/daemon/heartd"
SECRET = 173  # a heart rate that is nothing else

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)


def spin(seconds):
    loop = GLib.MainLoop()
    GLib.timeout_add(int(seconds * 1000), loop.quit)
    loop.run()


def until(condition, seconds=10):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        spin(0.05)
    return False


class Mce(dbus.service.Object):
    def __init__(self, bus):
        self.name = dbus.service.BusName("com.nokia.mce", bus)
        super().__init__(bus, "/com/nokia/mce/request")
        self.bus, self.display, self.charger = bus, "on", "off"

    @dbus.service.method("com.nokia.mce.request", out_signature="s")
    def get_display_status(self):
        return self.display

    @dbus.service.method("com.nokia.mce.request", out_signature="s")
    def get_charger_state(self):
        return self.charger

    def signal(self, name, value):
        m = dbus.lowlevel.SignalMessage("/com/nokia/mce/signal", "com.nokia.mce.signal", name)
        m.append(value)
        self.bus.send_message(m)


class RideStub(dbus.service.Object):
    def __init__(self, bus):
        self.name = dbus.service.BusName("org.asteroidos.Ride", bus, do_not_queue=True)
        super().__init__(bus, "/org/asteroidos/Ride")
        self.state = "idle"

    @dbus.service.method("org.asteroidos.Ride1", out_signature="s")
    def GetState(self):
        return json.dumps({"state": self.state})

    @dbus.service.signal("org.asteroidos.Ride1", signature="s")
    def StateChanged(self, state):
        pass

    def become(self, state):
        self.state = state
        self.StateChanged(json.dumps({"state": state}))


class Case(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.bus_process = subprocess.Popen(
            ["dbus-daemon", "--session", "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        self.address = self.bus_process.stdout.readline().strip()
        self.bus = dbus.bus.BusConnection(self.address)
        self.mce = Mce(self.bus)
        self.pipe, self.log = f"{self.dir}/pipe", f"{self.dir}/log"
        self.db, self.ini = f"{self.dir}/data/heart.db", f"{self.dir}/settings.ini"
        os.mkfifo(self.pipe)
        self.fd = os.open(self.pipe, os.O_RDWR)
        self.output = open(f"{self.dir}/output", "w+")
        self.process = None
        self.start()

    def tearDown(self):
        self.stop()
        self.mce.remove_from_connection()
        del self.mce.name
        self.bus.close()
        self.bus_process.kill()
        self.bus_process.wait()
        self.bus_process.stdout.close()
        os.close(self.fd)
        self.output.seek(0)
        text = self.output.read()
        self.output.close()
        shutil.rmtree(self.dir)
        self.assertNotIn("AddressSanitizer", text)
        self.assertNotIn("runtime error", text)
        self.assertNotIn(str(SECRET), text)

    def start(self):
        env = dict(os.environ, DBUS_SESSION_BUS_ADDRESS=self.address, DBUS_SYSTEM_BUS_ADDRESS=self.address,
                   ASAN_OPTIONS="detect_leaks=0")
        self.process = subprocess.Popen(
            [HEARTD, "--database", self.db, "--settings", self.ini, "--fake", self.pipe, "--fake-log", self.log,
             "--session"], env=env, stdout=self.output, stderr=self.output)
        self.assertTrue(until(lambda: self.bus.name_has_owner("org.asteroidos.Heart")))
        o = self.bus.get_object("org.asteroidos.Heart", "/org/asteroidos/Heart", introspect=False)
        self.heart = dbus.Interface(o, "org.asteroidos.Heart1")

        def ready():
            try:
                self.heart.GetState()
                return True
            except dbus.DBusException:
                return False
        self.assertTrue(until(ready))

    def stop(self, how=signal.SIGTERM):
        if self.process and self.process.poll() is None:
            self.process.send_signal(how)
            self.process.wait(10)
            self.assertTrue(until(lambda: not self.bus.name_has_owner("org.asteroidos.Heart")))

    def send(self, *lines):
        os.write(self.fd, "".join(x + "\n" for x in lines).encode())

    def asked(self):
        with open(self.log) as f:
            return f.read().split("\n")[:-1]

    def state(self):
        return json.loads(self.heart.GetState())

    def set(self, **changes):
        return json.loads(self.heart.SetSettings(json.dumps(changes)))

    def now(self):
        return int(time.time() * 1000)

    def range(self, ms=600000, count=100):
        return json.loads(self.heart.Range(dbus.Int64(self.now() - ms), dbus.Int64(self.now() + 1000), dbus.Int64(count)))


class Daemon(Case):
    def test_reading(self):
        # the default: every 10 minutes
        self.assertEqual(json.loads(self.heart.GetSettings())["mode"], "10min")
        self.assertIn("accel on", self.asked())
        for _ in range(16):
            self.send("acc 1.0")
            spin(0.16)
        self.assertTrue(until(lambda: "heart dark" in self.asked()))
        self.assertEqual(self.state()["state"], "measuring")
        for i in range(3):
            self.send(f"hr 0 {SECRET} 4")
            spin(0.1)
        self.assertTrue(until(lambda: self.state()["state"] == "between"))
        self.assertEqual(self.asked()[-1].split()[0], "alarm")
        self.assertAlmostEqual(int(self.asked()[-1].split()[1]), 600, delta=3)
        latest = json.loads(self.heart.Latest())
        self.assertEqual((latest["bpm"], latest["quality"]), (SECRET, 4))
        self.assertLess(latest["age"], 5000)
        r = self.range()
        self.assertEqual(len(r["points"]), 1)
        self.assertEqual(r["points"][0][1:4], [SECRET, SECRET, SECRET])
        day = json.loads(self.heart.Day(datetime.date.today().isoformat()))
        self.assertEqual((day["min"], day["max"], day["avg"], day["count"]), (SECRET, SECRET, SECRET, 3))

    def test_private_files(self):
        self.assertEqual(os.stat(self.db).st_mode & 0o777, 0o600)
        self.assertEqual(os.stat(os.path.dirname(self.db)).st_mode & 0o777, 0o700)
        for f in os.listdir(os.path.dirname(self.db)):
            self.assertEqual(os.stat(f"{os.path.dirname(self.db)}/{f}").st_mode & 0o077, 0, f)

    def test_batch_of_a_stream(self):
        self.set(mode="always")
        self.assertTrue(until(lambda: "heart dark" in self.asked()))
        spin(3)
        # kept by the hub, all the same value
        self.send(*[f"hr {i * 10} 62 4" for i in range(290, -1, -1)])
        self.assertTrue(until(lambda: self.range()["points"] != []))
        self.stop()
        with sqlite3.connect(self.db) as c:
            n = sum(len(r[0]) // 4 for r in c.execute("SELECT data FROM chunk"))
        self.assertEqual(n, 291)

    def test_kill_keeps_what_was_written(self):
        self.set(mode="always")
        for _ in range(5):
            self.send("hr 0 62 4")
            spin(0.1)
        self.set(mode="off")  # writes
        self.set(mode="always")
        self.stop(signal.SIGKILL)
        spin(1)
        self.start()
        r = self.range(60000, 60)
        self.assertEqual(sum(1 for _ in r["points"]) > 0, True)
        self.assertEqual(self.state()["bpm"], 62)
        self.assertEqual(self.state()["state"], "measuring")
        self.assertIn("notRunning", [g[2] for g in self.range(60000, 600)["gaps"]])

    def test_off_wrist(self):
        self.set(mode="always")
        for i in range(62):
            self.send(f"hr {61000 - i * 1000} 0 0")
        # what is older than the start of the sensor does not count
        spin(0.5)
        self.assertNotEqual(self.state()["state"], "offWrist")

    def test_charging_and_display(self):
        self.set(mode="always")
        self.assertTrue(until(lambda: self.asked()[-1] != "" and "heart dark" in self.asked()))
        self.mce.signal("charger_state_ind", "on")
        self.assertTrue(until(lambda: self.state()["state"] == "charging"))
        self.assertTrue(until(lambda: "heart off" in self.asked()))
        self.mce.signal("charger_state_ind", "off")
        self.assertTrue(until(lambda: self.state()["state"] == "measuring"))

    def test_starts_on_the_charger(self):
        self.stop()
        self.mce.charger = "on"
        self.start()
        self.assertTrue(until(lambda: self.state()["state"] == "charging"))

    def test_ride(self):
        self.set(mode="ride")
        self.assertEqual(self.state()["state"], "off")
        ride = RideStub(self.bus)
        spin(0.3)
        ride.become("recording")
        self.assertTrue(until(lambda: self.state()["state"] == "measuring"))
        ride.become("idle")
        self.assertTrue(until(lambda: self.state()["state"] == "off"))
        ride.become("paused")
        self.assertTrue(until(lambda: self.state()["state"] == "measuring"))
        ride.remove_from_connection()
        del ride.name
        self.bus.release_name("org.asteroidos.Ride")
        self.assertTrue(until(lambda: self.state()["state"] == "off"))

    def test_live(self):
        self.set(mode="off")
        seen = []
        client = dbus.bus.BusConnection(self.address)
        client.add_signal_receiver(lambda s: seen.append(json.loads(s)), "StateChanged", "org.asteroidos.Heart1")
        other = []
        stranger = dbus.bus.BusConnection(self.address)
        stranger.add_signal_receiver(lambda s: other.append(s), "StateChanged", "org.asteroidos.Heart1")
        o = dbus.Interface(client.get_object("org.asteroidos.Heart", "/org/asteroidos/Heart", introspect=False),
                           "org.asteroidos.Heart1")
        o.Attach(True)
        self.assertTrue(until(lambda: self.asked()[-1] == "heart on"))
        self.send(f"hr 0 {SECRET} 3")
        self.assertTrue(until(lambda: seen and seen[-1]["liveBpm"] == SECRET))
        self.assertFalse(seen[-1]["recording"])
        self.assertEqual(other, [])
        self.assertEqual(self.range()["points"], [])
        # gone without a word
        client.close()
        self.assertTrue(until(lambda: self.asked()[-1] == "heart off" or "heart off" in self.asked()[-2:]))
        stranger.close()

    def test_caller_that_is_gone(self):
        self.set(mode="off")
        for _ in range(5):
            n = len(self.asked())
            self.process.send_signal(signal.SIGSTOP)
            c = dbus.bus.BusConnection(self.address)
            m = dbus.lowlevel.MethodCallMessage("org.asteroidos.Heart", "/org/asteroidos/Heart",
                                                "org.asteroidos.Heart1", "Attach")
            m.set_no_reply(True)
            m.append(True)
            c.send_message(m)
            c.flush()
            time.sleep(0.2)
            c.close()
            self.process.send_signal(signal.SIGCONT)
            spin(0.5)
            on = [x for x in self.asked() if x.startswith("heart")]
            self.assertTrue(not on or on[-1] == "heart off", on)

    def test_delete_takes_the_last_one(self):
        self.set(mode="always")
        self.send("hr 0 62 4")
        self.assertTrue(until(lambda: json.loads(self.heart.Latest())["bpm"] == 62))
        self.assertTrue(self.heart.Delete(dbus.Int64(self.now() - 60000), dbus.Int64(self.now() + 1000)))
        self.assertEqual(json.loads(self.heart.Latest())["bpm"], 0)
        self.assertFalse(self.heart.Delete(dbus.Int64(5), dbus.Int64(5)))
        self.assertTrue(self.heart.Delete(dbus.Int64(-2**63), dbus.Int64(2**63 - 1)))
        self.assertEqual(json.loads(self.heart.Range(dbus.Int64(-2**63), dbus.Int64(2**63 - 1), dbus.Int64(5))), {})

    def test_storage_comes_back(self):
        self.stop()
        place = self.db = f"{self.dir}/later/heart.db"
        os.mkdir(os.path.dirname(place))
        os.mkdir(place)  # no file
        self.start()
        self.assertEqual(self.state()["problem"], "storage")
        # It is not tried all the time
        n = len(os.listdir(f"/proc/{self.process.pid}/fd"))
        for i in range(10):
            self.set(mode="off" if i % 2 else "ride")
            self.set(mode="always")
        self.assertEqual(len(os.listdir(f"/proc/{self.process.pid}/fd")), n)
        os.rmdir(place)
        self.stop()
        self.start()
        self.assertEqual(self.state()["problem"], "")
        self.send("hr 0 62 4")
        self.assertTrue(until(lambda: self.range()["points"]))

    def test_settings(self):
        self.assertEqual(self.set(mode="5min", night="off", nightFrom=1380, nightTo=420, days=7)["days"], 7)
        for bad in ({"mode": "often"}, {"days": 8}, {"nightFrom": 1440}, {"nightTo": "x"}, {"else": 1},
                    {"mode": "off", "days": -1}):
            with self.assertRaises(dbus.DBusException):
                self.set(**bad)
        self.stop()
        self.start()
        s = json.loads(self.heart.GetSettings())
        self.assertEqual((s["mode"], s["night"], s["nightFrom"], s["nightTo"], s["days"]),
                         ("5min", "off", 1380, 420, 7))
        self.assertFalse(s["offerAlways"])

    def test_delete(self):
        self.set(mode="always")
        for _ in range(5):
            self.send("hr 0 62 4")
            spin(0.05)
        self.assertTrue(until(lambda: self.range()["points"]))
        self.assertTrue(self.heart.DeleteAll())
        self.assertEqual(self.range()["points"], [])
        self.assertEqual(json.loads(self.heart.Latest())["bpm"], 0)
        self.send("hr 0 63 4")
        self.assertTrue(until(lambda: self.range()["points"]))
        self.assertTrue(self.heart.Delete(dbus.Int64(0), dbus.Int64(self.now() + 1000)))
        self.assertEqual(self.range()["points"], [])

    def test_nonsense(self):
        for a in ((0, 0, 1), (5, 1, 10), (0, 10**15, 100), (0, 1000, 0), (0, 1000, 100000), (-10**18, 10**18, 5)):
            self.assertEqual(json.loads(self.heart.Range(dbus.Int64(a[0]), dbus.Int64(a[1]), dbus.Int64(a[2]))), {})
        for d in ("", "x", "2026-02-30", "99999-01-01"):
            self.assertEqual(json.loads(self.heart.Day(d)), {})
        for s in ("", "[]", "{", "null"):
            json.loads(self.heart.SetSettings(s))
        self.send("", "hr", "hr x y z", "hr 0 300 9", "hr -5 1 1 1", "acc", "nothing")
        spin(0.3)
        self.assertIsNone(self.process.poll())

    def test_one_only(self):
        env = dict(os.environ, DBUS_SESSION_BUS_ADDRESS=self.address, ASAN_OPTIONS="detect_leaks=0")
        p = subprocess.run([HEARTD, "--database", f"{self.dir}/x/heart.db", "--session", "--fake", self.pipe],
                           env=env, capture_output=True, timeout=10)
        self.assertEqual(p.returncode, 1)
        self.assertFalse(os.path.exists(f"{self.dir}/x"))

    def test_no_place(self):
        self.stop()
        self.db = "/proc/nowhere/heart.db"
        self.start()
        self.set(mode="always")
        self.send("hr 0 62 4")
        self.assertTrue(until(lambda: self.state()["bpm"] == 62))
        self.assertEqual(self.state()["problem"], "storage")
        self.assertFalse(self.heart.DeleteAll())

    def test_sensorfwd_restart(self):
        self.set(mode="always")
        n = self.asked().count("heart dark")
        self.send("restarted")
        self.assertTrue(until(lambda: self.asked().count("heart dark") == n + 1))


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0], *sys.argv[1:]])
