# 05 --- Build System and Dependency Strategy

## 1. Toolchain

  Tool             Purpose
  ---------------- -----------------------------
  CMake            Build configuration
  Ninja            Build execution
  Clang/LLVM       Native and WASM compilation
  Emscripten SDK   Browser compilation
  vcpkg            Dependency management
  CTest            Test orchestration
  Git              Version control

Pin toolchain and dependency versions. Record exact versions in a
toolchain manifest and lockfile/manifest configuration.

## 2. Build configurations

-   Debug
-   Release
-   RelWithDebInfo
-   Sanitizer (native)
-   WASM Debug
-   WASM Release

## 3. Suggested repository targets

``` text
frontier_core
frontier_ecs
frontier_jobs
frontier_assets
frontier_physics
frontier_animation
frontier_ai
frontier_world
frontier_graphics
frontier_webgpu
frontier_browser
frontier_gameplay
frontier_runtime
```

## 4. Root CMake baseline

``` cmake
cmake_minimum_required(VERSION 3.25)

project(FRONTIER VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FRONTIER_BUILD_TESTS "Build tests" ON)
option(FRONTIER_BUILD_TOOLS "Build tools" ON)
option(FRONTIER_BUILD_BROWSER "Build browser runtime" OFF)
option(FRONTIER_BUILD_NATIVE "Build native runtime" ON)

add_subdirectory(engine)
add_subdirectory(gameplay)

if(FRONTIER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(FRONTIER_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
```

This is a starting skeleton. Platform-specific targets and dependencies
must be added in their owning directories.

## 5. Build commands

Native:

``` bash
cmake -S . -B build/native -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DFRONTIER_BUILD_NATIVE=ON \
  -DFRONTIER_BUILD_BROWSER=OFF

cmake --build build/native
ctest --test-dir build/native --output-on-failure
```

Browser:

``` bash
emcmake cmake -S . -B build/wasm -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DFRONTIER_BUILD_NATIVE=OFF \
  -DFRONTIER_BUILD_BROWSER=ON

cmake --build build/wasm
```

Use an Emscripten toolchain configuration that is compatible with the
selected WebGPU bindings and pinned SDK version.

## 6. Dependency register

  -----------------------------------------------------------------------
  Dependency              Purpose                 Policy
  ----------------------- ----------------------- -----------------------
  EnTT                    ECS                     Adapter/facade

  Jolt Physics            Physics                 Adapter; validate WASM

  Recast & Detour         Navigation              Adapter

  GLM                     Mathematics             Internal common type
                                                  policy

  cgltf                   GLTF parsing            Runtime/tool use as
                                                  required

  Assimp                  Import tooling          Prefer tools-only

  meshoptimizer           Geometry optimisation   Asset pipeline

  KTX-Software/Basis      Texture processing      Asset pipeline/runtime
  Universal                                       as appropriate

  GoogleTest              Unit tests              Test-only

  Tracy                   Profiling               Optional build
                                                  integration

  Playwright              Browser automation      CI tooling
  -----------------------------------------------------------------------

## 7. Dependency governance

For every dependency: - Pin version or commit. - Record licence and SPDX
identifier. - Review vulnerabilities. - Validate native and WASM
compatibility. - Record build options. - Document why it is needed. -
Keep third-party types out of public engine interfaces. - Establish
update ownership.

Do not add dependencies simply because they are popular. Each addition
must solve a defined problem.

## 8. Compilation policy

-   Enable strict warnings.
-   Use sanitizers in native test builds.
-   Keep debug symbols for diagnostic builds.
-   Define exception and RTTI policy explicitly.
-   Configure WASM memory deliberately.
-   Validate threading and cross-origin isolation.
-   Keep release optimisation separate from debug settings.
-   Do not enable Emscripten flags without documenting their effect.

## 9. Build artefacts

Expected browser output may include: - `index.html` - `frontier.js` -
`frontier.wasm` - asset package/manifest - shader assets - runtime
content

The exact output names and packaging are implementation decisions. Build
output must be reproducible and versioned.
