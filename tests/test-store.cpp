// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <sqlite3.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>

#include "store.h"

using namespace heart;

namespace {

const int64_t kUtc = 1796000000000; // at boot time 0

struct Dir {
    std::string path;
    Dir()
    {
        char t[] = "/tmp/heart-XXXXXX";
        path = mkdtemp(t);
    }
    ~Dir() { std::filesystem::remove_all(path); }
    std::string file() const { return path + "/heart.db"; }
};

Sample sample(int64_t s, uint8_t bpm = 60, uint8_t q = High)
{
    return { s * 1000, bpm, q };
}

int64_t scalar(const std::string &file, const char *sql)
{
    sqlite3 *db;
    sqlite3_stmt *s;
    REQUIRE(sqlite3_open(file.c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_prepare_v2(db, sql, -1, &s, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(s) == SQLITE_ROW);
    const int64_t v = sqlite3_column_int64(s, 0);
    sqlite3_finalize(s);
    sqlite3_close(db);
    return v;
}

} // namespace

TEST_CASE("what is written is read, in the time of the day")
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "a", 1000));
    s.setClock(1000, kUtc + 1000, 60, true);
    s.setState(1000, State::Measuring);
    for (int i = 2; i < 1000; i++)
        s.add(sample(i, uint8_t(40 + i % 100), uint8_t(i % 5)));
    auto check = [&] {
        const auto p = s.points(kUtc, kUtc + 2000000);
        REQUIRE(p.size() == 998);
        for (size_t i = 0; i < p.size(); i++) {
            CHECK(p[i].utc == kUtc + int64_t(i + 2) * 1000);
            CHECK(p[i].bpm == 40 + (i + 2) % 100);
            CHECK(p[i].quality == (i + 2) % 5);
        }
    };
    check(); // before it is written
    REQUIRE(s.flush(1000000));
    check();
    CHECK(s.points(kUtc + 100000, kUtc + 110000).size() == 10);
    CHECK(s.points(kUtc + 700000, kUtc + 700001).size() == 1);
    const auto spans = s.spans(kUtc, kUtc + 2000000);
    REQUIRE(spans.size() == 2);
    CHECK(spans[0].state == State::NotRunning);
    CHECK(spans[1].state == State::Measuring);
    CHECK(spans[1].to == kUtc + 1000000);
    const std::string series = s.series();
    CHECK(series.size() == 32);
    s.close(1000000);
    REQUIRE(s.open(d.file(), "a", 1000500));
    CHECK(s.series() == series);
    check();
    struct stat st;
    REQUIRE(stat(d.file().c_str(), &st) == 0);
    CHECK((st.st_mode & 0777) == 0600);
    CHECK(scalar(d.file(), "SELECT count(*) FROM chunk") == 4);
}

TEST_CASE("the same reading twice, and one of earlier, are taken once; after a restart, too")
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "a", 0));
    s.setClock(0, kUtc, 0, true);
    for (int i = 1; i < 10; i++)
        for (int k = 0; k < 2; k++)
            s.add(sample(i));
    s.add(sample(3));
    s.flush(10000);
    CHECK(s.points(kUtc, kUtc + 100000).size() == 9);
    s.close(10000);
    REQUIRE(s.open(d.file(), "a", 11000));
    for (int i = 1; i < 12; i++)
        s.add(sample(i));
    s.flush(12000);
    CHECK(s.points(kUtc, kUtc + 100000).size() == 11);
}

