# 02 --- Technical Architecture

## 1. Architecture summary

FRONTIER is a modular C++ engine with a browser platform implementation
and a native development implementation.

``` mermaid
flowchart TB
    A[Game Application] --> B[Gameplay Framework]
    B --> C[Simulation Systems]
    C --> D[Engine Core and Interfaces]
    D --> E[Platform Abstraction]
    E --> F[Browser: WASM + WebGPU]
    E --> G[Native: Windows / Linux]
    H[Asset Pipeline] --> D
    I[World Content] --> B
```

## 2. Architectural layers

### Application layer

Owns game state, missions, inventory, dialogue, player progression and
save orchestration.

### Gameplay framework

Owns character control, horse control, weapons, NPC framework, wildlife
framework and interaction systems.

### Simulation layer

Owns physics, animation, navigation, AI, time, weather, ecology and
world-state simulation.

### Engine core

Owns ECS integration, memory, job scheduling, events, logging, resource
management, timing and profiling.

### Platform abstraction

Owns rendering, input, audio, filesystem, networking, clock,
window/surface and platform lifecycle interfaces.

### Platform implementations

Initial implementations: - Browser: Emscripten, WebAssembly, WebGPU and
browser APIs. - Native: Windows and Linux for development, profiling and
debugging.

## 3. Technology baseline

  Area                  Technology
  --------------------- --------------------------------
  Primary language      C++23
  Secondary language    Rust, optional
  Compiler              Clang / LLVM
  Build system          CMake
  Build executor        Ninja
  Browser compilation   Emscripten
  Browser graphics      WebGPU
  Shader language       WGSL
  ECS                   EnTT
  Physics               Jolt Physics
  Navigation            Recast & Detour
  Mathematics           GLM
  Asset import          cgltf / Assimp for tools
  Mesh processing       meshoptimizer
  Texture pipeline      KTX-Software / Basis Universal
  Tests                 GoogleTest
  Profiling             Tracy plus browser GPU tooling
  Browser automation    Playwright

Dependency versions must be pinned in the repository. The table is an
architectural selection, not a claim that every dependency has already
passed a WASM compatibility spike.

## 4. Core subsystem specifications

### 4.1 Engine core

Modules: - Runtime lifecycle - Memory allocators - ECS facade - Job
scheduler - Event bus - Time and fixed-step simulation - Logging -
Resource handles - Configuration - Profiling

Memory strategies: - Frame allocator for transient frame data - Pool
allocator for fixed-size objects - Stack allocator for scoped temporary
data - Persistent allocator for long-lived engine data - Resource
allocator for asset lifetime management

Avoid general-purpose allocation in hot loops. All allocation strategies
must be measured before customisation becomes widespread.

### 4.2 Rendering

FRONTIER owns a Rendering Hardware Interface (RHI). The first backend is
browser WebGPU.

Core renderer modules: - Device and resource abstraction - Render
graph - Scene extraction - Visibility and culling - Materials -
Lighting - Shadows - Terrain - Vegetation - Atmosphere -
Post-processing - Presentation

Initial pipeline: 1. Scene extraction 2. Visibility and culling 3.
Shadow pass 4. Geometry pass 5. Lighting 6. Atmosphere 7.
Post-processing 8. Presentation

Rendering research targets: - Physically based materials - Cascaded
shadow maps - Clustered or deferred/forward-plus lighting - Screen-space
reflections - Probe-based or screen-space global illumination
experiments - Volumetric fog - Atmospheric scattering - GPU-instanced
vegetation - Adaptive terrain - Water rendering - Temporal anti-aliasing
where practical

Hardware ray tracing is not a baseline requirement because browser and
adapter support cannot be assumed.

### 4.3 Hardware adaptation

Select quality using: - Adapter and device capabilities - Device limits
and supported features - Resource allocation results - Measured CPU/GPU
frame times - Runtime stability

Quality tiers: Low, Medium, High and Ultra. Profiles control render
scale, shadow resolution/distance, texture quality, vegetation density,
draw distance, reflections, volumetrics, AO and post-processing.

Do not rely solely on GPU name strings. Support dynamic resolution and
runtime quality adjustment.

### 4.4 Physics

Jolt is wrapped behind a FRONTIER-owned interface. Initial
capabilities: - Rigid bodies - Collision detection - Character
collision - Raycasts - Constraints - Trigger volumes - Ragdoll
integration

Use fixed-step physics, initially 60 Hz, with render interpolation.
Validate the Jolt WASM build early.

### 4.5 Animation

Capabilities: - Skeletons and clips - Blend trees and state machines -
Root motion - IK - Animation events - Locomotion - Retargeting -
Procedural secondary motion

Animation evaluation is independent of rendering. Character and horse
locomotion are separate gameplay-facing systems.

### 4.6 World

World generation is hybrid: - Procedural terrain, biomes and
environmental distribution - Hand-authored settlements, landmarks and
narrative spaces - Procedural dressing constrained by authored rules

World chunks contain terrain data, biome metadata, vegetation
descriptors, static object references, navigation data, spawn data and
environmental metadata.

Chunk lifecycle:
`UNLOADED → REQUESTED → LOADING → READY → ACTIVE → INACTIVE → UNLOADED`

Large assets must not be synchronously loaded on the render thread.

Persistent world state must be separate from loaded visual resources.

### 4.7 AI

Core AI does not require LLMs. Use behaviour trees, finite state
machines, GOAP, utility scoring, perception, navigation and memory.

Simulation levels: - L0: full simulation and animation - L1: reduced
simulation - L2: abstract behavioural simulation - L3: statistical world
representation

### 4.8 Audio

Expose a FRONTIER audio abstraction. Browser implementation uses
WebAudio. Account for user-gesture activation, asynchronous
initialisation, spatial audio, ambience, occlusion and dynamic mixing.

### 4.9 Asset pipeline

Source assets are processed before runtime: 1. Import and validation 2.
Geometry processing 3. Texture processing 4. Material conversion 5. LOD
generation 6. Compression 7. Metadata generation 8. Runtime packaging

Runtime targets include GLB/internal geometry packages, KTX2 textures
and compressed audio. Asset identifiers must be stable and metadata
versioned.

## 5. World streaming

Use spatial chunks and asynchronous loading. Prioritise by player
proximity, direction, visibility, predicted movement and gameplay
relevance.

Visual resources can unload while persistent world state remains
available. Use staged resource creation so GPU resources are created on
an appropriate graphics execution context.

## 6. Simulation scheduling

Use a fixed simulation timestep and variable rendering timestep.
Separate: - Input sampling - Gameplay update - Physics update - AI
update - Animation evaluation - Render extraction - GPU submission

A job system may parallelise independent tasks. Explicitly declare data
dependencies and avoid unsynchronised ECS mutation.

## 7. Browser constraints

Design for: - WebGPU capability differences - WASM memory constraints -
Cross-origin isolation for threaded WASM - Browser audio activation -
Asset transfer and caching - Browser tab suspension - GPU device loss -
Shader compilation stalls - Storage quotas - Worker lifecycle

## 8. Portability

Platform-specific code stays behind interfaces. The engine core must not
depend on DOM types, browser globals or Emscripten-specific types.
Browser and native implementations should share engine contracts and
test fixtures.
