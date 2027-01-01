#!/usr/bin/env bash
# ZOOM L-8 ADVANCED - compilazione Linux dentro WSL, avviata da compila-linux.bat.
#
#   compila-wsl.sh [release|debug] [test]     (dalla cartella dei sorgenti)
#
# Installa i pacchetti mancanti (sudo), copia i sorgenti nel disco di Linux
# (più veloce di /mnt/c e lontano dai file della build Windows) e compila
# con i preset vs-linux-* di CMakePresets.json.
set -euo pipefail

CONFIG=release
TEST=0
for a in "$@"; do
  case "$a" in
    release|debug) CONFIG="$a" ;;
    test) TEST=1 ;;
    *) echo "Opzione sconosciuta: $a" >&2; exit 2 ;;
  esac
done

SRC="$PWD"
if [ ! -f "$SRC/CMakePresets.json" ] || [ ! -f "$SRC/src/main.cpp" ]; then
  echo "Sorgenti non trovati in $SRC" >&2; exit 2
fi
COPY="$HOME/zoom-l8-linux/ZoomL8Advanced"
PRESET="vs-linux-$CONFIG"
BUILD="$COPY-build/$PRESET"      # binaryDir dei preset vs-linux-*
LOG="$SRC/build/compila-linux.log"
export PATH="$HOME/.local/bin:$PATH"

# --- Strumenti e librerie -----------------------------------------------------
missing() {
  local t m
  for t in g++ cmake ninja git rsync pkg-config; do
    command -v "$t" >/dev/null || echo "$t"
  done
  command -v pkg-config >/dev/null || return 0
  for m in alsa x11 xext xft xinerama xcursor xfixes xrender fontconfig gl glu "$@"; do
    pkg-config --exists "$m" 2>/dev/null || echo "$m"
  done
}
if [ -n "$(missing libpulse-simple jack)" ]; then
  echo "Mancano: $(missing libpulse-simple jack | tr '\n' ' ')"
  echo "Installo i pacchetti: può servire la password dell'utente Linux."
  SUDO=sudo
  if [ "$(id -u)" = 0 ]; then SUDO=""; fi
  if command -v apt-get >/dev/null; then
    $SUDO apt-get update
    $SUDO apt-get install -y build-essential gdb cmake ninja-build git rsync zip pkg-config \
      libasound2-dev libpulse-dev libjack-jackd2-dev \
      libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev libxrender-dev \
      libxfixes-dev libfontconfig1-dev fonts-liberation libgl-dev libglu1-mesa-dev
  elif command -v dnf >/dev/null; then
    $SUDO dnf install -y gcc-c++ gdb cmake ninja-build git rsync zip pkgconf-pkg-config \
      alsa-lib-devel pulseaudio-libs-devel pipewire-jack-audio-connection-kit-devel \
      libX11-devel libXext-devel libXft-devel libXinerama-devel libXcursor-devel libXrender-devel \
      libXfixes-devel fontconfig-devel liberation-sans-fonts liberation-mono-fonts \
      mesa-libGL-devel mesa-libGLU-devel
  elif command -v pacman >/dev/null; then
    $SUDO pacman -S --needed --noconfirm base-devel gdb cmake ninja git rsync zip pkgconf \
      alsa-lib libpulse jack2 libx11 libxext libxft libxinerama libxcursor libxrender \
      libxfixes fontconfig ttf-liberation mesa glu
  else
    echo "Distribuzione non riconosciuta: installa a mano i pacchetti indicati nel README." >&2
    exit 1
  fi
  hash -r
  if [ -n "$(missing)" ]; then
    echo "Mancano ancora: $(missing | tr '\n' ' ')" >&2; exit 1
  fi
fi

CMAKE_V="$(cmake --version | sed -n '1s/[^0-9]*\([0-9.]*\).*/\1/p')"
if [ "$(printf '%s\n' 3.24 "$CMAKE_V" | sort -V | head -n1)" != 3.24 ]; then
  echo "CMake $CMAKE_V è troppo vecchio: serve almeno la 3.24." >&2
  echo "Su Ubuntu 22.04: sudo apt install python3-pip && python3 -m pip install --user cmake" >&2
  echo "poi avvia di nuovo compila-linux.bat. In alternativa usa Ubuntu 24.04." >&2
  exit 1
fi

# --- Copia dei sorgenti ---------------------------------------------------------
# Restano fuori i file della build Windows e ZoomL8Local.cmake (FLTK per Windows).
echo "Copio i sorgenti in $COPY"
mkdir -p "$COPY" "$SRC/build"
rsync -rt --delete --delete-excluded \
  --exclude=/.vs --exclude=/.git --exclude=/out --exclude=/build --exclude=/x64 \
  --exclude=/Debug --exclude=/Release --exclude=/RelWithDebInfo --exclude=/MinSizeRel \
  --exclude=/CMakeFiles --exclude=/CMakeCache.txt --exclude=/CTestTestfile.cmake \
  --exclude=/cmake_install.cmake --exclude=/_deps --exclude=/generated --exclude=/Testing \
  --exclude=/Recordings --exclude=/ZoomL8Local.cmake --exclude='/*.dir' --exclude='/*.sln' \
  --exclude='/*.vcxproj*' --exclude='/zl8_*' \
  "$SRC/" "$COPY/"

# --- Compilazione ---------------------------------------------------------------
build() {
  cmake --preset "$PRESET" || return 1
  cmake --build --preset "$PRESET" || return 1
  if [ "$TEST" = 1 ]; then
    ctest --preset "$PRESET" --output-on-failure || return 1
  fi
}
cd "$COPY"
build 2>&1 | tee "$LOG"

echo
echo "Programma: $BUILD/ZoomL8Advanced"
if command -v wslpath >/dev/null; then
  echo "Da Windows: $(wslpath -w "$BUILD")"
fi
echo "Per avviarlo nel terminale Linux: $BUILD/ZoomL8Advanced --demo"
