#include "configdialog.h"
#include "thermoapplication.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QTabWidget>
#include <QTimer>
#include <QDir>

namespace {

constexpr const char *ESTILO_DIALOG = R"(
    QDialog { background:#1a1a1a; color:#eee; }
    QTabWidget::pane { border: 1px solid #444; border-radius: 4px; top: -1px; background:#1a1a1a; }
    QTabBar::tab { background: #262626; color: #ccc; padding: 8px 16px; border: 1px solid #444; border-bottom: none; border-top-left-radius: 4px; border-top-right-radius: 4px; margin-right: 2px; }
    QTabBar::tab:selected { background: #1a1a1a; color: #bd00ff; font-weight: bold; }
    QScrollArea { border:none; background:transparent; }
    QGroupBox {
        border:1px solid #444; border-radius:6px; margin-top:14px;
        padding:10px; color:#bd00ff; font-weight:bold;
    }
    QGroupBox::title { subcontrol-origin:margin; left:8px; padding:0 6px; }
    QLabel { color:#ccc; }
    QSpinBox, QLineEdit {
        background:#262626; color:#fff; border:1px solid #555;
        border-radius:4px; padding:4px 8px; min-height:26px;
    }
    QCheckBox { spacing:6px; color:#ddd; }
    QPushButton#btnCor {
        color:#fff; font-weight:bold; border:2px solid #666; border-radius:6px;
    }
    QPushButton#btnExportar, QPushButton#btnSalvar {
        background:#bd00ff; color:#fff; font-weight:bold;
        padding:8px 16px; border-radius:6px; border:none;
    }
    QPushButton#btnCancelar { background:#333; color:#eee; padding:8px 16px; border-radius:6px; }
)";

} // namespace

ConfigDialog::ConfigDialog(ThermoApplication *app, QWidget *parent)
    : QDialog(parent)
    , m_app(app)
{
    setWindowTitle(QStringLiteral("Agildo Thermo — configurações"));
    setMinimumSize(480, 520);
    resize(500, 580);
    setStyleSheet(QString::fromUtf8(ESTILO_DIALOG));
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    setModal(false);

    auto *layoutPrincipal = new QVBoxLayout(this);
    layoutPrincipal->setContentsMargins(12, 12, 12, 12);
    
    auto *tabWidget = new QTabWidget(this);
    layoutPrincipal->addWidget(tabWidget);
    
    // --- ABA GERAL ---
    auto *tabGeral = new QWidget;
    auto *lGeral = new QVBoxLayout(tabGeral);
    
    m_chkAutostart = new QCheckBox(QStringLiteral("Iniciar automaticamente com o sistema"));
    lGeral->addWidget(m_chkAutostart);
    
    auto *gpExtra = new QGroupBox(QStringLiteral("Opções de Sistema"));
    auto *gExtra = new QGridLayout(gpExtra);
    gExtra->addWidget(new QLabel(QStringLiteral("Partição disco (%):")), 0, 0);
    m_editDisco = new QLineEdit(QStringLiteral("/"));
    m_editDisco->setPlaceholderText(QStringLiteral("/ ou /home"));
    gExtra->addWidget(m_editDisco, 0, 1, 1, 3);
    m_chkCheatsSudo = new QCheckBox(QStringLiteral("Abrir Agildo Cheats com kdesu/pkexec"));
    gExtra->addWidget(m_chkCheatsSudo, 1, 0, 1, 4);
    lGeral->addWidget(gpExtra);
    
    auto *dica = new QLabel(QStringLiteral(
        "Dica: botão direito em qualquer ícone da bandeja abre este menu.\n"
        "Duplo clique num ícone também abre as configurações."));
    dica->setWordWrap(true);
    dica->setStyleSheet(QStringLiteral("color:#888; font-size:11px;"));
    lGeral->addWidget(dica);
    lGeral->addStretch();
    
    // --- ABA APARÊNCIA ---
    auto *tabAparencia = new QWidget;
    auto *lAparencia = new QVBoxLayout(tabAparencia);
    
    m_chkFahrenheit = new QCheckBox(QStringLiteral("Mostrar temperatura em Fahrenheit (°F)"));
    lAparencia->addWidget(m_chkFahrenheit);
    
    auto *gpVis = new QGroupBox(QStringLiteral("Ícones na bandeja"));
    auto *gVis = new QGridLayout(gpVis);
    m_chkCpu = new QCheckBox(QStringLiteral("CPU"));
    m_chkGpu = new QCheckBox(QStringLiteral("GPU"));
    m_chkRam = new QCheckBox(QStringLiteral("RAM"));
    m_chkDisk = new QCheckBox(QStringLiteral("Disco"));
    m_chkNet = new QCheckBox(QStringLiteral("Rede"));
    gVis->addWidget(m_chkCpu, 0, 0);
    gVis->addWidget(m_chkGpu, 0, 1);
    gVis->addWidget(m_chkRam, 0, 2);
    gVis->addWidget(m_chkDisk, 1, 0);
    gVis->addWidget(m_chkNet, 1, 1);
    lAparencia->addWidget(gpVis);

    auto *gpCor = new QGroupBox(QStringLiteral("Cor de cada ícone (clique no botão)"));
    auto *gCor = new QGridLayout(gpCor);
    const struct {
        const char *id;
        const char *nome;
    } sensores[] = {
        {"cpu", "CPU"},
        {"gpu", "GPU"},
        {"ram", "RAM"},
        {"disk", "Disco"},
        {"net", "Rede"},
    };
    for (int i = 0; i < 5; ++i) {
        auto *botao = new QPushButton(QString::fromUtf8(sensores[i].nome));
        botao->setObjectName(QStringLiteral("btnCor"));
        botao->setFixedSize(110, 32);
        const QString chave = QString::fromUtf8(sensores[i].id);
        m_botoesCor[chave] = botao;
        connect(botao, &QPushButton::clicked, this, [this, chave, botao]() { escolherCor(chave, botao); });
        gCor->addWidget(botao, i / 2, i % 2);
    }
    lAparencia->addWidget(gpCor);
    lAparencia->addStretch();
    
    // --- ABA ALERTAS ---
    auto *tabAlertas = new QWidget;
    auto *lAlertas = new QVBoxLayout(tabAlertas);
    
    m_chkNotifications = new QCheckBox(QStringLiteral("Ativar notificações de desktop para alertas"));
    lAlertas->addWidget(m_chkNotifications);
    
    auto *gpAlt = new QGroupBox(QStringLiteral("Alertas e atualização"));
    auto *gAlt = new QGridLayout(gpAlt);
    m_spinTemp = new QSpinBox;
    m_spinTemp->setRange(50, 105);
    m_spinRam = new QSpinBox;
    m_spinRam->setRange(50, 99);
    m_spinMs = new QSpinBox;
    m_spinMs->setRange(500, 10000);
    m_spinMs->setSingleStep(100);
    gAlt->addWidget(new QLabel(QStringLiteral("Temp. máx (°C):")), 0, 0);
    gAlt->addWidget(m_spinTemp, 0, 1);
    gAlt->addWidget(new QLabel(QStringLiteral("RAM máx (%):")), 0, 2);
    gAlt->addWidget(m_spinRam, 0, 3);
    gAlt->addWidget(new QLabel(QStringLiteral("Intervalo (ms):")), 1, 0);
    gAlt->addWidget(m_spinMs, 1, 1, 1, 3);
    lAlertas->addWidget(gpAlt);
    lAlertas->addStretch();

    // --- ABA ESTATÍSTICAS ---
    auto *tabStats = new QWidget;
    auto *lStats = new QVBoxLayout(tabStats);
    
    auto *gpStats = new QGroupBox(QStringLiteral("Estatísticas de Uso"));
    auto *gStats = new QGridLayout(gpStats);
    
    m_lblUptime = new QLabel(QStringLiteral("Uptime: -"));
    m_lblPeakCpu = new QLabel(QStringLiteral("Pico CPU: -"));
    m_lblPeakGpu = new QLabel(QStringLiteral("Pico GPU: -"));
    m_lblPeakRam = new QLabel(QStringLiteral("Pico RAM: -"));
    m_lblAvgCpu = new QLabel(QStringLiteral("Média CPU: -"));
    m_lblAvgGpu = new QLabel(QStringLiteral("Média GPU: -"));
    m_lblAvgRam = new QLabel(QStringLiteral("Média RAM: -"));
    
    gStats->addWidget(m_lblUptime, 0, 0, 1, 2);
    gStats->addWidget(new QLabel(QStringLiteral("<b>Picos:</b>")), 1, 0);
    gStats->addWidget(m_lblPeakCpu, 2, 0);
    gStats->addWidget(m_lblPeakGpu, 3, 0);
    gStats->addWidget(m_lblPeakRam, 4, 0);
    gStats->addWidget(new QLabel(QStringLiteral("<b>Médias:</b>")), 1, 1);
    gStats->addWidget(m_lblAvgCpu, 2, 1);
    gStats->addWidget(m_lblAvgGpu, 3, 1);
    gStats->addWidget(m_lblAvgRam, 4, 1);
    
    lStats->addWidget(gpStats);
    
    auto *btnExportar = new QPushButton(QStringLiteral("Exportar Relatório..."));
    btnExportar->setObjectName(QStringLiteral("btnExportar"));
    connect(btnExportar, &QPushButton::clicked, this, &ConfigDialog::exportarEstatisticas);
    lStats->addWidget(btnExportar, 0, Qt::AlignLeft);
    lStats->addStretch();

    // Adiciona as abas ao widget
    tabWidget->addTab(tabGeral, QStringLiteral("Geral"));
    tabWidget->addTab(tabAparencia, QStringLiteral("Aparência"));
    tabWidget->addTab(tabAlertas, QStringLiteral("Alertas"));
    tabWidget->addTab(tabStats, QStringLiteral("Estatísticas"));

    auto *botoes = new QHBoxLayout;
    auto *btnSalvar = new QPushButton(QStringLiteral("Guardar"));
    btnSalvar->setObjectName(QStringLiteral("btnSalvar"));
    auto *btnCancelar = new QPushButton(QStringLiteral("Cancelar"));
    btnCancelar->setObjectName(QStringLiteral("btnCancelar"));
    botoes->addStretch();
    botoes->addWidget(btnCancelar);
    botoes->addWidget(btnSalvar);
    layoutPrincipal->addLayout(botoes);

    connect(btnSalvar, &QPushButton::clicked, this, [this]() {
        m_app->setVisibility(m_chkCpu->isChecked(), m_chkGpu->isChecked(), m_chkRam->isChecked(),
                             m_chkDisk->isChecked(), m_chkNet->isChecked());
        m_app->setLimits(m_spinTemp->value(), m_spinRam->value());
        m_app->setUpdateIntervalMs(m_spinMs->value());
        m_app->setSensorColors(m_cores);
        m_app->setDiskPath(m_editDisco->text().trimmed());
        m_app->setCheatsWithSudo(m_chkCheatsSudo->isChecked());
        
        m_app->setAutostart(m_chkAutostart->isChecked());
        m_app->setUseFahrenheit(m_chkFahrenheit->isChecked());
        m_app->setNotificationsEnabled(m_chkNotifications->isChecked());
        
        m_app->saveSettings();
        m_app->refreshAll();
        accept();
    });
    connect(btnCancelar, &QPushButton::clicked, this, &QDialog::reject);

    // Timer para atualizar as estatísticas em tempo real enquanto a janela está aberta
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &ConfigDialog::atualizarEstatisticas);
    timer->start(1000);

    recarregarDaApp();
}

void ConfigDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    recarregarDaApp();
    atualizarEstatisticas();
}

void ConfigDialog::recarregarDaApp()
{
    m_chkCpu->setChecked(m_app->showCpu());
    m_chkGpu->setChecked(m_app->showGpu());
    m_chkRam->setChecked(m_app->showRam());
    m_chkDisk->setChecked(m_app->showDisk());
    m_chkNet->setChecked(m_app->showNet());
    m_spinTemp->setValue(m_app->tempLimit());
    m_spinRam->setValue(m_app->ramLimit());
    m_spinMs->setValue(m_app->updateIntervalMs());
    m_editDisco->setText(m_app->diskPath());
    m_chkCheatsSudo->setChecked(m_app->cheatsWithSudo());
    
    m_chkAutostart->setChecked(m_app->autostart());
    m_chkFahrenheit->setChecked(m_app->useFahrenheit());
    m_chkNotifications->setChecked(m_app->notificationsEnabled());

    m_cores = m_app->sensorColors();
    for (auto it = m_botoesCor.cbegin(); it != m_botoesCor.cend(); ++it) {
        estiloBotaoCor(it.value(), m_cores.value(it.key()));
    }
}

void ConfigDialog::estiloBotaoCor(QPushButton *botao, const QColor &cor)
{
    const QString fundo = cor.isValid() ? cor.name() : QStringLiteral("#888");
    botao->setStyleSheet(QStringLiteral(
                             "QPushButton#btnCor { background:%1; color:%2; font-weight:bold; "
                             "border:2px solid #aaa; border-radius:6px; }")
                             .arg(fundo, cor.lightness() > 128 ? QStringLiteral("#111") : QStringLiteral("#fff")));
}

void ConfigDialog::escolherCor(const QString &chave, QPushButton *botao)
{
    const QColor atual = m_cores.value(chave, Qt::white);
    const QColor escolhida = QColorDialog::getColor(atual, this, QStringLiteral("Cor — %1").arg(chave),
                                                    QColorDialog::DontUseNativeDialog);
    if (!escolhida.isValid()) {
        return;
    }
    m_cores[chave] = escolhida;
    estiloBotaoCor(botao, escolhida);
}

void ConfigDialog::atualizarEstatisticas()
{
    const qint64 upSecs = m_app->uptimeSecs();
    const int upMins = upSecs / 60;
    
    m_lblUptime->setText(QStringLiteral("Uptime: %1 minutos").arg(upMins));
    m_lblPeakCpu->setText(QStringLiteral("CPU: %1 °C").arg(m_app->peakCpuTemp()));
    m_lblPeakGpu->setText(QStringLiteral("GPU: %1 °C").arg(m_app->peakGpuTemp()));
    m_lblPeakRam->setText(QStringLiteral("RAM: %1 %").arg(m_app->peakRam()));
    m_lblAvgCpu->setText(QStringLiteral("CPU: %1 °C").arg(m_app->avgCpuTemp()));
    m_lblAvgGpu->setText(QStringLiteral("GPU: %1 °C").arg(m_app->avgGpuTemp()));
    m_lblAvgRam->setText(QStringLiteral("RAM: %1 %").arg(m_app->avgRam()));
}

void ConfigDialog::exportarEstatisticas()
{
    const QString defaultPath = QDir::homePath() + QStringLiteral("/agildo_thermo_estatisticas.txt");
    const QString filePath = QFileDialog::getSaveFileName(this, QStringLiteral("Salvar Estatísticas"),
                                                          defaultPath,
                                                          QStringLiteral("Text Files (*.txt);;All Files (*)"));
    if (!filePath.isEmpty()) {
        m_app->exportStats(filePath);
    }
}
