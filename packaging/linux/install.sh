#!/usr/bin/env bash
# ZOOM L-8 ADVANCED - compilazione e installazione su Linux.
#
#   ./packaging/linux/install.sh            installa per l'utente in ~/.local (senza sudo)
#   ./packaging/linux/install.sh --system   installa per tutti in /usr/local (chiede sudo)
#   ./packaging/linux/install.sh --deps     installa prima i pacchetti di sviluppo (sudo)
#   --gpu / --no-gpu   installa / non installa le librerie OpenGL per la grafica
#                      GPU del secondo monitor senza chiederlo (senza opzione:
#                      se mancano, lo chiede)
#
# Da eseguire nella cartella dei sorgenti (clone di git). I dati dell'utente
# (impostazioni, profili, scalette, registrazioni) vanno in ~/.local/share/ZoomL8Advanced.
set -euo pipefail
cd "$(dirname "$0")/../.."

PREFIX="$HOME/.local"
SUDO=""
DEPS=0
GPU=ask
for a in "$@"; do
  case "$a" in
    --system) PREFIX=/usr/local; SUDO=sudo ;;
    --deps) DEPS=1 ;;
    --gpu) GPU=yes ;;
    --no-gpu) GPU=no ;;
    -h|--help) sed -n 2,12p "$0"; exit 0 ;;
    *) echo "Opzione sconosciuta: $a" >&2; exit 2 ;;
  esac
done

if [ "$DEPS" = 1 ]; then
  if command -v apt-get >/dev/null; then
    sudo apt-get update
    sudo apt-get install -y build-essential cmake ninja-build git pkg-config curl \
      libasound2-dev libpulse-dev libjack-jackd2-dev \
      libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev libxrender-dev \
      libxfixes-dev libfontconfig1-dev fonts-liberation
  elif command -v dnf >/dev/null; then
    sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf curl \
      alsa-lib-devel pulseaudio-libs-devel pipewire-jack-audio-connection-kit-devel \
      libX11-devel libXext-devel libXft-devel libXinerama-devel libXcursor-devel libXrender-devel \
      libXfixes-devel fontconfig-devel liberation-sans-fonts liberation-mono-fonts
  elif command -v pacman >/dev/null; then
    sudo pacman -S --needed --noconfirm base-devel cmake ninja git pkgconf curl \
      alsa-lib libpulse jack2 libx11 libxext libxft libxinerama libxcursor libxrender libxfixes fontconfig ttf-liberation
  else
    echo "Gestore di pacchetti non riconosciuto: installa a mano le dipendenze (vedi README)." >&2
  fi
fi

# Librerie OpenGL (facoltative): servono solo alla grafica GPU del secondo
# monitor. Senza, il programma si compila lo stesso e disegna con la CPU.
gl_present() {
  if command -v pkg-config >/dev/null && pkg-config --exists gl 2>/dev/null; then return 0; fi
  [ -f /usr/include/GL/gl.h ]
}
if ! gl_present && [ "$GPU" != no ]; then
  if [ "$GPU" = ask ]; then
    if [ -t 0 ]; then
      echo
      echo "Le librerie OpenGL di sviluppo non sono installate."
      echo "Servono per la grafica GPU del secondo monitor (spettro e spettrogramma disegnati"
      echo "dalla scheda video). Senza, il programma funziona lo stesso e disegna con la CPU."
      read -r -p "Installarle adesso? Serve la password di amministratore (sudo). [S/n] " ans
      case "${ans:-s}" in [sSyY]*) GPU=yes ;; *) GPU=no ;; esac
    else
      GPU=no   # senza terminale (es. script): nessuna domanda, si compila senza GPU
      echo "Librerie OpenGL assenti: compilo senza grafica GPU (usa --gpu per installarle)."
    fi
  fi
  if [ "$GPU" = yes ]; then
    if command -v apt-get >/dev/null; then
      sudo apt-get install -y libgl-dev libglu1-mesa-dev
    elif command -v dnf >/dev/null; then
      sudo dnf install -y mesa-libGL-devel mesa-libGLU-devel
    elif command -v pacman >/dev/null; then
      sudo pacman -S --needed --noconfirm mesa glu
    else
      echo "Gestore di pacchetti non riconosciuto: installa a mano le librerie OpenGL di sviluppo." >&2
    fi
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
