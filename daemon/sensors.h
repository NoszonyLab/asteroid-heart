// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusServiceWatcher>

#include "source.h"

class AbstractSensorChannelInterface;

// sensorfw, with its own client: that of QtSensors drops what comes in a batch
class Sensors : public Source
{
    Q_OBJECT

public:
    explicit Sensors(QObject *parent = nullptr);
    ~Sensors();
    void heart(bool on, bool dark) override;
    void accelerometer(bool on) override;
    void steps(bool on) override;
    void reset() override;

private:
    template<typename T>
    T *open(const char *name, AbstractSensorChannelInterface *&slot);
    void drop();

    QDBusServiceWatcher m_watcher;
    AbstractSensorChannelInterface *m_heart = nullptr, *m_accel = nullptr, *m_steps = nullptr;
};
