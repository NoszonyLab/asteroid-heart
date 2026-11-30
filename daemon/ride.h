// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusServiceWatcher>
#include <QObject>

// Whether asteroid-ride records a ride. It is never started for that.
class Ride : public QObject
{
    Q_OBJECT

public:
    explicit Ride(QObject *parent = nullptr);

Q_SIGNALS:
    void riding(bool on);

private Q_SLOTS:
    void onState(const QString &json);

private:
    void ask();
    QDBusServiceWatcher m_watcher;
};
