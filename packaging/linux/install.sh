#!/usr/bin/env bash
# ZOOM L-8 ADVANCED - compilazione e installazione su Linux.
#
#   ./packaging/linux/install.sh            installa per l'utente in ~/.local (senza sudo)
#   ./packaging/linux/install.sh --system   installa per tutti in /usr/local (chiede sudo)
#   ./packaging/linux/install.sh --deps     installa prima i pacchetti di sviluppo (sudo)
#
# Da eseguire nella cartella dei sorgenti (clone di git). I dati dell'utente
# (impostazioni, profili, scalette, registrazioni) vanno in ~/.local/share/ZoomL8Advanced.
set -euo pipefail
cd "$(dirname "$0")/../.."

PREFIX="$HOME/.local"
SUDO=""
DEPS=0
for a in "$@"; do
  case "$a" in
    --system) PREFIX=/usr/local; SUDO=sudo ;;
    --deps) DEPS=1 ;;
    -h|--help) sed -n 2,9p "$0"; exit 0 ;;
    *) echo "Opzione sconosciuta: $a" >&2; exit 2 ;;
  esac
done

if [ "$DEPS" = 1 ]; then
  if command -v apt-get >/dev/null; then
    sudo apt-get update
    sudo apt-get install -y build-essential cmake ninja-build git pkg-config curl \
      libasound2-dev libpulse-dev libjack-jackd2-dev \
      libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev libxrender-dev \
      libxfixes-dev libfontconfig1-dev fonts-liberation libgl-dev libglu1-mesa-dev
  elif command -v dnf >/dev/null; then
    sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf curl \
      alsa-lib-devel pulseaudio-libs-devel pipewire-jack-audio-connection-kit-devel \
      libX11-devel libXext-devel libXft-devel libXinerama-devel libXcursor-devel libXrender-devel \
      libXfixes-devel fontconfig-devel mesa-libGL-devel mesa-libGLU-devel liberation-sans-fonts liberation-mono-fonts
  elif command -v pacman >/dev/null; then
    sudo pacman -S --needed --noconfirm base-devel cmake ninja git pkgconf curl \
      alsa-lib libpulse jack2 libx11 libxext libxft libxinerama libxcursor libxrender libxfixes fontconfig ttf-liberation mesa glu
  else
    echo "Gestore di pacchetti non riconosciuto: installa a mano le dipendenze (vedi README)." >&2
  fi
fi

cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure
$SUDO cmake --install build/linux --prefix "$PREFIX" --component ZoomL8Advanced --strip

# Aggiorna menu e icone se gli strumenti ci sono (non indispensabile).
command -v update-desktop-database >/dev/null && $SUDO update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
command -v gtk-update-icon-cache >/dev/null && $SUDO gtk-update-icon-cache -q -t "$PREFIX/share/icons/hicolor" 2>/dev/null || true

echo
echo "Installato in $PREFIX:"
echo "  $PREFIX/bin/ZoomL8Advanced  (anche nel menu: ZOOM L-8 Advanced)"
echo "  dati utente: ${XDG_DATA_HOME:-$HOME/.local/share}/ZoomL8Advanced"
case ":$PATH:" in *":$PREFIX/bin:"*) ;; *) echo "Nota: $PREFIX/bin non è nel PATH; avvia dal menu o con il percorso completo." ;; esac
