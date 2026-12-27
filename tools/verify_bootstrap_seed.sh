#!/bin/sh
# Verify the checked-in Blue Stone Forge bootstrap seed and reproduce stage-0
# from the checked-in Red Stone Forge compiler seed.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
seed_dir=${1:-"$root/seed"}
case "$seed_dir" in
  /*) ;;
  *) seed_dir=$(CDPATH= cd -- "$seed_dir" && pwd) ;;
esac

hash_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print $1}'
    else
        echo "verify-seed: need sha256sum or shasum" >&2
        exit 2
    fi
}
hash_stdin() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 | awk '{print $1}'
    else
        echo "verify-seed: need sha256sum or shasum" >&2
        exit 2
    fi
}

expected_field() {
    # $1 = checksum file, $2 = filename column
    awk -v name="$2" '$2 == name { print $1; exit }' "$1"
}

if [ ! -f "$seed_dir/SHA256SUMS" ] || [ ! -f "$seed_dir/source.sha256" ] ||
   [ ! -x "$seed_dir/redstone" ] || [ ! -f "$seed_dir/bluestone-stage0" ]; then
    echo "verify-seed: incomplete seed directory: $seed_dir" >&2
    exit 2
fi

redstone_expected=$(expected_field "$seed_dir/SHA256SUMS" redstone)
stage0_expected=$(expected_field "$seed_dir/SHA256SUMS" bluestone-stage0)
source_expected=$(awk '{print $1; exit}' "$seed_dir/source.sha256")
for value in "$redstone_expected" "$stage0_expected" "$source_expected"; do
    if [ -z "$value" ] || [ "${#value}" -ne 64 ]; then
        echo "verify-seed: malformed checksum in $seed_dir" >&2
        exit 1
    fi
done

redstone_actual=$(hash_file "$seed_dir/redstone")
stage0_actual=$(hash_file "$seed_dir/bluestone-stage0")
if [ "$redstone_actual" != "$redstone_expected" ]; then
    echo "verify-seed: seed/redstone checksum mismatch" >&2
    exit 1
fi
if [ "$stage0_actual" != "$stage0_expected" ]; then
    echo "verify-seed: seed/bluestone-stage0 checksum mismatch" >&2
    exit 1
fi

source_actual=$(
    cd "$root"
    LC_ALL=C find compiler/bluestoneforge -maxdepth 1 -name '*.beal' -print |
        LC_ALL=C sort |
        while IFS= read -r file; do cat "$file"; done |
        hash_stdin
)
if [ "$source_actual" != "$source_expected" ]; then
    echo "verify-seed: compiler/bluestoneforge sources do not match source.sha256" >&2
    echo "verify-seed: expected $source_expected" >&2
    echo "verify-seed: actual   $source_actual" >&2
    echo "verify-seed: run tools/update_bootstrap_seed.sh after intentional compiler changes" >&2
    exit 1
fi

tmp_dir=$(mktemp -d)
trap 'rm -rf "$tmp_dir"' EXIT HUP INT TERM
stage0_s="$tmp_dir/stage0.s"
stage0_bin="$tmp_dir/stage0"
cd "$root"
ulimit -s 262144 2>/dev/null || true
echo "[verify-seed] redstone -> stage-0 (byte-for-byte reproduction)"
"$seed_dir/redstone" --asm compiler/bluestoneforge/bluestone.beal "$stage0_s"
"$seed_dir/redstone" --assemble "$stage0_s" "$stage0_bin"
chmod +x "$stage0_bin"
if ! cmp -s "$stage0_bin" "$seed_dir/bluestone-stage0"; then
    echo "verify-seed: reproduced stage-0 does not match seed/bluestone-stage0" >&2
    exit 1
fi
echo "[verify-seed] OK: redstone checksum, stage-0 checksum, source digest, and stage-0 reproduction verified"
