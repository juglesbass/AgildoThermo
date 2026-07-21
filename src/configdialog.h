#pragma once

#include <QColor>
#include <QDialog>
#include <QMap>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class ThermoApplication;

class ConfigDialog : public QDialog {
    Q_OBJECT
public:
    explicit ConfigDialog(ThermoApplication *app, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void recarregarDaApp();
    void estiloBotaoCor(QPushButton *botao, const QColor &cor);
    void escolherCor(const QString &chave, QPushButton *botao);
    void atualizarEstatisticas();
    void exportarEstatisticas();

    ThermoApplication *m_app;
    QMap<QString, QColor> m_cores;
    QMap<QString, QPushButton *> m_botoesCor;
    QCheckBox *m_chkCpu = nullptr;
    QCheckBox *m_chkGpu = nullptr;
    QCheckBox *m_chkRam = nullptr;
    QCheckBox *m_chkDisk = nullptr;
    QCheckBox *m_chkNet = nullptr;
    QSpinBox *m_spinTemp = nullptr;
    QSpinBox *m_spinRam = nullptr;
    QSpinBox *m_spinMs = nullptr;
    QLineEdit *m_editDisco = nullptr;
    QCheckBox *m_chkCheatsSudo = nullptr;
    
    QCheckBox *m_chkAutostart = nullptr;
    QCheckBox *m_chkFahrenheit = nullptr;
    QCheckBox *m_chkNotifications = nullptr;
    
    QLabel *m_lblUptime = nullptr;
    QLabel *m_lblPeakCpu = nullptr;
    QLabel *m_lblPeakGpu = nullptr;
    QLabel *m_lblPeakRam = nullptr;
    QLabel *m_lblAvgCpu = nullptr;
    QLabel *m_lblAvgGpu = nullptr;
    QLabel *m_lblAvgRam = nullptr;
};
