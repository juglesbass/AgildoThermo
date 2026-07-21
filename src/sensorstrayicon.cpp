#include "sensorstrayicon.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QPainter>
#include <QPixmap>

namespace {

QString familiaRotuloBandeja()
{
    const QStringList preferidas = {
        QStringLiteral("Noto Sans"),
        QStringLiteral("Inter"),
        QStringLiteral("Roboto"),
        QStringLiteral("Cantarell"),
        QStringLiteral("Segoe UI"),
        QStringLiteral("Sans Serif"),
    };
    const QStringList instaladas = QFontDatabase::families();
    for (const QString &familia : preferidas) {
        if (instaladas.contains(familia)) {
            return familia;
        }
    }
    return QFont().defaultFamily();
}

QString familiaValorBandeja()
{
    static QString cache;
    if (!cache.isEmpty()) {
        return cache;
    }
    const QStringList preferidas = {
        QStringLiteral("JetBrains Mono"),
        QStringLiteral("Noto Sans Mono"),
        QStringLiteral("DejaVu Sans Mono"),
        QStringLiteral("Liberation Mono"),
        QStringLiteral("Ubuntu Mono"),
        QStringLiteral("Monospace"),
    };
    const QStringList instaladas = QFontDatabase::families();
    for (const QString &familia : preferidas) {
        if (instaladas.contains(familia)) {
            cache = familia;
            return cache;
        }
    }
    cache = familiaRotuloBandeja();
    return cache;
}

QFont fonteRotuloBandeja()
{
    QFont fonte(familiaRotuloBandeja(), 36, QFont::Black);
    if (fonte.weight() < QFont::Bold) {
        fonte.setWeight(QFont::Bold);
    }
    fonte.setStyleStrategy(QFont::PreferAntialias);
    fonte.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
    return fonte;
}

QFont fonteValorBandeja(SensorTrayIcon::Kind tipo, const QString &texto)
{
    const int tamanhoBase = (tipo == SensorTrayIcon::Kind::Net || tipo == SensorTrayIcon::Kind::Disk) ? 50 : 66;
    QFont fonte(familiaValorBandeja(), tamanhoBase, QFont::Black);
    if (fonte.weight() < QFont::Bold) {
        fonte.setWeight(QFont::Bold);
    }
    fonte.setStyleHint(QFont::Monospace);
    fonte.setStyleStrategy(QFont::PreferAntialias);
    fonte.setLetterSpacing(QFont::AbsoluteSpacing, -0.25);

    QFontMetricsF metricas(fonte);
    constexpr qreal larguraMax = 120.0;
    if (metricas.horizontalAdvance(texto) > larguraMax) {
        const qreal escala = larguraMax / metricas.horizontalAdvance(texto);
        fonte.setPointSizeF(qMax(34.0, fonte.pointSizeF() * escala));
    }
    return fonte;
}

QColor corComDestaque(const QColor &base)
{
    if (!base.isValid()) {
        return base;
    }
    if (base.hsvHue() < 0) {
        return base.lighter(120);
    }
    QColor cor = base.toHsv();
    cor.setHsv(cor.hue(), qMin(255, cor.saturation() + 40), qMin(255, cor.value() + 50));
    return cor.toRgb();
}

void desenharTextoDestaque(QPainter &pintor, const QRect &area, int alinhamento, const QString &texto,
                           const QFont &fonte, const QColor &corPreenchimento)
{
    pintor.setFont(fonte);
    const QColor cor = corComDestaque(corPreenchimento);
    // Sombra minima (1 px, bem transparente) — sem mancha escura atras dos digitos
    pintor.setPen(QColor(0, 0, 0, 55));
    pintor.drawText(area.translated(1, 1), alinhamento, texto);
    pintor.setPen(cor);
    pintor.drawText(area, alinhamento, texto);
}

} // namespace

