// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFile>
#include <QSocketNotifier>
#include <QTimer>

#include "source.h"

// For tests: the sensors are lines of a pipe, and what is asked of them, and of
// the alarm, goes into a file.
class Fake : public Source
{
    Q_OBJECT

public:
    Fake(const QString &pipe, const QString &log, QObject *parent = nullptr);
    void heart(bool on, bool dark) override;
    void accelerometer(bool on) override;
    void steps(bool on) override;
    void note(const QString &line);

Q_SIGNALS:
    void ring(); // the alarm

private:
    QFile m_pipe, m_log;
    QSocketNotifier *m_notifier = nullptr;
};

class FakeAlarm : public Alarm
{
    Q_OBJECT

public:
    explicit FakeAlarm(Fake *fake);
    void set(int64_t at, bool awake) override;

private:
    Fake *m_fake;
    QTimer m_timer;
};
