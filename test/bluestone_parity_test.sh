#!/bin/sh
# Blue Stone Forge parity harness: compare C-hosted BEAL interpreter output
# against native Blue Stone Forge ELF output for the same BEAL source fixtures.
set -eu

if [ "$#" -lt 2 ]; then
    echo "usage: bluestone_parity_test.sh /path/to/game /path/to/bluestone" >&2
    exit 2
fi

game=$1
bluestone=$2
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

dir=$(mktemp -d "${TMPDIR:-/tmp}/bfe-bluestone-parity.XXXXXX")
trap 'rm -rf "$dir"' EXIT
export BFE_USER_DIR="$dir/userdata"
ulimit -s 65536 2>/dev/null || true

run_reference() {
    file=$1
    out=$2
    if timeout 30 "$game" --headless --ticks 1 "$file" >"$dir/c.raw" 2>&1; then
        grep -Ev '^\[|^$' "$dir/c.raw" >"$out" || true
        return 0
    fi
    return 1
}

run_native() {
    file=$1
    elf=$2
    out=$3
    if ! timeout 180 "$bluestone" --elf "$file" "$elf" >"$dir/compile.log" 2>&1; then
        return 1
    fi
    chmod +x "$elf" 2>/dev/null || return 1
    if timeout 30 "$elf" >"$out" 2>"$dir/native.err"; then
        return 0
    fi
    return 1
}

passed=0
failed=0

for file in "$root"/test/fixtures/bluestone-parity/cases/*.beal; do
    [ -e "$file" ] || continue
    label=$(basename "$file")
    c_out="$dir/c-$label.out"
    n_out="$dir/n-$label.out"
    elf="$dir/$label.elf"
    if ! run_reference "$file" "$c_out"; then
        echo "FAIL case $label (C reference failed)"
        sed -n '1,12p' "$dir/c.raw" || true
        failed=$((failed + 1))
        continue
    fi
    if ! run_native "$file" "$elf" "$n_out"; then
        echo "FAIL case $label (native compile/run failed)"
        sed -n '1,12p' "$dir/compile.log" || true
        sed -n '1,12p' "$dir/native.err" 2>/dev/null || true
        failed=$((failed + 1))
        continue
    fi
    if cmp -s "$c_out" "$n_out"; then
        echo "PASS case $label"
        passed=$((passed + 1))
    else
        echo "FAIL case $label (output mismatch)"
        diff -u "$c_out" "$n_out" || true
        failed=$((failed + 1))
    fi
done

echo "Blue Stone Forge parity: $passed cases passed, $failed failed"
[ "$failed" -eq 0 ]
