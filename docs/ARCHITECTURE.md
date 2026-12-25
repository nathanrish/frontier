# Code layout

The rules come from the handover's [module contracts](handover/03_MODULE_CONTRACTS.md). Each public header documents its own ownership, threading and failure behaviour.

| Module | Folder | Owns |
| --- | --- | --- |
| `frontier_core` | `engine/core` | Errors, logging, clocks, allocators, handles, configuration, maths types |
| `frontier_jobs` | `engine/jobs` | Worker threads and job scheduling |
| `frontier_platform` | `engine/platform` | Platform and input interfaces |
| `frontier_graphics` | `engine/graphics` | Rendering interface (RHI), renderer, camera, shaders, null device |
| `frontier_world` | `engine/world` | Streaming of square cells around a focus point |
| `frontier_ecs` | `engine/ecs` | Entities and components. The only module that includes EnTT |
| `frontier_physics` | `engine/physics` | Collision, bodies and characters. The only module that includes Jolt |
| `frontier_runtime` | `engine/runtime` | Engine lifecycle, frame loop, telemetry |
| `frontier_webgpu` | `engine/webgpu` | WebGPU device. The only module that includes `webgpu.h` |
| `frontier_browser` | `engine/browser` | Browser events, canvas and memory through Emscripten |
| `frontier_native` | `engine/native` | Windowless native platform |
| `frontier_gameplay` | `gameplay` | Game code |
| Entry points | `apps/browser`, `apps/native` | Put the pieces together |
| Page | `web` | HTML, on-screen text, sound and save storage |

## Game code

`Game` in `gameplay` implements the engine's application interface and connects these parts:

| File | Role |
| --- | --- |
| `terrain`, `vegetation`, `sky` | The land, what grows on it, and the light |
| `settlement` | Buildings of Dry Creek, the wagon, and where things start |
| `collision` | Solid ground and props near the player and the horse |
| `player` | Walking, jumping, swimming, and the follow camera. The horse uses it too |
| `creatures` | Animals and townsfolk |
| `climate`, `weather`, `quest`, `save` | Temperature by place and time, weather changes, the story, and the saved game |
| `gunfight`, `gang`, `wreckage`, `effects` | A fight: who shoots, what breaks and explodes, smoke and dust |
| `high_camp`, `avalanche`, `game_hunt` | The second story: the trail and the old mine, the snow slope, and how it plays |
| `railway`, `train`, `railway_models`, `game_train` | The third story: the line through the desert and its gorge, the moving cars, their meshes, and how it plays |
| `models`, `rigs` | Generated shapes, and posing them into people and animals |
| `figure` | A plain jointed figure that tests skeletons, shown with `figures=1` |

## A frame

1. The browser calls `Engine::Tick`.
2. The engine checks the GPU device. If it was lost, the engine builds a new device and renderer while the simulation state stays as it is.
3. Input is sampled once, and the application's per-frame update runs.
4. Fixed 60 Hz simulation steps run. Independent work goes to the job system.
5. The application fills a `RenderScene`, blending the last two steps.
6. The renderer records and submits it. The browser presents when the callback returns.

## Threads

The main thread owns the platform, the GPU device and all engine state. Workers run only jobs, and a job may not call the GPU or the browser. Jobs that span frames, such as building terrain, go to a background queue that never delays a frame.
