#!/bin/sh
# Bootstrap Blue Stone Forge without the C interpreter.
#
# Stage 0: the REAL compiler (Red Stone Forge's `redstone`) compiles the
#          BEAL-in-BEAL compiler source to native x86-64 assembly + ELF.
# Stage 1: the stage-0 binary (a BEAL compiler running natively) compiles the
#          same BEAL compiler source to assembly + ELF.
# Stage 2: the stage-1 binary compiles itself again; assembly and ELF must be
#          byte-identical to stage 1 (self-host fixed point).
#
# By default the checked-in `seed/redstone` and `seed/bluestone-stage0` are
# verified against `seed/SHA256SUMS` and `seed/source.sha256`. When the current
# compiler sources match the seed digest, the verified stage-0 seed is used
# directly. Set BFE_VERIFY_SEED=1 to force re-running redstone and checking
# byte-for-byte reproduction of seed/bluestone-stage0.
#
# Usage: tools/bootstrap_beal_compiler.sh <stage0-real-compiler> <out-dir>
# Outputs: <out-dir>/bluestone (self-hosted compiler), <out-dir>/bluestone.s
set -eu

if [ "$#" -lt 2 ]; then
    echo "usage: $0 <stage0-real-compiler> <out-dir>" >&2
    exit 2
fi

stage0_real=$1
out_dir=$2
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
seed_dir=${BFE_BOOTSTRAP_SEED_DIR:-"$root/seed"}
source_file="$root/compiler/bluestoneforge/bluestone.beal"

hash_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print $1}'
    else
        echo "bootstrap: need sha256sum or shasum" >&2
        exit 2
    fi
}
hash_stdin() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 | awk '{print $1}'
    else
        echo "bootstrap: need sha256sum or shasum" >&2
        exit 2
    fi
}
source_digest() {
    (
        cd "$root"
        LC_ALL=C find compiler/bluestoneforge -maxdepth 1 -name '*.beal' -print |
            LC_ALL=C sort |
            while IFS= read -r file; do cat "$file"; done |
            hash_stdin
    )
}

if [ ! -x "$stage0_real" ]; then
    echo "bootstrap: REAL stage-0 compiler not found or not executable: $stage0_real" >&2
    echo "bootstrap: expected a redstone binary (seed/redstone or BFE_STAGE0_REDSTONE)" >&2
    exit 2
fi
if [ ! -f "$source_file" ]; then
    echo "bootstrap: compiler source missing: $source_file" >&2
    exit 2
fi

# Canonicalize stage0_real so seed/redstone is recognized regardless of ./ paths.
stage0_real_dir=$(CDPATH= cd -- "$(dirname -- "$stage0_real")" 2>/dev/null && pwd || true)
stage0_real_abs="$stage0_real_dir/$(basename -- "$stage0_real")"
using_seed_redstone=false
if [ -f "$seed_dir/SHA256SUMS" ] && [ -f "$seed_dir/source.sha256" ]; then
    seed_dir=$(CDPATH= cd -- "$seed_dir" && pwd)
    if [ "$stage0_real_abs" = "$seed_dir/redstone" ]; then
        using_seed_redstone=true
    fi
    expected_redstone=$(awk '$2 == "redstone" { print $1; exit }' "$seed_dir/SHA256SUMS")
    expected_stage0=$(awk '$2 == "bluestone-stage0" { print $1; exit }' "$seed_dir/SHA256SUMS")
    actual_redstone=$(hash_file "$seed_dir/redstone")
    actual_stage0=$(hash_file "$seed_dir/bluestone-stage0")
    if [ -z "$expected_redstone" ] || [ "$expected_redstone" != "$actual_redstone" ]; then
        echo "bootstrap: seed/redstone checksum mismatch; refusing untrusted seed" >&2
        exit 1
    fi
    if [ -z "$expected_stage0" ] || [ "$expected_stage0" != "$actual_stage0" ]; then
        echo "bootstrap: seed/bluestone-stage0 checksum mismatch; refusing untrusted seed" >&2
        exit 1
    fi
fi

seed_source_matches=false
if [ -f "$seed_dir/source.sha256" ]; then
    expected_source=$(awk '{ print $1; exit }' "$seed_dir/source.sha256")
    actual_source=$(source_digest)
    if [ "$expected_source" = "$actual_source" ]; then
        seed_source_matches=true
    fi
fi

mkdir -p "$out_dir"
out_dir=$(CDPATH= cd -- "$out_dir" && pwd)
cd "$root"

stage0_s="$out_dir/stage0.s"
stage0="$out_dir/stage0"
stage1_s="$out_dir/stage1.s"
stage1="$out_dir/stage1"
stage2_s="$out_dir/stage2.s"
stage2="$out_dir/stage2"

ulimit -s 262144 2>/dev/null || true

if [ "${BFE_STRICT_SEED:-0}" = "1" ] && [ "$seed_source_matches" != "true" ]; then
    echo "bootstrap: strict mode requires seed/source.sha256 to match current compiler sources" >&2
    echo "bootstrap: run tools/update_bootstrap_seed.sh after intentional compiler changes" >&2
    exit 1
fi

if [ "$using_seed_redstone" = "true" ] && [ "$seed_source_matches" = "true" ] &&
   [ "${BFE_VERIFY_SEED:-0}" != "1" ]; then
    echo "[bootstrap] using verified stage-0 seed for current compiler sources"
    cp "$seed_dir/bluestone-stage0" "$stage0"
    chmod +x "$stage0"
else
    echo "[bootstrap] stage 0 (REAL compiler -> BEAL compiler)"
    "$stage0_real" --asm "$source_file" "$stage0_s"
    "$stage0_real" --assemble "$stage0_s" "$stage0"
    chmod +x "$stage0"
    if [ -f "$seed_dir/bluestone-stage0" ] && [ -f "$seed_dir/source.sha256" ]; then
        if [ "$seed_source_matches" = "true" ] &&
           { [ "$using_seed_redstone" = "true" ] || [ "${BFE_VERIFY_SEED:-0}" = "1" ]; }; then
            if ! cmp -s "$stage0" "$seed_dir/bluestone-stage0"; then
                echo "bootstrap: seed/bluestone-stage0 does not match reproduced stage-0" >&2
                exit 1
            fi
            echo "[bootstrap] seed stage-0 reproduced byte-identically from redstone"
        elif [ "$seed_source_matches" != "true" ] && [ "${BFE_STRICT_SEED:-0}" != "1" ]; then
            echo "[bootstrap] note: compiler sources changed from seed; using freshly built stage-0"
        fi
    fi
fi

echo "[bootstrap] stage 1 (BEAL compiler compiles itself)"
"$stage0" --asm "$source_file" "$stage1_s"
"$stage0" --assemble "$stage1_s" "$stage1"
chmod +x "$stage1"

echo "[bootstrap] stage 2 (BEAL compiler compiles itself again)"
"$stage1" --asm "$source_file" "$stage2_s"
if ! cmp -s "$stage1_s" "$stage2_s"; then
    echo "bootstrap: stage-1/stage-2 assembly mismatch" >&2
    exit 1
fi
"$stage1" --assemble "$stage2_s" "$stage2"
if ! cmp -s "$stage1" "$stage2"; then
    echo "bootstrap: stage-1/stage-2 ELF mismatch" >&2
    exit 1
fi

cp "$stage2" "$out_dir/bluestone"
cp "$stage2_s" "$out_dir/bluestone.s"
chmod +x "$out_dir/bluestone"
echo "[bootstrap] fixed point verified; wrote $out_dir/bluestone"
