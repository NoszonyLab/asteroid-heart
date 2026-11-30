// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "types.h"

struct sqlite3;

namespace heart {

// Readings and the reasons for their absence, in SQLite. Times in it are of the
// boot they were taken in; a table of clocks says what time of the day that was.
class Store
{
public:
    struct Point {
        int64_t utc;
        uint8_t bpm, quality;
    };
    struct Span {
        int64_t from, to; // utc
        State state;
    };

    Store();
    ~Store();
    Store(const Store &) = delete;

    // A file that is damaged is moved away and kept. False: there is no storage.
    bool open(const std::string &file, const std::string &boot, int64_t now);
    void close(int64_t now);
    const std::string &error() const { return m_error; }
    const std::string &series() const { return m_series; }

    // The clock of the day, at `now`. Not good: it was not set yet
    bool setClock(int64_t now, int64_t utc, int tzMinutes, bool good);
    void setState(int64_t now, State state);
    void add(const Sample &sample);
    // Writes what came since the last time. False: it could not, and keeps it, up to a limit
    bool flush(int64_t now);

    std::vector<Point> points(int64_t from, int64_t to) const;
    std::vector<Span> spans(int64_t from, int64_t to) const;
    std::optional<int64_t> first() const;

    bool remove(int64_t from, int64_t to, int64_t now);
    bool removeAll(int64_t now);
    // What is older, and what never got a time of the day, and damaged files of before
    bool prune(int64_t before, int64_t now);

    std::optional<int64_t> utc(int64_t boot, int64_t t) const;

    static constexpr int64_t kChunk = 300000;
    static constexpr size_t kPending = 7200;

private:
    struct Clock {
        int64_t at, offset;
        bool good;
    };
    struct Statement;

    bool exec(const char *sql) const;
    Statement prepare(const char *sql) const;
    bool create();
    bool write(int64_t now);
    void fail();
    void removeDamaged(int64_t before) const;

    sqlite3 *m_db = nullptr;
    std::string m_file, m_error, m_series;
    int64_t m_boot = 0;
    std::map<int64_t, std::vector<Clock>> m_clocks;

    std::vector<Sample> m_pending;
    int64_t m_last = 0; // sample, of this boot
    int64_t m_chunk = 0, m_chunkStart = 0; // the open one
    std::vector<uint8_t> m_data;

    State m_state = State::NotRunning;
    int64_t m_span = 0; // the open one
    std::vector<std::pair<int64_t, State>> m_pendingStates;
    int64_t m_lostFrom = 0;
};

} // namespace heart
