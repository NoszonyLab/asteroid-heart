// SPDX-License-Identifier: GPL-3.0-or-later
#include "heart.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

#include <algorithm>
#include <cstdlib>

using heart::Mode;
using heart::NightMode;
using heart::State;

namespace {

const int kFlush = 60000;
const int64_t kReopen = 600000;
const int64_t kSureOfClock = 6 * 3600000; // unchanged that long

const char *const kModes[] = { "off", "ride", "10min", "5min", "1min", "active", "always" };
const char *const kNights[] = { "same", "off", "10min" };
const char *const kStates[] = { "off",   "measuring", "between",     "offWrist", "charging",
                                "night", "error",     "notRunning", "noSpace",  "noReading" };

template<size_t N>
int find(const char *const (&list)[N], const QString &text, int otherwise)
{
    for (size_t i = 0; i < N; i++)
        if (text == QLatin1String(list[i]))
            return int(i);
    return otherwise;
}

} // namespace

Heart::Heart(const QString &database, const QString &settings, Source *source, Alarm *alarm, QObject *parent)
    : QObject(parent)
    , m_file(settings, QSettings::IniFormat)
    , m_source(source)
    , m_alarm(alarm)
    , m_engine(*this)
    , m_database(database)
{
    const int64_t now = Clock::now();
    QDir().mkpath(QFileInfo(database).path());
    QFile::setPermissions(QFileInfo(database).path(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    m_clockSet = now;
    openStore();

    connect(&m_clock, &ClockWatch::changed, this, [this] {
        checkClock();
        m_engine.tick(Clock::now());
    });
    checkClock();
    const int64_t utc = Clock::utc();
    for (const auto &p : m_store.points(utc - 3600000, utc)) {
        const heart::Sample s{ now - (utc - p.utc), p.bpm, p.quality };
        if (s.usable())
            m_last = s;
    }

    m_silence.setSingleShot(true);
    connect(&m_silence, &QTimer::timeout, this, [this] {
        m_engine.silent(Clock::now());
        listen();
    });
    m_flush.setSingleShot(true);
    m_flush.setInterval(kFlush);
    connect(&m_flush, &QTimer::timeout, this, &Heart::flush);

    connect(source, &Source::sample, this, &Heart::onSample);
    connect(source, &Source::acceleration, this, [this](double g) { m_engine.acceleration(g, Clock::now()); });
    connect(source, &Source::step, this, [this] { m_engine.step(Clock::now()); });
    connect(source, &Source::restarted, this, [this] { m_engine.restarted(Clock::now()); });
    connect(alarm, &Alarm::fired, this, [this] { m_engine.tick(Clock::now()); });

    load();
    m_engine.setSettings(m_settings, now);
    flush();
}

void Heart::openStore()
{
    const int64_t now = m_tried = Clock::now();
    m_open = m_store.open(QFile::encodeName(m_database).toStdString(), Clock::bootId(), now);
    if (!m_open) {
        qWarning("no storage: %s", m_store.error().c_str());
        return;
    }
    m_clockAt = -1;
    checkClock();
    if (m_engine.state() != State::NotRunning)
        m_store.setState(now, m_engine.state());
}

Heart::~Heart()
{
    m_source->heart(false, false);
    m_source->accelerometer(false);
    m_source->steps(false);
    m_alarm->set(0, false);
    if (m_open)
        m_store.close(Clock::now());
}

void Heart::load()
{
    m_settings.mode = Mode(find(kModes, m_file.value(QStringLiteral("mode")).toString(), int(Mode::Every10)));
    m_settings.night = NightMode(find(kNights, m_file.value(QStringLiteral("night")).toString(), 0));
    auto minute = [this](const QString &key) {
        const int m = m_file.value(key, -1).toInt();
        return m >= 0 && m < 1440 ? m : -1;
    };
    m_settings.nightFrom = minute(QStringLiteral("nightFrom"));
    m_settings.nightTo = minute(QStringLiteral("nightTo"));
    const int days = m_file.value(QStringLiteral("days"), 30).toInt();
    m_days = days == 7 || days == 90 ? days : 30;
}

QJsonObject Heart::settings() const
{
    return { { QStringLiteral("mode"), QLatin1String(kModes[int(m_settings.mode)]) },
             { QStringLiteral("night"), QLatin1String(kNights[int(m_settings.night)]) },
             { QStringLiteral("nightFrom"), m_settings.nightFrom },
             { QStringLiteral("nightTo"), m_settings.nightTo },
             { QStringLiteral("days"), m_days },
             { QStringLiteral("offerAlways"), bool(OFFER_ALWAYS) } };
}

bool Heart::set(const QJsonObject &changes)
{
    for (auto i = changes.begin(); i != changes.end(); ++i) {
        const QString key = i.key();
        const int n = i.value().toInt(-2);
        const bool ok = key == QLatin1String("mode") ? find(kModes, i.value().toString(), -1) >= 0
            : key == QLatin1String("night")          ? find(kNights, i.value().toString(), -1) >= 0
            : key == QLatin1String("nightFrom") || key == QLatin1String("nightTo") ? n >= -1 && n < 1440
            : key == QLatin1String("days") ? n == 7 || n == 30 || n == 90
                                           : false;
        if (!ok)
            return false;
    }
    for (auto i = changes.begin(); i != changes.end(); ++i)
        m_file.setValue(i.key(), i.value().toVariant());
    m_file.sync();
    load();
    m_engine.setSettings(m_settings, Clock::now());
    m_pruned = {};
    prune();
    Q_EMIT changed();
    return true;
}

void Heart::setDisplay(bool on)
{
    m_display = on;
    m_engine.setDisplay(on, Clock::now());
    listen();
}

void Heart::setCharging(bool on)
{
    m_engine.setCharging(on, Clock::now());
}

void Heart::setRide(bool on)
{
    m_engine.setRide(on, Clock::now());
}

void Heart::setWatched(bool on)
{
    m_engine.setWatched(on, Clock::now());
}

void Heart::sensor(bool on, bool dark)
{
    m_sensor = on;
    m_dark = dark;
    if (!on)
        m_live = {};
    m_source->heart(on, dark);
    listen();
}

void Heart::accelerometer(bool on)
{
    m_source->accelerometer(on);
}

void Heart::steps(bool on)
{
    m_source->steps(on);
}

void Heart::alarm(int64_t at, bool awake)
{
    m_alarm->set(at, awake);
}

int Heart::minute()
{
    return Clock::minute();
}

// Samples are expected while the sensor runs and the watch is awake: the timer
// does not go on while it sleeps. With the display off the hub may keep them.
void Heart::listen()
{
    if (m_sensor && (m_dark || m_display))
        m_silence.start(int(heart::Engine::kSilence * (m_display ? 1 : 10)));
    else
        m_silence.stop();
}

void Heart::state(int64_t t, State state)
{
    qInfo("%s", kStates[int(state)]);
    m_store.setState(t, state);
    if (state == State::SensorError)
        QTimer::singleShot(0, this, [this] {
            m_source->reset();
            if (m_sensor)
                m_source->heart(true, m_dark);
        });
    if (state != State::Measuring)
        flush(); // the watch may sleep now
    else
        later();
    Q_EMIT changed();
}

void Heart::store(const heart::Sample &sample)
{
    m_store.add(sample);
    if (Clock::now() - m_flushed >= kFlush)
        flush();
    else
        later();
}

void Heart::later()
{
    if (!m_flush.isActive())
        m_flush.start();
}

void Heart::onSample(const heart::Sample &sample)
{
    const int64_t now = Clock::now();
    listen();
    if (m_sensor && sample.t >= m_live.t && sample.t <= now + heart::Engine::kAhead) {
        m_live = sample;
        if (sample.usable())
            m_last = sample;
    }
    m_engine.sample(sample, now);
    Q_EMIT changed();
}

void Heart::flush()
{
    m_flush.stop();
    m_flushed = Clock::now();
    if (!m_open && m_flushed - m_tried >= kReopen)
        openStore();
    checkClock();
    if (!m_open)
        return;
    const bool failed = !m_store.flush(m_flushed);
    if (failed != m_failed) {
        m_failed = failed;
        if (failed)
            qWarning("cannot store: %s", m_store.error().c_str());
        Q_EMIT changed();
    }
    if (failed)
        later();
    prune();
}

void Heart::checkClock()
{
    const int64_t now = Clock::now(), utc = Clock::utc();
    const int zone = Clock::zone();
    const bool good = Clock::good();
    if (m_clockAt >= 0 && std::llabs(utc - now - m_clockOffset) < 1000 && zone == m_clockZone && good == m_clockGood
        && now - m_clockAt < 86400000)
        return;
    if (std::llabs(utc - now - m_clockOffset) >= 3600000)
        m_clockSet = now;
    m_clockAt = now;
    m_clockOffset = utc - now;
    m_clockZone = zone;
    m_clockGood = good;
    m_dayCache.clear();
    if (!m_store.setClock(now, utc, zone, good))
        m_clockAt = -1; // again
}

void Heart::prune()
{
    const QDate today = QDate::currentDate();
    // A clock that is wrong for a while must not delete anything
    if (!m_open || !Clock::good() || m_pruned == today || Clock::now() - m_clockSet < kSureOfClock)
        return;
    m_pruned = today;
    const int64_t before = today.addDays(1 - m_days).startOfDay().toMSecsSinceEpoch();
    m_dayCache.clear();
    if (!m_store.prune(before, Clock::now()))
        qWarning("cannot delete: %s", m_store.error().c_str());
}

QJsonObject Heart::latest() const
{
    const bool fresh = m_last.bpm > 0;
    return { { QStringLiteral("bpm"), m_last.bpm },
             { QStringLiteral("quality"), m_last.quality },
             { QStringLiteral("age"), fresh ? double(std::max<int64_t>(Clock::now() - m_last.t, 0)) : -1.0 } };
}

QJsonObject Heart::state() const
{
    QJsonObject o = latest();
    o[QStringLiteral("state")] = QLatin1String(kStates[int(m_engine.state())]);
    o[QStringLiteral("sensor")] = m_sensor;
    o[QStringLiteral("recording")] = m_engine.recording();
    o[QStringLiteral("liveBpm")] = m_live.bpm;
    o[QStringLiteral("liveQuality")] = m_live.t ? m_live.quality : -1;
    o[QStringLiteral("problem")] = !m_open || m_failed ? QStringLiteral("storage") : QString();
    return o;
}

QJsonObject Heart::range(int64_t from, int64_t to, int64_t count)
{
    QJsonObject o;
    if (from < 0 || to <= from || to > 1LL << 50 || to - from > 8 * 86400000LL || count < 1 || count > 1000)
        return o;
    const int64_t size = (to - from + count - 1) / count;
    QJsonArray points, gaps;
    for (const heart::Bucket &b : heart::buckets(m_store.points(from, to), from, size, int(count)))
        points << QJsonArray{ b.index, b.min, std::lround(b.avg * 10) / 10.0, b.max, b.joined ? 1 : 0 };
    // What is not worth a column is not shown
    for (const auto &s : m_store.spans(from, to))
        if (s.state != State::Measuring && s.state != State::Between && s.to - s.from >= size)
            gaps << QJsonArray{ double(s.from), double(s.to), QLatin1String(kStates[int(s.state)]) };
    o[QStringLiteral("from")] = double(from);
    o[QStringLiteral("to")] = double(to);
    o[QStringLiteral("size")] = double(size);
    o[QStringLiteral("points")] = points;
    o[QStringLiteral("gaps")] = gaps;
    return o;
}

QJsonObject Heart::day(const QDate &date)
{
    if (!date.isValid())
        return {};
    const bool past = date < QDate::currentDate();
    if (past && m_dayCache.contains(date))
        return m_dayCache[date];
    const int64_t from = date.startOfDay().toMSecsSinceEpoch(), to = date.addDays(1).startOfDay().toMSecsSinceEpoch();
    const heart::Summary s = heart::summary(m_store.points(from, to), m_store.spans(from, to));
    QJsonObject o{ { QStringLiteral("date"), date.toString(Qt::ISODate) },
                   { QStringLiteral("from"), double(from) },
                   { QStringLiteral("to"), double(to) },
                   { QStringLiteral("count"), s.n },
                   { QStringLiteral("min"), s.min },
                   { QStringLiteral("avg"), s.avg },
                   { QStringLiteral("max"), s.max },
                   { QStringLiteral("resting"), s.resting },
                   { QStringLiteral("worn"), double(s.worn) },
                   { QStringLiteral("measured"), double(s.measured) } };
    if (past) {
        if (m_dayCache.size() > 100)
            m_dayCache.clear();
        m_dayCache[date] = o;
    }
    return o;
}

bool Heart::remove(int64_t from, int64_t to)
{
    m_dayCache.clear();
    const int64_t last = Clock::utc() - (Clock::now() - m_last.t);
    if (last >= from && last < to)
        m_last = {};
    const bool ok = m_open && m_store.remove(from, to, Clock::now());
    Q_EMIT changed();
    return ok;
}

bool Heart::removeAll()
{
    m_dayCache.clear();
    m_last = {};
    const bool ok = m_open && m_store.removeAll(Clock::now());
    Q_EMIT changed();
    return ok;
}
