#!/bin/sh
# Installs the client to ${PREFIX:-~/.local} (binary, .desktop entry, icon).
# Example: PREFIX=/usr/local ./install.sh   (may need sudo for system paths)
set -eu
cd "$(dirname "$0")"

PREFIX="${PREFIX:-$HOME/.local}"

if [ -d build ]; then
    meson setup build --wipe --prefix="$PREFIX"
else
    meson setup build --prefix="$PREFIX"
fi
ninja -C build install

# Refresh desktop/icon caches when the tools are available (best effort).
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f "$PREFIX/share/icons/hicolor" 2>/dev/null || true
fi

echo "Installed to $PREFIX/bin/pianostudio-client"
