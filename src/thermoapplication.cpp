#include "thermoapplication.h"
#include "configdialog.h"

#include <QtConcurrent>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QWindow>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QSystemTrayIcon>

namespace {

QColor loadColor(QSettings &s, const char *key, const QString &hex)
{
    return QColor(s.value(QString::fromUtf8(key), hex).toString());
}

} // namespace

ThermoApplication::~ThermoApplication()
{
    for (SensorTrayIcon *icone : {m_trayCpu, m_trayGpu, m_trayRam, m_trayDisk, m_trayNet}) {
        if (icone) {
            icone->setContextMenu(nullptr);
        }
    }
    qDeleteAll(m_menusBandeja);
    m_menusBandeja.clear();
    delete m_config;
    m_config = nullptr;
}

ThermoApplication::ThermoApplication(QObject *parent)
    : QObject(parent)
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    m_trayCpu = new SensorTrayIcon(SensorTrayIcon::Kind::Cpu, m_corCpu, this);
    m_trayGpu = new SensorTrayIcon(SensorTrayIcon::Kind::Gpu, m_corGpu, this);
    m_trayRam = new SensorTrayIcon(SensorTrayIcon::Kind::Ram, m_corRam, this);
    m_trayDisk = new SensorTrayIcon(SensorTrayIcon::Kind::Disk, m_corDisk, this);
    m_trayNet = new SensorTrayIcon(SensorTrayIcon::Kind::Net, m_corNet, this);

    ligarMenuBandeja();

    loadSettings();
    aplicarCores();
    setLimits(m_tempLimit, m_ramLimit);
    setUseFahrenheit(m_useFahrenheit);
    
    m_appStartTime = QDateTime::currentDateTime();

    connect(&m_watcher, &QFutureWatcher<SensorSnapshot>::finished, this, &ThermoApplication::onSensorsReadFinished);
    connect(&m_timer, &QTimer::timeout, this, &ThermoApplication::refreshAll);
    m_timer.start();
    m_sensors.resetNetworkBaseline();
    m_sensors.resetCpuBaseline();
    SensorTrayIcon::aquecerFontes();
    QTimer::singleShot(0, this, &ThermoApplication::iniciarBandejaAdiado);
}

void ThermoApplication::iniciarBandejaAdiado()
{
    refreshAll();
    applyVisibility();
}

void ThermoApplication::aoAtivarIconeBandeja(QSystemTrayIcon::ActivationReason motivo)
{
    if (motivo == QSystemTrayIcon::Trigger) {
        refreshAll();
    } else if (motivo == QSystemTrayIcon::DoubleClick) {
        openConfig();
    } else if (motivo == QSystemTrayIcon::Context) {
        // Fallback Wayland: se o Plasma nao abrir o menu DBus, forcar popup
        if (auto *icone = qobject_cast<QSystemTrayIcon *>(sender())) {
            if (QMenu *menu = icone->contextMenu()) {
                menu->popup(QCursor::pos());
            }
        }
    }
}

void ThermoApplication::mostrarMenuBandeja()
{
    QMenu menu;
    menu.setObjectName(QStringLiteral("agildo_thermo_tray_menu"));
    preencherMenuBandeja(&menu);
    menu.popup(QCursor::pos());
}

void ThermoApplication::ligarMenuBandeja()
{
    qDeleteAll(m_menusBandeja);
    m_menusBandeja.clear();

    for (SensorTrayIcon *icone : {m_trayCpu, m_trayGpu, m_trayRam, m_trayDisk, m_trayNet}) {
        if (!icone) {
            continue;
        }
        auto *menu = new QMenu;
        menu->setObjectName(QStringLiteral("agildo_thermo_tray_menu"));
        preencherMenuBandeja(menu);
        m_menusBandeja.append(menu);
        icone->definirMenuBandeja(menu);

        connect(icone, &QSystemTrayIcon::activated, this, &ThermoApplication::aoAtivarIconeBandeja);
    }
}

