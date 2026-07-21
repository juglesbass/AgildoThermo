#!/usr/bin/env bash
# Instala Agildo Thermo C++ no sistema (substitui a versao Python em /usr).
set -euo pipefail
RAIZ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$RAIZ"

echo "==> Gerando icones (PNG + pixmaps)..."
bash packaging/gerar-icones.sh

echo "==> Compilando..."
GERADOR="Ninja"
if ! command -v ninja >/dev/null; then
  GERADOR="Unix Makefiles"
fi
if [[ -f build/CMakeCache.txt ]]; then
  GEN_CACHE="$(sed -n 's/^CMAKE_GENERATOR:INTERNAL=//p' build/CMakeCache.txt)"
  if [[ -n "$GEN_CACHE" && "$GEN_CACHE" != "$GERADOR" ]]; then
    echo "    (build antigo com $GEN_CACHE — a reconfigurar com $GERADOR)"
    rm -rf build
  fi
fi
if [[ "$GERADOR" == "Ninja" ]]; then
  cmake -S . -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr
  cmake --build build
else
  cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr
  cmake --build build -j"$(nproc)"
fi

remover_python() {
  if [[ -d /usr/lib/agildothermo ]] && [[ -f /usr/lib/agildothermo/agildo_thermo.py ]]; then
    echo "==> Removendo Thermo Python antigo em /usr/lib/agildothermo..."
    sudo rm -rf /usr/lib/agildothermo
  fi
  if [[ -L /usr/bin/agildothermo ]] || [[ -f /usr/bin/agildothermo ]]; then
    if head -1 /usr/bin/agildothermo 2>/dev/null | grep -q python; then
      echo "==> Removendo launcher Python em /usr/bin/agildothermo..."
      sudo rm -f /usr/bin/agildothermo
    fi
  fi
}

if command -v pacman >/dev/null; then
  if pacman -Qi agildothermo &>/dev/null; then
    if pacman -Ql agildothermo 2>/dev/null | grep -q 'agildo_thermo.py'; then
      echo "==> Desinstalando pacote AUR Python agildothermo..."
      sudo pacman -Rns agildothermo --noconfirm
    fi
  fi
fi
remover_python

echo "==> Instalando binario, desktop e icones..."
sudo cmake --install build

if [[ -f /usr/local/bin/agildothermo ]]; then
  echo "==> Removendo copia antiga em /usr/local/bin (causava SIGSEGV)..."
  sudo rm -f /usr/local/bin/agildothermo
fi

# Alias legado (menu/autostart antigo: Icon=agildothermo)
sudo ln -sf org.agildosoft.agildothermo.svg \
  /usr/share/icons/hicolor/scalable/apps/agildothermo.svg

echo "==> Activando arranque com o sistema..."
bash packaging/habilitar-autostart.sh
if [[ -f packaging/aur/agildothermo-autostart.desktop ]]; then
  sudo install -Dm644 packaging/aur/agildothermo-autostart.desktop \
    /etc/xdg/autostart/agildothermo.desktop
fi

echo "==> Atualizando cache de icones e menu..."
sudo gtk-update-icon-cache -f -t /usr/share/icons/hicolor 2>/dev/null || true
if command -v kbuildsycoca6 >/dev/null; then
  kbuildsycoca6 --noincremental 2>/dev/null || true
fi
if command -v update-desktop-database >/dev/null; then
  sudo update-desktop-database /usr/share/applications 2>/dev/null || true
fi

echo ""
echo "Instalado com sucesso."
echo "  Executar: /usr/bin/agildothermo   (ou: agildothermo, se /usr/bin estiver no PATH)"
echo "  NAO uses /usr/local/bin/agildothermo — era a build antiga."
echo "  Icone:    org.agildosoft.agildothermo (tambem agildothermo no tema)"
echo ""
echo "Autostart:"
echo "  ~/.config/autostart/agildothermo.desktop"
echo "  /etc/xdg/autostart/agildothermo.desktop (se instalado com sudo)"
echo "  Desactivar: ./packaging/desabilitar-autostart.sh"
