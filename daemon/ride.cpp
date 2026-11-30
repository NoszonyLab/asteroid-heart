// SPDX-License-Identifier: GPL-3.0-or-later
#include "ride.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonDocument>
#include <QJsonObject>

static const QString kService = QStringLiteral("org.asteroidos.Ride");
static const QString kPath = QStringLiteral("/org/asteroidos/Ride");
static const QString kInterface = QStringLiteral("org.asteroidos.Ride1");

Ride::Ride(QObject *parent)
    : QObject(parent)
    , m_watcher(kService, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange)
{
    QDBusConnection::sessionBus().connect(kService, kPath, kInterface, QStringLiteral("StateChanged"), this,
                                          SLOT(onState(QString)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] { Q_EMIT riding(false); });
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &Ride::ask);
    ask();
}

void Ride::ask()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("GetState"));
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> reply = *w;
        if (reply.isValid())
            onState(reply.value());
        w->deleteLater();
    });
}

void Ride::onState(const QString &json)
{
    const QString state = QJsonDocument::fromJson(json.toUtf8()).object().value(QLatin1String("state")).toString();
    Q_EMIT riding(!state.isEmpty() && state != QLatin1String("idle"));
}
