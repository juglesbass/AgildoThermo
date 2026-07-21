#include "sensorsbackend.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>
#include <QtMath>

#include <sys/statvfs.h>

namespace {

QString findGpuSysfsFile(const QString &fileName)
{
    const QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString &card : drm.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!card.startsWith(QLatin1String("card")) || card.contains(QLatin1Char('-'))) {
            continue;
        }
        const QString deviceBase = drm.filePath(card) + QStringLiteral("/device/");
        const QString direct = deviceBase + fileName;
        if (QFile::exists(direct)) {
            return direct;
        }
        const QDir hwmon(deviceBase + QStringLiteral("hwmon"));
        for (const QString &h : hwmon.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString p = hwmon.filePath(h) + QLatin1Char('/') + fileName;
            if (QFile::exists(p)) {
                return p;
            }
        }
    }
    return {};
}

bool ifaceIgnored(const QString &name)
{
    return name == QLatin1String("lo")
        || name.startsWith(QLatin1String("docker"))
        || name.startsWith(QLatin1String("veth"))
        || name.startsWith(QLatin1String("br-"));
}

} // namespace

SensorsBackend::SensorsBackend()
{
    m_gpuTempPath = findGpuSysfsFile(QStringLiteral("temp1_input"));
    m_gpuBusyPath = findGpuSysfsFile(QStringLiteral("gpu_busy_percent"));
    m_gpuVramPath = findGpuSysfsFile(QStringLiteral("mem_info_vram_used"));

    const QDir hwmon(QStringLiteral("/sys/class/hwmon"));
    for (const QString &entry : hwmon.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = hwmon.filePath(entry);
        const QString name = readStringFile(base + QStringLiteral("/name"));
        if (name == QLatin1String("k10temp") || name == QLatin1String("coretemp") || name == QLatin1String("zenpower")) {
            for (const QString &tempFile : QDir(base).entryList({QStringLiteral("temp*_input")}, QDir::Files)) {
                const QString p = base + QLatin1Char('/') + tempFile;
                if (readIntFile(p, 1000) > 0) {
                    m_cpuTempPath = p;
                    break;
                }
            }
            if (!m_cpuTempPath.isEmpty()) {
                break;
            }
        }
    }
    if (m_cpuTempPath.isEmpty()) {
        const QDir thermal(QStringLiteral("/sys/class/thermal"));
        for (const QString &zone : thermal.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString p = thermal.filePath(zone + QStringLiteral("/temp"));
            if (readIntFile(p, 1000) > 0) {
                m_cpuTempPath = p;
                break;
            }
        }
    }
}

void SensorsBackend::resetNetworkBaseline()
{
    m_netBaselineSet = false;
}

void SensorsBackend::resetCpuBaseline()
{
    m_cpuBaselineSet = false;
}

bool SensorsBackend::readCpuJiffies(quint64 &total, quint64 &idle) const
{
    QFile f(QStringLiteral("/proc/stat"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    const QString linhaCpu = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts).value(0);
    if (!linhaCpu.startsWith(QStringLiteral("cpu "))) {
        return false;
    }
    const QStringList partes = linhaCpu.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (partes.size() < 5) {
        return false;
    }
    auto campo = [&partes](int indice) -> quint64 {
        if (indice >= partes.size()) {
            return 0;
        }
        return partes.at(indice).toULongLong();
    };
    const quint64 user = campo(1);
    const quint64 nice = campo(2);
    const quint64 system = campo(3);
    const quint64 idleTicks = campo(4);
    const quint64 iowait = campo(5);
    const quint64 irq = campo(6);
    const quint64 softirq = campo(7);
    const quint64 steal = campo(8);
    const quint64 guest = campo(9);
    const quint64 guestNice = campo(10);
    total = user + nice + system + idleTicks + iowait + irq + softirq + steal + guest + guestNice;
    idle = idleTicks + iowait;
    return total > 0;
}

int SensorsBackend::readCpuUsagePercent() const
{
    quint64 total = 0;
    quint64 idle = 0;
    if (!readCpuJiffies(total, idle)) {
        return 0;
    }
    if (!m_cpuBaselineSet) {
        m_prevCpuTotal = total;
        m_prevCpuIdle = idle;
        m_cpuBaselineSet = true;
        return 0;
    }
    const quint64 totalDiff = total - m_prevCpuTotal;
    const quint64 idleDiff = idle - m_prevCpuIdle;
    m_prevCpuTotal = total;
    m_prevCpuIdle = idle;
    if (totalDiff == 0) {
        return 0;
    }
    const quint64 usado = totalDiff - idleDiff;
    return static_cast<int>(qBound<quint64>(0ULL, (usado * 100ULL) / totalDiff, 100ULL));
}

int SensorsBackend::readIntFile(const QString &path, int divisor)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }
    bool ok = false;
    const qint64 raw = QTextStream(&f).readAll().trimmed().toLongLong(&ok);
    if (!ok || divisor <= 0) {
        return 0;
    }
    return static_cast<int>(raw / divisor);
}

