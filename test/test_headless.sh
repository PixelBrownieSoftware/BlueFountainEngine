#!/bin/sh
set -eu
game=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export BFE_USER_DIR="$dir/default-userdata"
export BFE_TEST_TMP_DIR="$dir/work"
mkdir -p "$BFE_TEST_TMP_DIR"

printf '%s\n' '(define score 5)' '(define (update dt) (print score))' > "$dir/simple.beal"
"$game" --headless --ticks 1 "$dir/simple.beal" > "$dir/actual"
grep -E '^\[TICK |^5$' "$dir/actual" > "$dir/other"
printf '[TICK 0]\n5\n' > "$dir/expected"
cmp "$dir/expected" "$dir/other"

"$game" --headless --ticks 1 test/beal_core.beal > "$dir/actual"
grep -q 'BEAL core tests passed' "$dir/actual"

BFE_PRIMITIVE_ENV=present "$game" --headless --ticks 1 test/beal_bluestone_primitives.beal > "$dir/actual"
grep -q 'Blue Stone Forge primitive tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_global_command.beal > "$dir/actual"
grep -q 'Global BEAL command tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_visual_profiler.beal > "$dir/actual"
grep -q 'Visual profiler tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_launcher.beal > "$dir/actual"
grep -q 'Launcher blue theme tests passed' "$dir/actual"

BFE_WORLDS_DIR="$PWD/test/fixtures" "$game" --headless --ticks 1 test/beal_world_workbench.beal > "$dir/actual"
grep -q 'Launcher world workbench tests passed' "$dir/actual"

"$game" --headless --ticks 1 --project test/fixtures/project-world test/beal_project.beal > "$dir/actual"
grep -q 'Project manifest tests passed' "$dir/actual"

"$game" --headless --ticks 1 --project test/fixtures/project-world > "$dir/other"
grep -q '^\[TICK 0\]' "$dir/other"

"$game" --headless --ticks 1 test/beal_gc_mark_stack.beal > "$dir/actual"
grep -q 'GC mark stack tests passed' "$dir/actual"

# A project using a construct RXC's compiled launcher rejects (more than 16
# fixed parameters) must fall back to the interpreter path cleanly instead of
# exiting in the compiler.
mkdir -p "$dir/fallback-world"
cat >"$dir/fallback-world/manifest.beal" <<'EOF'
(project
  (id "fallback-world")
  (title "Fallback World")
  (version "0.1.0")
  (entry "main.beal")
  (files ("main.beal"))
  (save (schema 1)))
EOF
cat >"$dir/fallback-world/main.beal" <<'EOF'
(define (many a b c d e f1 g h i j k l m n o p q r)
  (+ a b c d e f1 g h i j k l m n o p q r))
(print (many 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1))
(define (update dt) (print "FALLBACK-UPDATE-RAN"))
EOF
"$game" --headless --ticks 1 --project "$dir/fallback-world" > "$dir/actual"
grep -q '^18$' "$dir/actual"
grep -q 'FALLBACK-UPDATE-RAN' "$dir/actual"
! grep -q 'GC error' "$dir/actual"
! grep -q 'RUNTIME-NATIVE-LAUNCH-ERR' "$dir/actual"

BFE_SAVE_DIR="$dir/saves" "$game" --headless --ticks 1 --project test/fixtures/vessel-world test/beal_vessel.beal > "$dir/actual"
grep -q 'Vessel save tests passed' "$dir/actual"

fixture_worlds=$(find test/fixtures -mindepth 1 -maxdepth 1 -type d -name '*-world' \
  -exec test -f '{}/manifest.beal' \; -print | wc -l | tr -d ' ')
printf '%s\n' '(define (update dt) (print (length (engine-world-project-entries))))' > "$dir/worlds.beal"
BFE_WORLDS_DIR="$PWD/test/fixtures" "$game" --headless --ticks 1 "$dir/worlds.beal" > "$dir/actual"
grep -q "^${fixture_worlds}$" "$dir/actual"

printf '%s\n' '(define (update dt) (print (user-data-path "sub/options.beal")))' > "$dir/userpath.beal"
BFE_USER_DIR="$dir/userdata" "$game" --headless --ticks 1 "$dir/userpath.beal" > "$dir/actual"
grep -q "$dir/userdata/sub/options.beal" "$dir/actual"
test -d "$dir/userdata/sub"

