#!/bin/sh
set -eu

game=$1
if [ -z "${DISPLAY:-}" ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
    echo "Renderer3D visibility probe skipped: no display"
    exit 77
fi
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export BFE_USER_DIR="$dir/userdata"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}"

set +e
timeout 20 "$game" --project "$PWD/test/fixtures/renderer3d-visibility-world" \
    >"$dir/out" 2>&1
rc=$?
set -e
if ! grep -q 'GPU backend: OpenGL ES 3' "$dir/out"; then
    echo "Renderer3D visibility probe skipped: GLES3 unavailable"
    exit 77
fi
if [ "$rc" -ne 0 ]; then
    echo "Renderer3D visibility probe failed: game exited $rc" >&2
    tail -30 "$dir/out" >&2
    exit 1
fi
if ! grep -q '^VISIBILITY_STATS ' "$dir/out"; then
    echo "Renderer3D visibility probe failed: no visibility stats" >&2
    tail -30 "$dir/out" >&2
    exit 1
fi

awk '
  $1 == "VISIBILITY_STATS" && NF == 7 {
    n++
    main = $2; shadow = $3; queries = $4
    occluded = $5; skipped = $6; shadow_chunks = $7
    if (main >= 1 && main <= 2 && shadow >= 1 && shadow <= 4 &&
        queries >= 1 && occluded >= 1 && skipped >= 1 && shadow_chunks == 4)
      ok = 1
  }
  END {
    if (!ok) {
      print "Renderer3D visibility probe failed: unexpected counts" > "/dev/stderr"
      exit 1
    }
    if (n < 1) exit 1
  }
' "$dir/out"

printf 'Renderer3D visibility probe passed\n'
