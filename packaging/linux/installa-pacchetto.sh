#!/usr/bin/env bash
# ZOOM L-8 ADVANCED - installazione del pacchetto precompilato (x86_64).
#   ./installa.sh            in ~/.local (senza sudo)
#   ./installa.sh --system   in /usr/local (sudo)
# Dati utente: ~/.local/share/ZoomL8Advanced (non toccati da reinstallazioni).
set -euo pipefail
cd "$(dirname "$0")"
PREFIX="$HOME/.local"; SUDO=""
[ "${1:-}" = "--system" ] && { PREFIX=/usr/local; SUDO=sudo; }
# Il programma precompilato usa OpenGL (grafica GPU del secondo monitor): la
# libreria di sistema libGL di solito c'è già; se manca si chiede se installarla.
if command -v ldconfig >/dev/null && ! ldconfig -p 2>/dev/null | grep -q 'libGL\.so\.1'; then
  echo "Manca la libreria OpenGL (libGL), necessaria per avviare il programma precompilato"
  echo "(grafica GPU del secondo monitor)."
  ans=n
  [ -t 0 ] && read -r -p "Installarla adesso? Serve la password di amministratore (sudo). [S/n] " ans && ans="${ans:-s}"
  case "$ans" in
    [sSyY]*)
      if command -v apt-get >/dev/null; then sudo apt-get install -y libgl1
      elif command -v dnf >/dev/null; then sudo dnf install -y mesa-libGL
      elif command -v pacman >/dev/null; then sudo pacman -S --needed --noconfirm libglvnd
      else echo "Gestore di pacchetti non riconosciuto: installa libGL a mano." >&2; fi ;;
    *) echo "Non installata: se il programma non parte, installa il pacchetto libgl1 (Debian/Ubuntu)." ;;
  esac
fi
$SUDO install -Dm755 bin/ZoomL8Advanced "$PREFIX/bin/ZoomL8Advanced"
$SUDO install -Dm755 bin/zl8_diag "$PREFIX/bin/zl8_diag"
$SUDO install -Dm644 share/zoom-l8-advanced/config/default.json "$PREFIX/share/zoom-l8-advanced/config/default.json"
$SUDO install -Dm644 share/icons/hicolor/scalable/apps/zoom-l8-advanced.svg "$PREFIX/share/icons/hicolor/scalable/apps/zoom-l8-advanced.svg"
# Nome casuale: un file fisso in /tmp potrebbe essere preparato da un altro utente.
TMP_DESKTOP="$(mktemp)"; trap 'rm -f "$TMP_DESKTOP"' EXIT
sed "s|@CMAKE_INSTALL_FULL_BINDIR@|$PREFIX/bin|" share/applications/zoom-l8-advanced.desktop.in > "$TMP_DESKTOP"
$SUDO install -Dm644 "$TMP_DESKTOP" "$PREFIX/share/applications/zoom-l8-advanced.desktop"
command -v update-desktop-database >/dev/null && $SUDO update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
echo "Installato in $PREFIX/bin/ZoomL8Advanced (anche nel menu: ZOOM L-8 Advanced)."
if ! "$PREFIX/bin/ZoomL8Advanced" --version >/dev/null 2>&1; then
  echo "ATTENZIONE: il programma non parte, mancano librerie. Su Debian/Ubuntu:"
  echo "  sudo apt install libasound2t64 libpulse0 libjack-jackd2-0 libxft2 libxinerama1 libxcursor1 libxfixes3 libfontconfig1 libgl1"
fi
