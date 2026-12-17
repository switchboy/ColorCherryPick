#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QDir>
#include <QQuickStyle>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("ColorCherryPick");
    app.setDesktopFileName("colorcherrypick");

    QQmlApplicationEngine engine;

    // The KDE style follows the Breeze theme and light/dark palette. Respect an
    // explicit user choice (QT_QUICK_CONTROLS_STYLE), otherwise prefer it and
    // fall back to Fusion when qqc2-desktop-style is not installed.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        bool hasKde = false;
        for (const QString &path : engine.importPathList())
            hasKde = hasKde || QDir(path).exists("org/kde/desktop");
        QQuickStyle::setStyle(hasKde ? "org.kde.desktop" : "Fusion");
    }

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("ColorCherryPick", "Main");
    return app.exec();
}
