// SPDX-License-Identifier: GPL-3.0-or-later
#include "fake.h"

#include "clock.h"

#include <fcntl.h>
#include <unistd.h>

Fake::Fake(const QString &pipe, const QString &log, QObject *parent)
    : Source(parent)
    , m_log(log)
{
    if (pipe.isEmpty())
        return;
    if (!m_log.open(QIODevice::WriteOnly | QIODevice::Append))
        qWarning("%s: %s", qPrintable(log), qPrintable(m_log.errorString()));
    const int fd = ::open(QFile::encodeName(pipe).constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0 || !m_pipe.open(fd, QIODevice::ReadOnly | QIODevice::Unbuffered, QFileDevice::AutoCloseHandle))
        return;
    m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        static QByteArray rest;
        char buffer[4096];
        const qint64 n = ::read(m_pipe.handle(), buffer, sizeof buffer);
        if (n <= 0)
            return;
        rest.append(buffer, n);
        for (qsizetype end; (end = rest.indexOf('\n')) >= 0; rest.remove(0, end + 1)) {
            const QList<QByteArray> w = rest.first(end).split(' ');
            if (w[0] == "hr" && w.size() == 4) // ms ago, bpm, quality
                Q_EMIT sample({ Clock::now() - w[1].toLongLong(), uint8_t(w[2].toInt()), uint8_t(w[3].toInt()) });
            else if (w[0] == "acc" && w.size() == 2)
                Q_EMIT acceleration(w[1].toDouble());
            else if (w[0] == "step")
                Q_EMIT step();
            else if (w[0] == "restarted")
                Q_EMIT restarted();
            else if (w[0] == "ring")
                Q_EMIT ring();
        }
    });
}

void Fake::note(const QString &line)
{
    if (!m_log.isOpen())
        return;
    m_log.write(line.toUtf8() + '\n');
    m_log.flush();
}

void Fake::heart(bool on, bool dark)
{
    note(on ? dark ? QStringLiteral("heart dark") : QStringLiteral("heart on") : QStringLiteral("heart off"));
}

void Fake::accelerometer(bool on)
{
    note(on ? QStringLiteral("accel on") : QStringLiteral("accel off"));
}

void Fake::steps(bool on)
{
    note(on ? QStringLiteral("steps on") : QStringLiteral("steps off"));
}

FakeAlarm::FakeAlarm(Fake *fake)
    : Alarm(fake)
    , m_fake(fake)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &Alarm::fired);
    connect(fake, &Fake::ring, this, &Alarm::fired);
}

void FakeAlarm::set(int64_t at, bool awake)
{
    const int64_t in = at - Clock::now();
    m_fake->note(at ? QStringLiteral("alarm %1%2").arg((in + 500) / 1000).arg(awake ? QStringLiteral(" awake") : QString())
                    : QStringLiteral("alarm none"));
    if (at)
        m_timer.start(int(std::max<int64_t>(in, 0)));
    else
        m_timer.stop();
}
