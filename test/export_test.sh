#!/bin/sh
set -eu
game=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export BFE_USER_DIR="$dir/userdata"

mkdir -p "$dir/arc-world/shaders"
cat > "$dir/arc-world/manifest.beal" <<'MANIFEST'
(project
  (id "export-arc")
  (title "Exported ARC")
  (version "0.1.0")
  (entry "main.beal")
  (files ("main.beal"))
  (save (schema 1)))
MANIFEST
cat > "$dir/arc-world/main.beal" <<'BEAL'
(define (console-main)
  (console-write "Exported Name? ")
  (let ((name (console-read-line)))
    (if (null? name)
        (console-write "eof\n")
        (console-write (string-append "Hello from ARC, " name "!\n")))))
BEAL
printf 'shader-source\n' > "$dir/arc-world/shaders/custom.frag"

arc_out="$dir/exported-arc"
"$game" --build --project "$dir/arc-world" --mode arc --output "$arc_out" > "$dir/build-arc.log"
test -x "$arc_out"
grep -qi 'embedded' "$dir/build-arc.log"

# The exported ARC executable runs from an unrelated cwd without the engine tree.
cp "$arc_out" "$dir/moved-arc"
(cd /tmp && printf 'Ada\n' | BFE_BUNDLE_DIR="$dir/unpacked-arc" "$dir/moved-arc") > "$dir/arc-stdout" 2> "$dir/arc-stderr"
printf 'Exported Name? Hello from ARC, Ada!\n' > "$dir/arc-expected"
cmp "$dir/arc-expected" "$dir/arc-stdout"
test -f "$dir/unpacked-arc/project/main.beal"
test -f "$dir/unpacked-arc/project/shaders/custom.frag"
test -x "$dir/unpacked-arc/runtime/bluestone-runtime-native"
cmp "$dir/arc-world/main.beal" "$dir/unpacked-arc/project/main.beal"
grep -q '(mode "arc")' "$dir/unpacked-arc/bundle.beal"

# Inspectable uncompressed bundle: list + extract commands.
"$dir/moved-arc" --bundle-list > "$dir/list.txt"
grep -q 'mode=arc entry=project/manifest.beal' "$dir/list.txt"
grep -q 'project/shaders/custom.frag' "$dir/list.txt"
grep -q 'beal/runtime/runtime_native.beal' "$dir/list.txt"
grep -q 'beal/runtime/shaders/builtin.vert' "$dir/list.txt"
grep -q 'runtime/bluestone-runtime-native' "$dir/list.txt"
"$dir/moved-arc" --bundle-extract "$dir/extracted-arc" > "$dir/extract-path"
cmp "$dir/extracted-arc/project/main.beal" "$dir/arc-world/main.beal"
cmp "$dir/extracted-arc/project/shaders/custom.frag" "$dir/arc-world/shaders/custom.frag"
test -r "$dir/extracted-arc/examples/config/engine.beal"
test -r "$dir/extracted-arc/beal/core.beal"

# Single-file ARC project export.
printf '%s\n' '(define (console-main) (console-write "single ok\n"))' > "$dir/single.beal"
"$game" --build --project "$dir/single.beal" --mode arc --output "$dir/exported-single" > /dev/null
(cd /tmp && BFE_BUNDLE_DIR="$dir/unpacked-single" "$dir/exported-single") > "$dir/single-out" 2> "$dir/single-err"
printf 'single ok\n' > "$dir/single-expected"
cmp "$dir/single-expected" "$dir/single-out"

# Windowed project export; use headless ticks to exercise the embedded project.
mkdir -p "$dir/win-world"
cat > "$dir/win-world/manifest.beal" <<'MANIFEST'
(project
  (id "export-win")
  (title "Exported Windowed")
  (version "0.1.0")
  (entry "main.beal")
  (files ("main.beal"))
  (save (schema 1)))
MANIFEST
cat > "$dir/win-world/main.beal" <<'BEAL'
(define (update dt) (print "WIN-TICK"))
(define (render) nil)
BEAL
if "$game" --build --project "$dir/win-world" --mode windowed --output "$dir/exported-win" > "$dir/build-win.log" 2> "$dir/build-win.err"; then
  test -x "$dir/exported-win"
  grep -q 'Windowed' "$dir/build-win.log"
  (cd /tmp && BFE_BUNDLE_DIR="$dir/unpacked-win" BFE_USER_DIR="$dir/win-user" \
    "$dir/exported-win" --headless --ticks 2) > "$dir/win-out" 2> "$dir/win-err"
  grep -q '^\[TICK 0\]$' "$dir/win-out"
  grep -q 'WIN-TICK' "$dir/win-out"
  grep -q '(mode "windowed")' "$dir/unpacked-win/bundle.beal"
  "$dir/exported-win" --bundle-list | grep -q 'beal/runtime/runtime_native.beal'
  echo "Windowed export verified"
else
  if grep -q 'No bundle-capable windowed host' "$dir/build-win.err"; then
    echo "Windowed export skipped (no windowed host build available)"
  else
    cat "$dir/build-win.err" >&2
    exit 1
  fi
fi

echo "Project export tests passed"
