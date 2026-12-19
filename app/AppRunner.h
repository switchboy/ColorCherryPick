#pragma once

// Everything the program does after its command line is understood: read the model files, build the controller and the
// editors, load the QML window and run the event loop. The shipped executable (app/main.cpp) and the UI test harness
// (tests/harness) differ only in the AppConfig they hand over, so the shipped program carries no test flags and no fake keyboard.

#include <QGuiApplication>
#include <QString>

#include <optional>

#include "app/KeyboardController.h"

namespace ccp {

struct AppConfig {
    KeyboardController::BackendFactory factory; // required: the keyboard to talk to

    bool singleInstance = true;                 // a second start raises the first window and exits
    bool useState = true;                       // remember (and restore) the last applied settings and the confirmed models
    std::optional<QString> stateFile;           // default: ~/.config/ColorCherryPick/last-applied.json
    bool loadModelFiles = true;                 // the user's model files
    std::optional<QString> modelsDir;           // default: ~/.config/ColorCherryPick/models

    // For the test harness and screenshots only (the shipped program never sets them).
    int startMode = 0;
    bool startPerKey = false;
    bool startGradient = false;
    bool startAbout = false;
    bool smokeTest = false;                     // load the UI, close it, exit 0 (1 on failure)
    QString screenshotFile;                     // save a PNG of the window, then exit
};

// Name, version and desktop file of the application (shown in the About dialog and used by the desktop).
void configureApplication(QGuiApplication &app);

// Runs the program; returns its exit code.
int runApp(QGuiApplication &app, const AppConfig &config);

} // namespace ccp
