# 03 --- Module Contracts

## 1. Contract rules

Every module must document: 1. Purpose 2. Public interface 3. Input and
output data 4. Ownership and lifetime 5. Threading constraints 6.
Dependencies 7. Failure behaviour 8. Lifecycle 9. Test requirements

Public interfaces use FRONTIER-owned types. Third-party types must not
leak across module boundaries without an approved ADR.

## 2. Module ownership

  -----------------------------------------------------------------------
  Module                  Owns                    Must not own
  ----------------------- ----------------------- -----------------------
  Core                    Runtime, time, memory,  GPU implementation
                          jobs, events            details

  ECS                     Entity/component        Gameplay policy
                          storage facade          

  Graphics                RHI and renderer        Persistent world truth

  Physics                 Physics world and body  Gameplay mission rules
                          mapping                 

  Animation               Skeleton and animation  GPU device lifetime
                          evaluation              

  Assets                  Asset registry and      Gameplay-specific
                          loading state           decisions

  World                   Chunks and persistent   Browser DOM
                          world state             

  Navigation              Navmesh and path        NPC personality
                          queries                 

  AI                      Decision-making and     Renderer internals
                          perception              

  Audio                   Audio graph and         Browser bootstrap
                          playback                

  Platform                OS/browser integration  Game narrative
  -----------------------------------------------------------------------

## 3. Key interfaces

Illustrative signatures; implementation may refine details through ADRs.

``` cpp
struct AssetHandle {
    uint32_t index;
    uint32_t generation;
};

enum class AssetState {
    Unloaded,
    Requested,
    Loading,
    Ready,
    Failed
};

class IAssetManager {
public:
    virtual ~IAssetManager() = default;
    virtual AssetHandle Request(const AssetDescriptor&) = 0;
    virtual AssetState GetState(AssetHandle) const = 0;
    virtual void Release(AssetHandle) = 0;
};
```

``` cpp
struct PhysicsBodyHandle {
    uint32_t index;
    uint32_t generation;
};

class IPhysicsWorld {
public:
    virtual ~IPhysicsWorld() = default;
    virtual PhysicsBodyHandle CreateBody(const BodyDescription&) = 0;
    virtual void DestroyBody(PhysicsBodyHandle) = 0;
    virtual void Step(float fixedDeltaTime) = 0;
    virtual RaycastResult Raycast(const Ray&) = 0;
};
```

``` cpp
class IWorldManager {
public:
    virtual ~IWorldManager() = default;
    virtual void Update(const WorldUpdateContext&) = 0;
    virtual void RequestChunk(ChunkCoordinate) = 0;
    virtual ChunkState GetChunkState(ChunkCoordinate) const = 0;
    virtual void UnloadChunk(ChunkCoordinate) = 0;
};
```

``` cpp
class IRenderer {
public:
    virtual ~IRenderer() = default;
    virtual void BeginFrame() = 0;
    virtual void Submit(const RenderScene&) = 0;
    virtual void Render() = 0;
    virtual void EndFrame() = 0;
};
```

## 4. Handle and lifetime policy

Resource and entity handles should use index plus generation where
appropriate to detect stale references.

Rules: - No dangling raw pointers across asynchronous boundaries. - GPU
resources have explicit creation and destruction ownership. - Chunk
unload must invalidate or release dependent transient resources
safely. - Resource state transitions are observable. - Failed operations
return structured errors or explicit failure states. - Async callbacks
must not capture objects whose lifetime is not guaranteed.

## 5. Threading contract

-   Main/browser thread coordinates browser lifecycle and presentation.
-   Worker threads execute approved CPU jobs.
-   GPU submission follows WebGPU and browser threading rules.
-   ECS writes must be scheduled or synchronised.
-   Asset decoding can run in workers where libraries support it.
-   GPU resource creation must be marshalled to the graphics execution
    context as required.
-   No module may assume arbitrary access to browser APIs from a worker.

## 6. Dependency direction

`Gameplay → Simulation → Engine Interfaces → Platform Implementations`

Lower-level modules must not depend on higher-level gameplay modules.
CMake target dependencies must reflect this direction.

## 7. Error contract

Errors should include: - Stable error category/code - Human-readable
message - Subsystem - Relevant resource/entity identifier -
Recoverability classification - Diagnostic context

Do not silently swallow GPU, asset, physics or platform errors.
