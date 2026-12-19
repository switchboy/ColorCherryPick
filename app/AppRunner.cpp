#include "app/AppRunner.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>

#include "app/ConfirmedModels.h"
#include "app/EffectCatalog.h"
#include "app/GradientEditor.h"
#include "app/ModelFiles.h"
#include "app/PerKeyEditor.h"
#include "app/PreviewAnimator.h"
#include "app/SingleInstance.h"
#include "app/StartValues.h"
#include "app/StateStore.h"
#include "core/Models.h"

namespace ccp {

void configureApplication(QGuiApplication &app) {
    app.setApplicationName("ColorCherryPick");
    app.setApplicationVersion(QStringLiteral(CCP_VERSION)); // shown in the About dialog
    app.setDesktopFileName("colorcherrypick");
}

int runApp(QGuiApplication &app, const AppConfig &config) {
    // One window at a time.
    SingleInstance instance(SingleInstance::defaultSocketPath());
    if (config.singleInstance && !instance.acquire()) return 0;

    // The user's model files are read before the keyboard thread exists (the model table is not thread safe).
    if (config.loadModelFiles) {
        const ModelFilesReport models = loadModelFiles(config.modelsDir ? *config.modelsDir : defaultModelFilesDir());
        for (const QString &problem : models.problems) qWarning().noquote() << "model files:" << problem;
    }
    freezeModels(); // the keyboard thread reads the table without a lock from here on

    // Everything the QML scene binds to is created BEFORE the engine, so it is destroyed
    // AFTER it: the scene must never outlive the objects it reads.
    // Declared before the controller so they outlive it (the controller's signals use the store).
    std::unique_ptr<StateStore> store;
    SavedState saved;
    KeyboardController controller(config.factory);
    // The last applied settings. The keyboard cannot be read back, so the app remembers what it sent.
    const QString stateFile = config.stateFile ? *config.stateFile
                                               : QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/last-applied.json";
    if (config.useState) {
        store = std::make_unique<StateStore>(stateFile);
        saved = store->load();
        QObject::connect(&controller, &KeyboardController::effectApplied, &app,
                         [&store](const proto::Effect &e) { store->saveEffect(e); });
        QObject::connect(&controller, &KeyboardController::frameApplied, &app,
                         [&store](const FrameRequest &f) { store->saveFrame(f); });
    }

    EffectCatalog catalog;
    PreviewAnimator animator;
    PerKeyEditor editor;
    GradientEditor gradient;
    const int modeIndex = qBound(0, config.startMode, static_cast<int>(catalog.modes().size()) - 1);

    // What the controls start with: the last applied settings, if there are any.
    const StartValues start = startValuesFrom(saved, catalog, modeIndex, config.startPerKey);
    if (saved.frame) editor.restore(saved.frame->frame, saved.frame->brightness);

    // Unverified models are confirmed once. The answers are kept next to the state file.
    if (config.useState) {
        const QString file = QFileInfo(stateFile).absolutePath() + "/confirmed-models.json";
        controller.setConfirmedModels(loadConfirmedModels(file));
        QObject::connect(&controller, &KeyboardController::modelConfirmed, &app, [file](int pid) {
            auto pids = loadConfirmedModels(file);
            pids.insert(pid);
            saveConfirmedModels(file, pids);
        });
    }

    // Every picture follows the keys the connected keyboard has.
    QObject::connect(&controller, &KeyboardController::layoutChanged, &app, [&](const DrawnLayout &layout) {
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
                                 {"startGradient", config.startGradient},
                                 {"startAbout", config.startAbout},
                                 {"restored", start.restored},
                                 {"initialEffectColor", start.color},
                                 {"initialRainbow", start.rainbow},
                                 {"initialSpeedValue", start.speedSlider},
                                 {"initialBrightness", start.brightness},
                                 {"initialIndex", start.modeIndex}});
    engine.loadFromModule("ColorCherryPick", "Main");
    QObject::connect(&instance, &SingleInstance::raiseRequested, &app, [&engine] {
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0))) {
            window->showNormal(); // un-minimise
            window->raise();
            window->requestActivate();
        }
    });

    if (config.smokeTest) {
        QTimer::singleShot(500, &app, [&] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
            // Close the window like a user does: the application then quits through the normal path
            // and tears the scene down, which is where "Cannot read property of null" can show up.
            if (window) window->close();
            else QCoreApplication::exit(1);
        });
    }
    if (!config.screenshotFile.isEmpty()) {
        const QString file = config.screenshotFile;
        QTimer::singleShot(1200, &app, [&engine, file] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
            const bool ok = window && window->grabWindow().save(file);
            QCoreApplication::exit(ok ? 0 : 1);
        });
    }
    return app.exec();
}

} // namespace ccp
