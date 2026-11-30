// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include <cstdint>
#include <string>

class QSocketNotifier;

namespace Clock {
int64_t now(); // ms of CLOCK_BOOTTIME
int64_t utc();
bool good(); // false: nobody has set it yet
int zone(); // minutes east of UTC, now
int minute(); // of the local day, -1 without a good clock
std::string bootId();
}

// Tells when somebody sets the clock
class ClockWatch : public QObject
{
    Q_OBJECT

public:
    explicit ClockWatch(QObject *parent = nullptr);
    ~ClockWatch();

Q_SIGNALS:
    void changed();

private:
    void arm();
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
};