TEST_CASE("setting the clock moves no reading")
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "a", 0));
    // not set after the boot, set a minute later: what came before is put right
    s.setClock(0, 1000, 0, false);
    for (int i = 1; i <= 60; i++)
        s.add(sample(i));
    s.flush(60000);
    CHECK(s.points(0, kUtc * 2).empty());
    CHECK_FALSE(s.first());
    s.setClock(60500, kUtc + 60500, 60, true);
    for (int i = 61; i <= 120; i++)
        s.add(sample(i));
    s.flush(120000);
    auto p = s.points(kUtc, kUtc + 1000000);
    REQUIRE(p.size() == 120);
    CHECK(p.front().utc == kUtc + 1000);
    // an hour forward, and two back: the readings keep the clock of their time
    s.setClock(120500, kUtc + 3600000 + 120500, 60, true);
    for (int i = 121; i <= 180; i++)
        s.add(sample(i));
    s.setClock(180500, kUtc - 3600000 + 180500, 60, true);
    for (int i = 181; i <= 240; i++)
        s.add(sample(i));
    s.flush(240000);
    CHECK(s.points(kUtc, kUtc + 1000000).size() == 120);
    CHECK(s.points(kUtc + 3600000, kUtc + 3600000 + 1000000).size() == 60);
    CHECK(s.points(kUtc - 3600000, kUtc - 3600000 + 1000000).size() == 60);
    CHECK(s.points(0, kUtc * 2).size() == 240);
    s.close(240000);
    // another boot
    REQUIRE(s.open(d.file(), "b", 5000));
    s.setClock(5000, kUtc + 86400000, 60, true);
    for (int i = 6; i <= 65; i++)
        s.add(sample(i));
    s.flush(66000);
    CHECK(s.points(kUtc + 86400000, kUtc + 2 * 86400000).size() == 60);
    CHECK(s.points(0, kUtc * 2).size() == 300);
}

TEST_CASE("every second since the start has one reason")
{
    Dir d;
    std::mt19937 rnd(3);
    int64_t now = 0;
    {
        Store s;
        REQUIRE(s.open(d.file(), "a", now));
        s.setClock(0, kUtc, 0, true);
        s.setState(now, State::Off);
        s.close(now);
    }
    for (int i = 0; i < 100; i++) {
        Store s;
        now += rnd() % 100000;
        REQUIRE(s.open(d.file(), "a", now));
        for (int k = rnd() % 5; k >= 0; k--) {
            s.setState(now, State(rnd() % 7));
            now += rnd() % 100000;
            if (rnd() % 2)
                s.flush(now);
        }
        if (rnd() % 2)
            s.close(now); // else it is killed
    }
    Store s;
    REQUIRE(s.open(d.file(), "a", now));
    const auto spans = s.spans(0, kUtc * 2);
    REQUIRE_FALSE(spans.empty());
    CHECK(spans.front().from <= kUtc);
    for (size_t i = 1; i < spans.size(); i++)
        CHECK(spans[i].from == spans[i - 1].to);
    CHECK(spans.back().to == kUtc + now);
}

TEST_CASE("a damaged file is kept beside a new one")
{
    Dir d;
    for (int i = 1; i <= 2; i++) {
        std::ofstream(d.file(), std::ios::trunc) << "this is not a database, and it is long enough to be seen as such"
                                                 << std::string(5000, 'x');
        Store s;
        REQUIRE(s.open(d.file(), "a", 0));
        s.setClock(0, kUtc, 0, true);
        s.add(sample(1));
        CHECK(s.flush(2000));
        CHECK(std::filesystem::exists(d.file() + ".damaged-" + std::to_string(i)));
        s.close(2000);
        std::filesystem::remove(d.file() + "-wal");
        std::filesystem::remove(d.file() + "-shm");
    }
    // in the middle of a real one
    {
        Store s;
        REQUIRE(s.open(d.file() + "2", "a", 0));
        s.setClock(0, kUtc, 0, true);
        for (int i = 1; i < 20000; i++) {
            s.add(sample(i));
            if (i % 1000 == 0)
                s.flush(i * 1000);
        }
        s.close(20000000);
    }
    {
        std::fstream f(d.file() + "2", std::ios::in | std::ios::out | std::ios::binary);
        f.seekp(4096);
        f << std::string(8192, '\x55');
    }
    Store s;
    REQUIRE(s.open(d.file() + "2", "a", 0));
    CHECK(std::filesystem::exists(d.file() + "2.damaged-1"));
}

TEST_CASE("without a place to write there is no storage, and no crash")
{
    Store s;
    CHECK_FALSE(s.open("/nonexistent/heart.db", "a", 0));
    CHECK_FALSE(s.error().empty());
    s.setClock(0, kUtc, 0, true);
    s.setState(0, State::Off);
    s.add(sample(1));
    CHECK_FALSE(s.flush(1000));
    CHECK_FALSE(s.remove(0, kUtc * 2, 1000));
    CHECK_FALSE(s.removeAll(1000));
    CHECK(s.points(0, 1).empty());
    CHECK(s.spans(0, kUtc * 2).empty());
    s.close(1000);
}