"$game" --headless --ticks 1 test/beal_inverse_parser.beal > "$dir/actual"
grep -q 'Inverse parser BEAL tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_character_look.beal > "$dir/actual"
grep -q 'Character look format tests passed' "$dir/actual"

"$game" --headless --ticks 1 "BEAL demos/character-editor/logic-test.beal" > "$dir/actual"
grep -q 'Character editor logic tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_level_file.beal > "$dir/actual"
grep -q 'Level file and camera tests passed' "$dir/actual"

"$game" --headless --ticks 1 "BEAL demos/level-editor/main.beal" > "$dir/other"
grep -q '^\[TICK 0\]' "$dir/other"

"$game" --headless --ticks 1 test/beal_level3d.beal > "$dir/actual"
grep -q '3D level and building tests passed' "$dir/actual"

python3 test/tscn_to_beal_test.py > "$dir/actual"
grep -q 'TSCN Python converter tests passed' "$dir/actual"
python3 test/tscn_cutscene_export_test.py > "$dir/actual"
grep -q 'TSCN cutscene exporter tests passed' "$dir/actual"
python3 tools/tscn_to_beal.py test/fixtures/tscn/sample.tscn "$dir/sample.beal" --source-path "res://sample.tscn" --quiet
BFE_TSCN_TEST_FILE="$dir/sample.beal" "$game" --headless --ticks 1 test/beal_tscn.beal > "$dir/actual"
grep -q 'TSCN converter tests passed' "$dir/actual"
python3 tools/tscn_to_beal.py test/fixtures/tscn/sample.tscn --project "$dir/tscn-project" \
  --project-id sample-project --project-title "Sample Project" \
  --source-path "res://sample.tscn" --quiet
"$game" --headless --ticks 1 --project "$dir/tscn-project" > "$dir/other"
grep -q '^\[TICK 0\]' "$dir/other"
"$game" --headless --ticks 1 --project "$dir/tscn-project" "$dir/tscn-project/tests/smoke.beal" > "$dir/actual"
grep -q 'TSCN project smoke test passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_tscn_convert.beal > "$dir/actual"
grep -q 'BEAL TSCN converter tests passed' "$dir/actual"
BFE_TSCN_INPUT=test/fixtures/tscn/polygon.tscn \
  BFE_TSCN_OUTPUT="$dir/polygon.beal" \
  BFE_TSCN_SOURCE="res://polygon.tscn" \
  "$game" --headless --ticks 1 tools/tscn_to_beal.beal > "$dir/actual"
grep -q 'BEAL TSCN converter wrote' "$dir/actual"
BFE_TSCN_TEST_FILE="$dir/polygon.beal" \
  "$game" --headless --ticks 1 test/beal_tscn_polygon.beal > "$dir/actual"
grep -q 'TSCN polygon viewer tests passed' "$dir/actual"
BFE_TSCN_INPUT=test/fixtures/tscn/sample.tscn \
  BFE_TSCN_OUTPUT="$dir/beal-sample.beal" \
  BFE_TSCN_SOURCE="res://sample.tscn" \
  "$game" --headless --ticks 1 tools/tscn_to_beal.beal > "$dir/actual"
grep -q 'BEAL TSCN converter wrote' "$dir/actual"
BFE_TSCN_TEST_FILE="$dir/beal-sample.beal" "$game" --headless --ticks 1 test/beal_tscn.beal > "$dir/actual"
grep -q 'TSCN converter tests passed' "$dir/actual"
BFE_TSCN_INPUT=test/fixtures/tscn/sample.tscn \
  BFE_TSCN_PROJECT="$dir/tscn-beal-project" \
  BFE_TSCN_SOURCE="res://sample.tscn" \
  BFE_TSCN_PROJECT_ID=sample-project \
  BFE_TSCN_PROJECT_TITLE="Sample BEAL Project" \
  "$game" --headless --ticks 1 tools/tscn_to_beal.beal > "$dir/actual"
