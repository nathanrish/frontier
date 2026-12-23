# 04 --- Architecture Decision Records

**Status convention:** Accepted means selected as the architecture
baseline. It does not mean implementation or compatibility has been
proven.

## ADR-001 --- C++23 as primary language

**Status:** Accepted

C++23 is the primary engine and gameplay language. Rust may be used for
isolated subsystems when a concrete advantage is documented. WGSL is
used for WebGPU shaders. Browser JavaScript is restricted to bootstrap
and platform bindings.

## ADR-002 --- Hybrid custom engine

**Status:** Accepted

Build differentiating engine systems internally and integrate mature
specialist libraries. All major third-party systems must sit behind
FRONTIER-owned interfaces.

## ADR-003 --- WebAssembly browser runtime

**Status:** Accepted

Use Emscripten to compile the C++ runtime to WASM. Browser constraints
are platform requirements, not afterthoughts.

## ADR-004 --- WebGPU primary browser graphics API

**Status:** Accepted

Use browser WebGPU as the primary graphics backend. Do not assume native
WebGPU libraries can be linked unchanged into browser WASM. A WebGL2
compatibility backend is a separately scoped decision.

## ADR-005 --- Adaptive hardware quality

**Status:** Accepted

Select profiles using capabilities and measured performance, not GPU
name alone. Provide Low, Medium, High and Ultra profiles with dynamic
resolution.

## ADR-006 --- Hybrid world generation

**Status:** Accepted

Procedural terrain and environmental distribution are combined with
handcrafted settlements, landmarks and narrative spaces.

## ADR-007 --- EnTT initial ECS

**Status:** Accepted

Use EnTT behind a FRONTIER ECS facade. Gameplay should not depend on
EnTT internals.

## ADR-008 --- Jolt Physics

**Status:** Accepted

Use Jolt behind a FRONTIER physics interface. WASM compilation and
runtime behaviour must be validated in an early compatibility spike.

## ADR-009 --- Rendering Hardware Interface

**Status:** Accepted

Create a FRONTIER-owned RHI to isolate renderer systems from
WebGPU-specific implementation types.

## ADR-010 --- Asynchronous world streaming

**Status:** Accepted

Use spatial chunk streaming. Persistent world state is independent of
loaded visual resources.

## ADR-011 --- Fixed-step simulation

**Status:** Accepted

Use fixed-step physics and simulation where appropriate. Do not claim
bitwise determinism across platforms unless demonstrated.

## ADR-012 --- Minimal browser JavaScript

**Status:** Accepted

C++ owns game logic. JavaScript is restricted to bootstrap and browser
API integration.

## ADR-013 --- WebAudio browser backend

**Status:** Accepted

Expose an audio abstraction and implement the browser backend with
WebAudio. Account for user activation requirements.

## ADR-014 --- Native development targets

**Status:** Accepted

Maintain Windows and Linux native builds for debugging, tests and
profiling.

## ADR-015 --- Conventional game AI first

**Status:** Accepted

Use behaviour trees, GOAP, perception, utility scoring and memory.
LLM-driven NPCs are optional future research, not a core dependency.

## ADR-016 --- M0 compatibility spike before engine expansion

**Status:** Accepted

Validate C++ → WASM → browser → WebGPU before large-scale subsystem
development. This is the primary early risk-reduction decision.

## ADR template

New decisions must include: - ID and title - Status - Date - Context -
Decision - Alternatives - Consequences - Validation evidence -
Superseded ADR, if applicable
