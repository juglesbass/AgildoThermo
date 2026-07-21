#pragma once

#include <QColor>
#include <QMap>
#include <QList>
#include <QObject>
#include <QTimer>

#include "sensorsbackend.h"
#include "sensorstrayicon.h"

#include <QDateTime>
#include <QFutureWatcher>
#include <QSystemTrayIcon>

class QMenu;
class ConfigDialog;

class ThermoApplication : public QObject {
    Q_OBJECT
public:
    explicit ThermoApplication(QObject *parent = nullptr);
    ~ThermoApplication() override;

    bool showCpu() const { return m_showCpu; }
    bool showGpu() const { return m_showGpu; }
    bool showRam() const { return m_showRam; }
    bool showDisk() const { return m_showDisk; }
    bool showNet() const { return m_showNet; }
    int tempLimit() const { return m_tempLimit; }
    int ramLimit() const { return m_ramLimit; }
    int updateIntervalMs() const { return m_timer.interval(); }
    QString diskPath() const { return m_diskPath; }
    bool cheatsWithSudo() const { return m_cheatsWithSudo; }
    bool autostart() const { return m_autostart; }
    bool useFahrenheit() const { return m_useFahrenheit; }
    bool notificationsEnabled() const { return m_notifications; }
    
    int peakCpuTemp() const { return m_peakCpuTemp; }
    int peakGpuTemp() const { return m_peakGpuTemp; }
    int peakRam() const { return m_peakRam; }
    qint64 uptimeSecs() const { return m_appStartTime.secsTo(QDateTime::currentDateTime()); }
    int avgCpuTemp() const { return m_samplesCount ? m_sumCpuTemp / m_samplesCount : 0; }
    int avgGpuTemp() const { return m_samplesCount ? m_sumGpuTemp / m_samplesCount : 0; }
    int avgRam() const { return m_samplesCount ? m_sumRam / m_samplesCount : 0; }

    QMap<QString, QColor> sensorColors() const;

    void setVisibility(bool cpu, bool gpu, bool ram, bool disk, bool net);
    void setLimits(int tempC, int ramPct);
    void setUpdateIntervalMs(int ms);
    void setSensorColors(const QMap<QString, QColor> &cores);
    void setDiskPath(const QString &path);
    void setCheatsWithSudo(bool on);
    void setAutostart(bool autostart);
    void setUseFahrenheit(bool use);
    void setNotificationsEnabled(bool enabled);
    void saveSettings();
    void openConfig();
    void refreshAll();
    void exportStats(const QString &filePath) const;

public slots:
    void quitApp();

private slots:
    void aoAtivarIconeBandeja(QSystemTrayIcon::ActivationReason motivo);
    void iniciarBandejaAdiado();
    void onSensorsReadFinished();

private:
    void loadSettings();
    void aplicarCores();
    void ligarMenuBandeja();
    void preencherMenuBandeja(QMenu *menu);
    void mostrarMenuBandeja();
    void applyVisibility();
    void checkAlerts(const SensorSnapshot &s);
    void launchExternal(const QString &program) const;
    void launchCheats() const;

    SensorsBackend m_sensors;
    SensorTrayIcon *m_trayCpu = nullptr;
    SensorTrayIcon *m_trayGpu = nullptr;
    SensorTrayIcon *m_trayRam = nullptr;
    SensorTrayIcon *m_trayDisk = nullptr;
    SensorTrayIcon *m_trayNet = nullptr;
    QTimer m_timer;
    ConfigDialog *m_config = nullptr;
    QList<QMenu *> m_menusBandeja;
    QFutureWatcher<SensorSnapshot> m_watcher;

    bool m_showCpu = true;
    bool m_showGpu = true;
    bool m_showRam = true;
    bool m_showDisk = true;
    bool m_showNet = true;
    int m_tempLimit = 80;
    int m_ramLimit = 90;
    bool m_cheatsWithSudo = false;
    bool m_autostart = false;
    bool m_useFahrenheit = false;
    bool m_notifications = true;
    QString m_diskPath = QStringLiteral("/");
    QColor m_corCpu = QColor(QStringLiteral("#00ffff"));
    QColor m_corGpu = QColor(QStringLiteral("#ff00ff"));
    QColor m_corRam = QColor(QStringLiteral("#89cff0"));
    QColor m_corDisk = QColor(QStringLiteral("#f39c12"));
    QColor m_corNet = QColor(QStringLiteral("#2ecc71"));
    qint64 m_lastAlertCpu = 0;
    qint64 m_lastAlertGpu = 0;
    qint64 m_lastAlertRam = 0;
    
    int m_peakCpuTemp = 0;
    int m_peakGpuTemp = 0;
    int m_peakRam = 0;
    qint64 m_samplesCount = 0;
    qint64 m_sumCpuTemp = 0;
    qint64 m_sumGpuTemp = 0;
    qint64 m_sumRam = 0;
    QDateTime m_appStartTime;
};