QMap<QString, QColor> ThermoApplication::sensorColors() const
{
    return {
        {QStringLiteral("cpu"), m_corCpu},
        {QStringLiteral("gpu"), m_corGpu},
        {QStringLiteral("ram"), m_corRam},
        {QStringLiteral("disk"), m_corDisk},
        {QStringLiteral("net"), m_corNet},
    };
}

void ThermoApplication::setSensorColors(const QMap<QString, QColor> &cores)
{
    if (cores.contains(QStringLiteral("cpu"))) {
        m_corCpu = cores.value(QStringLiteral("cpu"));
    }
    if (cores.contains(QStringLiteral("gpu"))) {
        m_corGpu = cores.value(QStringLiteral("gpu"));
    }
    if (cores.contains(QStringLiteral("ram"))) {
        m_corRam = cores.value(QStringLiteral("ram"));
    }
    if (cores.contains(QStringLiteral("disk"))) {
        m_corDisk = cores.value(QStringLiteral("disk"));
    }
    if (cores.contains(QStringLiteral("net"))) {
        m_corNet = cores.value(QStringLiteral("net"));
    }
    aplicarCores();
}

void ThermoApplication::aplicarCores()
{
    if (!m_trayCpu) {
        return;
    }
    m_trayCpu->setAccentColor(m_corCpu);
    m_trayGpu->setAccentColor(m_corGpu);
    m_trayRam->setAccentColor(m_corRam);
    m_trayDisk->setAccentColor(m_corDisk);
    m_trayNet->setAccentColor(m_corNet);
}

void ThermoApplication::loadSettings()
{
    QSettings s(QStringLiteral("AgildoSoft"), QStringLiteral("ThermoCpp"));
    m_showCpu = s.value(QStringLiteral("show_cpu"), true).toBool();
    m_showGpu = s.value(QStringLiteral("show_gpu"), true).toBool();
    m_showRam = s.value(QStringLiteral("show_ram"), true).toBool();
    m_showDisk = s.value(QStringLiteral("show_disk"), true).toBool();
    m_showNet = s.value(QStringLiteral("show_net"), true).toBool();
    m_tempLimit = s.value(QStringLiteral("limite_temp"), 80).toInt();
    m_ramLimit = s.value(QStringLiteral("limite_ram"), 90).toInt();
    m_diskPath = s.value(QStringLiteral("disk_path"), QStringLiteral("/")).toString();
    if (m_diskPath.isEmpty()) {
        m_diskPath = QStringLiteral("/");
    }
    m_cheatsWithSudo = s.value(QStringLiteral("cheats_com_sudo"), false).toBool();
    m_autostart = s.value(QStringLiteral("autostart"), false).toBool();
    m_useFahrenheit = s.value(QStringLiteral("use_fahrenheit"), false).toBool();
    m_notifications = s.value(QStringLiteral("notifications"), true).toBool();
    const int ms = s.value(QStringLiteral("intervalo"), 1000).toInt();
    m_timer.setInterval(ms);

    m_corCpu = loadColor(s, "cor_cpu", QStringLiteral("#00ffff"));
    m_corGpu = loadColor(s, "cor_gpu", QStringLiteral("#ff00ff"));
    m_corRam = loadColor(s, "cor_ram", QStringLiteral("#89cff0"));
    m_corDisk = loadColor(s, "cor_disk", QStringLiteral("#f39c12"));
    m_corNet = loadColor(s, "cor_net", QStringLiteral("#2ecc71"));
}

