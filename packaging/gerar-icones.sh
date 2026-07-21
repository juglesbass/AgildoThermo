#!/usr/bin/env bash
# Gera PNGs do icone para o tema hicolor (menu Plasma, AUR, etc.).
set -euo pipefail
RAIZ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NOME="org.agildosoft.agildothermo"
SVG="${RAIZ}/data/icons/hicolor/scalable/apps/${NOME}.svg"
OUT="${RAIZ}/data/icons/hicolor"

if [[ ! -f "$SVG" ]]; then
  echo "SVG em falta: $SVG" >&2
  exit 1
fi

if ! command -v rsvg-convert >/dev/null; then
  echo "Instala: sudo pacman -S librsvg" >&2
  exit 1
fi

for tam in 16 22 24 32 48 64 128 256; do
  mkdir -p "${OUT}/${tam}x${tam}/apps"
  rsvg-convert -w "$tam" -h "$tam" -o "${OUT}/${tam}x${tam}/apps/${NOME}.png" "$SVG"
  ln -sf "${NOME}.png" "${OUT}/${tam}x${tam}/apps/agildothermo.png"
done

mkdir -p "${RAIZ}/data/pixmaps"
rsvg-convert -w 512 -h 512 -o "${RAIZ}/data/pixmaps/${NOME}.png" "$SVG"
ln -sf "${NOME}.png" "${RAIZ}/data/pixmaps/agildothermo.png"

echo "Icones gerados em data/icons/hicolor e data/pixmaps."
