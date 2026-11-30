// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <csignal>
#include <sys/signalfd.h>
#include <sys/stat.h>

#include "fake.h"
#include "heart.h"
#include "mce.h"
#include "ride.h"
#include "service.h"
#ifdef HAVE_SENSORFW
#include "sensors.h"
#endif
#ifdef HAVE_KEEPALIVE
#include "wake.h"
#endif

int main(int argc, char **argv)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigprocmask(SIG_BLOCK, &mask, nullptr); // before there are other threads
    umask(077);

    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("asteroid-heart"));
    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption database(QStringLiteral("database"), QStringLiteral("Where the readings go"), QStringLiteral("file"),
                                QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                    + QStringLiteral("/asteroid-heart/heart.db"));
    QCommandLineOption settings(QStringLiteral("settings"), QStringLiteral("The settings"), QStringLiteral("file"),
                                QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                    + QStringLiteral("/asteroid-heart/settings.ini"));
    QCommandLineOption pipe(QStringLiteral("fake"), QStringLiteral("A pipe instead of the sensors, for tests"),
                            QStringLiteral("file"));
    QCommandLineOption log(QStringLiteral("fake-log"), QStringLiteral("What is asked of them"), QStringLiteral("file"));
    QCommandLineOption fakeAlarm(QStringLiteral("no-wake"), QStringLiteral("Timers do not wake the watch, for tests"));
    QCommandLineOption session(QStringLiteral("session"), QStringLiteral("Only the session bus, for tests"));
    parser.addOptions({ database, settings, pipe, log, fakeAlarm, session });
    parser.process(app);

    int fd = signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);
    QSocketNotifier notifier(fd, QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &app, &QCoreApplication::quit);

    // The name first: there is one who measures
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.asteroidos.Heart"))) {
        qCritical("%s", qPrintable(bus.lastError().message()));
        return 1;
    }

    Source *source = nullptr;
    Alarm *alarm = nullptr;
    Fake fake(parser.value(pipe), parser.value(log));
#ifdef HAVE_SENSORFW
    Sensors sensors;
    if (!parser.isSet(pipe))
        source = &sensors;
#endif
#ifdef HAVE_KEEPALIVE
    if (!parser.isSet(pipe) && !parser.isSet(fakeAlarm))
        alarm = new Wake(&app);
#endif
    if (!source)
        source = &fake;
    if (!alarm)
        alarm = new FakeAlarm(&fake);
    Heart heart(parser.value(database), parser.value(settings), source, alarm);
    Mce mce(parser.isSet(session) ? bus : QDBusConnection::systemBus());
    QObject::connect(&mce, &Mce::display, &heart, &Heart::setDisplay);
    QObject::connect(&mce, &Mce::charging, &heart, &Heart::setCharging);
    mce.ask();
    Ride ride;
    QObject::connect(&ride, &Ride::riding, &heart, &Heart::setRide);
    Service service(&heart);
    if (!bus.registerObject(QStringLiteral("/org/asteroidos/Heart"), &service, QDBusConnection::ExportScriptableSlots)) {
        qCritical("%s", qPrintable(bus.lastError().message()));
        return 1;
    }
    return app.exec();
}