void ThermoApplication::saveSettings()
{
    QSettings s(QStringLiteral("AgildoSoft"), QStringLiteral("ThermoCpp"));
    s.setValue(QStringLiteral("show_cpu"), m_showCpu);
    s.setValue(QStringLiteral("show_gpu"), m_showGpu);
    s.setValue(QStringLiteral("show_ram"), m_showRam);
    s.setValue(QStringLiteral("show_disk"), m_showDisk);
    s.setValue(QStringLiteral("show_net"), m_showNet);
    s.setValue(QStringLiteral("limite_temp"), m_tempLimit);
    s.setValue(QStringLiteral("limite_ram"), m_ramLimit);
    s.setValue(QStringLiteral("intervalo"), m_timer.interval());
    s.setValue(QStringLiteral("disk_path"), m_diskPath);
    s.setValue(QStringLiteral("cheats_com_sudo"), m_cheatsWithSudo);
    s.setValue(QStringLiteral("autostart"), m_autostart);
    s.setValue(QStringLiteral("use_fahrenheit"), m_useFahrenheit);
    s.setValue(QStringLiteral("notifications"), m_notifications);
    s.setValue(QStringLiteral("cor_cpu"), m_corCpu.name());
    s.setValue(QStringLiteral("cor_gpu"), m_corGpu.name());
    s.setValue(QStringLiteral("cor_ram"), m_corRam.name());
    s.setValue(QStringLiteral("cor_disk"), m_corDisk.name());
    s.setValue(QStringLiteral("cor_net"), m_corNet.name());
}

void ThermoApplication::setVisibility(bool cpu, bool gpu, bool ram, bool disk, bool net)
{
    m_showCpu = cpu;
    m_showGpu = gpu;
    m_showRam = ram;
    m_showDisk = disk;
    m_showNet = net;
    applyVisibility();
}

void ThermoApplication::setLimits(int tempC, int ramPct)
{
    m_tempLimit = tempC;
    m_ramLimit = ramPct;
    for (auto *t : {m_trayCpu, m_trayGpu, m_trayRam, m_trayDisk, m_trayNet}) {
        if (t) {
            t->setLimits(tempC, ramPct);
        }
    }
}

void ThermoApplication::setUpdateIntervalMs(int ms)
{
    m_timer.setInterval(ms);
}

void ThermoApplication::setDiskPath(const QString &path)
{
    m_diskPath = path.isEmpty() ? QStringLiteral("/") : path;
}

void ThermoApplication::setCheatsWithSudo(bool on)
{
    m_cheatsWithSudo = on;
}

void ThermoApplication::setAutostart(bool autostart)
{
    m_autostart = autostart;
    
    QDir autostartDir(QDir::homePath() + QStringLiteral("/.config/autostart"));
    if (!autostartDir.exists()) {
        autostartDir.mkpath(QStringLiteral("."));
    }
    
    const QString desktopFile = autostartDir.filePath(QStringLiteral("agildothermo.desktop"));
    if (autostart) {
        QFile f(desktopFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&f);
            out << "[Desktop Entry]\n"
                << "Type=Application\n"
                << "Name=Agildo Thermo C++\n"
                << "Exec=" << QCoreApplication::applicationFilePath() << "\n"
                << "Hidden=false\n"
                << "NoDisplay=false\n"
                << "X-GNOME-Autostart-enabled=true\n";
        }
    } else {
        QFile::remove(desktopFile);
    }
}

void ThermoApplication::setUseFahrenheit(bool use)
{
    m_useFahrenheit = use;
    for (auto *t : {m_trayCpu, m_trayGpu, m_trayRam, m_trayDisk, m_trayNet}) {
        if (t) {
            t->setUseFahrenheit(use);
        }
    }
}

void ThermoApplication::setNotificationsEnabled(bool enabled)
{
    m_notifications = enabled;
}

void ThermoApplication::applyVisibility()
{
    if (!m_trayCpu) {
        return;
    }
    m_trayCpu->setVisible(m_showCpu);
    m_trayGpu->setVisible(m_showGpu);
    m_trayRam->setVisible(m_showRam);
    m_trayDisk->setVisible(m_showDisk);
    m_trayNet->setVisible(m_showNet);
}

