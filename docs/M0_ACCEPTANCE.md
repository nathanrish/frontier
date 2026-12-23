# M0 acceptance

Evidence for the twelve criteria in the handover's [implementation plan](handover/08_M0_IMPLEMENTATION_PLAN.md). "CI" is the [workflow](../.github/workflows/ci.yml) that runs on every push to `main`.

| Criterion | Evidence |
| --- | --- |
| AC-01 Native build succeeds | CI jobs "Windows native" and "Linux native" |
| AC-02 WASM build succeeds | CI job "Browser build", artefact `frontier-web` |
| AC-03 Browser loads WASM | `smoke.spec.mjs`: "loads WASM, initialises WebGPU and renders the scene" |
| AC-04 WebGPU initialises | Same test, which finds "device ready" in the runtime log |
| AC-05 Geometry renders | Same test, which checks the pixels of a screenshot; [first M0 image](evidence/m0/chrome.png) |
| AC-06 Camera updates | `smoke.spec.mjs`: "keyboard moves the camera", "dragging the pointer turns the camera" |
| AC-07 Input works | The same two tests, and every test in `game.spec.mjs` |
| AC-08 Resize works | `smoke.spec.mjs`: "follows window resizes" |
| AC-09 No critical memory errors | CI step "Sanitizer build and tests" (AddressSanitizer, UndefinedBehaviorSanitizer), and ThreadSanitizer on Linux |
| AC-10 Unit tests pass | CTest output in both native jobs |
| AC-11 Browser smoke test passes | CI jobs "Browser tests" |
| AC-12 Telemetry is available | `smoke.spec.mjs`: "reports telemetry, worker threads and stable memory" |

Two limits apply:

- CI tests Chrome with a software GPU, which checks behaviour but not speed. Firefox needs a real GPU, so its tests run only on a developer's machine.
- The native build runs the engine and the game without drawing anything. See [ADR-017](adr/017-native-build-does-not-render.md).
