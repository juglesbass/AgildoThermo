#include "appbootstrap.h"
#include "thermoapplication.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QStyle>
#include <QStyleFactory>
#include <QSystemTrayIcon>
#include <QTextStream>

namespace {

QIcon loadThermoIcon()
{
    QIcon icone = QIcon::fromTheme(QStringLiteral("org.agildosoft.agildothermo"));
    if (icone.isNull()) {
        const QString path = AppBootstrap::resolveThermoIconPath();
        if (!path.isEmpty()) {
            icone = QIcon(path);
        }
    }
    if (icone.isNull()) {
        icone = QIcon(QStringLiteral(":/icons/org.agildosoft.agildothermo.svg"));
    }
    return icone;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    // Breeze + QMenu/QDialog no Plasma pode dar SIGSEGV; Fusion e estavel na bandeja
    if (QStyle *estilo = QStyleFactory::create(QStringLiteral("Fusion"))) {
        app.setStyle(estilo);
    }
    AppBootstrap::configurarIdentidadeApp();
    AppBootstrap::garantirEntradaDesktop();
    QGuiApplication::setDesktopFileName(QStringLiteral("org.agildosoft.agildothermo"));
    QApplication::setWindowIcon(loadThermoIcon());
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Monitor CPU/GPU/RAM na bandeja (C++/Qt6)"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        QTextStream(stderr) << "Bandeja do sistema indisponível.\n";
        return 1;
    }

    ThermoApplication thermo;
    QTextStream(stdout) << "Agildo Thermo C++ " << app.applicationVersion()
                        << " — a correr (Fusion). Ctrl+C para sair.\n";
    return app.exec();
}
