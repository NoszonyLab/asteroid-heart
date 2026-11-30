// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTimer>

#include "source.h"

class BackgroundActivity;

// nemo-keepalive: iphb wakes the watch, mce keeps it awake
class Wake : public Alarm
{
    Q_OBJECT

public:
    explicit Wake(QObject *parent = nullptr);
    void set(int64_t at, bool awake) override;

private:
    void arm();

    BackgroundActivity *m_activity, *m_backstop;
    QTimer m_timer;
    int64_t m_at = 0;
    bool m_awake = false;
};
