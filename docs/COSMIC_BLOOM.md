# Cosmic Bloom Model Format (`cosmic-bloom-v1`)

**Cosmic Bloom** is BlueFountainEngine's native editable model format for poly/box
modeling. A Cosmic Bloom model is *passive* BEAL data stored in a `.beal` file: it is
read with `(read-data-file path)` and written with `(write-data data)`. The
engine never executes a model file.

- Native/editable format: `cosmic-bloom-v1` in `.beal` files (authoritative).
- Export/interchange format: glTF 2.0 binary (`.glb`) for the engine renderer,
  Blender round-trips and tooling. Export mapping is specified below.

Validation and file helpers live in `examples/lib/cosmic-bloom.beal`.

## Conventions

- **Axes/units:** right-handed, Y-up, matching glTF and `renderer3d`.
  Recommended scale is 1 unit = 1 meter.
- **Winding:** face vertex loops are counter-clockwise (CCW) when viewed from
  outside the surface; the CCW side is the front face.
- **Rotations:** Euler angles in degrees, applied X then Y then Z about fixed
  axes, i.e. `R = Rz * Ry * Rx`.
- **UVs:** `(u v)` pairs with origin at the top-left of the texture, matching
  glTF and `renderer3d`. UVs may tile outside `0..1`.
- **Numbers:** all numeric values must be finite (no NaN/infinity).
- **Indices:** 0-based non-negative integers.

## Top-level structure

```lisp
("cosmic-bloom-v1"
  (name "crate")
  (kind object)
  (meta (author "studio") (notes "box-modeled"))
  (materials
    ("wood" (color 0.62 0.42 0.24 1.0) (roughness 0.85))
    ("trim" (color 0.22 0.22 0.25 1.0) (metallic 0.8) (roughness 0.35)))
  (objects
    ("body"
      (transform (pos 0 0 0) (rot 0 0 0) (scale 1 1 1))
      (mesh
        (verts ((0 0 0) (1 0 0) (1 1 0) (0 1 0)))
        (faces ((0 1 2 3)))
        (face-materials (0))
        (face-shading (#f))
        (face-uvs (((0 1) (1 1) (1 0) (0 0))))
        (colors ((1 1 1 1) (1 1 1 1) (1 1 1 1) (1 1 1 1)))
        (creases (((0 1) 0.5))))
      (groups
        ("lid" (faces (0)))
        ("seam" (verts (2 3)) (edges ((2 3)))))
      (modifiers
        (bevel (width 0.02) (segments 2))
        (subdiv (levels 1)))))
  (rig
    (joints
      ("root" (parent #f) (pos 0 0 0))
      ("tip" (parent "root") (pos 0 1 0)))
    (skins
      ("body"
        (joints ("root" "tip"))
        (weights (((root ...))))))))
```

The top-level value is a proper list beginning with the string tag
`"cosmic-bloom-v1"`, followed by **sections**. Each section is a proper list
starting with its symbol key (`name`, `materials`, `objects`, ...).

**Data conventions:** structural keys (section keys, field keys, modifier
kinds, mirror axis values, metadata keys) are BEAL symbols, written bare.
User-facing identifiers (model/material/object/group/joint names) are strings,
written in double quotes. This mirrors the rest of the engine's passive
`.beal` data files (e.g. `examples/config/engine.beal`).

- Section order is not significant.
- Section keys must be unique.
- `name` and `objects` are required. `kind`, `meta`, `materials` and `rig` are
  optional.
- **Forward compatibility:** unknown top-level sections are ignored by
  validators/exporters and must be preserved by round-tripping editors.
  Inside known sections, unknown keys/fields are validation errors (so typos
  fail loudly).
- Writers should emit sections in the order shown above for readable diffs.

### Records and fields

Named record lists (`materials`, `objects`, `groups`, modifiers, `rig/joints`,
`rig/skins`) are written directly after their key:

```lisp
(materials ("wood" ...) ("trim" ...))
(groups ("lid" (faces (0))) ("seam" (verts (2 3))))
(modifiers (bevel (width 0.02)) (subdiv (levels 1)))
```

A record is `(name-or-kind property...)`. Named records (materials, objects,
groups, joints, skins) start with a string name; modifiers start with a symbol
kind. Records in the same list must have unique names (where names are used).
A property is a proper list starting with a symbol key; properties within a
record must have unique keys.

Record lists are stored as stored data, not parsed text blobs: every vertex,
face, material, group, modifier and skin influence is an individual
structured field/record that tools and editors address directly.

## `name`

```lisp
(name "crate")
```

Required. Exactly one string argument: the human-readable model name.

## `kind` and profiles

```lisp
(kind character)
(kind object)
```