TEST_CASE("deleting with any times")
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "a", 0));
    s.setClock(0, kUtc, 0, true);
    s.setState(0, State::Measuring);
    for (int i = 1; i <= 100; i++)
        s.add(sample(i));
    s.flush(100000);
    CHECK_FALSE(s.remove(5, 5, 100000));
    CHECK_FALSE(s.remove(INT64_MAX, INT64_MIN, 100000));
    CHECK(s.points(0, kUtc * 2).size() == 100);
    CHECK(s.remove(INT64_MIN, INT64_MAX, 100000));
    CHECK(s.points(0, kUtc * 2).empty());
    s.close(101000);
    CHECK(scalar(d.file(), "SELECT count(*) FROM span WHERE t1 > 101000 OR t0 < 0") == 0);
    REQUIRE(s.open(d.file(), "a", 200000));
    CHECK(s.spans(0, kUtc * 2).back().state == State::NotRunning);
}

TEST_CASE("old readings, those without a time, and damaged files go")
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "unset", 0));
    s.setClock(0, 5000, 0, false);
    s.setState(0, State::Measuring);
    for (int i = 1; i <= 100; i++)
        s.add(sample(i));
    s.close(100000);
    REQUIRE(s.open(d.file(), "a", 0));
    s.setClock(0, kUtc, 0, true);
    for (int i = 1; i <= 2000; i++)
        s.add(sample(i));
    s.flush(2000000);
    std::ofstream(d.file() + ".damaged-3") << "x";
    REQUIRE(s.prune(kUtc + 1000000, 2000000));
    CHECK(std::filesystem::exists(d.file() + ".damaged-3")); // it is of now
    CHECK(s.points(0, kUtc * 2).size() == 1001);
    s.close(2000000);
    CHECK(scalar(d.file(), "SELECT count(*) FROM chunk WHERE boot = 1") == 0);
    CHECK(scalar(d.file(), "SELECT count(*) FROM span WHERE boot = 1") == 0);
    REQUIRE(s.open(d.file(), "a", 2000000));
    REQUIRE(s.removeAll(2000000));
    CHECK_FALSE(std::filesystem::exists(d.file() + ".damaged-3"));
}

// Run with a small file system in HEART_SMALL
TEST_CASE("a full disk" * doctest::skip(!getenv("HEART_SMALL")))
{
    const std::string dir = std::string(getenv("HEART_SMALL"));
    const std::string file = dir + "/heart.db";
    Store s;
    REQUIRE(s.open(file, "a", 0));
    s.setClock(0, kUtc, 0, true);
    s.setState(0, State::Measuring);
    for (int i = 1; i <= 100; i++)
        s.add(sample(i));
    REQUIRE(s.flush(100000));
    system(("dd if=/dev/zero of=" + dir + "/fill bs=4k 2>/dev/null").c_str());
    bool failed = false;
    int64_t t = 101;
    for (; t <= 30000; t++) {
        s.add(sample(t));
        if (t % 60 == 0 && !s.flush(t * 1000))
            failed = true;
    }
    CHECK(failed);
    CHECK_FALSE(s.error().empty());
    REQUIRE(unlink((dir + "/fill").c_str()) == 0);
    CHECK(s.flush(t * 1000));
    CHECK(s.error().empty());
    const auto p = s.points(kUtc, kUtc * 2);
    CHECK(p.size() >= Store::kPending);
    for (size_t i = 1; i < p.size(); i++)
        REQUIRE(p[i].utc > p[i - 1].utc);
    bool told = false;
    for (const auto &x : s.spans(kUtc, kUtc * 2))
        told |= x.state == State::NoSpace;
    CHECK(told);
    s.close(t * 1000);
}

