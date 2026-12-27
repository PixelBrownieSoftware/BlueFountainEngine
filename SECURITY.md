# Security Policy

BlueFountainEngine is a local game engine and development runtime. It does not
operate a hosted service. Please report suspected vulnerabilities privately via
GitHub Security Advisories on this repository rather than opening a public
issue with exploit details.

## Scope

- Native C host and platform bindings (`anima/`)
- Blue Stone Forge compiler/runtime (`compiler/`, `beal/`)
- Save container (`.besvsl`) handling and file/project path validation
- Standalone export/bundle extraction (`project_export.c`)

## Notes

- `.besvsl` files are a portable integrity keylock against casual editing, not
  a substitute for OS-level access control or DRM.
- Standalone export bundles are intentionally uncompressed and inspectable;
  they are not encrypted or code-signed.
- When reporting, include the engine version/commit, platform, minimal
  reproduction, and whether the issue affects headless, windowed, or exported
  builds.
