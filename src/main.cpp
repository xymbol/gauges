// gauges: instruments for the car screen, from the car's own data through carscreen.

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "dashboard.h"
#include "instruments.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("gauges");
    app.setApplicationVersion("0.1.0");

    // Matches the window to gauges.desktop, so the compositor (Wayland app_id) and the
    // launcher pick up the installed icon.
    app.setDesktopFileName("gauges");
    app.setWindowIcon(QIcon::fromTheme("gauges"));

    QCommandLineParser parser;
    parser.setApplicationDescription("Instruments for the car screen, from carscreen's events socket.");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption socket("socket", "carscreen's events socket.", "path", Backend::defaultSocket());
    QCommandLineOption obdSocket("obd-socket", "An OBD source's socket, sending engine events.", "path",
                                 Backend::defaultObdSocket());
    QCommandLineOption demo("demo", "Play a made-up drive, no car needed.");
    QCommandLineOption noObd("no-obd", "With --demo: no engine data, as without an OBD adapter.");
    QCommandLineOption replay("replay", "Play a recorded events file, looping.", "file");
    QCommandLineOption speed("speed", "Replay this many times faster.", "factor", "1");
    QCommandLineOption fullscreen("fullscreen", "Start full screen.");
    parser.addOptions({socket, obdSocket, demo, noObd, replay, speed, fullscreen});
    parser.process(app);

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is re-evaluated when
    // the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Instruments instruments;
    Dashboard dashboard;
    Backend backend(&instruments, &dashboard);
    if (parser.isSet(demo)) {
        backend.startDemo(!parser.isSet(noObd));
    } else if (parser.isSet(replay)) {
        if (!backend.startReplay(parser.value(replay), parser.value(speed).toDouble())) {
            qCritical("gauges: no events in %s", qPrintable(parser.value(replay)));
            return 1;
        }
    } else {
        backend.connectSocket(parser.value(socket), parser.value(obdSocket));
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("startFullScreen", parser.isSet(fullscreen));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
