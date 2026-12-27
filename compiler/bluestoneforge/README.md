# Blue Stone Forge (`bluestoneforge`, prefix `bsfrg`)

Blue Stone Forge is BlueFountainEngine's BEAL-in-BEAL compiler. It is adapted
from the sibling RedFountainEngine Red Stone Forge pipeline and bootstraps
without the legacy C interpreter:

1. A REAL stage-0 compiler (Red Stone Forge's native `redstone` binary,
   checked into `seed/redstone`) compiles the BEAL compiler source to x86-64
   assembly and assembles the freestanding stage-0 ELF. The checked-in
   `seed/bluestone-stage0` records the byte-for-byte stage-0 result and is
   verified against the current compiler sources and checksums.
2. The stage-0 binary (BEAL compiler logic running natively) compiles the same
   BEAL compiler source to assemble the stage-1 BEAL-in-BEAL compiler.
3. Stage-1 compiles itself again; the stage-1 and stage-2 assembly and ELF
   must be byte-identical (self-host fixed point). The resulting `bluestone`
   compiles `.beal` sources and `manifest.beal` projects to assembly,
   ELF64/PE32+ executables, or `.bfep` payload bundles.

`tools/bootstrap_beal_compiler.sh` performs this REAL -> BEAL -> BEAL double
bootstrap and verifies the fixed point. By default it verifies and uses the
checked-in seed in `seed/` (`seed/redstone` + `seed/bluestone-stage0`), so a
fresh clone needs no sibling checkout. `BFE_STAGE0_REDSTONE` can override the
stage-0 compiler for local development. Use `tools/verify_bootstrap_seed.sh`
to re-run redstone and verify byte-for-byte stage-0 reproduction, and
`tools/update_bootstrap_seed.sh` after intentional compiler changes.

## Modules

- `bluestone.beal` — canonical CLI program entry (loads the modules below).
- `reader.beal` — spanned S-expression reader/lexer.
- `load.beal` — recursive multi-file/project loader; top-level `load-file`
  and `require` are resolved at compile time. `bsfrg-load-beal-source-result`
  and `bsfrg-load-beal-project-result` add the shared BEAL bootstrap
  (`beal/core.beal`, `beal/prelude.beal`) when present.
- `macro.beal`, `expand.beal`, `eval.beal` — procedural and `syntax-rules`
  macro expansion plus the compile-time evaluator.
- `core.beal`, `resolve.beal`, `ir.beal`, `optimize.beal`, `closure.beal` —
  core AST lowering, binding resolution, ANF IR, optimization and closure
  conversion.
- `targets.beal`, `package.beal` — target registry, SHA-256, BFEP payload
  envelope and bundle manifest generation.
- `x86_64.beal`, `x86_asm.beal`, `elf64.beal`, `pe64.beal` — x86-64 Linux
  ELF and Windows PE backends.
- `aarch64.beal`, `aarch64_asm.beal`, `riscv64.beal`, `riscv_asm.beal` —
  AArch64 Linux/Windows and RISC-V 64 Linux backends.
- `cli.beal` — `bluestone` command-line driver (`--asm`, `--elf`,
  `--assemble`, `--project`, `--target`, `--wrap-payload`,
  `--inspect-payload`, `--package`, `--sha256`, `--help`, `--version`).

## Build and test

```sh
cmake --build --preset linux-headless-release --target bluestone --parallel
sh test/bluestone_cli_test.sh build/linux-headless-release/bin/bluestone
sh test/bluestone_parity_test.sh build/linux-headless-release/game \
    build/linux-headless-release/bin/bluestone
```

The first build uses the verified stage-0 seed and runs the two BEAL
self-host stages to the fixed point; subsequent builds are incremental. Seed
checksums are verified before use, and `tools/verify_bootstrap_seed.sh`
reproduces stage-0 from `seed/redstone`. Set `BFE_STAGE0_REDSTONE=/path/to/redstone`
to override the stage-0 compiler for development. On Linux x86-64 CMake
also builds
the grey-box headless `bin/platform-host` artifact and
`platform-host.meta.beal` next to it, so `--elf --backend headless` bundle
compiles can be executed directly. Enable `-DBFE_BUILD_BLUESTONE=ON` to add the
CLI/parity (and available qemu/wine cross-target) tests to CTest.

## Provenance

Adapted from RedFountainEngine's MIT-licensed `compiler/redstoneforge/*.real`
with BlueFountain branding, `.beal` paths/manifests, BFEP payload identity and
BEAL bootstrap loading. See `THIRD_PARTY_NOTICES.md` and `README.md`.
