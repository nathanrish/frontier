# FRONTIER --- Engineering Handover Package

**Version:** 1.0\
**Status:** Architecture baseline / POC handover\
**Primary implementation:** C++23\
**Browser target:** WebAssembly\
**Graphics:** WebGPU\
**Build:** CMake + Ninja + Clang + Emscripten

## Purpose

This package transfers the FRONTIER technical direction into an
actionable engineering baseline. It is intended for engineering leads,
engine developers, graphics programmers, simulation developers, QA and
technical contributors.

FRONTIER is a research POC for a high-fidelity, RDR2-inspired open-world
experience executed in a browser. It is not an attempt to reproduce
proprietary RDR2 technology, content or assets.

## Package contents

  -----------------------------------------------------------------------
  File                                Purpose
  ----------------------------------- -----------------------------------
  `01_PROJECT_BRIEF.md`               Vision, objectives, scope and
                                      success criteria

  `02_TECHNICAL_ARCHITECTURE.md`      System architecture and subsystem
                                      specifications

  `03_MODULE_CONTRACTS.md`            Module boundaries, interfaces,
                                      ownership and threading rules

  `04_ADRS.md`                        Architecture Decision Records

  `05_BUILD_AND_DEPENDENCIES.md`      Toolchain, CMake, dependency and
                                      build strategy

  `06_BROWSER_DEPLOYMENT.md`          WASM, WebGPU, workers, hosting and
                                      browser constraints

  `07_TESTING_AND_QUALITY.md`         Test strategy, CI and performance
                                      validation

  `08_M0_IMPLEMENTATION_PLAN.md`      First milestone work breakdown and
                                      acceptance criteria

  `09_RISK_REGISTER.md`               Technical risks and mitigation

  `10_ENGINEERING_GOVERNANCE.md`      Git, code review, documentation and
                                      Definition of Done

  `11_HANDOVER_CHECKLIST.md`          Readiness checklist for
                                      implementation ownership
  -----------------------------------------------------------------------

## Architecture baseline

-   C++23 is the primary language.
-   Rust is optional and must be justified per subsystem.
-   Emscripten compiles the browser runtime to WebAssembly.
-   WebGPU is the primary browser graphics API.
-   FRONTIER owns the rendering hardware interface (RHI).
-   EnTT is the initial ECS implementation.
-   Jolt Physics is the initial physics dependency.
-   Recast & Detour provide navigation functionality.
-   World generation is hybrid: procedural terrain/environment with
    handcrafted settlements and landmarks.
-   Hardware adaptation is capability- and measurement-driven.
-   Native Windows/Linux builds are retained for development and
    profiling.

## Critical implementation rule

Do not begin large-scale world content production before M0 proves the
complete C++ → WASM → browser → WebGPU execution path.

## First action

The implementation owner should: 1. Review all ADRs and identify any
blockers. 2. Confirm the development host OS and supported browser. 3.
Validate Emscripten and WebGPU integration in a minimal spike. 4. Create
the repository and build presets. 5. Deliver M0 acceptance evidence
before starting M1.

## Status semantics

The architecture decisions in this package are the agreed baseline from
the project direction. They are not claims that code has already been
implemented or validated. All implementation status remains **Not
started** until verified by the engineering team.
