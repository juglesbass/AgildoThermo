#!/usr/bin/env python3
import sys
import os


def _garantir_desktop_app_id() -> bool:
    """Regista agildothermo.desktop para o portal Wayland/KDE (evita aviso qt.qpa.services)."""
    destino = os.path.expanduser("~/.local/share/applications/agildothermo.desktop")
    if os.path.isfile("/usr/share/applications/agildothermo.desktop"):
        return True
    if os.path.isfile(destino):
        return True
    origem = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "agildothermo.desktop")
    if not os.path.isfile(origem):
        return False
    os.makedirs(os.path.dirname(destino), exist_ok=True)
    script = os.path.abspath(__file__)
    with open(origem, encoding="utf-8") as f:
        conteudo = f.read()
    # Desktop local aponta para este script (portal KDE reconhece a app)
    linhas = []
    for linha in conteudo.splitlines():
        if linha.startswith("Exec="):
            linha = f"Exec=python3 {script}"
        linhas.append(linha)
    with open(destino, "w", encoding="utf-8") as f:
        f.write("\n".join(linhas) + "\n")
    if shutil.which("update-desktop-database"):
        try:
            subprocess.run(
                ["update-desktop-database", os.path.expanduser("~/.local/share/applications")],
                check=False,
                timeout=5,
            )
        except Exception:
            pass
    return True


def _configurar_plataforma_qt() -> None:
    """Evita SIGSEGV: no Plasma 6 / Wayland o plugin xcb costuma crashar."""
    if os.environ.get("QT_QPA_PLATFORM"):
        return
    if os.environ.get("AGILDO_THERMO_FORCE_XCB") == "1":
        os.environ["QT_QPA_PLATFORM"] = "xcb"
        return
    if os.environ.get("XDG_SESSION_TYPE") == "wayland":
        # Wayland nativo (StatusNotifier no KDE)
        return
    os.environ.setdefault("QT_QPA_PLATFORM", "xcb")


_configurar_plataforma_qt()

import glob
import psutil
import time
import subprocess
import shutil
from PyQt6.QtWidgets import (
    QApplication, QSystemTrayIcon, QMenu, QDialog,
    QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QColorDialog, QSpinBox, QCheckBox, QWidget, QGridLayout,
    QGroupBox, QDoubleSpinBox, QLineEdit,
)
from PyQt6.QtGui import (
    QIcon, QPixmap, QPainter, QColor, QFont, QFontDatabase,
    QPainterPath, QPen, QAction,
)
from PyQt6.QtCore import QTimer, Qt, QSettings, QPoint, QRect

VERSAO_APP = "16.7"
AUTOSTART_NOME = "agildothermo.desktop"
AUTOSTART_ATRASO_SEG = 3
ESTILO_DIALOG = """
    QDialog { background-color: #1a1a1a; color: #eee; font-size: 13px; }
    QGroupBox {
        border: 1px solid #444;
        border-radius: 6px;
        margin-top: 14px;
        padding: 10px 10px 10px 10px;
        font-weight: bold;
    }
    QGroupBox::title {
        subcontrol-origin: margin;
        subcontrol-position: top left;
        left: 8px;
        padding: 0 6px;
        color: #bd00ff;
    }
    QLabel { color: #ccc; }
    QSpinBox, QDoubleSpinBox, QLineEdit {
        background-color: #262626;
        color: #fff;
        border: 1px solid #555;
        border-radius: 4px;
        padding: 4px 8px;
        min-height: 26px;
        max-height: 28px;
    }
    QCheckBox { spacing: 6px; }
"""
ESTILO_MENU = """
    QMenu { background-color: #1a1a1a; color: white; border: 1px solid #444; }
    QMenu::item { padding: 8px 25px; }
    QMenu::item:selected { background-color: #bd00ff; color: white; }
    QMenu::separator { background-color: #444; height: 1px; margin: 5px 0; }
"""
LIMITE_TEMP_PADRAO = 80
LIMITE_RAM_PADRAO = 90
HISTORICO_PONTOS = 40
FONTE_UI = "Noto Sans"
# Mono na bandeja: largura fixa por digito (evita "pulo" 9 -> 100)
FAMILIAS_FONTE_VALOR_BANDEJA = (
    "JetBrains Mono",
    "Noto Sans Mono",
    "DejaVu Sans Mono",
    "Liberation Mono",
    "Ubuntu Mono",
    "Monospace",
)
ALERTA_COOLDOWN_SEG = 300


_familia_valor_bandeja: str | None = None


def _resolver_familia_valor_bandeja() -> str:
    """Escolhe uma mono instalada (cacheada; compativel com PyQt6 antigo)."""
    global _familia_valor_bandeja
    if _familia_valor_bandeja is not None:
        return _familia_valor_bandeja
    instaladas = set(QFontDatabase.families())
    for familia in FAMILIAS_FONTE_VALOR_BANDEJA:
        if familia in instaladas:
            _familia_valor_bandeja = familia
            return familia
    _familia_valor_bandeja = FONTE_UI
    return _familia_valor_bandeja


def criar_fonte_valor_bandeja(tamanho: int) -> QFont:
    """Fonte monoespaçada para numeros nos icones da bandeja."""
    font = QFont(_resolver_familia_valor_bandeja(), tamanho, QFont.Weight.Bold)
    font.setStyleHint(QFont.StyleHint.Monospace)
    return font


PREFIXOS_REDE_IGNORAR = ("lo", "docker", "veth", "br-", "virbr", "tun", "wg", "zt")


def _caminho_autostart_usuario() -> str:
    return os.path.expanduser(f"~/.config/autostart/{AUTOSTART_NOME}")