grep -q 'BEAL TSCN converter created project' "$dir/actual"
"$game" --headless --ticks 1 --project "$dir/tscn-beal-project" "$dir/tscn-beal-project/tests/smoke.beal" > "$dir/actual"
grep -q 'TSCN project smoke test passed' "$dir/actual"
python3 test/tscn_convert_parity_test.py "$game" > "$dir/actual"
grep -q 'TSCN BEAL/Python parity tests passed' "$dir/actual"
"$game" --headless --ticks 1 test/beal_tscn_cutscene_export.beal > "$dir/actual"
grep -q 'TSCN cutscene exporter tests passed' "$dir/actual"
python3 test/tscn_cutscene_export_parity_test.py "$game" > "$dir/actual"
grep -q 'TSCN cutscene export BEAL/Python parity tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_svg.beal > "$dir/actual"
grep -q 'SVG parser tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_renderer3d_policy.beal > "$dir/actual"
grep -q 'Renderer3D policy tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_editor3d.beal > "$dir/actual"
grep -q '3D editor tests passed' "$dir/actual"

"$game" --headless --ticks 2 "BEAL demos/level-editor3d/main.beal" > "$dir/other"
grep -q '^\[TICK 1\]' "$dir/other"

"$game" --headless --ticks 1 test/beal_phantom_camera.beal > "$dir/actual"
grep -q 'Phantom camera tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_speech_bubble.beal > "$dir/actual"
grep -q 'Speech bubble tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_cutscene.beal > "$dir/actual"
grep -q 'Cutscene tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_cutscene_editor.beal > "$dir/actual"
grep -q 'Cutscene editor tests passed' "$dir/actual"

BFE_USER_DIR="$dir/procgen-userdata" "$game" --headless --ticks 1 test/beal_procgen.beal > "$dir/actual"
grep -q 'Procedural asset tests passed' "$dir/actual"
BFE_USER_DIR="$dir/glb-userdata" BFE_TEST_TMP_DIR="$dir/glb-work" "$game" --headless --ticks 1 test/beal_glb_tool.beal > "$dir/actual"
grep -q 'GLB tool tests passed' "$dir/actual"
"$game" --headless --ticks 1 "BEAL demos/game/procgen_demo.beal" > "$dir/other"
grep -q '^\[TICK 0\]' "$dir/other"

"$game" --headless --ticks 2 "BEAL demos/cutscene-editor/main.beal" > "$dir/other"
grep -q '^\[TICK 1\]' "$dir/other"

"$game" --headless --ticks 2 "BEAL demos/game/phantom_camera_demo.beal" > "$dir/other"
grep -q '^\[TICK 1\]' "$dir/other"

"$game" --headless --ticks 2 "BEAL demos/game/cutscene_demo.beal" > "$dir/other"
grep -q '^\[TICK 1\]' "$dir/other"

"$game" --headless --ticks 2 "BEAL demos/game/speech_bubble_demo.beal" > "$dir/other"
grep -q '^\[TICK 1\]' "$dir/other"

"$game" --headless --ticks 1 test/beal_platformer_reload.beal > "$dir/actual"
grep -q 'Platformer live look reload tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_event_dispatch.beal > "$dir/actual"
grep -q 'Input event routing tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_input_actions.beal > "$dir/actual"
grep -q 'Input action binding tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_options_menu.beal > "$dir/actual"
grep -q 'Options menu tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_object_pool.beal > "$dir/actual"
grep -q 'Object pool tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_spatial_grid.beal > "$dir/actual"
grep -q 'Spatial grid tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_quadtree.beal > "$dir/actual"
grep -q 'Quadtree tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_collision3d.beal > "$dir/actual"
grep -q '3D collision tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_spatial_grid3d.beal > "$dir/actual"
grep -q '3D spatial grid tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_octree3d.beal > "$dir/actual"
grep -q '3D octree tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_character_controller3d.beal > "$dir/actual"
grep -q '3D character controller tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_raycast3d.beal > "$dir/actual"
grep -q '3D raycast tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_trigger3d.beal > "$dir/actual"
grep -q '3D trigger tests passed' "$dir/actual"

"$game" --headless --ticks 1 test/beal_bullet_hell.beal > "$dir/actual"
grep -q 'Bullet-hell runtime tests passed' "$dir/actual"

