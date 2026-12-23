# 08 --- M0 Implementation Plan

## 1. Objective

Prove the complete execution path:

**C++ source → native build / WASM build → browser runtime → WebGPU
surface → rendered 3D scene.**

M0 is complete only when the same engine core builds natively and for
the browser, and the browser build renders a basic 3D scene through
WebGPU.

## 2. Work breakdown structure

  ID      Work package                 Priority   Output
  ------- ---------------------------- ---------- ------------------------------
  M0-01   Repository initialisation    P0         Repository skeleton
  M0-02   CMake/Ninja                  P0         Build configuration
  M0-03   Clang/Emscripten toolchain   P0         Reproducible toolchain
  M0-04   Platform abstraction         P0         Platform contracts
  M0-05   Engine lifecycle             P0         Start/update/shutdown
  M0-06   Logging                      P0         Structured logs
  M0-07   Time                         P0         Frame and fixed-step clock
  M0-08   Memory foundation            P0         Initial allocator interfaces
  M0-09   Job scheduler spike          P1         Basic task execution
  M0-10   WebGPU integration           P0         Browser GPU device
  M0-11   Rendering abstraction        P0         Initial RHI
  M0-12   Geometry rendering           P0         Triangle/cube
  M0-13   Camera                       P0         View/projection
  M0-14   Input                        P0         Keyboard/pointer
  M0-15   WASM deployment              P0         Served browser build
  M0-16   Automated tests              P0         Unit and smoke tests
  M0-17   Telemetry                    P0         Frame/memory metrics
  M0-18   Documentation                P0         Build and architecture guide

## 3. Phase A --- Repository and build

Tasks: - Create Git repository. - Add source, tests, tools, docs and
platform directories. - Configure CMake and Ninja. - Configure native
Clang build. - Pin Emscripten SDK. - Establish dependency manifest. -
Add formatting and static-analysis configuration. - Add build presets.

Exit evidence: - Clean native configure/build. - Clean WASM
configure/build. - Toolchain versions recorded.

## 4. Phase B --- Core runtime

Implement: - Engine lifecycle - Platform interface - Clock/time -
Logging - Configuration - Initial memory interfaces - Structured error
reporting

Exit evidence: - Runtime starts, executes a controlled loop and shuts
down cleanly in native and browser configurations.

## 5. Phase C --- Browser platform

Implement: - HTML bootstrap - WASM loading - WebGPU adapter/device
request - Canvas surface configuration - Resize handling - Input
bridge - Failure diagnostics

Exit evidence: - Browser loads the C++ runtime and initialises WebGPU on
a supported browser/device.

## 6. Phase D --- Graphics foundation

Implement: - GPU device abstraction - Buffer and texture abstraction -
Shader/pipeline creation - Vertex/index buffers - Depth buffer -
Camera - Basic geometry - Frame presentation

Exit evidence: - A rotating 3D object renders using WebGPU from the C++
runtime.

## 7. Phase E --- Testing and telemetry

Implement: - Unit test harness - Browser smoke test - CPU frame timing -
GPU timing where supported - Memory tracking - Runtime error capture -
Build artefact publication

Exit evidence: - Repeatable automated validation and diagnostic output.

## 8. Acceptance criteria

  ID      Criterion                   Required evidence
  ------- --------------------------- --------------------------
  AC-01   Native build succeeds       CI log
  AC-02   WASM build succeeds         CI log and artefacts
  AC-03   Browser loads WASM          Automated browser test
  AC-04   WebGPU initialises          Runtime log
  AC-05   Geometry renders            Screenshot/test evidence
  AC-06   Camera updates              Input test
  AC-07   Input works                 Browser test
  AC-08   Resize works                Browser test
  AC-09   No critical memory errors   Diagnostic results
  AC-10   Unit tests pass             CTest output
  AC-11   Browser smoke test passes   Playwright output
  AC-12   Telemetry is available      Runtime metrics

## 9. M0 exit decision

M0 is not complete because a page opens or a triangle appears once. All
mandatory acceptance criteria must pass, with reproducible build
instructions and evidence attached to the milestone.

## 10. Implementation sequencing rule

Do not begin large terrain, vegetation, animation, AI or world-content
work until M0 is accepted. A small compatibility spike for a dependency
may run in parallel if it directly reduces a documented risk.
