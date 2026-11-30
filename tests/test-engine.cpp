// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <random>
#include <string>
#include <vector>

#include "engine.h"

using namespace heart;

namespace {

// The watch: an alarm rings at its time, the sensor gives a reading a second
struct World : Host {
    Engine engine{ *this };
    int64_t now = 1000000;
    bool on = false, dark = false, accel = false, stepping = false;
    int64_t at = 0;
    bool awake = false;
    int wakes = 0;
    int64_t led = 0;
    std::vector<std::pair<int64_t, State>> states;
    std::vector<Sample> stored;
    int minuteOfDay = 720;
    bool contact = true, answers = true, wrist = true, moving = false;
    uint8_t quality = High, bpm = 62;
    int warmup = 0, warm = 0;

    void sensor(bool o, bool d) override
    {
        if (o && !on)
            warm = 0;
        on = o;
        dark = d;
    }
    void accelerometer(bool o) override { accel = o; }
    void steps(bool o) override { stepping = o; }
    void alarm(int64_t t, bool a) override
    {
        at = t;
        awake = a;
    }
    void state(int64_t t, State s) override { states.emplace_back(t, s); }
    void store(const Sample &s) override { stored.push_back(s); }
    int minute() override { return minuteOfDay < 0 ? -1 : int((minuteOfDay + now / 60000) % 1440); }

    void run(int64_t ms)
    {
        for (int64_t end = now + ms; now < end;) {
            now += 1000;
            if (on) {
                led += 1000;
                if (answers) {
                    warm++;
                    Sample s{ now, bpm, quality };
                    if (!contact)
                        s = { now, 0, NoContact };
                    else if (warm <= warmup)
                        s = { now, 0, Unreliable };
                    engine.sample(s, now);
                }
            }
            if (accel)
                for (int i = 0; i < 5; i++)
                    engine.acceleration(moving ? 1 + 0.3 * (i % 2) : 1.0, now - 800 + i * 200);
            if (at && now >= at) {
                const bool slept = !awake;
                at = 0;
                wakes += slept;
                engine.tick(now);
            }
        }
    }
    void mode(Mode m)
    {
        Settings s;
        s.mode = m;
        engine.setSettings(s, now);
    }
    State last() const { return states.empty() ? State::NotRunning : states.back().second; }
};

} // namespace

TEST_CASE("off does nothing at all")
{
    World w;
    w.mode(Mode::Off);
    w.run(3600000);
    CHECK_FALSE(w.on);
    CHECK(w.at == 0);
    CHECK(w.wakes == 0);
    CHECK(w.last() == State::Off);
    CHECK(w.stored.empty());
}

TEST_CASE("every ten minutes: a short reading, one wake for each")
{
    World w;
    w.warmup = 5;
    w.engine.setDisplay(false, w.now);
    w.mode(Mode::Every10);
    w.run(6 * 3600000);
    CHECK(w.wakes >= 35);
    CHECK(w.wakes <= 36);
    CHECK(w.led <= 37 * 9000);
    CHECK(w.stored.size() == size_t(w.led / 1000));
    CHECK(w.last() == State::Between);
    // ten minutes from the start of one to the start of the next
    std::vector<int64_t> starts;
    for (auto &[t, s] : w.states)
        if (s == State::Measuring)
            starts.push_back(t);
    REQUIRE(starts.size() > 30);
    for (size_t i = 2; i < starts.size(); i++) {
        CHECK(starts[i] - starts[i - 1] >= 600000);
        CHECK(starts[i] - starts[i - 1] <= 605000);
    }
}

TEST_CASE("five and one minute")
{
    for (auto [mode, n] : { std::pair{ Mode::Every5, 12 }, std::pair{ Mode::Every1, 60 } }) {
        World w;
        w.mode(mode);
        w.run(3600000);
        CHECK(w.wakes >= n - 6);
        CHECK(w.wakes <= n);
    }
}

TEST_CASE("a reading waits for stillness, not longer than ten seconds, and without a wake more")
{
    World still, moving;
    moving.moving = true;
    for (World *w : { &still, &moving }) {
        w->mode(Mode::Every10);
        w->run(60000);
    }
    auto started = [](World &w) {
        for (auto &[t, s] : w.states)
            if (s == State::Measuring)
                return t - 1000000;
        return int64_t(-1);
    };
    CHECK(started(still) >= 2000);
    CHECK(started(still) <= 4000);
    CHECK(started(moving) >= 10000);
    CHECK(started(moving) <= 12000);
    for (World *w : { &still, &moving }) {
        CHECK(w->wakes == 0);
        w->run(600000);
        CHECK(w->wakes == 1);
        CHECK_FALSE(w->accel);
    }
}

