// SPDX-License-Identifier: GPL-3.0-or-later
#include <QGuiApplication>
#include <QQmlEngine>
#include <QQuickView>
#include <QScreen>

#include "chart.h"
#include "client.h"

#ifdef STANDALONE
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QSocketNotifier>
#include <QTranslator>

#include <iostream>
#include <string>

// On a PC: JavaScript from the standard input, and "grab FILE"
static void console(QQuickView *view)
{
    auto *n = new QSocketNotifier(0, QSocketNotifier::Read, view);
    QObject::connect(n, &QSocketNotifier::activated, view, [view, n] {
        std::string line;
        if (!std::getline(std::cin, line)) {
            n->setEnabled(false);
            return;
        }
        const QString text = QString::fromStdString(line);
        if (text.startsWith(QLatin1String("grab "))) {
            view->grabWindow().save(text.mid(5));
            std::cout << "grabbed" << std::endl;
            return;
        }
        QQmlExpression e(QQmlEngine::contextForObject(view->rootObject()), view->rootObject(), text);
        const QVariant v = e.evaluate();
        if (e.hasError())
            std::cout << "error " << qPrintable(e.error().toString()) << std::endl;
        else
            std::cout << qPrintable(v.toString()) << std::endl;
    });
}
#else
#include <asteroidapp.h>
#endif

int main(int argc, char **argv)
{
#ifdef STANDALONE
    QGuiApplication application(argc, argv);
    QGuiApplication *app = &application;
    QTranslator translator;
    if (translator.load(qEnvironmentVariable("HEART_QM")))
        app->installTranslator(&translator);
    QScopedPointer<QQuickView> view(new QQuickView);
#else
    QScopedPointer<QGuiApplication> app(AsteroidApp::application(argc, argv));
    QScopedPointer<QQuickView> view(AsteroidApp::createView());
#endif

    qmlRegisterSingletonInstance("org.asteroid.heart", 1, 0, "Heart", new Client(qApp));
    qmlRegisterType<Chart>("org.asteroid.heart", 1, 0, "Chart");

    view->setColor(Qt::black);
    view->setSource(QUrl(QStringLiteral("qrc:/Heart/main.qml")));
#ifdef STANDALONE
    view->resize(450, 450);
    console(view.data());
#else
    view->resize(app->primaryScreen()->size());
#endif
    view->show();
#ifdef STANDALONE
    view->requestActivate(); // there may be no window manager
#endif
    return app->exec();
}
