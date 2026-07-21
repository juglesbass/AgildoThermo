#!/usr/bin/env bash
set -euo pipefail
rm -f "${HOME}/.config/autostart/agildothermo.desktop"
echo "Autostart do utilizador removido."
if [[ -f /etc/xdg/autostart/agildothermo.desktop ]]; then
  echo "Ainda existe autostart de sistema: /etc/xdg/autostart/agildothermo.desktop"
  echo "  Remover: sudo rm /etc/xdg/autostart/agildothermo.desktop"
fi