TEST_CASE("stillness without an accelerometer: ten seconds, and the reading goes on")
{
    World w;
    w.mode(Mode::Every10);
    for (int i = 0; i < 12; i++) {
        w.accel = false;
        w.run(1000);
    }
    CHECK(w.on);
}

TEST_CASE("a bad reading ends after 30 seconds; nothing keeps the watch awake")
{
    World w;
    w.quality = Unreliable;
    w.mode(Mode::Every10);
    w.run(50000);
    CHECK_FALSE(w.on);
    CHECK_FALSE(w.awake);
    CHECK(w.led <= 31000);
    CHECK(w.last() == State::Between);
    CHECK(w.stored.size() >= 29); // also what is not good
}

TEST_CASE("a silent sensor")
{
    World w;
    w.answers = false;
    w.mode(Mode::Every10);
    w.run(3600000);
    CHECK(w.last() == State::SensorError);
    CHECK(w.led <= 7 * 31000);
    w.answers = true;
    w.run(1200000);
    CHECK(w.last() == State::Between);
}

TEST_CASE("always: one stream, no wakes, off the wrist after a minute, tries again")
{
    World w;
    w.engine.setDisplay(false, w.now);
    w.mode(Mode::Always);
    w.run(3600000);
    CHECK(w.on);
    CHECK(w.dark);
    CHECK(w.wakes == 0);
    CHECK(w.at == 0);
    CHECK(w.stored.size() == 3600);
    CHECK(w.last() == State::Measuring);

    w.contact = false;
    w.run(62000);
    CHECK_FALSE(w.on);
    CHECK(w.last() == State::OffWrist);
    const auto led = w.led;
    w.run(3600000);
    CHECK(w.led - led <= 6 * 62000);
    CHECK(w.led - led >= 4 * 60000);
    CHECK(w.last() == State::OffWrist);

    w.run(700000 - 600000);
    w.contact = true;
    w.run(700000);
    CHECK(w.on);
    CHECK(w.last() == State::Measuring);
}

TEST_CASE("a short loss of contact is none")
{
    World w;
    w.mode(Mode::Always);
    w.run(60000);
    w.contact = false;
    w.run(50000);
    w.contact = true;
    w.run(60000);
    CHECK(w.on);
    for (auto &[t, s] : w.states)
        CHECK(s != State::OffWrist);
}

TEST_CASE("the display or the end of charging start a try at once, but not all the time")
{
    World w;
    w.engine.setDisplay(false, w.now);
    w.contact = false;
    w.mode(Mode::Always);
    w.run(90000);
    REQUIRE_FALSE(w.on);
    w.engine.setDisplay(true, w.now);
    CHECK(w.on);
    w.run(62000);
    CHECK_FALSE(w.on);
    // glances within a minute of the last try
    w.engine.setDisplay(false, w.now);
    w.engine.setDisplay(true, w.now);
    const bool second = w.on;
    w.engine.setDisplay(false, w.now);
    w.engine.setDisplay(true, w.now + 500);
    CHECK(second == w.on);
    w.run(62000);
    CHECK_FALSE(w.on);

    w.engine.setCharging(true, w.now);
    CHECK(w.last() == State::Charging);
    w.run(3600000);
    CHECK_FALSE(w.on);
    CHECK(w.at == 0);
    w.contact = true;
    w.engine.setCharging(false, w.now);
    CHECK(w.on);
    w.run(3000);
    CHECK(w.last() == State::Measuring);
}

TEST_CASE("readings off the wrist: not more often than every ten minutes")
{
    World w;
    w.contact = false;
    w.mode(Mode::Every1);
    w.run(3600000);
    CHECK(w.last() == State::OffWrist);
    CHECK(w.led <= 7 * 31000);
    w.contact = true;
    w.run(700000);
    CHECK(w.last() == State::Between);
}