QString SensorsBackend::readStringFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QTextStream(&f).readAll().trimmed();
}

int SensorsBackend::readCpuTempC() const
{
    if (!m_cpuTempPath.isEmpty()) {
        return readIntFile(m_cpuTempPath, 1000);
    }
    return 0;
}

void SensorsBackend::readGpuData(int &temp, int &usagePct, QString &vramStr) const
{
    temp = 0;
    usagePct = 0;
    vramStr.clear();

    QProcess proc;
    proc.start(QStringLiteral("nvidia-smi"),
               {QStringLiteral("--query-gpu=temperature.gpu,utilization.gpu,memory.used"),
                QStringLiteral("--format=csv,noheader,nounits")});
    if (proc.waitForFinished(2000) && proc.exitCode() == 0) {
        const QString line = QString::fromUtf8(proc.readAllStandardOutput()).trimmed().split(QLatin1Char('\n')).value(0);
        const QStringList parts = line.split(QStringLiteral(", "));
        if (parts.size() >= 3) {
            bool ok = false;
            temp = parts.at(0).toInt(&ok);
            if (!ok || temp < 0) {
                temp = 0;
            }
            usagePct = static_cast<int>(parts.at(1).toDouble());
            const double mb = parts.at(2).toDouble();
            vramStr = mb > 1024 ? QString::number(mb / 1024.0, 'f', 1) + QStringLiteral("GB")
                                : QString::number(static_cast<int>(mb)) + QStringLiteral("MB");
            return;
        }
    }

    if (!m_gpuTempPath.isEmpty()) {
        temp = readIntFile(m_gpuTempPath, 1000);
    }
    if (!m_gpuBusyPath.isEmpty()) {
        usagePct = readIntFile(m_gpuBusyPath);
    }
    if (!m_gpuVramPath.isEmpty()) {
        bool ok = false;
        const qint64 b = readStringFile(m_gpuVramPath).toLongLong(&ok);
        if (ok && b > 0) {
            const double mb = b / (1024.0 * 1024.0);
            vramStr = mb > 1024 ? QString::number(mb / 1024.0, 'f', 1) + QStringLiteral("GB")
                                : QString::number(static_cast<int>(mb)) + QStringLiteral("MB");
        }
    }
}