Optional; defaults to `object`. `kind` is a symbol naming the model profile.
**There is deliberately one `cosmic-bloom-v1` format, not separate character
and object file variants.** Characters, props and environment pieces share the
same mesh core (cage topology, UVs, materials, groups, modifiers, rig/skin);
forking the format would duplicate parsing/operations and complicate engine
interchange. The profile is a semantic hint for editors, templates, defaults
and validation UX:

- **`object`** (default): props, environment/hard-surface pieces. Tooling
  emphasizes the modifier stack (mirror, bevel, array, solidify), hard edges,
  material slots and instanceable nodes. A rig section is still allowed for
  mechanical/posable props.
- **`character`**: deformable characters/creatures (humanoid or not). Tooling
  emphasizes clean deformation edge loops, symmetry, subdivision preview,
  rig/skin weights and part groups. Modifiers and materials work the same as
  for objects. Future character-only extensions (e.g. blend shapes/expression
  data) are optional top-level sections; unknown sections are preserved by
  this version's round-trippers.

Profiles change tool presets/guidance, not the record schema: a valid model is
valid regardless of `kind`, except that `kind` must be `character` or `object`.

## `meta`

```lisp
(meta (author "studio") (source "hand-authored") (notes "box-modeled"))
```

Optional. Zero or more `(key value)` entries; `key` is a symbol and `value`
is arbitrary data. Keys are metadata labels only.

## `materials`

Optional; zero or more material records:

```lisp
(name
  (color r g b a)        ; default (0.8 0.8 0.8 1.0), each 0..1 (sRGB base color factor)
  (metallic 0..1)        ; default 0.0
  (roughness 0..1)       ; default 0.8
  (double-sided bool)    ; default #f
  (unlit bool)           ; default #f -> KHR_materials_unlit
  (texture "path")       ; project-relative image path (PNG/JPEG), default none
  (emissive r g b))      ; linear RGB >= 0, default (0 0 0)
```

- Material names must be unique.
- `texture` is a non-empty path string resolved relative to the project folder
  at export time; the image is embedded in the exported GLB.
- Missing properties use the defaults above.

If a mesh has no `face-materials`, all its faces use a default neutral
material (exported as a default glTF material).

## `objects`

Required; one or more object records:

```lisp
(name
  (transform (pos x y z) (rot x y z) (scale x y z))
  (mesh (verts ...) (faces ...) ...)
  (groups ...)
  (modifiers ...))
```

- Object names must be unique and are used as glTF node names.
- `mesh` is required. `transform`, `groups` and `modifiers` are optional.
- `transform` may be omitted (identity). Its `pos`, `rot`, `scale` subfields
  are each optional: `pos` defaults `(0 0 0)`, `rot` `(0 0 0)`, `scale`
  `(1 1 1)`. Subfield keys must be unique.

### `mesh`

```lisp
(mesh
  (verts ((x y z) ...))
  (faces ((i j k ...) ...))
  (face-materials (material-index ...))
  (face-shading (#f|#t ...))
  (face-uvs (((u v) (u v) ...) ...))
  (colors ((r g b a) ...))
  (creases (((a b) weight) ...)))
```

Required fields: `verts`, `faces`. All other fields are optional.

- **`verts`:** non-empty list of `(x y z)` position triples (model/local
  object space). Vertex order is stable and referenced by faces, groups,
  creases and skin weights.
- **`faces`:** non-empty list of polygon loops. Each face is a list of at
  least 3 vertex indices. Indices must be in range, must not repeat within a
  face, and the loop follows the CCW front-face winding. Triangles, quads and
  simple n-gons are allowed. Edges are **derived** from faces; they are not
  stored.
- **`face-materials`:** optional list parallel to `faces`; each entry is a
  0-based index into `materials`. Omitted means the default material for all
  faces. If present, its length must equal the face count and every index must
  be in range.
- **`face-shading`:** optional list parallel to `faces` of booleans; `#t`
  selects smooth shading, `#f` flat. Default is flat (`#f`) for every face.
- **`face-uvs`:** optional list parallel to `faces`. Each face entry is a list
  of `(u v)` pairs, one per face corner in the same order as the face's vertex
  loop. UVs are per face-corner so seams and shared positions with different
  UVs round-trip exactly.
- **`colors`:** optional per-vertex RGBA list parallel to `verts`; each
  component is in `0..1`. Exported as `COLOR_0`.
- **`creases`:** optional list of `((a b) weight)` entries. `a < b` are vertex
  indices of an edge; `weight` is in `0..1`. Edge keys must be unique. Creases
  feed subdivision/support-loop modifiers; they do not affect shading normals.

Normals are **derived**, never stored: flat faces use their geometric normal,
smooth faces average adjacent face normals.

### `groups`

Optional named selection sets on an object:

