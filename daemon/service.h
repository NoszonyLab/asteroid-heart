// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QSet>

class Heart;

// org.asteroidos.Heart1. Answers are JSON.
class Service : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.asteroidos.Heart1")

public:
    explicit Service(Heart *heart);

public Q_SLOTS:
    Q_SCRIPTABLE QString Attach(bool live); // the state, and StateChanged until the caller leaves; live: the sensor runs
    Q_SCRIPTABLE void Detach();
    Q_SCRIPTABLE QString GetState();
    Q_SCRIPTABLE QString Latest(); // the last reading; never starts the sensor
    Q_SCRIPTABLE QString Range(qlonglong from, qlonglong to, qlonglong count);
    Q_SCRIPTABLE QString Day(const QString &date);
    Q_SCRIPTABLE QString GetSettings();
    Q_SCRIPTABLE QString SetSettings(const QString &changes);
    Q_SCRIPTABLE bool Delete(qlonglong from, qlonglong to);
    Q_SCRIPTABLE bool DeleteAll();

private:
    void leave(const QString &name);
    void tell();
    void check(const QString &name);

    Heart *m_heart;
    QDBusServiceWatcher m_clients;
    QSet<QString> m_attached, m_live;
};
