#!/bin/sh
set -eu

game=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export BFE_USER_DIR="$dir/userdata"

cat >"$dir/profile_project.beal" <<'PROJ'
(define (update dt) (gc-collect) (list dt dt))
(define (render) nil)
PROJ

BFE_PROFILE_LOG="$dir/profile.log" "$game" --headless --ticks 2 \
    "$dir/profile_project.beal" >"$dir/stdout" 2>"$dir/stderr"
awk '
  /phase=startup / { startup++ }
  /phase=session version=2/ { session++ }
  /phase=project / && /project=1 / && /status=loaded / { project++ }
  /^phase=profiler / {
    delete profiler
    for (i = 1; i <= NF; i++) {
      split($i, field, "=")
      profiler[field[1]] = field[2]
    }
    if (profiler["overhead_ms"] !~ /^[0-9]+[.][0-9]+$/) exit 1
    if (profiler["operation"] == "sample") sample_overhead++
    else if (profiler["operation"] == "project") project_overhead++
    else exit 1
  }
  !/^phase=(project|session|profiler) / {
    delete data
    for (i = 1; i <= NF; i++) {
      split($i, field, "=")
      data[field[1]] = field[2]
    }
    census = data["live_bool"] + data["live_number"] + data["live_string"]
    census += data["live_symbol"] + data["live_cons"] + data["live_function"]
    census += data["live_builtin"] + data["live_entity_value"] + data["live_env"]
    census += data["live_entity"] + data["live_other"]
    histogram = data["gc_lt_1ms"] + data["gc_1_5ms"] + data["gc_5_20ms"] + data["gc_ge_20ms"]
    if (census != data["live_objects"] || histogram != data["gc_scans"] ||
        data["gc_empty"] > data["gc_scans"]) exit 1
    if (seen && data["live_objects"] - previous != data["allocated"] - data["freed"]) exit 1
    previous = data["live_objects"]
    seen = 1
    samples++
  }
  !/phase=startup / {
    for (i = 1; i <= NF; i++) {
      split($i, field, "=")
      if (field[1] == "updates") updates += field[2]
      if (field[1] == "gc_scans") scans += field[2]
      if (field[1] == "update_gc_ms") update_gc += field[2]
      if (field[1] == "gc_ms") gc_time += field[2]
    }
  }
  /phase=shutdown / {
    shutdown++
    for (i = 1; i <= NF; i++) {
      split($i, field, "=")
      if (field[1] == "live_objects") live = field[2]
    }
  }
  END {
    if (startup != 1 || session != 1 || project != 1 || shutdown != 1 || updates != 2 || scans < 1 ||
        sample_overhead != samples || project_overhead != project ||
        live < 1 || update_gc <= 0 || update_gc > gc_time + 0.001) exit 1
  }
' "$dir/profile.log"
if grep -q 'profile_project\|hé' "$dir/profile.log"; then
    echo "Performance log contains project names or input text" >&2
    exit 1
fi

cat >"$dir/switch_project.beal" <<PROJ
(define (update dt) (engine-launch-project "$dir/profile_project.beal"))
(define (render) nil)
PROJ
BFE_PROFILE_LOG="$dir/switch.log" "$game" --headless --ticks 1 \
    "$dir/switch_project.beal" >"$dir/stdout" 2>"$dir/stderr"
grep -q 'phase=project project=1 status=loaded ' "$dir/switch.log"
grep -q 'phase=project project=2 status=loaded ' "$dir/switch.log"
grep -q 'phase=shutdown project=2 ' "$dir/switch.log"
session=$(sed -n 's/^phase=session version=2 session=//p' "$dir/switch.log")
grep -Fq "session=$session project=1 status=loaded path=\"$dir/switch_project.beal\"" "$dir/switch.log.projects.log"
grep -Fq "session=$session project=2 status=loaded path=\"$dir/profile_project.beal\"" "$dir/switch.log.projects.log"
test "$(ls -l "$dir/switch.log.projects.log" | cut -c1-10)" = "-rw-------"
if grep -q 'switch_project\|profile_project\|hé' "$dir/switch.log"; then
    echo "Performance log contains project names or input text" >&2
    exit 1
fi
awk '
  /phase=shutdown / {
    for (i = 1; i <= NF; i++) {
      split($i, field, "=")
      data[field[1]] = field[2]
    }
    if (data["updates"] != 1 || data["update_allocated"] < 1 ||
        data["update_gc_ms"] > data["update_ms"] + 0.001) exit 1
    found = 1
  }
  END { if (!found) exit 1 }