def _caminho_exec_autostart() -> str:
    """Caminho absoluto: evita abrir copia antiga se 'agildothermo' no PATH for outro."""
    bin_aur = "/usr/bin/agildothermo"
    if os.path.isfile(bin_aur) and os.access(bin_aur, os.X_OK):
        return bin_aur
    script = os.path.realpath(__file__)
    if script.startswith("/usr/lib/agildothermo"):
        return bin_aur
    return f"python3 {script}"


def autostart_ficheiro_existe() -> bool:
    return os.path.isfile(_caminho_autostart_usuario())


def autostart_preferencia(settings: QSettings) -> bool:
    if settings.contains("autostart"):
        return settings.value("autostart", False, type=bool)
    return autostart_ficheiro_existe()


def aplicar_autostart(ativo: bool) -> None:
    caminho = _caminho_autostart_usuario()
    if not ativo:
        if os.path.isfile(caminho):
            os.remove(caminho)
        return
    os.makedirs(os.path.dirname(caminho), exist_ok=True)
    exec_cmd = _caminho_exec_autostart()
    conteudo = (
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Agildo Thermo\n"
        "Comment=Monitor na bandeja (CPU, GPU, RAM, disco, rede)\n"
        f"Exec={exec_cmd}\n"
        "Icon=agildothermo\n"
        "Terminal=false\n"
        "Categories=Utility;System;\n"
        "StartupNotify=false\n"
        "Hidden=false\n"
        "NoDisplay=true\n"
        "X-GNOME-Autostart-enabled=true\n"
        f"X-GNOME-Autostart-Delay={AUTOSTART_ATRASO_SEG}\n"
    )
    with open(caminho, "w", encoding="utf-8") as f:
        f.write(conteudo)


def sincronizar_autostart(settings: QSettings) -> None:
    """Actualiza .desktop do utilizador (ex.: corrigir Exec antigo)."""
    if autostart_preferencia(settings):
        aplicar_autostart(True)


def migrar_settings_antigas(novas: QSettings) -> None:
    """Copia preferências de ThermoV14/V15 para ThermoV16."""
    for grupo in ("ThermoV15", "ThermoV14"):
        antigas = QSettings("AgildoSoft", grupo)
        for chave in antigas.allKeys():
            if not novas.contains(chave):
                novas.setValue(chave, antigas.value(chave))


# --- HUD FLUTUANTE ---
class GameOverlay(QWidget):
    ALTURA_MODULO = 65
    ALTURA_NET = 35
    ALTURA_RODAPE = 28

    def __init__(self, app_parent):
        super().__init__()
        self.app_parent = app_parent
        self.setWindowFlags(
            Qt.WindowType.FramelessWindowHint
            | Qt.WindowType.WindowStaysOnTopHint
            | Qt.WindowType.Tool
        )
        self.setAttribute(Qt.WidgetAttribute.WA_TranslucentBackground)
        self.setCursor(Qt.CursorShape.OpenHandCursor)

        self.base_width = 340
        self._arrastando = False
        self.aplicar_escala()

        pos_x = int(self.app_parent.settings.value("hud_x", 100))
        pos_y = int(self.app_parent.settings.value("hud_y", 100))
        self.move(pos_x, pos_y)
        self.oldPos = self.pos()

    def altura_conteudo(self) -> int:
        app = self.app_parent
        h = 20
        if app.show_cpu:
            h += self.ALTURA_MODULO
        if app.show_gpu:
            h += self.ALTURA_MODULO
        if app.show_ram:
            h += self.ALTURA_MODULO
        if app.show_disk:
            h += self.ALTURA_MODULO
        if app.show_net:
            h += self.ALTURA_NET
        return h + self.ALTURA_RODAPE

    def aplicar_escala(self):
        self.escala = float(self.app_parent.settings.value("hud_scale", 1.0))
        self.base_height = self.altura_conteudo()
        self.resize(
            int(self.base_width * self.escala),
            int(self.base_height * self.escala),
        )

    def desenhar_modulo_avancado(self, painter, x, y, nome, valor_texto, progresso, historico, cor, icone_txt=""):
        painter.setPen(cor)
        painter.setFont(QFont(FONTE_UI, 12, QFont.Weight.Bold))
        painter.drawText(x, y + 18, f"{icone_txt} {nome}: {valor_texto}")

        painter.setBrush(QColor(30, 30, 30, 200))
        painter.setPen(Qt.PenStyle.NoPen)
        painter.drawRoundedRect(x, y + 25, 300, 8, 2, 2)

        largura_barra = max(0, min(int((progresso / 100) * 300), 300))
        painter.setBrush(cor)
        painter.drawRoundedRect(x, y + 25, largura_barra, 8, 2, 2)

        if historico and len(historico) > 1:
            largura_grafico = 300
            altura_grafico = 20
            y_base_grafico = y + 55
            painter.setBrush(QColor(20, 20, 20, 150))
            painter.drawRect(x, y + 35, largura_grafico, altura_grafico)

            path = QPainterPath()
            passo_x = largura_grafico / (len(historico) - 1)
            for i, val in enumerate(historico):
                px = x + (i * passo_x)
                py = y_base_grafico - ((val / 100) * altura_grafico)
                if i == 0:
                    path.moveTo(px, py)
                else:
                    path.lineTo(px, py)

            pen_grafico = QPen(cor, 1.5)
            pen_grafico.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
            painter.setPen(pen_grafico)
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.drawPath(path)

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.scale(self.escala, self.escala)

        painter.setBrush(QColor(10, 10, 10, 230))
        painter.setPen(QPen(QColor(60, 60, 60), 2))
        painter.drawRoundedRect(0, 0, self.base_width, self.base_height, 8, 8)

        y_offset = 10
        x_offset = 20
        app = self.app_parent

        if app.show_cpu:
            texto = f"{app.last_cpu_usage}% | {app.last_cpu}°C"
            self.desenhar_modulo_avancado(
                painter, x_offset, y_offset, "CPU", texto,
                app.last_cpu_usage, app.hist_cpu, app.tray_cpu.cor_normal, "⚙️",
            )
            y_offset += self.ALTURA_MODULO

        if app.show_gpu:
            vram_txt = f" | VRAM: {app.last_vram_str}" if app.last_vram_str else ""
            texto = f"{app.last_gpu_usage}% | {app.last_gpu}°C{vram_txt}"
            self.desenhar_modulo_avancado(
                painter, x_offset, y_offset, "GPU", texto,
                app.last_gpu_usage, app.hist_gpu, app.tray_gpu.cor_normal, "🎮",
            )
            y_offset += self.ALTURA_MODULO

        if app.show_ram:
            texto = f"{app.last_ram}%"
            self.desenhar_modulo_avancado(
                painter, x_offset, y_offset, "RAM", texto,
                app.last_ram, app.hist_ram, app.tray_ram.cor_normal, "🧠",
            )
            y_offset += self.ALTURA_MODULO

        if app.show_disk:
            texto = (
                f"{app.last_disk_usage}% | R: {app.last_disk_read_str} "
                f"| W: {app.last_disk_write_str}"
            )
            self.desenhar_modulo_avancado(
                painter, x_offset, y_offset, "DISK", texto,
                app.last_disk_io_pct, app.hist_disk_io,
                app.tray_disk.cor_normal, "💾",
            )
            y_offset += self.ALTURA_MODULO

        if app.show_net:
            painter.setPen(app.tray_net.cor_normal)
            painter.setFont(QFont(FONTE_UI, 11, QFont.Weight.Bold))
            painter.drawText(
                x_offset, y_offset + 25,
                f"🌐 DL: {app.last_net_recv_str} | UP: {app.last_net_sent_str}",
            )
            y_offset += self.ALTURA_NET

        painter.setPen(QColor(150, 150, 150))
        painter.setFont(QFont(FONTE_UI, 9))
        painter.drawText(x_offset, self.base_height - 15, f"⏱️ Tempo ligado: {app.uptime_str}")

    def mousePressEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self._arrastando = True
            self.setCursor(Qt.CursorShape.ClosedHandCursor)
            self.oldPos = event.globalPosition().toPoint()

    def mouseMoveEvent(self, event):
        if self._arrastando and event.buttons() & Qt.MouseButton.LeftButton:
            delta = QPoint(event.globalPosition().toPoint() - self.oldPos)
            self.move(self.x() + delta.x(), self.y() + delta.y())
            self.oldPos = event.globalPosition().toPoint()

    def mouseReleaseEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self._arrastando = False
        self.setCursor(Qt.CursorShape.OpenHandCursor)

    def moveEvent(self, event):
        super().moveEvent(event)
        if self.isVisible():
            self.app_parent.settings.setValue("hud_x", self.x())
            self.app_parent.settings.setValue("hud_y", self.y())


