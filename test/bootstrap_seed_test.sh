#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
seed_dir=${1:-"$root/seed"}
cd "$seed_dir"
if command -v sha256sum >/dev/null 2>&1; then
    sha256sum -c SHA256SUMS >/dev/null
else
    shasum -a 256 -c SHA256SUMS >/dev/null
fi
cd "$root"
source_actual=$(
    LC_ALL=C find compiler/bluestoneforge -maxdepth 1 -name '*.beal' -print |
        LC_ALL=C sort |
        while IFS= read -r file; do cat "$file"; done |
        sha256sum | awk '{print $1}'
)
source_expected=$(awk '{print $1; exit}' "$seed_dir/source.sha256")
if [ "$source_actual" != "$source_expected" ]; then
    echo "bootstrap seed source digest mismatch" >&2
    echo "run tools/update_bootstrap_seed.sh after intentional compiler changes" >&2
    exit 1
fi
echo "Bootstrap seed checksums and source digest verified"