```lisp
(groups
  ("lid" (faces (4 5)))
  ("seam" (verts (2 3)) (edges ((2 3)))))
```

- Group names must be unique within the object.
- Each group has optional `verts` (list of vertex indices), `edges` (list of
  `(a b)` index pairs with `a < b`) and `faces` (list of face indices)
  properties, each with indices in range.
- Groups are editor/script semantics (part selection, rig masks, material
  assignment helpers). They are not exported as separate glTF primitives.

### `modifiers`

Optional non-destructive stack, evaluated in listed order for previews and
before GLB export:

```lisp
(modifiers
  (mirror (axis z) (clip #t) (merge 0.001))
  (subdiv (levels 1))
  (solidify (thickness 0.02) (offset 0))
  (bevel (width 0.01) (segments 2))
  (array (count 3) (offset 1.0 0.0 0.0)))
```

Each modifier is `(kind (key value...)...)`; `kind` is a lowercase symbol.
Duplicate keys are invalid. Parameter defaults:

| Kind | Parameters (defaults) |
|------|-----------------------|
| `mirror` | `axis` `x|y|z` (default `x`), `clip` bool (default `#t`), `merge` number >= 0 (default `0.001`) |
| `subdiv` | `levels` integer 0..6 (default `1`, Catmull-Clark with creases) |
| `solidify` | `thickness` number >= 0 (default `0.01`), `offset` -1..1 (default `0`) |
| `bevel` | `width` number >= 0 (default `0.01`), `segments` integer >= 1 (default `1`) |
| `array` | `count` integer >= 1 (default `2`), `offset` `(x y z)` (default `(1 0 0)`) |

Unknown modifier kinds are preserved (syntactically validated only); exporters
must error on unsupported kinds rather than silently export different geometry.
The current GLB exporter bakes `array` and `mirror`; `subdiv`, `solidify`,
`bevel` and unknown kinds are export errors until the editor-side modifier
evaluator (shared by preview and export) lands.

## `rig` (optional, reserved)

Skinning metadata for a simple FK linear-blend skeleton. If a model has no
`rig` section it is a static mesh. Editors may keep the data without exposing
gizmos yet.

```lisp
(rig
  (joints
    ("root" (parent #f) (pos 0 0 0))
    ("spine" (parent "root") (pos 0 1 0) (rot 0 0 0)))
  (skins
    ("body"
      (joints ("root" "spine"))
      (weights
        ((("root" 1.0))
         (("root" 0.5) ("spine" 0.5)))))))
```

- **`joints`** is required when `rig` is present and must be non-empty. Each
  joint is `(name (parent #f|"name") (pos x y z) (rot x y z))`; `parent`
  defaults `#f`, `pos` `(0 0 0)`, `rot` `(0 0 0)`. Names are unique; a parent
  must name another joint; the hierarchy must be acyclic (a forest with roots
  having `parent #f`). Joint rest transforms are in model space (parent
  chain composed with the same Euler convention as objects).
- **`skins`** is optional. Each skin is `(object-name (joints (names)) (weights ...))`:
  - `object-name` must match an object in `objects`.
  - `joints` is a non-empty list of distinct joint names (the joints this skin
    may influence; glTF skin joint ordering follows this list).
  - `weights` is a list parallel to that object's vertices. Each vertex entry
    is a non-empty list of 1..4 `(joint-name weight)` pairs; joint names must
    be in the skin's `joints` list, weights are finite `> 0`, and a joint may
    not repeat within one vertex. Weights need not sum to 1; exporters
    normalize them.
- Skin names (object names) must be unique in `skins`.

Rigging is deliberately data-only in v1: no animation channels, IK,
constraints or morph targets. Exported GLBs contain the skeleton and bind-pose
skin so animation can be authored in-engine or in an external DCC.

## Validation summary

`bloom-model-valid?` checks:

1. Top-level proper list starting with `"cosmic-bloom-v1"`; sections are
   `(symbol-key ...)` lists with unique keys; required `name`/`objects`.
2. `name` has one string; `kind` (when present) is `character` or `object`;
   `meta` entries are `(symbol value)` pairs.
3. Materials: valid known fields/types/ranges, unique names.
4. Objects: unique names; known fields; valid transform; valid mesh (index
   bounds, no repeated vertex in a face, parallel face list lengths, valid
   UV/shading/material/color/crease entries); valid groups; valid modifiers.
5. Rig (when present): valid joint records, unique names, existing acyclic
   parents; skins reference existing objects/joints, weight list length matches
   object vertex count, 1..4 positive influences per vertex.

## File helpers

`examples/lib/cosmic-bloom.beal` provides:

- `(bloom-model-valid? data)` -> boolean
- `(bloom-model-read-safe path)` -> data or `nil` (missing/invalid)
- `(bloom-model-read path)` -> data, or errors on missing/invalid
- `(bloom-model-write path data)` -> writes `(write-data data)`, errors if invalid
- `(bloom-model-make name materials objects &optional kind)` -> builds a minimal
  model value (pass `'character`/`'object` to include a `kind` section)
- `(bloom-model-name data)`, `(bloom-model-kind data)`,
  `(bloom-model-materials data)`, `(bloom-model-objects data)`,
  `(bloom-model-rig data)` -> section accessors (`kind` defaults to `object`)

Files use the `.beal` extension (for example
`<project>/assets/models/crate.beal`); the tag is authoritative.

## GLB export mapping

The exporter lives in `examples/lib/cosmic-bloom-glb.beal`:

- `(bloom-glb-bytes model &optional project-root)` -> GLB byte list
- `(bloom-glb-write path model &optional project-root)` -> byte count
  (`project-root` resolves material `texture` paths; defaults to `.`)

It is pure BEAL and expands existing libraries rather than adding C code:
`examples/lib/meshgen.beal` (normals, float/u16/u32 byte encoding, bounds),
`examples/lib/json.beal` (JSON value construction/stringify),
`examples/lib/glb-tool.beal` (GLB container writer, string byte helpers) and
`examples/lib/png-write.beal` (already required by meshgen). The mapping
targets plain glTF 2.0 binary supported by `renderer3d`:

1. **Modifiers** are evaluated in listed order and baked into the object's
   mesh before export. The v1 exporter implements `array` (translated copies)
   and `mirror` (mirrored half with reversed winding/UVs; vertices within
   `merge` of the axis plane snap to the plane and are shared across the
   seam). `subdiv`, `solidify`, `bevel` and unknown kinds are export errors
   until the shared editor-side modifier evaluator lands.
2. **Objects -> nodes.** Each object becomes a glTF node with its name and TRS
   (Euler `rot` converted to a quaternion for `R = Rz * Ry * Rx`; `pos` and
   `scale` copied). Node order follows `objects` order.
3. **Faces -> primitives.** Faces are grouped by material per object; each
   material group is one primitive with `mode: 4` (TRIANGLES). Faces without
   `face-materials` use an appended default neutral material.
4. **Triangulation.** Quads/n-gons are triangulated preserving winding with a
   fan from the first corner (convex faces). Concave n-gons should be
   triangulated/avoided before export; ear clipping can be added later.
5. **Attributes.** Positions come from `verts`. Normals are generated from
   face winding and `face-shading` (flat per face; smooth uses averaged
   adjacent face normals). `face-uvs` become `TEXCOORD_0` (if absent, omit the
   attribute so `renderer3d` can use its triplanar path). `colors` become
   `COLOR_0`. The exporter emits unshared per-face-corner vertices (handling
   flat/smooth and UV/color seams simply); index component is `uint16` when
   the primitive has <= 65535 vertices, otherwise `uint32`. Accessor min/max
   are emitted for `POSITION`.
6. **Materials.** `color` -> `pbrMetallicRoughness.baseColorFactor`,
   `metallic`/`roughness` -> `metallicFactor`/`roughnessFactor`,
   `double-sided` -> `doubleSided`, `emissive` -> `emissiveFactor`, `unlit` ->
   `extensions.KHR_materials_unlit` (plus `extensionsUsed`), `texture` ->
   `baseColorTexture` with the PNG/JPEG embedded as an image bufferView in the
   GLB BIN chunk (self-contained `.glb`, mime type from extension).
7. **Rig.** Joints become nodes in hierarchy order; each skin becomes a glTF
   `skin` with `joints` and computed `inverseBindMatrices` from the rest pose
   (Euler/TRS rest matrices, affine inverse); skinned object nodes reference
   the skin; vertex weights are trimmed to 4 influences and normalized
   (`JOINTS_0` unsigned-short VEC4, `WEIGHTS_0` float VEC4). Skinned objects
   also propagate weights through `array`/`mirror` baking.
8. **Out of scope for v1 export:** animation channels, morph targets,
   compression extensions (Draco), `.gltf` + external `.bin`. Use Blender or
   in-engine animation for those and round-trip static meshes through GLB.

## Example

A runnable fixture covering transforms, two materials, face materials,
shading flags, per-corner UVs, vertex colors, creases, groups and modifiers:
`test/fixtures/cosmic-bloom/crate.beal`. (Its `bevel`/`subdiv` modifiers are
valid data but not yet exportable; the GLB exporter test uses models with no
modifiers or `array`/`mirror`.)

Export tests: `test/beal_cosmic_bloom_glb.beal` (scene nodes/TRS, materials,
primitives, attributes, modifiers, rig/skin, embedded texture).
