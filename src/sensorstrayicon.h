#pragma once

#include <QColor>
#include <QSystemTrayIcon>

class QMenu;

/// Icone na bandeja com nome + valor desenhados (estilo Agildo Thermo Python).
class SensorTrayIcon : public QSystemTrayIcon {
    Q_OBJECT
public:
    enum class Kind { Cpu, Gpu, Ram, Disk, Net };

    SensorTrayIcon(Kind kind, const QColor &color, QObject *parent = nullptr);

    void setAccentColor(const QColor &color);
    void setLimits(int tempC, int ramPct);
    void updateValue(int value, const QString &textOverride = {}, const QString &tooltipExtra = {});
    void setUseFahrenheit(bool use);
    static void aquecerFontes();
    void definirMenuBandeja(QMenu *menu);

private:
    QString labelForKind() const;
    QColor textColorFor(int value) const;
    QPixmap renderPixmap(const QString &valueText, int numericValue) const;

    Kind m_kind;
    QColor m_color;
    int m_tempLimit = 80;
    int m_ramLimit = 90;
    bool m_useFahrenheit = false;
};
