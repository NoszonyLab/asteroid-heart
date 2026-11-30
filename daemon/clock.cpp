// SPDX-License-Identifier: GPL-3.0-or-later
#include "clock.h"

#include <QSocketNotifier>

#include <cstdio>
#include <ctime>
#include <sys/timerfd.h>
#include <unistd.h>

namespace Clock {

int64_t now()
{
    struct timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

int64_t utc()
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

bool good()
{
    const int64_t t = utc() / 1000;
    return t > BUILD_TIME && t < BUILD_TIME + 15 * 366 * 86400LL;
}

static struct tm local()
{
    struct tm tm;
    const time_t t = utc() / 1000;
    tzset(); // the zone may be another one by now
    localtime_r(&t, &tm);
    return tm;
}

int zone()
{
    return int(local().tm_gmtoff / 60);
}

int minute()
{
    if (!good())
        return -1;
    const struct tm tm = local();
    return tm.tm_hour * 60 + tm.tm_min;
}

std::string bootId()
{
    char id[64] = "";
    if (FILE *f = fopen("/proc/sys/kernel/random/boot_id", "re")) {
        if (fscanf(f, "%63s", id) != 1)
            id[0] = 0;
        fclose(f);
    }
    return id;
}

} // namespace Clock

ClockWatch::ClockWatch(QObject *parent)
    : QObject(parent)
{
    m_fd = timerfd_create(CLOCK_REALTIME, TFD_CLOEXEC | TFD_NONBLOCK);
    if (m_fd < 0)
        return;
    arm();
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        uint64_t n;
        if (read(m_fd, &n, sizeof n) < 0 && errno == EAGAIN)
            return;
        arm();
        Q_EMIT changed();
    });
}

ClockWatch::~ClockWatch()
{
    delete m_notifier;
    if (m_fd >= 0)
        ::close(m_fd);
}

// A time that does not come, only to be told that the clock was set
void ClockWatch::arm()
{
    struct itimerspec t = {};
    t.it_value.tv_sec = 0x7fffffff;
    timerfd_settime(m_fd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &t, nullptr);
}
