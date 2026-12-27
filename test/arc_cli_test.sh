#!/bin/sh
set -eu
game=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export BFE_USER_DIR="$dir/userdata"

mkdir -p "$dir/world"
cat > "$dir/world/manifest.beal" <<'MANIFEST'
(project
  (id "arc-cli-test")
  (title "ARC CLI Test")
  (version "0.1.0")
  (entry "main.beal")
  (files ("main.beal"))
  (save (schema 1)))
MANIFEST
cat > "$dir/world/main.beal" <<'BEAL'
(define (console-main)
  (console-write "Name? ")
  (let ((name (console-read-line)))
    (if (null? name)
        (console-write "bye\n")
        (console-write (string-append "Hello, " name "!\n")))))
BEAL

# Project mode: --cli and --arc, CRLF stripping, stdout belongs to the project.
printf 'Ada\r\n' | "$game" --cli --project "$dir/world" > "$dir/out" 2> "$dir/err"
printf 'Name? Hello, Ada!\n' > "$dir/expected"
cmp "$dir/expected" "$dir/out"
grep -q 'ARC console' "$dir/err"
if grep -q '\[IO\] Watching' "$dir/out"; then echo 'engine diagnostics leaked to ARC stdout' >&2; exit 1; fi

printf 'Ada\n' | "$game" --arc "$dir/world/manifest.beal" > "$dir/out" 2> "$dir/err"
cmp "$dir/expected" "$dir/out"

# EOF returns nil from console-read-line.
printf '' | "$game" --cli --project "$dir/world" > "$dir/out" 2> "$dir/err"
printf 'Name? bye\n' > "$dir/expected-eof"
cmp "$dir/expected-eof" "$dir/out"

# console-read-line accepts an optional prompt argument.
cat > "$dir/prompt.beal" <<'BEAL'
(define (console-main)
  (let ((line (console-read-line "Prompt> ")))
    (console-write (if (null? line) "eof\n" (string-append "[" line "]\n")))))
BEAL
printf 'value\n' | "$game" --cli "$dir/prompt.beal" > "$dir/out" 2> "$dir/err"
printf 'Prompt> [value]\n' > "$dir/expected-prompt"
cmp "$dir/expected-prompt" "$dir/out"

# A project without console-main fails with a nonzero status and no stdout noise.
printf '%s\n' '(define (update dt) #t)' > "$dir/no-hook.beal"
if "$game" --cli "$dir/no-hook.beal" > "$dir/out" 2> "$dir/err"; then
  echo "expected missing console-main to fail" >&2
  exit 1
fi
test ! -s "$dir/out"
grep -q 'console-main' "$dir/err"

# Console mode rejects --headless and simulation options.
if "$game" --cli --headless --ticks 1 "$dir/prompt.beal" > "$dir/out" 2> "$dir/err"; then
  echo "expected --cli --headless to fail" >&2
  exit 1
fi
grep -q 'cannot be combined' "$dir/err"

echo "ARC CLI tests passed"