void ThermoApplication::preencherMenuBandeja(QMenu *menu)
{
    if (!menu) {
        return;
    }

    auto addActionId = [menu](const QString &id, const QString &text) -> QAction * {
        QAction *a = menu->addAction(text);
        a->setObjectName(id);
        return a;
    };
    auto addSeparadorId = [menu](const QString &id) {
        QAction *sep = menu->addAction(QString());
        sep->setSeparator(true);
        sep->setObjectName(id);
    };

    QAction *cabecalho = addActionId(QStringLiteral("agildo_header"), QStringLiteral("Agildo Thermo C++ v1.0.0"));
    cabecalho->setEnabled(false);
    addSeparadorId(QStringLiteral("agildo_sep_header"));
    QAction *actPrefs = addActionId(QStringLiteral("agildo_prefs"), QStringLiteral("Painel de configurações…"));
    addSeparadorId(QStringLiteral("agildo_sep_prefs"));
    QAction *actRefresh = addActionId(QStringLiteral("agildo_refresh"), QStringLiteral("Atualizar agora"));
    addSeparadorId(QStringLiteral("agildo_sep_refresh"));
    QAction *actSpecs = addActionId(QStringLiteral("agildo_specs"), QStringLiteral("Abrir Agildo Specs"));
    QAction *actDock = addActionId(QStringLiteral("agildo_dock"), QStringLiteral("Abrir Agildo Dock"));
    QAction *actCheats = addActionId(QStringLiteral("agildo_cheats"), QStringLiteral("Abrir Agildo Cheats"));
    addSeparadorId(QStringLiteral("agildo_sep_quit"));
    QAction *actQuit = addActionId(QStringLiteral("agildo_quit"), QStringLiteral("Sair"));

    connect(actRefresh, &QAction::triggered, this, &ThermoApplication::refreshAll);
    connect(actSpecs, &QAction::triggered, this, [this]() { launchExternal(QStringLiteral("agildospecs")); });
    connect(actDock, &QAction::triggered, this, [this]() { launchExternal(QStringLiteral("agildodock")); });
    connect(actCheats, &QAction::triggered, this, [this]() { launchCheats(); });
    connect(actPrefs, &QAction::triggered, this, &ThermoApplication::openConfig);
    connect(actQuit, &QAction::triggered, this, &ThermoApplication::quitApp);
}

void ThermoApplication::launchExternal(const QString &program) const
{
    if (QProcess::startDetached(program, {}, QDir::homePath())) {
        return;
    }
    const QString script = QDir::homePath() + QStringLiteral("/ScriptsAgildo/") + program + QStringLiteral(".py");
    if (QFile::exists(script)) {
        QProcess::startDetached(QStringLiteral("python3"), {script}, QFileInfo(script).absolutePath());
    }
}

void ThermoApplication::launchCheats() const
{
    QString executavel;
    const QString home = QDir::homePath();
    const QStringList pastas = {QStringLiteral("AgildoCheats"), QStringLiteral("agildocheats")};
    for (const QString &pasta : pastas) {
        const QString legado = home + QStringLiteral("/Apps/") + pasta + QLatin1Char('/') + pasta;
        if (QFile::exists(legado)) {
            executavel = legado;
            break;
        }
    }
    if (executavel.isEmpty()) {
        executavel = QStandardPaths::findExecutable(QStringLiteral("agildocheats"));
    }
    if (executavel.isEmpty()) {
        if (m_trayCpu) {
            m_trayCpu->showMessage(QStringLiteral("Agildo Thermo"),
                                   QStringLiteral("Agildo Cheats não encontrado."),
                                   QSystemTrayIcon::Warning, 4000);
        }
        return;
    }

    QStringList args;
    if (m_cheatsWithSudo) {
        if (!QStandardPaths::findExecutable(QStringLiteral("kdesu")).isEmpty()) {
            args = {QStringLiteral("kdesu"), executavel};
        } else if (!QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()) {
            args = {QStringLiteral("pkexec"), executavel};
        } else {
            args = {executavel};
        }
    } else {
        args = {executavel};
    }
    QProcess::startDetached(args.value(0), args.mid(1), QFileInfo(executavel).absolutePath());
}

void ThermoApplication::openConfig()
{
    if (!m_config) {
        m_config = new ConfigDialog(this, nullptr);
        m_config->setObjectName(QStringLiteral("agildo_thermo_config"));
        m_config->setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint
                                 | Qt::WindowStaysOnTopHint);
    }
    m_config->show();
    m_config->raise();
    m_config->activateWindow();
    if (QWindow *janela = m_config->windowHandle()) {
        janela->requestActivate();
    }
}

