#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QCoreApplication>
#include <QIcon>
#include "radiomanager.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("RadioApp"));
    QCoreApplication::setApplicationName(QStringLiteral("RadioApp"));
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/RadioApp/icons/appicon.png")));
    QQmlApplicationEngine engine;


    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection
        );

    engine.loadFromModule("RadioApp", "Main");

    return app.exec();
}