"$game" --headless --step-us 16667 --ticks 3 "BEAL demos/game/object_pool_demo.beal" > "$dir/other"
grep -q '^\[TICK 2\]' "$dir/other"

"$game" --headless --step-us 16667 --ticks 3 "BEAL demos/game/options_demo.beal" > "$dir/other"
grep -q '^\[TICK 2\]' "$dir/other"

# update(dt) receives the fixed simulation step in seconds.
printf '%s\n' '(define (update dt) (print (= (- dt (/ (simulation-step-us) 1000000)) 0)))' > "$dir/simple.beal"
"$game" --headless --step-us 10000 --ticks 2 "$dir/simple.beal" > "$dir/other"
grep -E '^\[TICK |^#t$' "$dir/other" > "$dir/actual"
printf '[TICK 0]\n#t\n[TICK 1]\n#t\n' > "$dir/expected"
cmp "$dir/expected" "$dir/actual"

# The continuous real-time demo must run through the same headless sim path.
"$game" --headless --step-us 100000 --ticks 3 "BEAL demos/game/realtime_demo.beal" > "$dir/other"
grep -q '^\[TICK 2\]' "$dir/other"

# The platformer placeholder must load character-look.beal and simulate.
"$game" --headless --step-us 16667 --ticks 3 "BEAL demos/game/platformer_demo.beal" > "$dir/other"
grep -q '^\[TICK 2\]' "$dir/other"

# The 3D demo loads and ticks headlessly (renderer3d bindings are render-only).
"$game" --headless --step-us 16667 --ticks 2 "BEAL demos/game/renderer3d_demo.beal" > "$dir/other"
grep -q '^\[TICK 1\]' "$dir/other"

printf '%s\n' '(define (sample) (random-u32))' '(define (update dt) (print (sample)))' > "$dir/game.beal"
SDL_VIDEODRIVER=invalid "$game" --headless --seed 1 --ticks 3 "$dir/game.beal" > "$dir/first"
SDL_VIDEODRIVER=invalid "$game" --headless --seed 1 --ticks 3 "$dir/game.beal" > "$dir/second"
cmp "$dir/first" "$dir/second"
grep -E '^\[TICK |^[0-9]+$' "$dir/first" > "$dir/actual"
printf '[TICK 0]\n1015568748\n[TICK 1]\n1586005467\n[TICK 2]\n2165703038\n' > "$dir/expected"
cmp "$dir/expected" "$dir/actual"
"$game" --headless --seed 2 --ticks 3 "$dir/game.beal" > "$dir/other"
if cmp -s "$dir/first" "$dir/other"; then
    echo "Different seeds produced the same output" >&2
    exit 1
fi
"$game" --headless --ticks 0 "$dir/game.beal" > "$dir/other"
if grep -q '^\[TICK ' "$dir/other"; then
    echo "Zero ticks executed an update" >&2
    exit 1
fi
printf '%s\n' '(define state (entity-create "counter"))' \
    '(entity-set state "value" 0)' \
    '(define (update dt) (entity-set state "value" (+ (entity-get state "value") 1)) (print (entity-get state "value")))' > "$dir/fail.beal"
"$game" --headless --ticks 3 "$dir/fail.beal" > "$dir/other"
grep -E '^\[TICK |^[0-9]+$' "$dir/other" > "$dir/actual"
printf '[TICK 0]\n1\n[TICK 1]\n2\n[TICK 2]\n3\n' > "$dir/expected"
cmp "$dir/expected" "$dir/actual"
printf '%s\n' '(define (update dt) (print (simulation-time-us) (simulation-step-us)))' > "$dir/fail.beal"
"$game" --headless --step-us 10000 --duration-us 30000 "$dir/fail.beal" > "$dir/other"
grep -E '^\[TICK |^[0-9]+ [0-9]+$' "$dir/other" > "$dir/actual"
printf '[TICK 0]\n0 10000\n[TICK 1]\n10000 10000\n[TICK 2]\n20000 10000\n' > "$dir/expected"
cmp "$dir/expected" "$dir/actual"
if "$game" --headless --step-us 10000 --duration-us 25000 "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Partial simulation step accepted" >&2
    exit 1
