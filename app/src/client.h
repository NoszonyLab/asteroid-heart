// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusServiceWatcher>
#include <QJSValue>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// The daemon, as QML sees it.
class Client : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY connectedChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)

public:
    explicit Client(QObject *parent = nullptr);

    bool connected() const { return m_connected; }
    QString problem() const { return m_problem; }
    bool live() const { return m_live; }
    void setLive(bool live);
    QVariantMap state() const { return m_state; }
    QVariantMap settings() const { return m_settings; }

    // `done` gets the answer, parsed if it is JSON
    Q_INVOKABLE void call(const QString &method, const QVariantList &arguments = {}, const QJSValue &done = {});
    Q_INVOKABLE void set(const QString &key, const QVariant &value);

Q_SIGNALS:
    void connectedChanged();
    void liveChanged();
    void stateChanged();
    void settingsChanged();

private Q_SLOTS:
    void onState(const QString &json);

private:
    void attach();
    void sendLive();
    void lost(const QString &why);

    QDBusServiceWatcher m_watcher;
    QTimer m_retry;
    bool m_connected = false, m_live = false;
    QString m_problem;
    QVariantMap m_state, m_settings;
};
