#include <QCommandLineParser>
#include <QGuiApplication>

#include "app/AppRunner.h"
#include "backend/HidrawBackend.h"

// The shipped program: the real keyboard, the real settings, one window. It takes no options beyond --help and --version; the
// flags that tests and screenshots need live in a separate executable (tests/harness) that is not installed.
int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    ccp::configureApplication(app);

    QCommandLineParser parser;
    parser.setApplicationDescription("Set the RGB lighting of a Cherry keyboard.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    ccp::AppConfig config;
    config.factory = [] { return std::make_unique<ccp::HidrawBackend>(); };
    return ccp::runApp(app, config);
}