TEST_CASE("opening again and again without room leaks nothing" * doctest::skip(!getenv("HEART_SMALL")))
{
    const std::string dir = std::string(getenv("HEART_SMALL"));
    for (int free : { 16, 32, 40 }) {
        const std::string file = dir + "/leak.db";
        system(("rm -f " + dir + "/*; dd if=/dev/zero of=" + dir + "/fill bs=1k count=" + std::to_string(600 - free)
                + " 2>/dev/null").c_str());
        auto handles = [] { return std::distance(std::filesystem::directory_iterator("/proc/self/fd"), {}); };
        Store s;
        s.open(file, "a", 0);
        const auto before = handles();
        for (int i = 0; i < 20; i++)
            s.open(file, "a", 0);
        CHECK(handles() <= before + 3);
    }
}

TEST_CASE("killed at any time: what was written stays")
{
    Dir d;
    std::mt19937 rnd(11);
    int64_t t = 0;
    size_t flushed = 0;
    for (int i = 0; i < 30; i++) {
        Store s;
        REQUIRE(s.open(d.file(), "a", t * 1000));
        s.setClock(t * 1000, kUtc + t * 1000, 0, true);
        s.setState(t * 1000, State::Measuring);
        for (int k = rnd() % 400; k >= 0; k--)
            s.add(sample(++t));
        REQUIRE(s.flush(t * 1000));
        flushed += 0;
        const size_t written = s.points(0, kUtc * 2).size();
        for (int k = rnd() % 60; k >= 0; k--)
            s.add(sample(++t));
        flushed = written;
        // and the destructor is a kill: nothing is written any more
    }
    Store s;
    REQUIRE(s.open(d.file(), "a", t * 1000));
    CHECK(s.points(0, kUtc * 2).size() == flushed);
}

TEST_CASE("deleting")
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "a", 0));
    s.setClock(0, kUtc, 0, true);
    s.setState(0, State::Measuring);
    for (int i = 1; i <= 2000; i++)
        s.add(sample(i, 77));
    s.flush(2000000);
    const int64_t ids = scalar(d.file(), "SELECT max(id) FROM chunk");
    REQUIRE(s.remove(kUtc + 500000, kUtc + 1000000, 2000000));
    const auto p = s.points(0, kUtc * 2);
    CHECK(p.size() == 1500);
    for (const auto &x : p)
        CHECK((x.utc < kUtc + 500000 || x.utc >= kUtc + 1000000));
    CHECK(scalar(d.file(), "SELECT max(id) FROM chunk") > ids);
    for (const auto &x : s.spans(0, kUtc * 2))
        CHECK((x.to <= kUtc + 500000 || x.from >= kUtc + 1000000));
    // it goes on
    for (int i = 2001; i <= 2100; i++)
        s.add(sample(i, 78));
    REQUIRE(s.flush(2100000));
    CHECK(s.points(0, kUtc * 2).size() == 1600);

    const std::string series = s.series();
    REQUIRE(s.removeAll(2100000));
    CHECK(s.points(0, kUtc * 2).empty());
    s.add(sample(2200, 79));
    s.flush(2200000);
    CHECK(s.points(0, kUtc * 2).size() == 1);
    s.close(2200000);
    CHECK(scalar(d.file(), "SELECT count(*) FROM chunk") == 1);
    // not in the free pages either
    std::ifstream f(d.file(), std::ios::binary);
    const std::string all((std::istreambuf_iterator<char>(f)), {});
    size_t n = 0;
    for (size_t i = 0; i + 1 < all.size(); i++)
        n += all[i] == 77 && all[i + 1] == High;
    CHECK(n < 3);
}

TEST_CASE("thirty days at one a second" * doctest::skip(!getenv("HEART_SLOW")))
{
    Dir d;
    Store s;
    REQUIRE(s.open(d.file(), "a", 0));
    s.setClock(0, kUtc, 0, true);
    for (int64_t i = 1; i <= 30 * 86400; i++) {
        s.add(sample(i, uint8_t(50 + i % 60)));
        if (i % 3600 == 0)
            s.flush(i * 1000);
    }
    s.flush(30 * 86400000LL);
    CHECK(s.points(kUtc + 10 * 86400000LL, kUtc + 11 * 86400000LL).size() == 86400);
    s.close(30 * 86400000LL);
    const auto size = std::filesystem::file_size(d.file());
    MESSAGE("bytes: " << size);
    CHECK(size < 14u << 20);
}
