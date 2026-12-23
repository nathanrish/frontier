# ADR-017: The native build does not render yet

**Status:** Accepted · **Date:** 2026-12-23

**Context.** M0 needs a native build, but the handover names no native graphics backend. Its acceptance criteria ask only that the native build succeeds and its tests pass (AC-01, AC-10). Rendering is required in the browser.

**Decision.** The native build runs the same engine core, simulation and renderer code against `NullDevice`, which checks every call and draws nothing.

**Alternatives.** Dawn or wgpu-native would add a large dependency and a window layer before the browser path, which is the main risk, was proven.

**Consequences.** Native debugging, sanitizers and profiling cover everything except the GPU. A native backend can be added behind `rhi::IDevice` without touching the renderer.

**Validation.** Unit tests and the `headless_run` test.
