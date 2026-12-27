# Windows x86-64 port

BlueFountainEngine runs on Windows x86-64 through the CMake `windows-msvc`
preset. The C host (`anima/`) links SDL3/SDL3_ttf, and the embedded BEAL runtime
is a Blue Stone Forge-compiled PE32+ image mapped in-process with base
relocations and called through the Win64 host ABI.

## Build

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc --config Release
```

With `BFE_WITH_SDL=ON` (the default) SDL3/SDL3_ttf are fetched at pinned
versions by CMake FetchContent if not installed. `-DBFE_WITH_SDL=OFF` builds a
headless host without SDL dependencies.

The build stages the runtime image from
`seed/bluestone-runtime-native-win64.exe` into
`build/windows-msvc/bin/bluestone-runtime-native.exe`. Override it with
`-DBFE_WINDOWS_RUNTIME_IMAGE=<path>`, or rebuild from Linux x86-64 with:

```sh
cmake --build --preset linux-headless-release --target bluestone-runtime-native-win64 --parallel
```

and copy `build/linux-headless-release/bin/bluestone-runtime-native-win64.exe`
over the seed after refreshing `seed/SHA256SUMS`.

## Run

```powershell
.\build\windows-msvc\Release\game.exe --headless --ticks 1 --project test\fixtures\project-world
.\build\windows-msvc\Release\game.exe --headless --ticks 1 --project test\fixtures\vessel-world test\beal_vessel.beal
.\build\windows-msvc\Release\game.exe --cli --project C:\path\to\world
.\build\windows-msvc\Release\game.exe --build --project C:\path\to\world --mode arc --output dist\world-arc.exe
```

`BFE_NATIVE_RUNTIME` overrides the runtime image path;
`BFE_BUNDLE_DIR`, `BFE_SAVE_DIR`, `BFE_USER_DIR`, `BFE_WORLDS_DIR` behave as
on Linux. Standalone exports append the bundle to the PE host and launcher
(`--bundle-list`, `--bundle-extract DIR`); use an explicit `.exe` output path
when exporting on Windows.

## Implementation notes

- `anima/src/platform_compat.c` bridges POSIX/Windows filesystem, environment,
  directory listing, temp paths, crypto RNG, and process execution.
- `anima/src/native_runtime_host.c` keeps the Linux ELF loader and adds a
  bounded PE32+ loader: section mapping, base relocations
  (`IMAGE_REL_BASED_DIR64`), kernel32 import resolution, W^X-friendly section
  protections, and Win64-ABI host callback dispatch.
- `compiler/bluestoneforge/x86_64.beal` Windows runtime support accepts the
  host boot handshake (Win64 registers) in `_start_windows`, adapts host calls
  to the Win64 ABI, and uses a host-call trampoline; standalone PE programs keep
  the normal Windows entry path.
- `compiler/bluestoneforge/pe64.beal` emits `.reloc` base-relocation blocks for
  absolute 64-bit fixups and marks the image relocatable (no
  `RELOCS_STRIPPED`).
- Windows path separators (`\` and drive-letter absolute paths) are handled by
  the BEAL compiler/loader, runtime watcher, export policy, and host helpers.
- `game.exe` reserves a 256 MiB stack (`/STACK` on MSVC or `-Wl,--stack` on
  MinGW) matching the Linux host's `setrlimit` stack raise.

## Current limitations

- Supported host target: Windows x86-64 via the MSVC preset (MinGW is
  untested). 32-bit Windows is not supported.
- The `bluestone` compiler driver itself still bootstraps on Linux x86-64; the
  Windows host uses the prebuilt PE runtime image (or an explicitly supplied
  `--runtime-image`/`BFE_WINDOWS_RUNTIME_IMAGE`).
- CTest shell integration tests are gated to UNIX; native Windows builds can
  run `test_anima` and the direct `ProjectManifestTest` / `VesselTest` entries.
- Windowed SDL3 rendering/audio should be validated on real Windows hardware;
  headless runtime, vessels, TSCN conversion, cutscene export, and bundle
  export are exercised through Wine-compatible builds.