fi
if "$game" --headless --ticks 1 --duration-us 0 "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Conflicting duration and ticks accepted" >&2
    exit 1
fi
if "$game" --headless --step-us 0 "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Zero simulation step accepted" >&2
    exit 1
fi
printf '%s\n' '(define (update dt) (error "tick failed"))' > "$dir/fail.beal"
if "$game" --headless --ticks 3 "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Failed update returned success" >&2
    exit 1
fi
grep -q 'Update failed on tick 0' "$dir/error"
if grep -q '^\[TICK 1\]' "$dir/other"; then
    echo "Updates continued after an error" >&2
    exit 1
fi
if "$game" --headless --ticks -1 "$dir/game.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Invalid tick count accepted" >&2
    exit 1
fi
if "$game" --headless --seed 4294967296 "$dir/game.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Out-of-range seed accepted" >&2
    exit 1
fi
printf '%s\n' '(define (update dt) (random-u32 1))' > "$dir/fail.beal"
if "$game" --headless "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Invalid random-u32 arguments accepted" >&2
    exit 1
fi
grep -q 'random-u32 expects no arguments' "$dir/error"
printf '%s\n' '(define update 1)' > "$dir/fail.beal"
if "$game" --headless "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Non-callable update accepted" >&2
    exit 1
fi
grep -q 'update must be callable' "$dir/error"
printf '%s\n' '(define native (inline-c "return 1;"))' \
    '(define (update dt) (print (native)))' > "$dir/fail.beal"
if "$game" --headless "$dir/fail.beal" > "$dir/other" 2> "$dir/error"; then
    echo "Retired inline-c still callable" >&2
    exit 1
fi
grep -q 'Undefined symbol: inline-c' "$dir/error"

# RXC has no default 1024-global cap; large value-global worlds compile and run.
awk 'BEGIN {
  for (i = 0; i < 300; i++) printf "(define g%d %d)\n", i, i;
  print "(define (update dt) (print (+ g0 g299)))";
  print "(define (render) nil)";
}' > "$dir/globals300.beal"
"$game" --headless --ticks 1 "$dir/globals300.beal" > "$dir/actual"
grep -q '^299$' "$dir/actual"
awk 'BEGIN {
  for (i = 0; i < 1100; i++) printf "(define g%d %d)\n", i, i;
  print "(define (update dt) (print g1099))";
  print "(define (render) nil)";
}' > "$dir/globals1100.beal"
"$game" --headless --ticks 1 "$dir/globals1100.beal" > "$dir/actual"
grep -q '^1099$' "$dir/actual"

cat > "$dir/draw_api.beal" <<'BEAL'
(define (update dt)
  (renderer-draw-rect-filled 0 0 4 4 255 0 0 255)
  (renderer-draw-rect-outline 0 0 4 4 255 255 255 255)
  (renderer-draw-line-fixed 0 0 4 4 255 255 255 255 1)
  (renderer-draw-texture-fixed 1 0 0 4 4 0 1 1)
  (renderer-draw-texture-region-fixed 1 0 0 1 1 0 0 4 4 #f #f 0)
  (renderer-draw-text-outlined "x" 0 0 255 255 255 255 0 0 0 255 1 1)
  (measure-text-fixed "x" 1)
  (renderer-batch-begin)
  (renderer-batch-rect 0 0 4 4 255 0 0 255 #t)
  (renderer-batch-line 0 0 4 4 255 255 255 255 1)
  (renderer-batch-text "x" 0 0 255 255 255 255 1)
  (renderer-batch-texture 1 0 0 4 4 0 1 1)
  (renderer-batch-texture-region 1 0 0 1 1 0 0 4 4 #f #f 0)
  (renderer-batch-flush)
  (renderer-draw-batch (list (list "r" 0 0 4 4 255 0 0 255 1)
                             (list "l" 0 0 4 4 255 255 255 255 1)
                             (list "t" "x" 0 0 255 255 255 255 1)))
  (print "Draw binding tests passed"))
(define (render) nil)
BEAL
"$game" --headless --ticks 1 "$dir/draw_api.beal" > "$dir/actual"
grep -q 'Draw binding tests passed' "$dir/actual"
printf '%s\n' "Headless tests passed"
