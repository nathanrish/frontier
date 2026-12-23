# 06 --- Browser Deployment Architecture

## 1. Runtime model

The browser shell is minimal. The C++ engine executes as WebAssembly and
accesses browser capabilities through platform bindings.

``` mermaid
flowchart TB
    A[Browser HTML shell] --> B[Minimal bootstrap]
    B --> C[C++ WebAssembly runtime]
    C --> D[FRONTIER platform layer]
    D --> E[WebGPU]
    D --> F[Input / Audio / Storage / Network]
    C --> G[Worker job system]
    H[CDN asset delivery] --> C
```

## 2. Browser APIs

  Capability            Browser mechanism
  --------------------- -----------------------------------------
  Graphics              WebGPU
  Input                 Keyboard, pointer, gamepad APIs
  Audio                 WebAudio
  Background CPU work   Web Workers
  Threaded WASM         Emscripten pthreads / SharedArrayBuffer
  Persistence           IndexedDB through platform adapter
  Networking            Fetch and WebSocket APIs
  Timing                Performance APIs and engine clock

## 3. Threading

Threading requires browser support and cross-origin isolation. Configure
appropriate response headers:

``` http
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

Ensure cross-origin resources comply with the embedding policy.

The main browser thread coordinates lifecycle and presentation. Workers
perform approved CPU jobs. Do not assume a worker can freely own or
present a browser graphics surface.

## 4. WebGPU

Use browser WebGPU bindings from the selected Emscripten toolchain. The
browser owns the GPU implementation.

Handle: - Adapter request failure - Device request failure - Unsupported
features - Surface resize - Device loss - Shader/pipeline compilation
errors - Resource creation failure

Do not assume native WebGPU libraries are interchangeable with browser
WebGPU bindings.

## 5. Memory and loading

-   Establish a WASM memory budget.
-   Track heap usage and high-water marks.
-   Stream assets asynchronously.
-   Avoid blocking the frame thread.
-   Use compressed textures and optimised geometry.
-   Release chunk resources deterministically.
-   Handle browser storage quotas.
-   Avoid assuming desktop-scale address space.

## 6. Asset delivery

Use HTTPS and a CDN for immutable, content-hashed assets. A manifest
should map stable asset IDs to content hashes, sizes, formats and
dependencies.

Suggested layout:

``` text
/engine/
/assets/characters/
/assets/environments/
/assets/vegetation/
/assets/textures/
/assets/audio/
/world/chunks/
/world/metadata/
/shaders/
```

Set correct MIME types and caching headers for WASM and asset formats.
Use immutable caching for hashed content and controlled caching for
manifests.

## 7. Browser lifecycle

Handle: - Page visibility changes - Tab suspension - Resize and device
pixel ratio changes - Pointer lock loss - Input focus loss - Audio
context suspension - GPU device loss - Network interruption

The simulation must not advance by an unbounded delta after a suspended
tab resumes.

## 8. Security

-   HTTPS only
-   Content Security Policy
-   Strict origin allowlist
-   Validate asset metadata
-   Treat save data as untrusted
-   No embedded secrets
-   No arbitrary remote code execution
-   No unnecessary browser permissions

## 9. Deployment stages

1.  Local development server
2.  Internal test environment
3.  Browser compatibility environment
4.  Performance test environment
5.  Public POC deployment

Use the same build artefacts across environments where possible.
Environment-specific configuration must not alter engine binaries
unexpectedly.
