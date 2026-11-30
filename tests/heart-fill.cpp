// SPDX-License-Identifier: GPL-3.0-or-later
// heart-fill FILE BOOT always|10min DAYS: made up days up to now, for pictures
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>

#include "store.h"

using namespace heart;

int main(int argc, char **argv)
{
    if (argc != 5)
        return 2;
    const bool always = !strcmp(argv[3], "always");
    const int64_t utc = time(nullptr) * 1000LL, length = atoll(argv[4]) * 86400000LL;
    Store s;
    if (!s.open(argv[1], argv[2], 1000))
        return 1;
    s.setClock(1000, utc - length, 0, true);
    std::mt19937 rnd(5);
    double drift = 0;
    State state = State::NotRunning;
    for (int64_t t = 1000; t <= length; t += 1000) {
        const double hour = std::fmod(double(utc - length + t) / 3600000, 24);
        const bool off = hour >= 6.2 && hour < 7.1, charging = hour >= 19 && hour < 19.8;
        const bool run = hour >= 16.5 && hour < 17.3, reading = always || t % 600000 < 9000;
        const State now = off ? State::OffWrist : charging ? State::Charging : reading ? State::Measuring : State::Between;
        if (now != state)
            s.setState(t, state = now);
        drift = drift * 0.995 + (int(rnd() % 200) - 100) / 260.0;
        const double base = hour < 6 ? 53 : 68 + 8 * std::sin((hour - 8) / 4);
        const double bpm = base + drift * 3 + (run ? 62 * std::sin((hour - 16.5) / 0.8 * M_PI) : 0);
        if (now == State::Measuring)
            s.add({ t, uint8_t(std::clamp(bpm, 42.0, 185.0)), uint8_t(rnd() % 12 ? High : Low) });
        if (t % 3600000 == 0)
            s.flush(t);
    }
    s.close(length);
    return 0;
}
