#!/usr/bin/env bash
# ZOOM L-8 ADVANCED - crea il pacchetto precompilato per Linux x86_64.
#   ./packaging/linux/crea-pacchetto.sh [cartella-di-uscita]
# Compila in Release (preset linux-release), esegue i test e produce
#   ZoomL8Advanced-<versione>-linux-x86_64.tar.gz
# con bin/, share/, installa.sh e la documentazione.
set -euo pipefail
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${1:-$SRC/build}"
cd "$SRC"
cmake --preset linux-release
cmake --build build/linux
ctest --test-dir build/linux --output-on-failure
VER="$(sed -n 's/^ *VERSION \([0-9.]*\)$/\1/p' CMakeLists.txt | head -1)"
NAME="ZoomL8Advanced-$VER-linux-x86_64"
STAGE="$(mktemp -d)"
DEST="$STAGE/$NAME"
cmake --install build/linux --component ZoomL8Advanced --prefix "$DEST" >/dev/null
# Il .desktop installato ha il percorso di $DEST: lo sostituisce il modello,
# che installa.sh completa con il percorso scelto all'installazione.
rm -f "$DEST/share/applications/zoom-l8-advanced.desktop"
install -Dm644 packaging/linux/zoom-l8-advanced.desktop.in "$DEST/share/applications/zoom-l8-advanced.desktop.in"
strip "$DEST/bin/ZoomL8Advanced" "$DEST/bin/zl8_diag"
install -m755 packaging/linux/installa-pacchetto.sh "$DEST/installa.sh"
mkdir -p "$DEST/doc/img"
cp README.md CHANGELOG.md docs/MANUALE_PROCEDURE.md "$DEST/doc/"
cp docs/img/* "$DEST/doc/img/"
mkdir -p "$OUT"
tar -C "$STAGE" -czf "$OUT/$NAME.tar.gz" "$NAME"
rm -rf "$STAGE"
echo "Pacchetto: $OUT/$NAME.tar.gz"