TEST_CASE("a ride is recorded at one a second in every mode but off")
{
    for (Mode m : { Mode::Ride, Mode::Every10, Mode::Always, Mode::Active }) {
        World w;
        w.mode(m);
        w.run(60000);
        w.stored.clear();
        w.engine.setRide(true, w.now);
        w.engine.setDisplay(false, w.now);
        w.run(600000);
        CHECK(w.on);
        CHECK(w.dark);
        CHECK(w.stored.size() == 600);
        w.engine.setRide(false, w.now);
        w.run(2000);
        if (m != Mode::Active) // its time is just over
            CHECK(w.on == (m == Mode::Always));
        if (m == Mode::Ride) {
            CHECK(w.last() == State::Off);
        }
    }
    World w;
    w.mode(Mode::Off);
    w.engine.setRide(true, w.now);
    w.run(10000);
    CHECK_FALSE(w.on);
}

TEST_CASE("who looks sees live values; what is off is not stored")
{
    World w;
    w.mode(Mode::Off);
    w.engine.setWatched(true, w.now);
    w.run(10000);
    CHECK(w.on);
    CHECK_FALSE(w.dark);
    CHECK(w.stored.empty());
    CHECK(w.last() == State::Off);
    w.engine.setWatched(false, w.now);
    CHECK_FALSE(w.on);

    w.mode(Mode::Every10);
    w.run(60000);
    w.stored.clear();
    w.engine.setWatched(true, w.now);
    w.run(30000);
    CHECK(w.stored.size() == 30);
    CHECK(w.last() == State::Measuring);
    w.engine.setWatched(false, w.now);
    CHECK_FALSE(w.on);
    CHECK(w.last() == State::Between);
    CHECK(w.at == w.now + 600000);
}

TEST_CASE("night")
{
    World w;
    w.minuteOfDay = -int(w.now / 60000) % 1440 + 1440 + 22 * 60; // 22:00 now
    Settings s;
    s.mode = Mode::Always;
    s.nightFrom = 23 * 60;
    s.nightTo = 7 * 60;
    s.night = NightMode::Off;
    w.engine.setSettings(s, w.now);
    w.run(3500000);
    CHECK(w.on);
    w.run(160000);
    CHECK_FALSE(w.on);
    CHECK(w.last() == State::Night);
    CHECK(w.at >= w.now + 7 * 3600000);
    w.run(8 * 3600000 - 120000);
    CHECK_FALSE(w.on);
    CHECK(w.wakes == 0);
    w.run(180000);
    CHECK(w.on);
    CHECK(w.last() == State::Measuring);

    s.night = NightMode::Every10;
    s.nightFrom = 0;
    s.nightTo = 1439;
    w.engine.setSettings(s, w.now);
    w.run(5000);
    CHECK_FALSE(w.on);
    CHECK(w.at > w.now);
    // without a clock there is no night
    w.minuteOfDay = -1;
    w.engine.tick(w.now);
    w.run(2000);
    CHECK(w.on);
}

TEST_CASE("active: while the display is on or after steps, else every ten minutes")
{
    World w;
    w.mode(Mode::Active);
    CHECK(w.stepping);
    w.run(10000);
    CHECK(w.on);
    w.engine.setDisplay(false, w.now);
    w.run(590000);
    CHECK(w.on);
    w.run(20000);
    CHECK_FALSE(w.on);
    w.engine.step(w.now);
    CHECK(w.on);
    w.run(605000);
    CHECK_FALSE(w.on);
    w.mode(Mode::Every10);
    CHECK_FALSE(w.stepping);
}

TEST_CASE("a stream that falls silent is started again, less and less often")
{
    World w;
    w.mode(Mode::Always);
    w.run(10000);
    w.answers = false;
    int starts = 0;
    bool was = true;
    for (int i = 0; i < 3600; i += 30) {
        w.run(30000);
        if (w.on) {
            if (!was)
                starts++;
            w.engine.silent(w.now);
        }
        was = w.on;
    }
    CHECK(w.last() == State::SensorError);
    CHECK(starts >= 4);
    CHECK(starts <= 20);
    w.answers = true;
    w.run(700000);
    CHECK(w.last() == State::Measuring);
}

TEST_CASE("readings of before the start are not taken; those a hub kept are")
{
    World w;
    w.mode(Mode::Always);
    w.answers = false;
    w.run(600000);
    w.engine.sample({ 900000, 99, High }, w.now);
    CHECK(w.stored.empty());
    for (int i = 590; i > 0; i--)
        w.engine.sample({ w.now - i * 1000, 60, High }, w.now);
    CHECK(w.stored.size() == 590);
}

TEST_CASE("sensorfwd came back")
{
    World w;
    w.mode(Mode::Always);
    w.run(5000);
    w.on = false;
    w.engine.restarted(w.now);
    CHECK(w.on);
}

