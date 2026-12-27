#!/bin/bash
# Build (so the SDL3 backend is always picked up when available) and run the game.

BUILD_DIR="./build"

if [ "${BFE_NO_BUILD:-0}" != "1" ]; then
    ./build.sh debug
fi

if [ ! -x "$BUILD_DIR/game" ]; then
    echo "Game executable not found. Build failed?" >&2
    exit 1
fi

echo "🎮 Starting BlueFountainEngine..."
echo ""
"$BUILD_DIR/game" "$@"
