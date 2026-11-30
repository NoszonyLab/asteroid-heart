// SPDX-License-Identifier: GPL-3.0-or-later
#include "wake.h"

#include <backgroundactivity.h>

#include "clock.h"

Wake::Wake(QObject *parent)
    : Alarm(parent)
    , m_activity(new BackgroundActivity(this))
    , m_backstop(new BackgroundActivity(this))
{
    m_timer.setSingleShot(true);
    auto fire = [this] {
        const int64_t at = m_at;
        Q_EMIT fired();
        // Too early, or nobody wanted anything else: the activity must not stay as it is
        if (m_at == at)
            arm();
    };
    connect(&m_timer, &QTimer::timeout, this, fire);
    connect(m_activity, &BackgroundActivity::running, this, [this, fire] {
        if (!m_awake)
            fire();
    });
    // The watch slept although it was asked not to
    connect(m_backstop, &BackgroundActivity::running, this, [this, fire] {
        if (m_awake)
            fire();
        else
            m_backstop->stop();
    });
}

void Wake::set(int64_t at, bool awake)
{
    m_at = at;
    m_awake = awake;
    arm();
}

void Wake::arm()
{
    m_backstop->stop();
    if (!m_at) {
        m_timer.stop();
        m_activity->stop();
        return;
    }
    const int64_t in = std::max<int64_t>(m_at - Clock::now(), 0);
    if (m_awake) {
        m_timer.start(int(std::max<int64_t>(in, 100)));
        m_activity->run();
        m_backstop->wait(int(in / 1000) + 5, int(in / 1000) + 15);
    } else {
        // Together with other wakes, if there is one within a minute
        m_timer.stop();
        const int seconds = int(std::max<int64_t>((in + 999) / 1000, 1));
        if (m_activity->isWaiting())
            m_activity->stop(); // it would keep its old time
        m_activity->wait(seconds, seconds + (seconds >= 240 ? 60 : seconds >= 50 ? 10 : 2));
    }
}
