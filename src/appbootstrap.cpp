#include "appbootstrap.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>

namespace {

QString substituirExecNoDesktop(const QString &conteudo, const QString &execPath)
{
    QStringList linhas;
    for (const QString &linha : conteudo.split(QLatin1Char('\n'))) {
        if (linha.startsWith(QStringLiteral("Exec="))) {
            linhas << QStringLiteral("Exec=%1").arg(execPath);
        } else {
            linhas << linha;
        }
    }
    return linhas.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString lerDesktopModelo()
{
    const QStringList candidatos = {
        QStringLiteral(":/data/org.agildosoft.agildothermo.desktop"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../data/org.agildosoft.agildothermo.desktop"),
        QDir::homePath() + QStringLiteral("/AgildoThermoCpp/data/org.agildosoft.agildothermo.desktop"),
    };
    for (const QString &path : candidatos) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return QTextStream(&f).readAll();
        }
    }
    return QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Agildo Thermo\n"
        "Exec=agildothermo\n"
        "Icon=org.agildosoft.agildothermo\n"
        "Terminal=false\n"
        "Categories=Utility;System;Monitor;\n");
}

} // namespace

namespace AppBootstrap {

QString resolveThermoIconPath()
{
    const QStringList candidatos = {
        QStringLiteral(":/icons/org.agildosoft.agildothermo.svg"),
        QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                               QStringLiteral("icons/hicolor/scalable/apps/org.agildosoft.agildothermo.svg")),
        QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                             QStringLiteral("icons/hicolor/scalable/apps/agildothermo.svg")),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../share/icons/hicolor/scalable/apps/org.agildosoft.agildothermo.svg"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../data/icons/hicolor/scalable/apps/org.agildosoft.agildothermo.svg"),
    };
    for (const QString &path : candidatos) {
        if (!path.isEmpty() && QFile::exists(path)) {
            return path;
        }
    }
    return {};
}

void garantirEntradaDesktop()
{
    const QString sistema1 = QStringLiteral("/usr/share/applications/org.agildosoft.agildothermo.desktop");
    const QString sistema2 = QStringLiteral("/usr/share/applications/agildothermo.desktop");
    if (QFile::exists(sistema1) || QFile::exists(sistema2)) {
        return;
    }

    const QString pastaApps = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if (pastaApps.isEmpty()) {
        return;
    }
    QDir().mkpath(pastaApps);
    const QString destino = pastaApps + QStringLiteral("/org.agildosoft.agildothermo.desktop");
    const QString execPath = QFileInfo(QCoreApplication::applicationFilePath()).absoluteFilePath();
    const QString conteudo = substituirExecNoDesktop(lerDesktopModelo(), execPath);

    QFile f(destino);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return;
    }
    QTextStream(&f) << conteudo;
    f.close();

    const QString upd = QStandardPaths::findExecutable(QStringLiteral("update-desktop-database"));
    if (!upd.isEmpty()) {
        QProcess::execute(upd, {pastaApps});
    }
}

void configurarIdentidadeApp()
{
    QCoreApplication::setApplicationName(QStringLiteral("AgildoThermo"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.1"));
    QCoreApplication::setOrganizationName(QStringLiteral("AgildoSoft"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("agildosoft.local"));
}

} // namespace AppBootstrap