SensorTrayIcon::SensorTrayIcon(Kind kind, const QColor &color, QObject *parent)
    : QSystemTrayIcon(parent)
    , m_kind(kind)
    , m_color(color)
{
    // ID estavel para o StatusNotifierItem / DBus no Plasma
    switch (kind) {
    case Kind::Cpu:
        setObjectName(QStringLiteral("agildo_tray_cpu"));
        break;
    case Kind::Gpu:
        setObjectName(QStringLiteral("agildo_tray_gpu"));
        break;
    case Kind::Ram:
        setObjectName(QStringLiteral("agildo_tray_ram"));
        break;
    case Kind::Disk:
        setObjectName(QStringLiteral("agildo_tray_disk"));
        break;
    case Kind::Net:
        setObjectName(QStringLiteral("agildo_tray_net"));
        break;
    }
    
    // Set a placeholder icon to avoid "No Icon set" warnings when showing for the first time
    setIcon(QIcon(renderPixmap(QStringLiteral("--"), 0)));
}

void SensorTrayIcon::setAccentColor(const QColor &color)
{
    m_color = color;
}

void SensorTrayIcon::setUseFahrenheit(bool use)
{
    m_useFahrenheit = use;
}

void SensorTrayIcon::setLimits(int tempC, int ramPct)
{
    m_tempLimit = tempC;
    m_ramLimit = ramPct;
}

void SensorTrayIcon::aquecerFontes()
{
    (void)QFontDatabase::families();
}

void SensorTrayIcon::definirMenuBandeja(QMenu *menu)
{
    setContextMenu(menu);
}

QString SensorTrayIcon::labelForKind() const
{
    switch (m_kind) {
    case Kind::Cpu: return QStringLiteral("CPU");
    case Kind::Gpu: return QStringLiteral("GPU");
    case Kind::Ram: return QStringLiteral("RAM");
    case Kind::Disk: return QStringLiteral("DISK");
    case Kind::Net: return QStringLiteral("NET");
    }
    return QStringLiteral("?");
}

QColor SensorTrayIcon::textColorFor(int value) const
{
    if (m_kind == Kind::Ram && value >= m_ramLimit) {
        return QColor(QStringLiteral("#ff3333"));
    }
    if ((m_kind == Kind::Cpu || m_kind == Kind::Gpu) && value >= m_tempLimit) {
        return QColor(QStringLiteral("#ff3333"));
    }
    return corComDestaque(m_color);
}

QPixmap SensorTrayIcon::renderPixmap(const QString &valueText, int numericValue) const
{
    QPixmap pix(128, 128);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QString label = labelForKind();
    const QFont fontLabel = fonteRotuloBandeja();
    const QFont fontValue = fonteValorBandeja(m_kind, valueText);
    const QColor cor = textColorFor(numericValue);

    const QRect areaRotulo(0, 0, 128, 58);
    const QRect areaValor(0, 50, 128, 76);

    desenharTextoDestaque(p, areaRotulo, Qt::AlignHCenter | Qt::AlignBottom, label, fontLabel, cor);
    desenharTextoDestaque(p, areaValor, Qt::AlignHCenter | Qt::AlignTop, valueText, fontValue, cor);

    p.end();
    return pix;
}

void SensorTrayIcon::updateValue(int value, const QString &textOverride, const QString &tooltipExtra)
{
    QString text;
    if (!textOverride.isEmpty()) {
        text = textOverride;
    } else {
        switch (m_kind) {
        case Kind::Ram:
        case Kind::Disk:
            text = QString::number(value) + QLatin1Char('%');
            break;
        case Kind::Net:
            text = QStringLiteral("--");
            break;
        default:
            if (m_useFahrenheit) {
                int f = (value * 9) / 5 + 32;
                text = QString::number(f) + QStringLiteral("°");
            } else {
                text = QString::number(value) + QStringLiteral("°");
            }
            break;
        }
    }

    setIcon(QIcon(renderPixmap(text, value)));
    QString tip = labelForKind() + QStringLiteral(": ") + text;
    if (!tooltipExtra.isEmpty()) {
        tip += QLatin1Char('\n') + tooltipExtra;
    }
    tip += QStringLiteral("\nBotão direito: menu | Duplo clique: painel de configurações");
    setToolTip(tip);
}
