// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSettings>
#include <QTimer>

#include "clock.h"
#include "engine.h"
#include "source.h"
#include "stats.h"
#include "store.h"

// The engine, the storage and the sensors together
class Heart : public QObject, private heart::Host
{
    Q_OBJECT

public:
    Heart(const QString &database, const QString &settings, Source *source, Alarm *alarm, QObject *parent = nullptr);
    ~Heart();

    void setDisplay(bool on);
    void setCharging(bool on);
    void setRide(bool on);
    void setWatched(bool on);

    QJsonObject state() const;
    QJsonObject latest() const;
    QJsonObject range(int64_t from, int64_t to, int64_t count);
    QJsonObject day(const QDate &date);
    QJsonObject settings() const;
    bool set(const QJsonObject &changes);
    bool remove(int64_t from, int64_t to);
    bool removeAll();

Q_SIGNALS:
    void changed();

private:
    void sensor(bool on, bool dark) override;
    void accelerometer(bool on) override;
    void steps(bool on) override;
    void alarm(int64_t at, bool awake) override;
    void state(int64_t t, heart::State state) override;
    void store(const heart::Sample &sample) override;
    int minute() override;

    void onSample(const heart::Sample &sample);
    void listen();
    void load();
    void openStore();
    void flush();
    void checkClock();
    void prune();
    void later();

    QSettings m_file;
    Source *m_source;
    Alarm *m_alarm;
    heart::Store m_store;
    heart::Engine m_engine;
    heart::Settings m_settings;
    int m_days = 30;
    ClockWatch m_clock;
    QTimer m_silence, m_flush;
    QString m_database;
    bool m_open = false, m_display = true, m_sensor = false, m_dark = false, m_failed = false;
    int64_t m_flushed = 0;
    int64_t m_clockAt = -1, m_clockOffset = 0, m_clockSet = 0, m_tried = 0;
    int m_clockZone = 0;
    bool m_clockGood = false;
    QDate m_pruned;
    heart::Sample m_last, m_live; // the last usable one, and the last one
    QHash<QDate, QJsonObject> m_dayCache;
};
