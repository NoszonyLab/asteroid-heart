// SPDX-License-Identifier: GPL-3.0-or-later
#include "service.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDate>
#include <QJsonDocument>
#include <QJsonObject>

#include "heart.h"

static QString text(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

Service::Service(Heart *heart)
    : m_heart(heart)
    , m_clients(QString(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    connect(&m_clients, &QDBusServiceWatcher::serviceUnregistered, this, &Service::leave);
    connect(heart, &Heart::changed, this, &Service::tell);
}

// Only to those who asked: a signal for all would be read by all
void Service::tell()
{
    if (m_attached.isEmpty())
        return;
    const QString state = text(m_heart->state());
    for (const QString &name : std::as_const(m_attached)) {
        QDBusMessage m = QDBusMessage::createTargetedSignal(name, QStringLiteral("/org/asteroidos/Heart"),
                                                            QStringLiteral("org.asteroidos.Heart1"),
                                                            QStringLiteral("StateChanged"));
        m << state;
        QDBusConnection::sessionBus().send(m);
    }
}

void Service::leave(const QString &name)
{
    m_clients.removeWatchedService(name);
    m_attached.remove(name);
    m_live.remove(name);
    m_heart->setWatched(!m_live.isEmpty());
}

// One that left before it was watched
void Service::check(const QString &name)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/"),
                                                    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameHasOwner"));
    m << name;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, name](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<bool> reply = *w;
        if (reply.isValid() && !reply.value())
            leave(name);
        w->deleteLater();
    });
}

QString Service::Attach(bool live)
{
    if (calledFromDBus()) {
        const QString name = message().service();
        if (!m_attached.contains(name)) {
            m_attached.insert(name);
            m_clients.addWatchedService(name);
            check(name);
        }
        if (live)
            m_live.insert(name);
        else
            m_live.remove(name);
        m_heart->setWatched(!m_live.isEmpty());
    }
    return text(m_heart->state());
}

void Service::Detach()
{
    if (calledFromDBus())
        leave(message().service());
}

QString Service::GetState()
{
    return text(m_heart->state());
}

QString Service::Latest()
{
    return text(m_heart->latest());
}

QString Service::Range(qlonglong from, qlonglong to, qlonglong count)
{
    return text(m_heart->range(from, to, count));
}

QString Service::Day(const QString &date)
{
    return text(m_heart->day(QDate::fromString(date, Qt::ISODate)));
}

QString Service::GetSettings()
{
    return text(m_heart->settings());
}

QString Service::SetSettings(const QString &changes)
{
    if (!m_heart->set(QJsonDocument::fromJson(changes.toUtf8()).object()) && calledFromDBus())
        sendErrorReply(QDBusError::InvalidArgs, QStringLiteral("not a setting"));
    return text(m_heart->settings());
}

bool Service::Delete(qlonglong from, qlonglong to)
{
    return m_heart->remove(from, to);
}

bool Service::DeleteAll()
{
    return m_heart->removeAll();
}
