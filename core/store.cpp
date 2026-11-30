// SPDX-License-Identifier: GPL-3.0-or-later
#include "store.h"

#include <sqlite3.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <random>

namespace heart {

// A prepared statement; false everywhere after the first error
struct Store::Statement {
    sqlite3_stmt *s = nullptr;
    int n = 0;

    Statement(sqlite3 *db, const char *sql)
    {
        if (sqlite3_prepare_v2(db, sql, -1, &s, nullptr) != SQLITE_OK)
            s = nullptr;
    }
    Statement(Statement &&o) : s(o.s), n(o.n) { o.s = nullptr; }
    ~Statement() { sqlite3_finalize(s); }

    Statement &arg(int64_t v)
    {
        if (s)
            sqlite3_bind_int64(s, ++n, v);
        return *this;
    }
    Statement &arg(const std::string &v)
    {
        if (s)
            sqlite3_bind_text(s, ++n, v.data(), int(v.size()), SQLITE_TRANSIENT);
        return *this;
    }
    Statement &arg(const std::vector<uint8_t> &v)
    {
        if (s)
            sqlite3_bind_blob(s, ++n, v.empty() ? reinterpret_cast<const uint8_t *>("") : v.data(), int(v.size()),
                              SQLITE_TRANSIENT);
        return *this;
    }
    bool row() { return s && sqlite3_step(s) == SQLITE_ROW; }
    bool run() { return s && sqlite3_step(s) == SQLITE_DONE; }
    int64_t i(int c) { return sqlite3_column_int64(s, c); }
    std::string text(int c)
    {
        const auto *t = reinterpret_cast<const char *>(sqlite3_column_text(s, c));
        return t ? t : "";
    }
    std::vector<uint8_t> blob(int c)
    {
        const auto *p = static_cast<const uint8_t *>(sqlite3_column_blob(s, c));
        return p ? std::vector<uint8_t>(p, p + sqlite3_column_bytes(s, c)) : std::vector<uint8_t>();
    }
};

Store::Store() = default;

Store::~Store()
{
    sqlite3_close(m_db);
}

bool Store::exec(const char *sql) const
{
    return sqlite3_exec(m_db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

Store::Statement Store::prepare(const char *sql) const
{
    return Statement(m_db, sql);
}

void Store::fail()
{
    m_error = m_db ? sqlite3_errmsg(m_db) : "no database";
}

// 1 is the version of these tables
bool Store::create()
{
    return exec("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA secure_delete=ON;"
                "PRAGMA journal_size_limit=1048576; BEGIN IMMEDIATE;"
                "CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT) WITHOUT ROWID;"
                "CREATE TABLE IF NOT EXISTS boot (id INTEGER PRIMARY KEY AUTOINCREMENT, uuid TEXT UNIQUE);"
                "CREATE TABLE IF NOT EXISTS clock (id INTEGER PRIMARY KEY AUTOINCREMENT, boot INTEGER, at INTEGER,"
                "  offset INTEGER, tz INTEGER, good INTEGER);"
                "CREATE TABLE IF NOT EXISTS chunk (id INTEGER PRIMARY KEY AUTOINCREMENT, boot INTEGER, t0 INTEGER,"
                "  kind INTEGER, closed INTEGER, data BLOB);"
                "CREATE INDEX IF NOT EXISTS chunk_time ON chunk (boot, t0);"
                "CREATE TABLE IF NOT EXISTS span (id INTEGER PRIMARY KEY AUTOINCREMENT, boot INTEGER, t0 INTEGER,"
                "  t1 INTEGER, state INTEGER, closed INTEGER);"
                "CREATE INDEX IF NOT EXISTS span_time ON span (boot, t0);"
                "INSERT OR IGNORE INTO meta VALUES ('version', '1');"
                "COMMIT;");
}

bool Store::open(const std::string &file, const std::string &boot, int64_t now)
{
    sqlite3_close(m_db);
    m_db = nullptr;
    m_file = file;
    m_series.clear();
    m_error.clear();
    m_boot = m_last = m_lostFrom = 0;
    m_chunk = m_chunkStart = m_span = 0;
    m_data.clear();
    m_pending.clear();
    m_pendingStates.clear();
    m_state = State::NotRunning;
    auto attempt = [this, &file]() -> int {
        if (sqlite3_open_v2(file.c_str(), &m_db,
                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOFOLLOW, nullptr) != SQLITE_OK)
            return sqlite3_errcode(m_db);
        sqlite3_busy_timeout(m_db, 2000);
        chmod(file.c_str(), 0600);
        {
            Statement check(m_db, "PRAGMA quick_check(1)");
            if (!check.row())
                return sqlite3_errcode(m_db);
            if (check.text(0) != "ok")
                return SQLITE_CORRUPT;
        }
        if (!create())
            return sqlite3_errcode(m_db);
        return SQLITE_OK;
    };
    int rc = attempt();
    if (rc == SQLITE_CORRUPT || rc == SQLITE_NOTADB) {
        sqlite3_close(m_db);
        m_db = nullptr;
        // Its log goes with it: it belongs to no other file
        for (int i = 1; i < 100; i++) {
            const std::string to = file + ".damaged-" + std::to_string(i);
            struct stat st;
            if (stat(to.c_str(), &st) == 0)
                continue;
            rename(file.c_str(), to.c_str());
            rename((file + "-wal").c_str(), (to + "-wal").c_str());
            ::remove((file + "-shm").c_str());
            break;
        }
        rc = attempt();
    }
    if (rc != SQLITE_OK) {
        fail();
        sqlite3_close(m_db);
        m_db = nullptr;
        return false;
    }

    if (Statement s = prepare("SELECT value FROM meta WHERE key = 'series'"); s.row())
        m_series = s.text(0);
    if (m_series.empty()) {
        std::random_device r;
        char id[33];
        snprintf(id, sizeof id, "%08x%08x%08x%08x", r(), r(), r(), r());
        m_series = id;
        prepare("INSERT OR REPLACE INTO meta VALUES ('series', ?)").arg(m_series).run();
    }
    prepare("INSERT OR IGNORE INTO boot (uuid) VALUES (?)").arg(boot).run();
    if (Statement s = std::move(prepare("SELECT id FROM boot WHERE uuid = ?").arg(boot)); s.row())
        m_boot = s.i(0);
    if (!m_boot) {
        fail();
        sqlite3_close(m_db);
        m_db = nullptr;
        return false;
    }
    exec("UPDATE chunk SET closed = 1 WHERE closed = 0; UPDATE span SET closed = 1 WHERE closed = 0;");

    m_clocks.clear();
    for (Statement s = prepare("SELECT boot, at, offset, good FROM clock ORDER BY boot, at, id"); s.row();)
        m_clocks[s.i(0)].push_back({ s.i(1), s.i(2), s.i(3) != 0 });

    if (Statement s = std::move(prepare("SELECT t0, data FROM chunk WHERE boot = ? ORDER BY t0 DESC LIMIT 1").arg(m_boot)); s.row()) {
        const auto d = s.blob(1);
        m_last = s.i(0) + (d.size() >= 4 ? (d[d.size() - 4] | d[d.size() - 3] << 8) * 1000LL + 999 : 0);
        m_last = std::min(m_last, now);
    }
    // Nobody measured from the end of the last span to now
    int64_t end = 0;
    if (Statement s = std::move(prepare("SELECT max(t1) FROM span WHERE boot = ?").arg(m_boot)); s.row())
        end = s.i(0);
    if (end < now)
        prepare("INSERT INTO span (boot, t0, t1, state, closed) VALUES (?,?,?,?,1)")
            .arg(m_boot).arg(end).arg(now).arg(int64_t(State::NotRunning)).run();
    return true;
}

void Store::close(int64_t now)
{
    if (!m_db)
        return;
    flush(now);
    exec("UPDATE chunk SET closed = 1 WHERE closed = 0; UPDATE span SET closed = 1 WHERE closed = 0;");
    sqlite3_close(m_db);
    m_db = nullptr;
}

bool Store::setClock(int64_t now, int64_t utc, int tz, bool good)
{
    if (!m_db)
        return false;
    const int64_t offset = utc - now;
    if (!prepare("INSERT INTO clock (boot, at, offset, tz, good) VALUES (?,?,?,?,?)")
             .arg(m_boot).arg(now).arg(offset).arg(tz).arg(good).run())
        return false;
    m_clocks[m_boot].push_back({ now, offset, good });
    return true;
}

std::optional<int64_t> Store::utc(int64_t boot, int64_t t) const
{
    const auto it = m_clocks.find(boot);
    if (it == m_clocks.end())
        return {};
    const Clock *before = nullptr, *first = nullptr;
    for (const Clock &c : it->second) {
        if (!c.good)
            continue;
        if (!first)
            first = &c;
        if (c.at <= t)
            before = &c;
    }
    if (!before)
        before = first;
    if (!before)
        return {};
    return t + before->offset;
}

void Store::setState(int64_t now, State state)
{
    if (!m_db || (state == m_state && m_span))
        return;
    m_pendingStates.emplace_back(now, state);
    m_state = state;
}

void Store::add(const Sample &s)
{
    const int64_t last = m_pending.empty() ? m_last : m_pending.back().t;
    if (!m_db || s.t <= last || s.t <= 0)
        return;
    if (m_pending.size() >= kPending) {
        if (!m_lostFrom)
            m_lostFrom = s.t;
        return;
    }
    m_pending.push_back(s);
}

bool Store::write(int64_t now)
{
    struct {
        int64_t chunk, chunkStart, span;
        std::vector<uint8_t> data;
        int64_t last;
    } was{ m_chunk, m_chunkStart, m_span, m_data, m_last };
    auto back = [&] {
        fail();
        exec("ROLLBACK");
        m_chunk = was.chunk;
        m_chunkStart = was.chunkStart;
        m_span = was.span;
        m_data = was.data;
        m_last = was.last;
        return false;
    };
    if (!exec("BEGIN IMMEDIATE")) {
        fail();
        return false;
    }

    auto put = [this](bool closed) {
        if (m_chunk)
            return prepare("UPDATE chunk SET data = ?, closed = ? WHERE id = ?").arg(m_data).arg(closed).arg(m_chunk).run();
        if (!prepare("INSERT INTO chunk (boot, t0, kind, closed, data) VALUES (?,?,1,?,?)")
                 .arg(m_boot).arg(m_chunkStart).arg(closed).arg(m_data).run())
            return false;
        m_chunk = sqlite3_last_insert_rowid(m_db);
        return true;
    };
    for (const Sample &s : m_pending) {
        if ((m_chunk || !m_data.empty()) && s.t - m_chunkStart >= kChunk) {
            if (!put(true))
                return back();
            m_chunk = 0;
            m_data.clear();
        }
        if (!m_chunk && m_data.empty())
            m_chunkStart = s.t;
        const int64_t second = (s.t - m_chunkStart) / 1000;
        m_data.insert(m_data.end(), { uint8_t(second), uint8_t(second >> 8), s.bpm, s.quality });
        m_last = s.t;
    }
    if (!m_pending.empty() && !put(false))
        return back();

    auto span = [this](int64_t to, bool closed) {
        if (m_span)
            return prepare("UPDATE span SET t1 = ?, closed = ? WHERE id = ?").arg(to).arg(closed).arg(m_span).run();
        return true;
    };
    for (const auto &[t, state] : m_pendingStates) {
        if (!span(t, true))
            return back();
        if (!prepare("INSERT INTO span (boot, t0, t1, state, closed) VALUES (?,?,?,?,0)")
                 .arg(m_boot).arg(t).arg(t).arg(int64_t(state)).run())
            return back();
        m_span = sqlite3_last_insert_rowid(m_db);
    }
    if (!span(now, false))
        return back();
    if (m_lostFrom
        && !prepare("INSERT INTO span (boot, t0, t1, state, closed) VALUES (?,?,?,?,1)")
                .arg(m_boot).arg(m_lostFrom).arg(now).arg(int64_t(State::NoSpace)).run())
        return back();
    if (!exec("COMMIT"))
        return back();
    m_pending.clear();
    m_pendingStates.clear();
    m_lostFrom = 0;
    return true;
}

bool Store::flush(int64_t now)
{
    if (!m_db)
        return false;
    if (!write(now))
        return false;
    m_error.clear();
    return true;
}

std::vector<Store::Point> Store::points(int64_t from, int64_t to) const
{
    std::vector<Point> out;
    auto unpack = [&](int64_t boot, int64_t t0, const std::vector<uint8_t> &d) {
        for (size_t i = 0; i + 4 <= d.size(); i += 4) {
            const auto u = utc(boot, t0 + (d[i] | d[i + 1] << 8) * 1000LL);
            if (u && *u >= from && *u < to)
                out.push_back({ *u, d[i + 2], d[i + 3] });
        }
    };
    for (const auto &[boot, clocks] : m_clocks) {
        // Any of the clocks may be the one of a chunk
        int64_t a = INT64_MAX, b = INT64_MIN;
        for (const Clock &c : clocks) {
            if (!c.good)
                continue;
            a = std::min(a, from - c.offset - kChunk - 1000);
            b = std::max(b, to - c.offset);
        }
        for (Statement s = std::move(prepare("SELECT t0, data FROM chunk WHERE boot = ? AND t0 >= ? AND t0 < ? AND kind = 1")
                               .arg(boot).arg(a).arg(b));
             s.row();)
            unpack(boot, s.i(0), s.blob(1));
    }
    for (const Sample &s : m_pending) {
        const auto u = utc(m_boot, s.t);
        if (u && *u >= from && *u < to)
            out.push_back({ *u, s.bpm, s.quality });
    }
    std::stable_sort(out.begin(), out.end(), [](const Point &a, const Point &b) { return a.utc < b.utc; });
    return out;
}

std::vector<Store::Span> Store::spans(int64_t from, int64_t to) const
{
    std::vector<Span> out;
    for (Statement s = prepare("SELECT boot, t0, t1, state FROM span WHERE t1 > t0"); s.row();) {
        const auto a = utc(s.i(0), s.i(1)), b = utc(s.i(0), s.i(2));
        if (a && b && *b > from && *a < to && *b > *a)
            out.push_back({ std::max(*a, from), std::min(*b, to), State(s.i(3)) });
    }
    std::stable_sort(out.begin(), out.end(), [](const Span &a, const Span &b) { return a.from < b.from; });
    return out;
}

std::optional<int64_t> Store::first() const
{
    std::optional<int64_t> least;
    for (Statement s = prepare("SELECT boot, min(t0) FROM chunk GROUP BY boot"); s.row();) {
        const auto u = utc(s.i(0), s.i(1));
        if (u && (!least || *u < *least))
            least = u;
    }
    return least;
}

// A chunk does not change once it is closed: what is left of one is a new one
bool Store::remove(int64_t from, int64_t to, int64_t now)
{
    // Times that can be reckoned with
    from = std::max<int64_t>(from, 0);
    to = std::min<int64_t>(to, 1LL << 50);
    if (from >= to)
        return false;
    flush(now); // on a full disk there are pending ones
    std::erase_if(m_pending, [&](const Sample &s) {
        const auto u = utc(m_boot, s.t);
        return u && *u >= from && *u < to;
    });
    if (!m_db || !exec("BEGIN IMMEDIATE")) {
        fail();
        return false;
    }
    bool ok = true;
    struct Row {
        int64_t id, boot, t0;
        std::vector<uint8_t> data;
    };
    std::vector<Row> rows;
    for (Statement s = prepare("SELECT id, boot, t0, data FROM chunk"); s.row();) {
        const auto u = utc(s.i(1), s.i(2));
        if (u && *u < to && *u + kChunk + 1000 > from)
            rows.push_back({ s.i(0), s.i(1), s.i(2), s.blob(3) });
    }
    for (const Row &r : rows) {
        std::vector<uint8_t> left;
        for (size_t i = 0; i + 4 <= r.data.size(); i += 4) {
            const auto u = utc(r.boot, r.t0 + (r.data[i] | r.data[i + 1] << 8) * 1000LL);
            if (!u || *u < from || *u >= to)
                left.insert(left.end(), r.data.begin() + i, r.data.begin() + i + 4);
        }
        if (left.size() == r.data.size())
            continue;
        ok = ok && prepare("DELETE FROM chunk WHERE id = ?").arg(r.id).run();
        if (!left.empty())
            ok = ok && prepare("INSERT INTO chunk (boot, t0, kind, closed, data) VALUES (?,?,1,1,?)")
                           .arg(r.boot).arg(r.t0).arg(left).run();
    }
    struct Piece {
        int64_t id, boot, t0, t1, state, a, b;
    };
    std::vector<Piece> pieces;
    for (Statement s = prepare("SELECT id, boot, t0, t1, state FROM span"); s.row();) {
        const auto a = utc(s.i(1), s.i(2)), b = utc(s.i(1), s.i(3));
        if (a && b && *a < to && *b > from)
            pieces.push_back({ s.i(0), s.i(1), s.i(2), s.i(3), s.i(4), *a, *b });
    }
    for (const Piece &p : pieces) {
        ok = ok && prepare("DELETE FROM span WHERE id = ?").arg(p.id).run();
        auto keep = [&](int64_t t0, int64_t t1) {
            if (t1 > t0)
                ok = ok && prepare("INSERT INTO span (boot, t0, t1, state, closed) VALUES (?,?,?,?,1)")
                               .arg(p.boot).arg(t0).arg(t1).arg(p.state).run();
        };
        keep(p.t0, p.t0 + (from - p.a));
        keep(p.t1 - (p.b - to), p.t1);
    }
    if (!ok || !exec("COMMIT")) {
        fail();
        exec("ROLLBACK");
        return false;
    }
    // The open ones may have been among them
    m_chunk = m_span = 0;
    m_data.clear();
    if (m_state != State::NotRunning)
        m_pendingStates.emplace_back(now, m_state);
    exec("PRAGMA wal_checkpoint(TRUNCATE)");
    return true;
}

void Store::removeDamaged(int64_t before) const
{
    for (int i = 1; i < 100; i++) {
        const std::string file = m_file + ".damaged-" + std::to_string(i);
        struct stat st;
        if (stat(file.c_str(), &st) == 0 && st.st_mtime * 1000LL < before) {
            ::remove(file.c_str());
            ::remove((file + "-wal").c_str());
        }
    }
}

bool Store::removeAll(int64_t now)
{
    if (!m_db)
        return false;
    if (!exec("BEGIN IMMEDIATE; DELETE FROM chunk; DELETE FROM span; COMMIT")) {
        fail();
        exec("ROLLBACK");
        return false;
    }
    m_pending.clear();
    m_pendingStates.clear();
    m_lostFrom = 0;
    m_chunk = m_span = 0;
    m_data.clear();
    if (m_state != State::NotRunning)
        m_pendingStates.emplace_back(now, m_state);
    removeDamaged(INT64_MAX);
    // Deleted pages are overwritten; the log has the old ones until it is emptied
    const bool ok = exec("PRAGMA wal_checkpoint(TRUNCATE)");
    if (!ok)
        fail();
    if (exec("VACUUM")) // needs room, and is for that only
        exec("PRAGMA wal_checkpoint(TRUNCATE)");
    return ok;
}

bool Store::prune(int64_t before, int64_t now)
{
    if (!m_db)
        return false;
    removeDamaged(before);
    for (const char *sql : { "DELETE FROM chunk WHERE boot <> ? AND boot NOT IN (SELECT boot FROM clock WHERE good)",
                             "DELETE FROM span WHERE boot <> ? AND boot NOT IN (SELECT boot FROM clock WHERE good)" })
        prepare(sql).arg(m_boot).run();
    const auto oldest = first();
    return !oldest || *oldest >= before || remove(0, before, now);
}

} // namespace heart
