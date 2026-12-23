# 01 --- Project Brief

## 1. Project identity

**Name:** FRONTIER\
**Type:** Browser-native open-world game engine and game POC\
**Reference:** RDR2-style immersive open-world experience\
**Primary language:** C++23\
**Execution:** WebAssembly in a modern browser\
**Graphics API:** WebGPU\
**Architecture:** Hybrid custom engine with selected open-source
libraries\
**Hardware strategy:** Adaptive\
**World strategy:** Hybrid procedural and handcrafted

## 2. Vision

Build a native-code game engine whose core runtime is written primarily
in C++ and compiled to WebAssembly. The browser is the initial execution
platform, not the application architecture.

The POC explores the limits of browser-based graphics, physics,
simulation, streaming and interaction.

## 3. Research questions

1.  Can a C++ engine compiled to WASM sustain a sophisticated real-time
    3D workload in a browser?
2.  How close can WebGPU rendering approach desktop-class visual quality
    on supported hardware?
3.  Can world streaming and simulation be designed to operate within
    browser memory and threading constraints?
4.  Can a common engine core support both browser and native desktop
    builds?
5.  Can adaptive quality provide useful performance across different GPU
    classes?

## 4. Objectives

  -----------------------------------------------------------------------
  ID                      Objective               Evidence
  ----------------------- ----------------------- -----------------------
  OBJ-01                  Native-code browser     C++ runtime executes as
                          execution               WASM

  OBJ-02                  Advanced rendering      WebGPU 3D scene
                          foundation              

  OBJ-03                  Adaptive graphics       Capability-based
                                                  quality profiles

  OBJ-04                  Scalable world          Asynchronous chunk
                                                  streaming

  OBJ-05                  World simulation        Independent
                                                  entity/environment
                                                  state

  OBJ-06                  Physical interaction    Physics and character
                                                  integration

  OBJ-07                  Intelligent entities    Behaviour-driven AI

  OBJ-08                  Browser delivery        URL-based execution
                                                  without game client
                                                  installation

  OBJ-09                  Portability             Native Windows/Linux
                                                  build

  OBJ-10                  Extensibility           Stable module contracts
  -----------------------------------------------------------------------

## 5. Scope

### In scope

-   C++ engine runtime
-   WebAssembly browser target
-   WebGPU renderer
-   Platform abstraction
-   ECS
-   Physics integration
-   Asset processing and streaming
-   Terrain and environment
-   Character and animation systems
-   NPC and wildlife simulation
-   Browser deployment and performance telemetry

### Out of scope for the initial POC

-   Full RDR2-sized content volume
-   Complete narrative campaign
-   Production multiplayer
-   Persistent MMO backend
-   Full cinematic facial performance capture
-   Mandatory LLM-driven NPCs
-   Commercial distribution infrastructure

## 6. Success definition

The project succeeds as an engineering POC when it demonstrates a
playable, visually compelling, streamed open-world slice in a browser,
with a documented and measurable C++ engine architecture.

M0 is a prerequisite, not the final POC.
