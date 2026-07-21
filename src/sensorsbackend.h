#pragma once

#include <QString>

/// Leitura de sensores via sysfs e /proc (sem psutil).
struct SensorSnapshot {
    int cpuTempC = 0;
    int cpuUsagePercent = 0;
    int gpuTempC = 0;
    int ramPercent = 0;
    int diskPercent = 0;
    QString netDown;
    QString netUp;
    QString gpuVram;
    int gpuUsagePercent = 0;
};

class SensorsBackend {
public:
    SensorsBackend();

    SensorSnapshot read(const QString &diskMount = QStringLiteral("/")) const;
    void resetNetworkBaseline();
    void resetCpuBaseline();
    int readDiskPercentForPath(const QString &mountPoint) const;

private:
    static int readIntFile(const QString &path, int divisor = 1);
    static QString readStringFile(const QString &path);
    int readCpuTempC() const;
    int readCpuUsagePercent() const;
    bool readCpuJiffies(quint64 &total, quint64 &idle) const;
    void readGpuData(int &temp, int &usagePct, QString &vramStr) const;
    int readRamPercent() const;
    void readNetworkRates(QString &down, QString &up) const;
    static QString formatSpeed(double bytesPerSec);

    QString m_cpuTempPath;
    QString m_gpuTempPath;
    QString m_gpuBusyPath;
    QString m_gpuVramPath;
    mutable quint64 m_lastNetRx = 0;
    mutable quint64 m_lastNetTx = 0;
    mutable qint64 m_lastNetMs = 0;
    mutable bool m_netBaselineSet = false;
    mutable quint64 m_prevCpuTotal = 0;
    mutable quint64 m_prevCpuIdle = 0;
    mutable bool m_cpuBaselineSet = false;
};