' "$dir/switch.log"

cat >"$dir/failed_project.beal" <<PROJ
(define (update dt) (engine-launch-project "$dir/no-such-private-project.beal"))
PROJ
if BFE_PROFILE_LOG="$dir/failed.log" "$game" --headless --ticks 1 \
    "$dir/failed_project.beal" >"$dir/stdout" 2>"$dir/stderr"; then
    echo "Invalid project unexpectedly loaded" >&2
    exit 1
fi
grep -q 'phase=project project=1 status=failed ' "$dir/failed.log"
grep -Fq "project=1 status=failed path=\"$dir/no-such-private-project.beal\"" "$dir/failed.log.projects.log"
if grep -q 'failed_project' "$dir/failed.log"; then
    echo "Performance log contains a project name" >&2
    exit 1
fi

cat >"$dir/interactive_project.beal" <<'PROJ'
(define t 0)
(define (update dt)
  (set! t (+ t dt))
  (if (> t 0.2) (request-quit)))
(define (render) (list 1 2))
PROJ
BFE_PROFILE_LOG="$dir/interactive.log" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    timeout 10 "$game" "$dir/interactive_project.beal" >"$dir/stdout" 2>"$dir/stderr"
grep -q 'phase=shutdown ' "$dir/interactive.log"
awk '
  /phase=shutdown / {
    for (i = 1; i <= NF; i++) {
      split($i, field, "=")
      data[field[1]] = field[2]
    }
    if (data["updates"] < 1 || data["renders"] < 1 || data["render_allocated"] < 1 ||
        data["render_beal_ms"] > data["render_ms"] + 0.001) exit 1
    found = 1
  }
  END { if (!found) exit 1 }
' "$dir/interactive.log"
if grep -q 'interactive_project' "$dir/interactive.log"; then
    echo "Interactive performance log contains a project name" >&2
    exit 1
fi

BFE_PROFILE_LOG="$dir/profile.log" "$game" --headless --ticks 0 \
    "$dir/profile_project.beal" >"$dir/stdout" 2>"$dir/stderr"
test "$(grep -c 'phase=startup ' "$dir/profile.log")" -eq 2
test "$(grep -c 'phase=session version=2' "$dir/profile.log")" -eq 2
test "$(sed -n 's/^phase=session version=2 session=//p' "$dir/profile.log" | sort -u | wc -l)" -eq 2
grep -q 'phase=profiler .*operation=sample .*overhead_ms=' "$dir/profile.log"
grep -q 'phase=profiler .*operation=project .*overhead_ms=' "$dir/profile.log"

if BFE_PROFILE_LOG="$dir/missing/profile.log" "$game" --headless --ticks 0 \
    "$dir/profile_project.beal" >"$dir/stdout" 2>"$dir/stderr"; then
    echo "Invalid performance log path unexpectedly succeeded" >&2
    exit 1
fi
grep -q '\[PROFILE\] Cannot open log' "$dir/stderr"

printf 'unchanged\n' >"$dir/protected"
ln -s "$dir/protected" "$dir/unsafe.log.projects.log"
if BFE_PROFILE_LOG="$dir/unsafe.log" "$game" --headless --ticks 0 \
    "$dir/profile_project.beal" >"$dir/stdout" 2>"$dir/stderr"; then
    echo "Symlink project map unexpectedly accepted" >&2
    exit 1
fi
grep -q '\[PROFILE\] Cannot open project map' "$dir/stderr"
test "$(cat "$dir/protected")" = unchanged

printf 'unchanged\n' >"$dir/public.log.projects.log"
chmod 644 "$dir/public.log.projects.log"
if BFE_PROFILE_LOG="$dir/public.log" "$game" --headless --ticks 0 \
    "$dir/profile_project.beal" >"$dir/stdout" 2>"$dir/stderr"; then
    echo "Public project map unexpectedly accepted" >&2
    exit 1
fi
grep -q '\[PROFILE\] Project map' "$dir/stderr"
test "$(cat "$dir/public.log.projects.log")" = unchanged

if [ -e /dev/full ]; then
    BFE_PROFILE_LOG=/dev/full "$game" --headless --ticks 0 \
        "$dir/profile_project.beal" >"$dir/stdout" 2>"$dir/stderr"
    grep -q '\[PROFILE\] Could not write performance log' "$dir/stderr"
fi

printf 'Performance log tests passed\n'
