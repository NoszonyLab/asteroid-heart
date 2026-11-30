// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "stats.h"

using namespace heart;

namespace {
const int64_t kDay = 1796000400000 / 86400000 * 86400000;
using Points = std::vector<Store::Point>;

void run(Points &p, int64_t from, int64_t seconds, uint8_t bpm, uint8_t q = High)
{
    for (int64_t i = 0; i < seconds; i++)
        p.push_back({ kDay + (from + i) * 1000, bpm, q });
}
}

TEST_CASE("buckets: what is not usable does not count, a pause is a gap")
{
    Points p;
    run(p, 0, 120, 60);
    run(p, 120, 60, 200, Unreliable);
    run(p, 180, 60, 80);
    run(p, 240, 60, 100, NoContact);
    p.push_back({ kDay + 290000, 0, High });
    run(p, 300, 60, 90);
    const auto b = buckets(p, kDay, 60000, 10);
    REQUIRE(b.size() == 4);
    CHECK(b[0].index == 0);
    CHECK_FALSE(b[0].joined);
    CHECK(b[1].joined);
    CHECK(b[2].index == 3);
    CHECK_FALSE(b[2].joined);
    CHECK(b[3].index == 5);
    CHECK_FALSE(b[3].joined);
    CHECK(b[3].n == 60);
    CHECK(b[2].avg == doctest::Approx(80));
    CHECK(buckets(p, kDay, 0, 10).empty());
    CHECK(buckets({}, kDay, 1000, 10).empty());
    CHECK(buckets(p, kDay + 60000, 60000, 2).size() == 1);

    Points q;
    for (int i = 0; i < 10; i++)
        q.push_back({ kDay + i * 1000, uint8_t(50 + i), Low });
    const auto c = buckets(q, kDay, 10000, 1);
    REQUIRE(c.size() == 1);
    CHECK(c[0].min == 50);
    CHECK(c[0].max == 59);
    CHECK(c[0].avg == doctest::Approx(54.5));
}

TEST_CASE("readings every ten minutes are never joined, whatever the size of a column")
{
    Points p;
    for (int i = 0; i < 144; i++)
        run(p, i * 600, 10, 70);
    for (int64_t size : { 192000, 600000, 1800000 })
        for (const auto &b : buckets(p, kDay, size, int(86400000 / size) + 1))
            CHECK_FALSE(b.joined);
}

TEST_CASE("at rest")
{
    Points p;
    CHECK(resting(p) == 0);
    run(p, 0, 3 * 3600, 70);
    CHECK(resting(p) == 0); // not enough of a day
    run(p, 3 * 3600, 3600, 80);
    CHECK(resting(p) == 70);
    // nine minutes are not enough, ten are
    Points nine = p, ten = p;
    run(nine, 4 * 3600, 540, 50);
    run(ten, 4 * 3600, 600, 50);
    CHECK(resting(nine) > 50);
    CHECK(resting(ten) == 50);
    // not of bad readings
    Points bad = p;
    run(bad, 4 * 3600, 1200, 45, Low);
    CHECK(resting(bad) == 70);
}

TEST_CASE("at rest from single readings: three in a row")
{
    Points p;
    for (int i = 0; i < 60; i++)
        run(p, i * 600, 5, i == 10 ? 40 : i >= 30 && i < 33 ? 52 : 66);
    CHECK(resting(p) == 52);
    // not across a hole
    Points q;
    for (int i = 0; i < 30; i++)
        run(q, i * 1200, 5, i == 7 || i == 8 || i == 9 ? 50 : 66);
    CHECK(resting(q) == 0);
}

TEST_CASE("summary")
{
    Points p;
    run(p, 0, 100, 60);
    run(p, 100, 100, 90);
    run(p, 200, 100, 30, Unreliable);
    const std::vector<Store::Span> spans = { { 0, 1000, State::Measuring }, { 1000, 4000, State::Between },
                                             { 4000, 9000, State::OffWrist } };
    const Summary s = summary(p, spans);
    CHECK(s.min == 60);
    CHECK(s.max == 90);
    CHECK(s.avg == 75);
    CHECK(s.resting == 0);
    CHECK(s.worn == 4000);
    CHECK(s.measured == 1000);
    const Summary none = summary({}, {});
    CHECK(none.n == 0);
    CHECK(none.min == 0);
}
