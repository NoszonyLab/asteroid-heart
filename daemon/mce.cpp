// SPDX-License-Identifier: GPL-3.0-or-later
#include "mce.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

static const QString kService = QStringLiteral("com.nokia.mce");

Mce::Mce(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    const QString path = QStringLiteral("/com/nokia/mce/signal"), signal = QStringLiteral("com.nokia.mce.signal");
    m_bus.connect(QString(), path, signal, QStringLiteral("display_status_ind"), this, SLOT(onDisplay(QString)));
    m_bus.connect(QString(), path, signal, QStringLiteral("charger_state_ind"), this, SLOT(onCharger(QString)));
    auto *watcher = new QDBusServiceWatcher(kService, m_bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &Mce::ask);
}

void Mce::ask()
{
    get("get_display_status", &Mce::onDisplay);
    get("get_charger_state", &Mce::onCharger);
}

void Mce::get(const char *method, void (Mce::*slot)(const QString &))
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, QStringLiteral("/com/nokia/mce/request"),
                                                    QStringLiteral("com.nokia.mce.request"), QLatin1String(method));
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, slot](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> reply = *w;
        if (reply.isValid())
            (this->*slot)(reply.value());
        w->deleteLater();
    });
}
