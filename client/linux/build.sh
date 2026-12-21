#!/bin/sh
# Builds the client into ./build/pianostudio-client
set -eu
cd "$(dirname "$0")"

if [ -d build ]; then
    meson setup build --wipe
else
    meson setup build
fi
ninja -C build
echo "Built: $(pwd)/build/pianostudio-client"
