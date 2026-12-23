# ADR-018: WebGPU through a pinned emdawnwebgpu package

**Status:** Accepted · **Date:** 2026-12-23

**Context.** Emscripten provides WebGPU through `emdawnwebgpu`, a package built from Dawn. By default, Emscripten downloads it during the first compile and renames the unpacked folder. On the Windows development laptop that rename failed every time with "Access is denied", most likely because a virus scanner was still reading the files.

**Decision.** `tools/setup_toolchain.py` downloads the same version and checks its hash. The build uses it as a local port.

**Consequences.** Builds need no network. The version in `toolchain.json` should move together with the Emscripten version.

**Also learned.** Firefox returns no WebGPU canvas context when no GPU adapter is available. The device therefore requests the adapter first and creates the canvas surface afterwards, so the player sees a readable message instead of a crash.

**Validation.** Browser tests in Chrome and Firefox, including one with no adapter.