TEST_CASE("whatever happens: the sensor is off when it should be, the watch is never kept awake for long")
{
    std::mt19937 rnd(7);
    for (int round = 0; round < 60; round++) {
        World w;
        Settings s;
        int64_t awakeSince = 0;
        bool charging = false, ride = false, watched = false, display = true;
        for (int i = 0; i < 3000; i++) {
            switch (rnd() % 12) {
            case 0: s.mode = Mode(rnd() % 7); w.engine.setSettings(s, w.now); break;
            case 1: s.night = NightMode(rnd() % 3); s.nightFrom = rnd() % 1440; s.nightTo = rnd() % 1440;
                    w.engine.setSettings(s, w.now); break;
            case 2: w.engine.setDisplay(display = rnd() % 2, w.now); break;
            case 3: if (rnd() % 4 == 0) w.engine.setCharging(charging = rnd() % 2, w.now); break;
            case 4: if (rnd() % 8 == 0) w.engine.setRide(ride = rnd() % 2, w.now); break;
            case 5: if (rnd() % 4 == 0) w.engine.setWatched(watched = rnd() % 2, w.now); break;
            case 6: w.contact = rnd() % 3; break;
            case 7: w.answers = rnd() % 5; break;
            case 8: w.engine.silent(w.now); break;
            case 9: w.engine.step(w.now); break;
            case 10: w.quality = rnd() % 5; break;
            case 11: w.moving = rnd() % 2; break;
            }
            w.run(1000 * (1 + rnd() % 40));
            if (w.awake && !awakeSince)
                awakeSince = w.now;
            if (!w.awake)
                awakeSince = 0;
            if (awakeSince)
                REQUIRE(w.at - w.now <= Engine::kReading + 1000);
            const bool looked = watched && display;
            if (s.mode == Mode::Off && !looked)
                REQUIRE_FALSE(w.on);
            if (charging && !looked && !(ride && s.mode != Mode::Off))
                REQUIRE_FALSE(w.on);
            // somebody will wake it
            if (w.engine.recording() && !w.on)
                REQUIRE(w.at > 0);
            REQUIRE(w.on == w.engine.sensorOn());
        }
    }
}

TEST_CASE("who looked and let the display go off: no sensor without a need")
{
    World w;
    w.contact = false;
    w.mode(Mode::Every10);
    w.engine.setWatched(true, w.now);
    w.run(30000);
    CHECK(w.on);
    w.engine.setDisplay(false, w.now);
    CHECK_FALSE(w.on);
    w.led = 0;
    w.run(600000);
    CHECK(w.led <= 31000);
    w.engine.setDisplay(true, w.now);
    CHECK(w.on);
    w.mode(Mode::Off);
    w.engine.setDisplay(false, w.now);
    CHECK_FALSE(w.on);
}

TEST_CASE("a sensor that answers without a heart rate is like none at the wrist, with another reason")
{
    World w;
    w.warmup = 1 << 30;
    w.mode(Mode::Always);
    w.run(3600000);
    CHECK_FALSE(w.on);
    CHECK(w.last() == State::NoReading);
    CHECK(w.led <= 7 * 62000);
    World r;
    r.warmup = 1 << 30;
    r.mode(Mode::Every1);
    r.run(3600000);
    CHECK(r.last() == State::NoReading);
    CHECK(r.led <= 7 * 31000);
    r.warmup = 0;
    r.run(700000);
    CHECK(r.last() == State::Between);
}

TEST_CASE("a reading of the future is none")
{
    World w;
    w.mode(Mode::Always);
    w.engine.sample({ w.now + 100000, 60, High }, w.now);
    CHECK(w.stored.empty());
    w.run(5000);
    CHECK(w.stored.size() == 5);
}

TEST_CASE("the end of the night that moves nearer moves the alarm")
{
    World w;
    w.minuteOfDay = 1440 - int(w.now / 60000) % 1440 + 600; // 10:00
    Settings s;
    s.mode = Mode::Every10;
    s.nightFrom = 9 * 60;
    s.nightTo = 20 * 60;
    s.night = NightMode::Off;
    w.engine.setSettings(s, w.now);
    CHECK(w.at - w.now >= 9 * 3600000);
    s.nightTo = 11 * 60;
    w.engine.setSettings(s, w.now);
    CHECK(w.at - w.now <= 3600000 + 60000);
}