void ThermoApplication::refreshAll()
{
    if (!m_trayCpu || m_watcher.isRunning()) {
        return;
    }
    
    QFuture<SensorSnapshot> future = QtConcurrent::run([this]() {
        return m_sensors.read(m_diskPath);
    });
    m_watcher.setFuture(future);
}

void ThermoApplication::onSensorsReadFinished()
{
    if (!m_trayCpu) {
        return;
    }
    const SensorSnapshot s = m_watcher.result();
    
    m_peakCpuTemp = qMax(m_peakCpuTemp, s.cpuTempC);
    m_peakGpuTemp = qMax(m_peakGpuTemp, s.gpuTempC);
    m_peakRam = qMax(m_peakRam, s.ramPercent);
    m_sumCpuTemp += s.cpuTempC;
    m_sumGpuTemp += s.gpuTempC;
    m_sumRam += s.ramPercent;
    m_samplesCount++;

    QString gpuTip;
    if (s.gpuUsagePercent > 0 || !s.gpuVram.isEmpty()) {
        gpuTip = QStringLiteral("Uso: %1%").arg(s.gpuUsagePercent);
        if (!s.gpuVram.isEmpty()) {
            gpuTip += QStringLiteral(" | VRAM: ") + s.gpuVram;
        }
    }

    const QString cpuTip = QStringLiteral("Uso: %1%").arg(s.cpuUsagePercent);
    m_trayCpu->updateValue(s.cpuTempC, {}, cpuTip);
    m_trayGpu->updateValue(s.gpuTempC, {}, gpuTip);
    m_trayRam->updateValue(s.ramPercent);
    m_trayDisk->updateValue(s.diskPercent);
    m_trayNet->updateValue(0, s.netDown, QStringLiteral("↓%1 ↑%2").arg(s.netDown, s.netUp));

    checkAlerts(s);
}

void ThermoApplication::checkAlerts(const SensorSnapshot &s)
{
    if (!m_notifications) {
        return;
    }
    
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    auto notify = [&](qint64 &last, bool cond, const QString &title, const QString &body) {
        if (!cond || now - last < 60) {
            return;
        }
        last = now;
        if (m_trayCpu) {
            m_trayCpu->showMessage(title, body, QSystemTrayIcon::Warning, 4000);
        }
    };
    notify(m_lastAlertCpu, s.cpuTempC >= m_tempLimit,
           QStringLiteral("CPU quente"),
           QStringLiteral("Temperatura: %1°C").arg(s.cpuTempC));
    notify(m_lastAlertGpu, s.gpuTempC >= m_tempLimit,
           QStringLiteral("GPU quente"),
           QStringLiteral("Temperatura: %1°C").arg(s.gpuTempC));
    notify(m_lastAlertRam, s.ramPercent >= m_ramLimit,
           QStringLiteral("RAM alta"),
           QStringLiteral("Uso: %1%").arg(s.ramPercent));
}

void ThermoApplication::exportStats(const QString &filePath) const
{
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return;
    }
    QTextStream out(&f);
    out << "Agildo Thermo C++ - Relatório de Estatísticas\n";
    out << "Data/Hora: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
    out << "=============================================\n";
    out << "Tempo de Execução (Uptime): " << uptimeSecs() / 60 << " minutos\n\n";
    out << "Picos Registrados:\n";
    out << " - Temperatura Máxima da CPU: " << peakCpuTemp() << " °C\n";
    out << " - Temperatura Máxima da GPU: " << peakGpuTemp() << " °C\n";
    out << " - Uso Máximo de RAM: " << peakRam() << " %\n\n";
    out << "Médias:\n";
    out << " - Temperatura Média da CPU: " << avgCpuTemp() << " °C\n";
    out << " - Temperatura Média da GPU: " << avgGpuTemp() << " °C\n";
    out << " - Uso Médio de RAM: " << avgRam() << " %\n";
}

void ThermoApplication::quitApp()
{
    QCoreApplication::quit();
}
