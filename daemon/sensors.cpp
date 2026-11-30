// SPDX-License-Identifier: GPL-3.0-or-later
#include "sensors.h"

#include <QTimer>

#include <accelerometersensor_i.h>
#include <hrmsensor_i.h>
#include <sensormanagerinterface.h>
#include <stepcountersensor_i.h>

#include <cmath>

Sensors::Sensors(QObject *parent)
    : Source(parent)
    , m_watcher(QStringLiteral("com.nokia.SensorService"), QDBusConnection::systemBus(),
                QDBusServiceWatcher::WatchForOwnerChange)
{
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] { drop(); });
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        // Its sensors are there a little later than its name
        QTimer::singleShot(1000, this, [this] {
            drop();
            Q_EMIT restarted();
        });
    });
}

Sensors::~Sensors()
{
    drop();
}

void Sensors::drop()
{
    for (auto *s : { &m_heart, &m_accel, &m_steps }) {
        delete *s;
        *s = nullptr;
    }
}

void Sensors::reset()
{
    delete m_heart;
    m_heart = nullptr;
}

template<typename T>
T *Sensors::open(const char *name, AbstractSensorChannelInterface *&slot)
{
    if (slot)
        return static_cast<T *>(slot);
    auto &manager = SensorManagerInterface::instance();
    const QString id = QLatin1String(name);
    if (!manager.isValid() || !manager.loadPlugin(id).value()) {
        qWarning("no %s: %s", name, qPrintable(manager.errorString()));
        return nullptr;
    }
    manager.registerSensorInterface<T>(id);
    T *i = T::interface(id);
    if (!i || !i->isValid()) {
        qWarning("no %s", name);
        delete i;
        return nullptr;
    }
    slot = i;
    return i;
}

void Sensors::heart(bool on, bool dark)
{
    if (!on) {
        if (m_heart)
            m_heart->stop();
        return;
    }
    const bool fresh = !m_heart;
    auto *i = open<HrmSensorChannelInterface>("hrmsensor", m_heart);
    if (!i)
        return;
    if (fresh)
        connect(i, &HrmSensorChannelInterface::HeartRateChanged, this, [this](const HeartRate &r) {
            static const heart::Quality quality[] = { heart::NoContact, heart::Unreliable, heart::Low, heart::Medium,
                                                      heart::High };
            const HeartRateData d = r.heartRateData();
            const int status = int(d.status_), bpm = d.bpm_;
            heart::Sample s;
            s.t = int64_t(d.timestamp_ / 1000);
            s.quality = status < 0 || status > 4 ? heart::NoContact : quality[status];
            s.bpm = s.quality == heart::NoContact || bpm < 20 || bpm > 250 ? 0 : uint8_t(bpm);
            Q_EMIT sample(s);
        });
    // Before the start: it sends both
    i->setStandbyOverride(dark);
    i->setDownsampling(false);
    i->start();
}

void Sensors::accelerometer(bool on)
{
    if (!on) {
        if (m_accel)
            m_accel->stop();
        return;
    }
    const bool fresh = !m_accel;
    auto *i = open<AccelerometerSensorChannelInterface>("accelerometersensor", m_accel);
    if (!i)
        return;
    if (fresh)
        connect(i, &AccelerometerSensorChannelInterface::dataAvailable, this, [this](const XYZ &d) {
            Q_EMIT acceleration(std::sqrt(double(d.x()) * d.x() + double(d.y()) * d.y() + double(d.z()) * d.z()) / 1000);
        });
    i->setStandbyOverride(true);
    i->setInterval(160);
    i->start();
}

void Sensors::steps(bool on)
{
    if (!on) {
        if (m_steps)
            m_steps->stop();
        return;
    }
    const bool fresh = !m_steps;
    auto *i = open<StepCounterSensorChannelInterface>("stepcountersensor", m_steps);
    if (!i)
        return;
    if (fresh)
        connect(i, &StepCounterSensorChannelInterface::StepCounterChanged, this, [this](const Unsigned &) {
            Q_EMIT step();
        });
    i->setStandbyOverride(true);
    i->start();
}
