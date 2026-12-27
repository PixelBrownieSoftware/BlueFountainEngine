#!/bin/sh
# Rebuild seed/bluestone-stage0 from seed/redstone and current compiler sources,
# then refresh seed/source.sha256 and seed/SHA256SUMS.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
seed_dir="$root/seed"

hash_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print $1}'
    else
        echo "update-seed: need sha256sum or shasum" >&2
        exit 2
    fi
}
hash_stdin() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 | awk '{print $1}'
    else
        echo "update-seed: need sha256sum or shasum" >&2
        exit 2
    fi
}

if [ ! -x "$seed_dir/redstone" ]; then
    echo "update-seed: missing executable $seed_dir/redstone" >&2
    exit 2
fi

tmp_dir=$(mktemp -d)
trap 'rm -rf "$tmp_dir"' EXIT HUP INT TERM
cd "$root"
ulimit -s 262144 2>/dev/null || true
"$seed_dir/redstone" --asm compiler/bluestoneforge/bluestone.beal "$tmp_dir/stage0.s"
"$seed_dir/redstone" --assemble "$tmp_dir/stage0.s" "$tmp_dir/stage0"
chmod +x "$tmp_dir/stage0"
cp "$tmp_dir/stage0" "$seed_dir/bluestone-stage0"
chmod +x "$seed_dir/bluestone-stage0"

source_digest=$(
    LC_ALL=C find compiler/bluestoneforge -maxdepth 1 -name '*.beal' -print |
        LC_ALL=C sort |
        while IFS= read -r file; do cat "$file"; done |
        hash_stdin
)
printf '%s  compiler/bluestoneforge/*.beal\n' "$source_digest" > "$seed_dir/source.sha256"
redstone_sha=$(hash_file "$seed_dir/redstone")
stage0_sha=$(hash_file "$seed_dir/bluestone-stage0")
{
    printf '%s  redstone\n' "$redstone_sha"
    printf '%s  bluestone-stage0\n' "$stage0_sha"
} > "$seed_dir/SHA256SUMS"
echo "[update-seed] updated seed/bluestone-stage0, seed/source.sha256, seed/SHA256SUMS"
