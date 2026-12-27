#!/bin/bash
# BlueFountainEngine build script
# Builds the Anima C backend + Blue Stone Forge native BEAL runtime + game/tests.

set -e

TARGET="${1:-test}"
BUILD_DIR="./build"
ANIMA_SRC="anima/src"
ANIMA_INCLUDE="anima/include"
CC="${CC:-gcc}"
COMMON_FLAGS="-Wall -Wextra -pedantic -std=c17 -fPIC"

echo "BlueFountainEngine Build"
echo "   Target: $TARGET"
echo ""

# Allow an explicit SDL3 prefix via BFE_SDL3_PREFIX, then check common local
# prefixes (including any shared SDL3 install under ~/.local/opt/*/SDL3).
# Users can also set PKG_CONFIG_PATH directly.
for prefix in "${BFE_SDL3_PREFIX:-}" "$HOME/.local/opt/BlueFountainEngine/SDL3" \
              "$HOME/.local/opt/SDL3" "$HOME"/.local/opt/*/SDL3; do
  if [ -n "$prefix" ] && [ -d "$prefix/lib/pkgconfig" ]; then
    export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
  fi
done

SDL3_AVAILABLE=false
TTF_AVAILABLE=false
SDL3_CFLAGS=()
SDL3_LIBS=()
TTF_CFLAGS=()
TTF_LIBS=()

if pkg-config --atleast-version=3.2.0 sdl3 2>/dev/null; then
  SDL3_AVAILABLE=true
  read -r -a SDL3_CFLAGS <<< "$(pkg-config --cflags sdl3)"
  read -r -a SDL3_LIBS <<< "$(pkg-config --libs sdl3)"
  if pkg-config --atleast-version=3.2.0 sdl3-ttf 2>/dev/null; then
    TTF_INCLUDEDIR="$(pkg-config --variable=includedir sdl3-ttf 2>/dev/null)"
    if [ -n "$TTF_INCLUDEDIR" ] && [ -f "$TTF_INCLUDEDIR/SDL3_ttf/SDL_ttf.h" ]; then
      TTF_LIBS_STR="$(pkg-config --libs sdl3-ttf 2>/dev/null || true)"
      if [ -n "$TTF_LIBS_STR" ]; then
        TTF_AVAILABLE=true
        TTF_CFLAGS=("-I$TTF_INCLUDEDIR")
        read -r -a TTF_LIBS <<< "$TTF_LIBS_STR"
      fi
    fi
  fi
fi

if [ "$SDL3_AVAILABLE" = true ]; then
  echo "   SDL3 3.2+ found: 2D renderer and audio backends enabled"
  if [ "$TTF_AVAILABLE" = true ]; then
    echo "   SDL3_ttf found: TrueType text enabled"
  else
    echo "   SDL3_ttf not found: using embedded bitmap font"
  fi
else
  echo "   SDL3 not found: renderer/audio backends will be stubs (headless-capable)"
fi

case "$TARGET" in
  debug)
    FLAGS="-g -O0 -DDEBUG"
    ;;
  release)
    FLAGS="-O3"
    ;;
  test)
    FLAGS="-g -O0"
    ;;
  clean)
    rm -rf "$BUILD_DIR"
    echo "Cleaned"
    exit 0
    ;;
  help)
    echo "Usage: ./build.sh [debug|release|test|clean|help]"
    echo "  debug   - Build with debug symbols and tests"
    echo "  release - Build optimized game and libraries"
    echo "  test    - Build and run tests (default)"
    echo "  clean   - Remove build artifacts"
    exit 0
    ;;
  *)
    echo "Unknown target: $TARGET" >&2
    echo "Use './build.sh help' for options" >&2
    exit 1
    ;;
esac

mkdir -p "$BUILD_DIR"

ANIMA_CFLAGS=($FLAGS $COMMON_FLAGS -I"$ANIMA_INCLUDE" -I"third_party/monocypher")

compile_anima() {
  local src="$1" out="$2"
  shift 2
  "$CC" -c "${ANIMA_CFLAGS[@]}" "$@" "$ANIMA_SRC/$src" -o "$BUILD_DIR/$out"
}

echo "   Compiling Anima..."
ANIMA_OBJS=()
for src in file_util.c platform_compat.c input_manager.c platform_modules.c \
           platform_module_renderer.c platform_module_renderer3d.c \
           platform_module_sound.c renderer_2d.c renderer_3d.c renderer_3d_gpu.c \
           vector_raster.c \
           sound.c \
           vessel.c user_data.c native_runtime_host.c project_export.c; do
  obj="${src%.c}.o"
  if [ "$SDL3_AVAILABLE" = true ]; then
    case "$src" in
      input_manager.c|sound.c|vessel.c|user_data.c)
        compile_anima "$src" "$obj" -DBFE_HAVE_SDL3 "${SDL3_CFLAGS[@]}"
        ;;
      renderer_2d.c)
        if [ "$TTF_AVAILABLE" = true ]; then
          compile_anima "$src" "$obj" -DBFE_HAVE_SDL3 -DBFE_HAVE_TTF \
            "${SDL3_CFLAGS[@]}" "${TTF_CFLAGS[@]}"
        else
          compile_anima "$src" "$obj" -DBFE_HAVE_SDL3 "${SDL3_CFLAGS[@]}"
        fi
        ;;
      renderer_3d.c|renderer_3d_gpu.c)
        compile_anima "$src" "$obj" -DBFE_HAVE_SDL3 "${SDL3_CFLAGS[@]}"
        ;;
      *)
        compile_anima "$src" "$obj"
        ;;
    esac
  else
    compile_anima "$src" "$obj"
  fi
  ANIMA_OBJS+=("$BUILD_DIR/$obj")
done
# Monocypher (third-party authenticated encryption for vessel saves).
"$CC" -c "${ANIMA_CFLAGS[@]}" third_party/monocypher/monocypher.c \
  -o "$BUILD_DIR/monocypher.o"
ANIMA_OBJS+=("$BUILD_DIR/monocypher.o")
echo "     Anima objects ready"

echo "   Archiving..."
ar rcs "$BUILD_DIR/libanima.a" "${ANIMA_OBJS[@]}"

LINK_LIBS=("$BUILD_DIR/libanima.a" -lm -ldl)
if [ "$SDL3_AVAILABLE" = true ]; then
  LINK_LIBS+=("${SDL3_LIBS[@]}")
  if [ "$TTF_AVAILABLE" = true ]; then
    LINK_LIBS+=("${TTF_LIBS[@]}")
  fi
fi

echo "   Linking game executable..."
GAME_CFLAGS=($FLAGS $COMMON_FLAGS -I"$ANIMA_INCLUDE")
if [ "$SDL3_AVAILABLE" = true ]; then
  GAME_CFLAGS+=(-DBFE_HAVE_SDL3 "${SDL3_CFLAGS[@]}")
fi
"$CC" "${GAME_CFLAGS[@]}" "$ANIMA_SRC/main.c" "${LINK_LIBS[@]}" -o "$BUILD_DIR/game"
echo "     game"

if [ "$TARGET" != "release" ]; then
  echo "   Linking test executables..."
  TEST_FLAGS=($FLAGS $COMMON_FLAGS -I"$ANIMA_INCLUDE")

  if [ "$SDL3_AVAILABLE" = true ]; then
    "$CC" "${TEST_FLAGS[@]}" -DBFE_HAVE_SDL3 "${SDL3_CFLAGS[@]}" \
      test/test_anima.c "${LINK_LIBS[@]}" -o "$BUILD_DIR/test_anima"
  else
    "$CC" "${TEST_FLAGS[@]}" test/test_anima.c "${LINK_LIBS[@]}" -o "$BUILD_DIR/test_anima"
  fi
fi

# Build the native BEAL runtime image before running tests. Use an existing
# Blue Stone Forge binary, or bootstrap one from the checked-in seed.
BLUESTONE=""
for candidate in "$BUILD_DIR/linux-headless-release/bin/bluestone" \
                 "$BUILD_DIR/bin/bluestone" \
                 "$BUILD_DIR/bluestone"; do
  if [ -x "$candidate" ]; then
    BLUESTONE="$candidate"
    break
  fi
done
if [ -z "$BLUESTONE" ] && [ -f seed/redstone ] && [ -f tools/bootstrap_beal_compiler.sh ]; then
  echo "   Bootstrapping Blue Stone Forge from seed (first build may take a few minutes)..."
  if sh tools/bootstrap_beal_compiler.sh seed/redstone "$BUILD_DIR/bluestone-bootstrap"; then
    mkdir -p "$BUILD_DIR/bin"
    cp "$BUILD_DIR/bluestone-bootstrap/bluestone" "$BUILD_DIR/bin/bluestone"
    cp "$BUILD_DIR/bluestone-bootstrap/bluestone.s" "$BUILD_DIR/bin/bluestone.s"
    chmod +x "$BUILD_DIR/bin/bluestone"
    BLUESTONE="$BUILD_DIR/bin/bluestone"
  fi
fi
if [ -n "$BLUESTONE" ] && [ -f beal/runtime/runtime_native.beal ]; then
  if "$BLUESTONE" --elf beal/runtime/runtime_native.beal \
      "$BUILD_DIR/bluestone-runtime-native" >/dev/null 2>&1; then
    chmod +x "$BUILD_DIR/bluestone-runtime-native"
  else
    echo "   Warning: failed to build native BEAL runtime image" >&2
  fi
else
  echo "   Warning: no Blue Stone Forge compiler available; native runtime image not built" >&2
fi

if [ "$TARGET" = "test" ]; then
  echo ""
  echo "Running tests..."
  "$BUILD_DIR/test_anima"
  echo ""
  sh test/test_headless.sh "$BUILD_DIR/game"
  echo ""
  sh test/arc_cli_test.sh "$BUILD_DIR/game"
  echo ""
  sh test/export_test.sh "$BUILD_DIR/game"
  echo ""
  sh test/performance_log_test.sh "$BUILD_DIR/game"
fi

echo ""
echo "Build successful"
if [ "$TARGET" = "release" ]; then
  echo "   Libraries: $BUILD_DIR/libanima.a"
  echo "   Executable: $BUILD_DIR/game"
fi
