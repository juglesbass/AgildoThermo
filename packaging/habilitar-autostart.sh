#!/usr/bin/env bash
# Autostart no Plasma/KDE (~/.config/autostart).
set -euo pipefail
DEST="${HOME}/.config/autostart/agildothermo.desktop"
for candidato in /usr/bin/agildothermo /usr/local/bin/agildothermo; do
  if [[ -x "$candidato" ]]; then
    EXEC="$candidato"
    break
  fi
done
if [[ -z "${EXEC:-}" ]]; then
  RAIZ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
  if [[ -x "${RAIZ}/build/agildothermo" ]]; then
    EXEC="${RAIZ}/build/agildothermo"
  else
    echo "Binario nao encontrado. Instala primeiro: ./packaging/instalar-local.sh" >&2
    exit 1
  fi
fi

mkdir -p "$(dirname "$DEST")"
cat >"$DEST" <<EOF
[Desktop Entry]
Type=Application
Name=Agildo Thermo
Comment=Monitor na bandeja (CPU, GPU, RAM, disco, rede)
Exec=sh -c 'export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-0}"; export DISPLAY="${DISPLAY:-:0}"; export QT_STYLE_OVERRIDE="${QT_STYLE_OVERRIDE:-Fusion}"; exec '"${EXEC}"''
Icon=org.agildosoft.agildothermo
Terminal=false
Hidden=false
NoDisplay=true
X-GNOME-Autostart-enabled=true
X-GNOME-Autostart-Delay=3
X-KDE-autostart-after=panel
X-KDE-StartupNotify=false
EOF

echo "Autostart activado: ${DEST}"
echo "  Exec: ${EXEC}"
echo "  Reinicia a sessao ou: systemctl --user restart plasma-plasmashell 2>/dev/null || true"