# --- ÍCONE NA BANDEJA (um por sensor activo) ---
class SensorTrayIcon(QSystemTrayIcon):
    def __init__(self, nome: str, cor_padrao: str, app_ref):
        super().__init__()
        self.nome = nome
        self.app_ref = app_ref
        cor_salva = app_ref.settings.value(f"cor_{nome}", cor_padrao)
        self.cor_normal = QColor(cor_salva)

        self.setContextMenu(app_ref.criar_menu_bandeja())
        self.activated.connect(self._ao_clicar)
        # Icone ja com nome + valor (evita quadrados coloridos vazios no arranque)
        self.atualizar(0, texto_custom=self._texto_placeholder())
        self.setVisible(False)

    def _ao_clicar(self, razao):
        if razao == QSystemTrayIcon.ActivationReason.Trigger:
            self.app_ref.atualizar_tudo()
        elif razao == QSystemTrayIcon.ActivationReason.DoubleClick:
            self.app_ref.abrir_config()

    def _texto_placeholder(self) -> str:
        if self.nome == "NET":
            return "--"
        if self.nome in ("RAM", "DISK"):
            return "0%"
        return "0"

    def _cor_texto(self, valor: int) -> QColor:
        app = self.app_ref
        if self.nome == "RAM" and valor >= app.limite_ram:
            return QColor("#ff3333")
        if self.nome in ("CPU", "GPU") and valor >= app.limite_temp:
            return QColor("#ff3333")
        return self.cor_normal

    def atualizar(self, valor, texto_custom=None, tooltip_extra=""):
        if not QSystemTrayIcon.isSystemTrayAvailable():
            return

        cor_texto = self._cor_texto(int(valor) if isinstance(valor, int) else 0)

        if texto_custom is not None:
            txt_valor = texto_custom
        elif self.nome in ("RAM", "DISK"):
            txt_valor = f"{valor}%"
        elif self.nome == "NET":
            txt_valor = str(valor)
        else:
            txt_valor = f"{valor}°"

        pixmap = QPixmap(128, 128)
        pixmap.fill(Qt.GlobalColor.transparent)
        painter = QPainter(pixmap)
        if painter.isActive():
            try:
                painter.setRenderHint(QPainter.RenderHint.Antialiasing)
                tamanho_fonte = 42 if self.nome in ("NET", "DISK") else 56
                font_nome = QFont(FONTE_UI, 32, QFont.Weight.Bold)
                font_valor = criar_fonte_valor_bandeja(tamanho_fonte)

                painter.setPen(QColor(0, 0, 0, 150))
                painter.setFont(font_nome)
                painter.drawText(
                    QRect(2, 2, 128, 64),
                    Qt.AlignmentFlag.AlignCenter | Qt.AlignmentFlag.AlignBottom,
                    self.nome,
                )
                painter.setFont(font_valor)
                painter.drawText(
                    QRect(2, 58, 128, 70),
                    Qt.AlignmentFlag.AlignCenter | Qt.AlignmentFlag.AlignTop,
                    txt_valor,
                )

                painter.setPen(cor_texto)
                painter.setFont(font_nome)
                painter.drawText(
                    QRect(0, 0, 128, 64),
                    Qt.AlignmentFlag.AlignCenter | Qt.AlignmentFlag.AlignBottom,
                    self.nome,
                )
                painter.setFont(font_valor)
                painter.drawText(
                    QRect(0, 56, 128, 70),
                    Qt.AlignmentFlag.AlignCenter | Qt.AlignmentFlag.AlignTop,
                    txt_valor,
                )
            finally:
                painter.end()

        self.setIcon(QIcon(pixmap))
        if tooltip_extra:
            self.setToolTip(f"{self.nome}\n{tooltip_extra}")
        else:
            self.setToolTip(f"{self.nome}: {txt_valor}")


