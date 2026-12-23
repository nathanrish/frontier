# 11 --- Engineering Handover Checklist

## A. Architecture review

-   [ ] Engineering lead has reviewed the architecture.
-   [ ] All 16 ADRs have been reviewed.
-   [ ] Any objections or changes are recorded.
-   [ ] Browser support policy is defined.
-   [ ] Initial hardware test matrix is defined.

## B. Repository

-   [ ] Git repository created.
-   [ ] Branch and PR policy configured.
-   [ ] Directory structure created.
-   [ ] CMake root project added.
-   [ ] CMake presets added.
-   [ ] Formatting and static analysis configured.
-   [ ] Dependency versions pinned.

## C. Toolchain

-   [ ] Clang installed and version pinned.
-   [ ] CMake installed and version pinned.
-   [ ] Ninja installed.
-   [ ] Emscripten SDK installed and pinned.
-   [ ] Native compiler verified.
-   [ ] WASM compiler verified.
-   [ ] Browser test environment available.

## D. M0 compatibility spike

-   [ ] Minimal C++ executable compiles natively.
-   [ ] Minimal C++ executable compiles to WASM.
-   [ ] Browser loads WASM.
-   [ ] WebGPU adapter/device initialises.
-   [ ] Canvas surface is configured.
-   [ ] A frame is presented.
-   [ ] GPU failure diagnostics are available.
-   [ ] Threading/cross-origin isolation requirements are documented.

## E. M0 engine foundation

-   [ ] Runtime lifecycle implemented.
-   [ ] Logging implemented.
-   [ ] Time subsystem implemented.
-   [ ] Initial memory interfaces implemented.
-   [ ] Platform abstraction implemented.
-   [ ] Rendering abstraction implemented.
-   [ ] Basic geometry rendered.
-   [ ] Camera and input implemented.
-   [ ] Resize handling implemented.
-   [ ] Telemetry available.

## F. Quality

-   [ ] Unit tests pass.
-   [ ] Browser smoke tests pass.
-   [ ] Native diagnostics pass.
-   [ ] Build is reproducible.
-   [ ] No critical runtime errors.
-   [ ] M0 acceptance evidence attached.

## G. Handover completion

-   [ ] Module owners assigned.
-   [ ] Open risks assigned.
-   [ ] Build instructions verified by another developer.
-   [ ] Architecture documentation updated.
-   [ ] M0 exit review completed.

## Handover statement

This package defines the intended architecture and implementation
direction. It does not certify that the toolchain, dependencies or
runtime have already been validated. The receiving engineering team must
complete the compatibility spikes and acceptance evidence before
declaring M0 complete.
