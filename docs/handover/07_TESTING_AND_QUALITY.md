# 07 --- Testing and Quality Strategy

## 1. Test layers

### Static analysis and build verification

-   Compiler diagnostics
-   clang-format
-   clang-tidy
-   Dependency integrity
-   Licence checks
-   Build reproducibility

### Unit tests

Use GoogleTest for: - Allocators - Entity lifecycle - Component
operations - Events - Time - Handles - Chunk state transitions -
Configuration - Mathematics utilities - Job scheduler

### Integration tests

-   ECS + physics transform synchronisation
-   ECS + renderer scene extraction
-   Asset manager + GPU resource lifecycle
-   World manager + streaming
-   Physics + character controller
-   Animation + gameplay state
-   Platform + WebGPU surface

### Browser tests

Use Playwright where appropriate to validate: - WASM startup - WebGPU
initialisation - Shader compilation - Input - Resize - Asset loading -
Audio activation - Thread availability - Device loss handling -
Visibility lifecycle

## 2. Performance testing

Record: - CPU frame time - GPU frame time where available - Render
submission time - Physics time - ECS update time - AI time - Asset
streaming time - Memory usage and high-water mark - Draw calls -
Triangle counts - Visible entities - Shader compilation time -
P50/P95/P99 frame times

Average FPS alone is insufficient.

## 3. Native diagnostics

Use: - AddressSanitizer - UndefinedBehaviorSanitizer - ThreadSanitizer
where supported - Static analysis - Strict compiler warnings

Sanitizer availability differs between native and browser builds. Do not
assume identical instrumentation in WASM.

## 4. CI pipeline

``` mermaid
flowchart TD
    A[Push / Pull Request] --> B[Format and Static Analysis]
    B --> C[Native Build]
    C --> D[Unit Tests]
    D --> E[Integration Tests]
    E --> F[WASM Build]
    F --> G[Browser Smoke Tests]
    G --> H[Performance Checks]
    H --> I[Publish Build Artefacts]
```

## 5. Initial quality gates

A pull request must: - Build in the affected configurations. - Pass
relevant tests. - Contain no unresolved critical diagnostics. - Include
tests for new behaviour. - Document public API changes. - Identify
performance implications. - Update ADRs where architecture changes.

## 6. Performance goals

Initial engineering goals, not guaranteed outcomes: - 60 FPS on
supported high-end configurations. - Adaptive quality on constrained
systems. - Fixed-step physics. - No synchronous large-asset loads on the
frame thread. - No unbounded memory or entity growth. - Measured
P50/P95/P99 frame times.

Establish stable hardware-specific baselines before enforcing strict
regression thresholds.