# --- CONFIGURAÇÃO ---
class ConfigDialog(QDialog):
    def __init__(self, app_parent):
        super().__init__()
        self.app_parent = app_parent
        self.setWindowTitle(f"Agildo Thermo V{VERSAO_APP}")
        self.setFixedSize(480, 545)
        self.setStyleSheet(ESTILO_DIALOG)

        raiz = QVBoxLayout(self)
        raiz.setContentsMargins(14, 14, 14, 14)
        raiz.setSpacing(10)

        # --- Bandeja: icones visiveis ---
        gp_bandeja = QGroupBox("Icones na bandeja")
        g_bandeja = QGridLayout()
        g_bandeja.setHorizontalSpacing(12)
        g_bandeja.setVerticalSpacing(6)
        self.chk_cpu = QCheckBox("CPU")
        self.chk_cpu.setChecked(app_parent.show_cpu)
        self.chk_gpu = QCheckBox("GPU")
        self.chk_gpu.setChecked(app_parent.show_gpu)
        self.chk_ram = QCheckBox("RAM")
        self.chk_ram.setChecked(app_parent.show_ram)
        self.chk_disk = QCheckBox("Disco")
        self.chk_disk.setChecked(app_parent.show_disk)
        self.chk_net = QCheckBox("Rede")
        self.chk_net.setChecked(app_parent.show_net)
        g_bandeja.addWidget(self.chk_cpu, 0, 0)
        g_bandeja.addWidget(self.chk_gpu, 0, 1)
        g_bandeja.addWidget(self.chk_ram, 0, 2)
        g_bandeja.addWidget(self.chk_disk, 1, 0)
        g_bandeja.addWidget(self.chk_net, 1, 1)
        gp_bandeja.setLayout(g_bandeja)
        raiz.addWidget(gp_bandeja)

        # --- Cores: grelha 2 colunas, botoes compactos com nome ---
        gp_cor = QGroupBox("Cor de cada icone")
        g_cor = QGridLayout()
        g_cor.setHorizontalSpacing(10)
        g_cor.setVerticalSpacing(8)
        self._botoes_cor = {}
        sensores = (
            ("CPU", "cpu", app_parent.tray_cpu.cor_normal),
            ("GPU", "gpu", app_parent.tray_gpu.cor_normal),
            ("RAM", "ram", app_parent.tray_ram.cor_normal),
            ("Disco", "disk", app_parent.tray_disk.cor_normal),
            ("Rede", "net", app_parent.tray_net.cor_normal),
        )
        for i, (nome, chave, cor_atual) in enumerate(sensores):
            linha, coluna = divmod(i, 2)
            botao = QPushButton(nome)
            botao.setFixedSize(100, 30)
            self.estilo_btn_cor(botao, cor_atual, nome)
            botao.clicked.connect(lambda _c=False, t=chave, b=botao, n=nome: self.cor(t, b, n))
            self._botoes_cor[chave] = botao
            g_cor.addWidget(botao, linha, coluna)
        gp_cor.setLayout(g_cor)
        raiz.addWidget(gp_cor)

        # --- Alertas + actualizacao na mesma linha logica ---
        gp_alertas = QGroupBox("Alertas e actualizacao")
        g_alt = QGridLayout()
        g_alt.setHorizontalSpacing(10)
        g_alt.setVerticalSpacing(8)
        g_alt.addWidget(QLabel("Temp. max (C):"), 0, 0)
        self.spin_temp = QSpinBox()
        self.spin_temp.setRange(50, 105)
        self.spin_temp.setValue(app_parent.limite_temp)
        self.spin_temp.setFixedWidth(72)
        g_alt.addWidget(self.spin_temp, 0, 1)
        g_alt.addWidget(QLabel("RAM max (%):"), 0, 2)
        self.spin_ram = QSpinBox()
        self.spin_ram.setRange(50, 99)
        self.spin_ram.setValue(app_parent.limite_ram)
        self.spin_ram.setFixedWidth(72)
        g_alt.addWidget(self.spin_ram, 0, 3)
        g_alt.addWidget(QLabel("Intervalo (ms):"), 1, 0)
        self.spin = QSpinBox()
        self.spin.setRange(500, 10000)
        self.spin.setValue(app_parent.timer.interval())
        self.spin.setFixedWidth(90)
        g_alt.addWidget(self.spin, 1, 1, 1, 3)
        gp_alertas.setLayout(g_alt)
        raiz.addWidget(gp_alertas)

        # --- HUD + disco ---
        gp_extra = QGroupBox("HUD e disco")
        g_extra = QGridLayout()
        g_extra.setHorizontalSpacing(8)
        g_extra.setVerticalSpacing(6)
        g_extra.addWidget(QLabel("Zoom HUD:"), 0, 0)
        self.spin_zoom = QDoubleSpinBox()
        self.spin_zoom.setRange(0.5, 3.0)
        self.spin_zoom.setSingleStep(0.1)
        self.spin_zoom.setDecimals(1)
        self.spin_zoom.setValue(float(app_parent.settings.value("hud_scale", 1.0)))
        self.spin_zoom.setFixedWidth(72)
        g_extra.addWidget(self.spin_zoom, 0, 1)
        g_extra.addWidget(QLabel("Particao:"), 0, 2)
        self.edit_disco = QLineEdit(app_parent.disk_path)
        self.edit_disco.setFixedWidth(120)
        g_extra.addWidget(self.edit_disco, 0, 3)
        self.chk_hud_inicio = QCheckBox("Abrir HUD ao iniciar")
        self.chk_hud_inicio.setChecked(app_parent.settings.value("hud_visible", False, type=bool))
        g_extra.addWidget(self.chk_hud_inicio, 1, 0, 1, 2)
        self.chk_cheats_sudo = QCheckBox("Cheats com kdesu/pkexec")
        self.chk_cheats_sudo.setChecked(app_parent.cheats_com_sudo)
        g_extra.addWidget(self.chk_cheats_sudo, 1, 2, 1, 2)
        self.chk_autostart = QCheckBox("Iniciar com o sistema")
        self.chk_autostart.setChecked(autostart_preferencia(app_parent.settings))
        self.chk_autostart.setToolTip(
            f"Ao iniciar sessao KDE/Plasma.\nComando: {_caminho_exec_autostart()}"
        )
        g_extra.addWidget(self.chk_autostart, 2, 0, 1, 4)
        gp_extra.setLayout(g_extra)
        raiz.addWidget(gp_extra)

        raiz.addStretch()

        btn_save = QPushButton("SALVAR")
        btn_save.setFixedHeight(40)
        btn_save.setStyleSheet(
            "background-color: #bd00ff; color: white; font-weight: bold; "
            "border: none; border-radius: 5px;"
        )
        btn_save.clicked.connect(self.salvar)
        raiz.addWidget(btn_save)

    def estilo_btn_cor(self, btn, cor: QColor, titulo: str):
        r, g, b, _ = cor.getRgb()
        luminancia = (0.299 * r + 0.587 * g + 0.114 * b) / 255
        cor_texto = "#111" if luminancia > 0.55 else "#fff"
        btn.setText(titulo)
        btn.setToolTip(f"Clique para mudar a cor do icone {titulo}")
        btn.setStyleSheet(
            f"background-color: {cor.name()}; color: {cor_texto}; font-weight: bold; "
            "border: 1px solid #888; border-radius: 4px;"
        )

    def cor(self, tipo, btn, titulo):
        ref = getattr(self.app_parent, f"tray_{tipo}").cor_normal
        c = QColorDialog.getColor(ref, self, f"Cor do icone {titulo}")
        if c.isValid():
            self.estilo_btn_cor(btn, c, titulo)
            setattr(self.app_parent, f"tmp_{tipo}", c)

    def salvar(self):
        titulos = {"cpu": "CPU", "gpu": "GPU", "ram": "RAM", "disk": "Disco", "net": "Rede"}
        for tipo in ("cpu", "gpu", "ram", "disk", "net"):
            tmp_val = getattr(self.app_parent, f"tmp_{tipo}", None)
            if tmp_val:
                getattr(self.app_parent, f"tray_{tipo}").cor_normal = tmp_val
                self.app_parent.settings.setValue(f"cor_{tipo.upper()}", tmp_val.name())
                if tipo in self._botoes_cor:
                    self.estilo_btn_cor(self._botoes_cor[tipo], tmp_val, titulos[tipo])

        self.app_parent.limite_temp = self.spin_temp.value()
        self.app_parent.limite_ram = self.spin_ram.value()
        self.app_parent.settings.setValue("limite_temp", self.app_parent.limite_temp)
        self.app_parent.settings.setValue("limite_ram", self.app_parent.limite_ram)

        self.app_parent.show_cpu = self.chk_cpu.isChecked()
        self.app_parent.show_gpu = self.chk_gpu.isChecked()
        self.app_parent.show_ram = self.chk_ram.isChecked()
        self.app_parent.show_disk = self.chk_disk.isChecked()
        self.app_parent.show_net = self.chk_net.isChecked()
        for chave in ("cpu", "gpu", "ram", "disk", "net"):
            self.app_parent.settings.setValue(f"show_{chave}", getattr(self.app_parent, f"show_{chave}"))

        self.app_parent.disk_path = self.edit_disco.text().strip() or "/"
        self.app_parent.settings.setValue("disk_path", self.app_parent.disk_path)

        self.app_parent.settings.setValue("hud_scale", self.spin_zoom.value())
        self.app_parent.hud.aplicar_escala()

        self.app_parent.cheats_com_sudo = self.chk_cheats_sudo.isChecked()
        self.app_parent.settings.setValue("cheats_com_sudo", self.app_parent.cheats_com_sudo)

        hud_vis = self.chk_hud_inicio.isChecked()
        self.app_parent.settings.setValue("hud_visible", hud_vis)
        if hud_vis and not self.app_parent.hud.isVisible():
            self.app_parent.hud.show()
        elif not hud_vis and self.app_parent.hud.isVisible():
            self.app_parent.hud.hide()

        self.app_parent.timer.setInterval(self.spin.value())
        self.app_parent.settings.setValue("intervalo", self.spin.value())

        autostart_on = self.chk_autostart.isChecked()
        self.app_parent.settings.setValue("autostart", autostart_on)
        aplicar_autostart(autostart_on)

        self.app_parent.aplicar_visibilidade()
        self.app_parent.atualizar_tudo()
        self.close()


