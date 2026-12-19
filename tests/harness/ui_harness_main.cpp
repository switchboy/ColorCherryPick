// The UI test harness: the same window and wiring as the shipped program, but with an in-memory fake keyboard and the options
// that tests and screenshots need. Not installed. `ctest` runs it for the smoke tests; developers use it to try the UI without
// hardware and to take screenshots:
//   ccp-ui-harness --fake-backend --no-state --per-key --screenshot out.png

#include <QCommandLineParser>
#include <QGuiApplication>

#include "app/AppRunner.h"
#include "backend/HidrawBackend.h"
#include "tests/support/FakeBackend.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    ccp::configureApplication(app);

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption fakeOpt("fake-backend", "Run without hardware (in-memory keyboard).");
    QCommandLineOption smokeOpt("smoke-test", "Load the UI, then exit 0 (exit 1 if it failed).");
    QCommandLineOption shotOpt("screenshot", "Save a PNG of the window, then exit.", "file");
    QCommandLineOption modeOpt("mode", "Start with the effect at this list index.", "index", "0");
    QCommandLineOption perKeyOpt("per-key", "Start on the per-key tab.");
    QCommandLineOption gradientOpt("gradient", "Start on the gradient tab.");
    QCommandLineOption aboutOpt("open-about", "Open the About dialog at start.");
    QCommandLineOption modelsOpt("models-dir", "Read model files from this folder instead of ~/.config/ColorCherryPick/models.", "dir");
    QCommandLineOption stateOpt("state-file", "Remember the last applied settings in this file.", "file");
    QCommandLineOption noStateOpt("no-state", "Neither load nor save the last applied settings.");
    parser.addOptions({fakeOpt, smokeOpt, shotOpt, modeOpt, perKeyOpt, gradientOpt, aboutOpt, modelsOpt, stateOpt, noStateOpt});
    parser.process(app);

    const bool fake = parser.isSet(fakeOpt);
    ccp::AppConfig config;
    if (fake) config.factory = [] { return std::make_unique<ccp::FakeBackend>(); };
    else config.factory = [] { return std::make_unique<ccp::HidrawBackend>(); };

    // Tests, screenshots and the fake keyboard run beside the real app, and a fake keyboard must never overwrite the record of
    // what the real one shows: the state and the user's model files are only used with the real keyboard, unless named.
    config.singleInstance = !fake && !parser.isSet(smokeOpt) && !parser.isSet(shotOpt);
    config.useState = !parser.isSet(noStateOpt) && (!fake || parser.isSet(stateOpt));
    if (parser.isSet(stateOpt)) config.stateFile = parser.value(stateOpt);
    config.loadModelFiles = !fake || parser.isSet(modelsOpt);
    if (parser.isSet(modelsOpt)) config.modelsDir = parser.value(modelsOpt);

    config.startMode = parser.value(modeOpt).toInt();
    config.startPerKey = parser.isSet(perKeyOpt);
    config.startGradient = parser.isSet(gradientOpt);
    config.startAbout = parser.isSet(aboutOpt);
    config.smokeTest = parser.isSet(smokeOpt);
    config.screenshotFile = parser.value(shotOpt);
    return ccp::runApp(app, config);
}
