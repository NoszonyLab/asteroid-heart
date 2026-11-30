// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QObject>

// The display and the charger
class Mce : public QObject
{
    Q_OBJECT

public:
    explicit Mce(const QDBusConnection &bus, QObject *parent = nullptr);
    void ask(); // once somebody listens

Q_SIGNALS:
    void display(bool on);
    void charging(bool on);

private Q_SLOTS:
    void onDisplay(const QString &state) { Q_EMIT display(state != QLatin1String("off")); }
    void onCharger(const QString &state) { Q_EMIT charging(state == QLatin1String("on")); }

private:
    void get(const char *method, void (Mce::*slot)(const QString &));
    QDBusConnection m_bus;
};