# --- APP PRINCIPAL ---
class AgildoThermoV16(QApplication):
    def __init__(self):
        super().__init__(sys.argv)
        self.setQuitOnLastWindowClosed(False)
        self.setApplicationName("AgildoThermo")
        self.setApplicationVersion(VERSAO_APP)
        if _garantir_desktop_app_id():
            self.setDesktopFileName("agildothermo")

        self.settings = QSettings("AgildoSoft", "ThermoV16")
        migrar_settings_antigas(self.settings)
        sincronizar_autostart(self.settings)

        self._cpu_percent_inicial = True
        self.cheats_com_sudo = self.settings.value("cheats_com_sudo", False, type=bool)
        self.limite_temp = int(self.settings.value("limite_temp", LIMITE_TEMP_PADRAO))
        self.limite_ram = int(self.settings.value("limite_ram", LIMITE_RAM_PADRAO))
        self.disk_path = self.settings.value("disk_path", "/") or "/"
        self._nvidia_smi = shutil.which("nvidia-smi")

        self.last_cpu = 0
        self.last_cpu_usage = 0
        self.last_gpu = 0
        self.last_gpu_usage = 0
        self.last_vram_str = ""
        self.last_ram = 0

        self.pontos_grafico = HISTORICO_PONTOS
        self.hist_cpu = [0] * self.pontos_grafico
        self.hist_gpu = [0] * self.pontos_grafico
        self.hist_ram = [0] * self.pontos_grafico
        self.hist_disk = [0] * self.pontos_grafico
        self.hist_disk_io = [0] * self.pontos_grafico

        recv, sent = self._ler_rede_total()
        self.last_net_recv = recv
        self.last_net_sent = sent
        self.last_net_recv_str = "0KB/s"
        self.last_net_sent_str = "0KB/s"

        disk_io = psutil.disk_io_counters()
        self.last_disk_read = disk_io.read_bytes if disk_io else 0
        self.last_disk_write = disk_io.write_bytes if disk_io else 0
        self.last_disk_read_str = "0KB/s"
        self.last_disk_write_str = "0KB/s"
        self.last_disk_usage = 0
        self.last_disk_io_pct = 0

        self.last_alerta_cpu = 0
        self.last_alerta_gpu = 0
        self.last_alerta_ram = 0
        self.boot_time = psutil.boot_time()
        self.uptime_str = ""

        self.show_cpu = self.settings.value("show_cpu", True, type=bool)
        self.show_gpu = self.settings.value("show_gpu", True, type=bool)
        self.show_ram = self.settings.value("show_ram", True, type=bool)
        self.show_disk = self.settings.value("show_disk", True, type=bool)
        self.show_net = self.settings.value("show_net", True, type=bool)

        self.tray_cpu = SensorTrayIcon("CPU", "#00ffff", self)
        self.tray_gpu = SensorTrayIcon("GPU", "#ff00ff", self)
        self.tray_ram = SensorTrayIcon("RAM", "#89cff0", self)
        self.tray_disk = SensorTrayIcon("DISK", "#f39c12", self)
        self.tray_net = SensorTrayIcon("NET", "#2ecc71", self)

        self.hud = GameOverlay(self)

        intervalo = int(self.settings.value("intervalo", 1000))
        self.timer = QTimer()
        self.timer.timeout.connect(self.atualizar_tudo)
        self.timer.start(intervalo)

        self.caminho_gpu_temp = self.achar_gpu_sensor("temp1_input")
        self.caminho_gpu_busy = self.achar_gpu_sensor("gpu_busy_percent", eh_hwmon=False)
        self.caminho_vram = self.achar_gpu_sensor("mem_info_vram_used", eh_hwmon=False)

        # Valores reais antes de mostrar icones na bandeja
        self.atualizar_tudo()
        self.aplicar_visibilidade()

        if self.settings.value("hud_visible", False, type=bool):
            self.hud.show()

    def criar_menu_bandeja(self) -> QMenu:
        menu = QMenu()
        menu.setStyleSheet(ESTILO_MENU)
        menu.addAction(f"Agildo Thermo V{VERSAO_APP}").setEnabled(False)
        menu.addSeparator()
        menu.addAction("Atualizar agora", self.atualizar_tudo)
        menu.addAction("Ligar/Desligar HUD", self.toggle_hud)
        menu.addSeparator()
        menu.addAction("Abrir Agildo Monitor", lambda: self.lancar_app(["agildomonitor"]))
        menu.addAction(
            "Abrir Agildo Cheats",
            lambda: self.lancar_app(["agildocheats"], root=self.cheats_com_sudo),
        )
        menu.addSeparator()
        menu.addAction("Configuracoes", self.abrir_config)
        menu.addAction("Sair", self.sair_app)
        return menu

    def aplicar_visibilidade(self):
        self.tray_cpu.setVisible(self.show_cpu)
        self.tray_gpu.setVisible(self.show_gpu)
        self.tray_ram.setVisible(self.show_ram)
        self.tray_disk.setVisible(self.show_disk)
        self.tray_net.setVisible(self.show_net)

    def tray_para_alertas(self) -> QSystemTrayIcon:
        for tray in (self.tray_cpu, self.tray_gpu, self.tray_ram, self.tray_disk, self.tray_net):
            if tray.isVisible():
                return tray
        return self.tray_cpu

    def lancar_app(self, comandos, root=False):
        executavel = None
        pasta_trabalho = None
        for nome in comandos:
            no_path = shutil.which(nome)
            if no_path:
                executavel = no_path
                pasta_trabalho = os.path.dirname(no_path) or None
                break
            home = os.path.expanduser("~")
            pastas_legado = (nome, f"{nome}_Folder", f"{nome}_Portable")
            if nome == "agildocheats":
                pastas_legado = ("AgildoCheats", "agildocheats") + pastas_legado
            elif nome == "agildomonitor":
                pastas_legado = ("AgildoMonitor", "agildomonitor") + pastas_legado
            for pasta in pastas_legado:
                for binario in (nome, pasta):
                    legado = os.path.join(home, "Apps", pasta, binario)
                    if os.path.isfile(legado) and os.access(legado, os.X_OK):
                        executavel = legado
                        pasta_trabalho = os.path.dirname(legado)
                        break
                if executavel:
                    break
            if executavel:
                break

        tray = self.tray_para_alertas()
        if not executavel:
            tray.showMessage(
                "Erro",
                f"Nao encontrei: {', '.join(comandos)}",
                QSystemTrayIcon.MessageIcon.Warning,
            )
            return

        if root:
            if shutil.which("kdesu"):
                cmd = ["kdesu", executavel]
            elif shutil.which("pkexec"):
                cmd = ["pkexec", executavel]
            else:
                tray.showMessage(
                    "Aviso",
                    "Instala kdesu ou pkexec para abrir com privilegios.",
                    QSystemTrayIcon.MessageIcon.Warning,
                )
                return
        else:
            cmd = [executavel]

        try:
            subprocess.Popen(cmd, cwd=pasta_trabalho, start_new_session=True)
        except OSError as e:
            tray.showMessage("Erro", str(e), QSystemTrayIcon.MessageIcon.Critical)

    def resumo_tooltip(self) -> str:
        linhas = [f"Agildo Thermo V{VERSAO_APP}"]
        if self.show_cpu:
            linhas.append(f"CPU: {self.last_cpu}°C | {self.last_cpu_usage}%")
        if self.show_gpu:
            linhas.append(f"GPU: {self.last_gpu}°C | {self.last_gpu_usage}%")
        if self.show_ram:
            linhas.append(f"RAM: {self.last_ram}%")
        if self.show_disk:
            linhas.append(f"Disco: {self.last_disk_usage}%")
        if self.show_net:
            linhas.append(f"Rede: ↓{self.last_net_recv_str} ↑{self.last_net_sent_str}")
        return "\n".join(linhas)

    def _ler_rede_total(self):
        try:
            por_iface = psutil.net_io_counters(pernic=True)
            recv = sent = 0
            for iface, cnt in por_iface.items():
                if iface.startswith(PREFIXOS_REDE_IGNORAR):
                    continue
                recv += cnt.bytes_recv
                sent += cnt.bytes_sent
            return recv, sent
        except Exception:
            net = psutil.net_io_counters()
            return net.bytes_recv, net.bytes_sent

    def achar_gpu_sensor(self, arquivo, eh_hwmon=True):
        try:
            if eh_hwmon:
                c = glob.glob(f"/sys/class/drm/card*/device/hwmon/hwmon*/{arquivo}")
            else:
                c = glob.glob(f"/sys/class/drm/card*/device/{arquivo}")
            return c[0] if c else None
        except Exception:
            return None

    def pegar_temp_gpu_nvidia(self):
        if not self._nvidia_smi:
            return None
        try:
            saida = subprocess.check_output(
                [self._nvidia_smi, "--query-gpu=temperature.gpu", "--format=csv,noheader,nounits"],
                text=True,
                timeout=2,
                stderr=subprocess.DEVNULL,
            )
            return int(float(saida.strip().split("\n")[0]))
        except Exception:
            return None

    def pegar_info_gpu_nvidia(self):
        if not self._nvidia_smi:
            return False
        try:
            saida = subprocess.check_output(
                [
                    self._nvidia_smi,
                    "--query-gpu=utilization.gpu,memory.used",
                    "--format=csv,noheader,nounits",
                ],
                text=True,
                timeout=2,
                stderr=subprocess.DEVNULL,
            )
            linha = saida.strip().split("\n")[0]
            uso, vram_mb = linha.split(", ")
            self.last_gpu_usage = int(float(uso))
            vram_mb = float(vram_mb)
            if vram_mb > 1024:
                self.last_vram_str = f"{vram_mb / 1024:.1f}GB"
            else:
                self.last_vram_str = f"{vram_mb:.0f}MB"
            return True
        except Exception:
            return False

    def pegar_temp(self, tipo):
        try:
            if tipo == "GPU":
                temp_nv = self.pegar_temp_gpu_nvidia()
                if temp_nv is not None:
                    return temp_nv
                if self.caminho_gpu_temp:
                    with open(self.caminho_gpu_temp) as f:
                        return int(f.read().strip()) // 1000
            elif tipo == "RAM":
                return int(psutil.virtual_memory().percent)
            else:
                temps = psutil.sensors_temperatures()
                if "coretemp" in temps:
                    return int(temps["coretemp"][0].current)
                if "k10temp" in temps:
                    return int(temps["k10temp"][0].current)
                for v in temps.values():
                    if v:
                        return int(v[0].current)
        except Exception:
            pass
        return 0

    def pegar_info_gpu(self):
        if self.pegar_info_gpu_nvidia():
            return
        try:
            if self.caminho_gpu_busy:
                with open(self.caminho_gpu_busy) as f:
                    self.last_gpu_usage = int(f.read().strip())
        except Exception:
            self.last_gpu_usage = 0
        try:
            if self.caminho_vram:
                with open(self.caminho_vram) as f:
                    vram_bytes = int(f.read().strip())
                    vram_mb = vram_bytes / (1024 * 1024)
                    if vram_mb > 1024:
                        self.last_vram_str = f"{vram_mb / 1024:.1f}GB"
                    else:
                        self.last_vram_str = f"{vram_mb:.0f}MB"
        except Exception:
            self.last_vram_str = ""

    @staticmethod
    def formatar_velocidade(bps):
        if bps > 1024 * 1024:
            return f"{bps / (1024 * 1024):.1f}MB/s"
        return f"{bps / 1024:.0f}KB/s"

    def checar_alertas(self):
        agora = time.time()
        tray = self.tray_para_alertas()
        if self.show_cpu and self.last_cpu >= self.limite_temp and (agora - self.last_alerta_cpu > ALERTA_COOLDOWN_SEG):
            tray.showMessage(
                "CPU quente",
                f"Processador a {self.last_cpu} C (limite {self.limite_temp} C).",
                QSystemTrayIcon.MessageIcon.Warning,
                5000,
            )
            self.last_alerta_cpu = agora

        if self.show_gpu and self.last_gpu >= self.limite_temp and (agora - self.last_alerta_gpu > ALERTA_COOLDOWN_SEG):
            tray.showMessage(
                "GPU quente",
                f"Placa de video a {self.last_gpu} C (limite {self.limite_temp} C).",
                QSystemTrayIcon.MessageIcon.Warning,
                5000,
            )
            self.last_alerta_gpu = agora

        if self.show_ram and self.last_ram >= self.limite_ram and (agora - self.last_alerta_ram > ALERTA_COOLDOWN_SEG):
            tray.showMessage(
                "RAM alta",
                f"Memoria a {self.last_ram}% (limite {self.limite_ram}%).",
                QSystemTrayIcon.MessageIcon.Warning,
                5000,
            )
            self.last_alerta_ram = agora

    def atualizar_tudo(self):
        self.last_cpu = self.pegar_temp("CPU")
        if self._cpu_percent_inicial:
            self.last_cpu_usage = int(psutil.cpu_percent(interval=0.25))
            self._cpu_percent_inicial = False
        else:
            self.last_cpu_usage = int(psutil.cpu_percent(interval=None))

        self.last_gpu = self.pegar_temp("GPU")
        self.pegar_info_gpu()
        self.last_ram = self.pegar_temp("RAM")

        self.hist_cpu.pop(0)
        self.hist_cpu.append(self.last_cpu_usage)
        self.hist_gpu.pop(0)
        self.hist_gpu.append(self.last_gpu_usage)
        self.hist_ram.pop(0)
        self.hist_ram.append(self.last_ram)

        segundos = max(0.1, self.timer.interval() / 1000.0)

        try:
            self.last_disk_usage = int(psutil.disk_usage(self.disk_path).percent)
            disk_io = psutil.disk_io_counters()
            if disk_io:
                delta_d_read = disk_io.read_bytes - self.last_disk_read
                delta_d_write = disk_io.write_bytes - self.last_disk_write
                self.last_disk_read = disk_io.read_bytes
                self.last_disk_write = disk_io.write_bytes
                self.last_disk_read_str = self.formatar_velocidade(delta_d_read / segundos)
                self.last_disk_write_str = self.formatar_velocidade(delta_d_write / segundos)
                vel_total = (delta_d_read + delta_d_write) / segundos
                teto = 100 * 1024 * 1024
                self.last_disk_io_pct = min(100, int((vel_total / teto) * 100))
                self.hist_disk.pop(0)
                self.hist_disk.append(self.last_disk_usage)
                self.hist_disk_io.pop(0)
                self.hist_disk_io.append(self.last_disk_io_pct)
        except Exception:
            pass

        recv, sent = self._ler_rede_total()
        delta_recv = recv - self.last_net_recv
        delta_sent = sent - self.last_net_sent
        self.last_net_recv = recv
        self.last_net_sent = sent
        self.last_net_recv_str = self.formatar_velocidade(delta_recv / segundos)
        self.last_net_sent_str = self.formatar_velocidade(delta_sent / segundos)

        uptime_secs = int(time.time() - self.boot_time)
        horas, resto = divmod(uptime_secs, 3600)
        minutos, _ = divmod(resto, 60)
        self.uptime_str = f"{horas}h {minutos}m"

        self.checar_alertas()

        if self.show_cpu:
            self.tray_cpu.atualizar(self.last_cpu, tooltip_extra=f"Uso: {self.last_cpu_usage}%")
        if self.show_gpu:
            self.tray_gpu.atualizar(self.last_gpu, tooltip_extra=f"Carga: {self.last_gpu_usage}%")
        if self.show_ram:
            self.tray_ram.atualizar(self.last_ram)
        if self.show_disk:
            self.tray_disk.atualizar(
                self.last_disk_usage,
                tooltip_extra=f"R: {self.last_disk_read_str}\nW: {self.last_disk_write_str}",
            )
        if self.show_net:
            compact_dl = self.last_net_recv_str.replace("B/s", "")
            self.tray_net.atualizar(
                0, compact_dl,
                tooltip_extra=f"DL: {self.last_net_recv_str}\nUP: {self.last_net_sent_str}",
            )

        if self.hud.isVisible():
            self.hud.aplicar_escala()
            self.hud.update()

    def toggle_hud(self):
        if self.hud.isVisible():
            self.hud.hide()
            self.settings.setValue("hud_visible", False)
        else:
            pos_x = int(self.settings.value("hud_x", 100))
            pos_y = int(self.settings.value("hud_y", 100))
            self.hud.move(pos_x, pos_y)
            self.hud.aplicar_escala()
            self.hud.show()
            self.settings.setValue("hud_visible", True)

    def sair_app(self):
        QApplication.instance().quit()

    def abrir_config(self):
        if hasattr(self, "dlg") and self.dlg.isVisible():
            self.dlg.raise_()
            return
        self.dlg = ConfigDialog(self)
        self.dlg.show()


if __name__ == "__main__":
    app = AgildoThermoV16()
    if not QSystemTrayIcon.isSystemTrayAvailable():
        print("Bandeja do sistema indisponível nesta sessão.")
        print("Dica: no Plasma, ativa o widget da bandeja ou usa AGILDO_THERMO_FORCE_XCB=1")
        sys.exit(1)
    sys.exit(app.exec())
