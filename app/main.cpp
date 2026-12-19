#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>

#include "app/EffectCatalog.h"
#include "app/ConfirmedModels.h"
#include "app/GradientEditor.h"
#include "app/KeyboardController.h"
#include "app/ModelFiles.h"
#include "app/PerKeyEditor.h"
#include "app/SingleInstance.h"
#include "app/StartValues.h"
#include "app/StateStore.h"
#include "app/PreviewAnimator.h"
#include "backend/FakeBackend.h"
#include "backend/HidrawBackend.h"
#include "core/Models.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("ColorCherryPick");
    app.setApplicationVersion(QStringLiteral(CCP_VERSION)); // shown in the About dialog
    app.setDesktopFileName("colorcherrypick");

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption fakeOpt("fake-backend", "Run without hardware (in-memory keyboard).");
    QCommandLineOption smokeOpt("smoke-test", "Load the UI, then exit 0 (exit 1 if it failed).");
    QCommandLineOption shotOpt("screenshot", "Save a PNG of the window, then exit.", "file");
    QCommandLineOption modeOpt("mode", "Start with the effect at this list index (for tests and screenshots).", "index", "0");
    QCommandLineOption perKeyOpt("per-key", "Start on the per-key tab (for tests and screenshots).");
    QCommandLineOption gradientOpt("gradient", "Start on the gradient tab (for tests and screenshots).");
    QCommandLineOption modelsOpt("models-dir", "Read model files from this folder instead of ~/.config/ColorCherryPick/models.", "dir");
    QCommandLineOption aboutOpt("open-about", "Open the About dialog at start (for tests and screenshots).");
    QCommandLineOption stateOpt("state-file", "Remember the last applied settings in this file.", "file");
    QCommandLineOption noStateOpt("no-state", "Neither load nor save the last applied settings.");
    parser.addOptions({fakeOpt, smokeOpt, shotOpt, modeOpt, perKeyOpt, gradientOpt, stateOpt, noStateOpt, modelsOpt, aboutOpt});
    parser.process(app);

    // One window at a time. Tests, screenshots and the fake keyboard run alongside the real app.
    ccp::SingleInstance instance(ccp::SingleInstance::defaultSocketPath());
    if (!parser.isSet(fakeOpt) && !parser.isSet(smokeOpt) && !parser.isSet(shotOpt) && !instance.acquire()) return 0;

    // The user's model files are read before the keyboard thread exists (the model table is not thread safe).
    // Smoke tests and the fake backend ignore the real folder unless one is named.
    if (!parser.isSet(fakeOpt) || parser.isSet(modelsOpt)) {
        const ccp::ModelFilesReport models =
            ccp::loadModelFiles(parser.isSet(modelsOpt) ? parser.value(modelsOpt) : ccp::defaultModelFilesDir());
        for (const QString &problem : models.problems) qWarning().noquote() << "model files:" << problem;
    }
    ccp::freezeModels(); // the keyboard thread reads the table without a lock from here on

    // Everything the QML scene binds to is created BEFORE the engine, so it is destroyed
    // AFTER it: the scene must never outlive the objects it reads.
    ccp::KeyboardController::BackendFactory factory;
    if (parser.isSet(fakeOpt))
        factory = [] { return std::make_unique<ccp::FakeBackend>(); };
    else
        factory = [] { return std::make_unique<ccp::HidrawBackend>(); };
    // Declared before the controller so they outlive it (the controller's signals use the store).
    std::unique_ptr<ccp::StateStore> store;
    ccp::SavedState saved;
    ccp::KeyboardController controller(factory);
    // The last applied settings. The keyboard cannot be read back, so the app remembers what it sent.
    // A fake keyboard must never overwrite the record of what the real one shows: with --fake-backend
    // (and in smoke tests) the store is off unless a state file is named explicitly.
    if (!parser.isSet(noStateOpt) && (!parser.isSet(fakeOpt) || parser.isSet(stateOpt))) {
        const QString file = parser.isSet(stateOpt)
            ? parser.value(stateOpt)
            : QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/last-applied.json";
        store = std::make_unique<ccp::StateStore>(file);
        saved = store->load();
        QObject::connect(&controller, &ccp::KeyboardController::effectApplied, &app,
                         [&store](const ccp::proto::Effect &e) { store->saveEffect(e); });
        QObject::connect(&controller, &ccp::KeyboardController::frameApplied, &app,
                         [&store](const ccp::FrameRequest &f) { store->saveFrame(f); });
    }

    ccp::EffectCatalog catalog;
    ccp::PreviewAnimator animator;
    ccp::PerKeyEditor editor;
    ccp::GradientEditor gradient;
    const int modeIndex = qBound(0, parser.value(modeOpt).toInt(), static_cast<int>(catalog.modes().size()) - 1);

    // What the controls start with: the last applied settings, if there are any.
    const ccp::StartValues start = ccp::startValuesFrom(saved, catalog, modeIndex, parser.isSet(perKeyOpt));
    if (saved.frame) editor.restore(saved.frame->frame, saved.frame->brightness);

    // Unverified models are confirmed once. The answers are kept next to the state file, never by the fake keyboard
    // unless a state file is named (same rule as the saved lighting).
    if (!parser.isSet(noStateOpt) && (!parser.isSet(fakeOpt) || parser.isSet(stateOpt))) {
        const QString file = (parser.isSet(stateOpt) ? QFileInfo(parser.value(stateOpt)).absolutePath()
                                                     : QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)) +
                             "/confirmed-models.json";
        controller.setConfirmedModels(ccp::loadConfirmedModels(file));
        QObject::connect(&controller, &ccp::KeyboardController::modelConfirmed, &app, [file](int pid) {
            auto pids = ccp::loadConfirmedModels(file);
            pids.insert(pid);
            ccp::saveConfirmedModels(file, pids);
        });
    }

    // Every picture follows the keys the connected keyboard has.
    QObject::connect(&controller, &ccp::KeyboardController::layoutChanged, &app,
                     [&](const ccp::DrawnLayout &layout) {
                         animator.setLayout(layout);
                         editor.setLayout(layout);
                         gradient.setLayout(layout);
                     });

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
                                 {"gradient", QVariant::fromValue(&gradient)},
                                 {"startPerKey", start.perKey},
                                 {"startGradient", parser.isSet(gradientOpt)},
                                 {"startAbout", parser.isSet(aboutOpt)},
                                 {"restored", start.restored},
                                 {"initialEffectColor", start.color},
                                 {"initialRainbow", start.rainbow},
                                 {"initialSpeedValue", start.speedSlider},
                                 {"initialBrightness", start.brightness},
                                 {"initialIndex", start.modeIndex}});
    engine.loadFromModule("ColorCherryPick", "Main");
    QObject::connect(&instance, &ccp::SingleInstance::raiseRequested, &app, [&engine] {
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0))) {
            window->showNormal(); // un-minimise
            window->raise();
            window->requestActivate();
        }
    });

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
