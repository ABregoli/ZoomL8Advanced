#!/usr/bin/env bash
# Rimuove ZOOM L-8 ADVANCED installato da install.sh.
#   ./packaging/linux/uninstall.sh            da ~/.local
#   ./packaging/linux/uninstall.sh --system   da /usr/local (sudo)
# I dati dell'utente (~/.local/share/ZoomL8Advanced) NON vengono toccati.
set -euo pipefail
PREFIX="$HOME/.local"; SUDO=""
[ "${1:-}" = "--system" ] && { PREFIX=/usr/local; SUDO=sudo; }
$SUDO rm -f "$PREFIX/bin/ZoomL8Advanced" "$PREFIX/bin/zl8_diag" \
  "$PREFIX/share/applications/zoom-l8-advanced.desktop" \
  "$PREFIX/share/icons/hicolor/scalable/apps/zoom-l8-advanced.svg"
$SUDO rm -rf "$PREFIX/share/zoom-l8-advanced"
echo "Rimosso da $PREFIX. Dati utente conservati in ${XDG_DATA_HOME:-$HOME/.local/share}/ZoomL8Advanced"