int SensorsBackend::readRamPercent() const
{
    QFile f(QStringLiteral("/proc/meminfo"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }

    auto lerKb = [](const QByteArray &linha, const QByteArray &chave, qint64 &destino) {
        if (!linha.startsWith(chave)) {
            return;
        }
        int pos = chave.length();
        while (pos < linha.size() && (linha.at(pos) == ' ' || linha.at(pos) == '\t')) pos++;
        int endPos = pos;
        while (endPos < linha.size() && linha.at(endPos) >= '0' && linha.at(endPos) <= '9') endPos++;
        if (endPos > pos) {
            destino = linha.mid(pos, endPos - pos).toLongLong();
        }
    };

    qint64 memTotalKb = 0;
    qint64 memAvailKb = 0;
    qint64 memFreeKb = 0;
    qint64 buffersKb = 0;
    qint64 cachedKb = 0;
    qint64 sReclaimableKb = 0;

    while (true) {
        QByteArray linha = f.readLine();
        if (linha.isEmpty()) break;

        lerKb(linha, QByteArrayLiteral("MemTotal:"), memTotalKb);
        lerKb(linha, QByteArrayLiteral("MemAvailable:"), memAvailKb);
        lerKb(linha, QByteArrayLiteral("MemFree:"), memFreeKb);
        lerKb(linha, QByteArrayLiteral("Buffers:"), buffersKb);
        lerKb(linha, QByteArrayLiteral("Cached:"), cachedKb);
        lerKb(linha, QByteArrayLiteral("SReclaimable:"), sReclaimableKb);
    }

    if (memTotalKb <= 0) {
        return 0;
    }
    if (memAvailKb <= 0) {
        memAvailKb = memFreeKb + buffersKb + cachedKb + sReclaimableKb;
    }

    const qint64 usadoKb = qMax<qint64>(0, memTotalKb - memAvailKb);
    return static_cast<int>(qBound<qint64>(0LL, (usadoKb * 100) / memTotalKb, 100LL));
}

int SensorsBackend::readDiskPercentForPath(const QString &mountPoint) const
{
    const QByteArray path = mountPoint.isEmpty() ? QByteArray("/") : mountPoint.toUtf8();
    struct statvfs st {};
    if (statvfs(path.constData(), &st) != 0) {
        return 0;
    }
    const quint64 total = static_cast<quint64>(st.f_blocks) * st.f_frsize;
    const quint64 free = static_cast<quint64>(st.f_bavail) * st.f_frsize;
    if (total == 0) {
        return 0;
    }
    const quint64 used = total - free;
    return static_cast<int>((used * 100) / total);
}

QString SensorsBackend::formatSpeed(double bytesPerSec)
{
    if (bytesPerSec >= 1024.0 * 1024.0) {
        return QString::number(bytesPerSec / (1024.0 * 1024.0), 'f', 1) + QStringLiteral("MB/s");
    }
    return QString::number(static_cast<int>(bytesPerSec / 1024.0)) + QStringLiteral("KB/s");
}

void SensorsBackend::readNetworkRates(QString &down, QString &up) const
{
    QFile f(QStringLiteral("/proc/net/dev"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        down = up = QStringLiteral("--");
        return;
    }
    quint64 rx = 0;
    quint64 tx = 0;
    int indice = 0;

    while (true) {
        QByteArray line = f.readLine();
        if (line.isEmpty()) break;
        if (indice++ < 2) continue;

        int colon = line.indexOf(':');
        if (colon < 0) continue;

        QString iface = QString::fromUtf8(line.left(colon).trimmed());
        if (ifaceIgnored(iface)) continue;

        QList<QByteArray> parts = line.mid(colon + 1).trimmed().split(' ');
        parts.removeAll(QByteArray());

        if (parts.size() >= 9) {
            rx += parts.at(0).toULongLong();
            tx += parts.at(8).toULongLong();
        }
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (!m_netBaselineSet) {
        m_lastNetRx = rx;
        m_lastNetTx = tx;
        m_lastNetMs = nowMs;
        m_netBaselineSet = true;
        down = up = QStringLiteral("0KB/s");
        return;
    }
    const double sec = qMax(0.001, (nowMs - m_lastNetMs) / 1000.0);
    const double downBps = (rx - m_lastNetRx) / sec;
    const double upBps = (tx - m_lastNetTx) / sec;
    m_lastNetRx = rx;
    m_lastNetTx = tx;
    m_lastNetMs = nowMs;
    down = formatSpeed(qMax(0.0, downBps));
    up = formatSpeed(qMax(0.0, upBps));
}

SensorSnapshot SensorsBackend::read(const QString &diskMount) const
{
    SensorSnapshot s;
    s.cpuTempC = readCpuTempC();
    s.cpuUsagePercent = readCpuUsagePercent();
    readGpuData(s.gpuTempC, s.gpuUsagePercent, s.gpuVram);
    s.ramPercent = readRamPercent();
    s.diskPercent = readDiskPercentForPath(diskMount.isEmpty() ? QStringLiteral("/") : diskMount);
    readNetworkRates(s.netDown, s.netUp);
    return s;
}
