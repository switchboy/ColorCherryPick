#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

#include "app/EffectCatalog.h"
#include "app/KeyboardController.h"
#include "app/PerKeyEditor.h"
#include "app/PreviewAnimator.h"
#include "backend/FakeBackend.h"
#include "backend/HidrawBackend.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("ColorCherryPick");
    app.setDesktopFileName("colorcherrypick");

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption fakeOpt("fake-backend", "Run without hardware (in-memory keyboard).");
    QCommandLineOption smokeOpt("smoke-test", "Load the UI, then exit 0 (exit 1 if it failed).");
    QCommandLineOption shotOpt("screenshot", "Save a PNG of the window, then exit.", "file");
    QCommandLineOption modeOpt("mode", "Start with the effect at this list index (for tests and screenshots).", "index", "0");
    QCommandLineOption perKeyOpt("per-key", "Start on the per-key tab (for tests and screenshots).");
    parser.addOptions({fakeOpt, smokeOpt, shotOpt, modeOpt, perKeyOpt});
    parser.process(app);

    // Everything the QML scene binds to is created BEFORE the engine, so it is destroyed
    // AFTER it: the scene must never outlive the objects it reads.
    ccp::KeyboardController::BackendFactory factory;
    if (parser.isSet(fakeOpt))
        factory = [] { return std::make_unique<ccp::FakeBackend>(); };
    else
        factory = [] { return std::make_unique<ccp::HidrawBackend>(); };
    ccp::KeyboardController controller(factory);
    ccp::EffectCatalog catalog;
    ccp::PreviewAnimator animator;
    ccp::PerKeyEditor editor;
    const int modeIndex = qBound(0, parser.value(modeOpt).toInt(), static_cast<int>(catalog.modes().size()) - 1);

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
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                 {"catalog", QVariant::fromValue(&catalog)},
                                 {"animator", QVariant::fromValue(&animator)},
                                 {"editor", QVariant::fromValue(&editor)},
                                 {"startPerKey", parser.isSet(perKeyOpt)},
                                 {"initialIndex", modeIndex}});
    engine.loadFromModule("ColorCherryPick", "Main");

    if (parser.isSet(smokeOpt)) {
        QTimer::singleShot(500, &app, [&] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
            // Close the window like a user does: the application then quits through the normal path
            // and tears the scene down, which is where "Cannot read property of null" can show up.
            if (window) window->close();
            else QCoreApplication::exit(1);
        });
    }
    if (parser.isSet(shotOpt)) {
        const QString file = parser.value(shotOpt);
        QTimer::singleShot(1200, &app, [&engine, file] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
            const bool ok = window && window->grabWindow().save(file);
            QCoreApplication::exit(ok ? 0 : 1);
        });
    }
    return app.exec();
}
