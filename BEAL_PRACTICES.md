# BEAL practices

Guidelines for BEAL game/world code. Measure with F6 (visual profiler) or
`BFE_PROFILE_LOG` before and after changing hot paths; optimize the measured
bottleneck rather than guessing.

## First practice: no allocation churn in hot paths

### Build lists linearly

Do not accumulate lists with `append` inside per-frame or large loops. `append`
copies the whole accumulated list each time, making the loop O(n²).

```lisp
; Bad: copies acc on every iteration.
(loop (cdr rest) (append acc (list item)))

; Good: prepend, then reverse once at the end (or iterate in reverse).
(loop (cdr rest) (cons item acc))
```

- For generated record arrays, prefer `cons`/prepend and a single `reverse`, or
  preallocated/pooled records or flat buffers updated in place.
- Cache static record lists (building/prop/background batches) and reuse them
  instead of rebuilding them every frame.
- Apply the same rule to generators and editors; setup-time O(n²) loops also
  cause startup stalls and excess GC.

### Avoid formatted strings as hot keys

Do not call `string-append`/`write-to-string` every frame just to make a key,
lookup name, or entity property name.

```lisp
; Bad: allocates a string on every input check / item lookup.
(string-append "k" (write-to-string key))
(string-append "tile-mesh-" (write-to-string frame))

; Good: use numeric slots, symbols/constants, local bindings, or a table
; built once at setup.
```

- Cache derived HUD/label strings when the underlying value has not changed.
- Keep per-item mesh/model/texture ids in a precomputed list or table rather
  than rebuilding names inside render loops.

### Pool hot objects and keep active sets small

Use `examples/lib/object-pool.beal` (`pool-create`, `pool-acquire`/`pool-release`,
`pool-each`, `pool-active-items`, `pool-clear`, handles/generations) for
projectiles, bullets, particles, pickups and enemies.

- Do not `entity-create` per shot/bullet or `append` onto entity collections
  per spawn.
- Iterate active items only; keep inactive items out of update and render
  loops.
- Reuse particle/spark buffers and mutate existing records in place instead of
  rebuilding a new list per particle every tick.

### Keep renders and loops flat

- Hoist per-call `letrec`/lambda loop closures to top-level helpers in
  update/render paths.
- Keep hot entity/field lookups in local bindings; avoid repeated `nth` /
  `length` scans on long lists where a flat entity/record, vector or cached
  table works.
- Skip offscreen, hidden, inactive and zero-alpha objects; run non-urgent work
  at a slower/event-driven rate when frame accuracy is not needed.

### Use cached/batched 3D paths for static scenery

- Render static 3D scenery through static batch caches or native draw plans
  (`renderer3d-create-batch-cache`, `renderer3d-create-draw-plan`) and
  instanced/batched draws, not per-object `renderer3d-draw-*` calls with record
  lists or formatted names rebuilt every frame.
- Keep only genuinely animated/moving objects on dynamic per-frame paths.
- Prefer `renderer3d-draw-primitive-batch` / `renderer3d-draw-model-batch`
  over repeated per-instance wrapper calls when calling from BEAL.

### Cache probes and validate

- Cache one-shot capability/asset probes and `try-eval` checks instead of
  re-running them in interactive loops.
- Load models, textures, fonts and sounds once and reuse handles; never put
  file I/O, logging, parser work, synchronous reloads or `(gc-collect)` in
  per-frame paths.
- Validate with F6 and `BFE_PROFILE_LOG`: compare identical workloads on a
  Release build, watch update/render time, frame spikes, allocations, GC pauses
  and heap growth, and keep a regression check for fragile hotspots.

## Related engine libraries

- `examples/lib/object-pool.beal` — preallocated entity pools and active lists
- `examples/lib/spatial-grid.beal`, `examples/lib/quadtree.beal` — 2D queries
- `examples/lib/spatial-grid3d.beal`, `examples/lib/octree3d.beal` — 3D queries
- `examples/lib/collision3d.beal`, `examples/lib/raycast3d.beal`,
  `examples/lib/character-controller3d.beal`, `examples/lib/trigger3d.beal` —
  3D gameplay primitives
- `docs/RENDERER_3D.md` — batch caches, draw plans, frustum/occlusion culling,
  independent shadows and F6 visibility diagnostics
