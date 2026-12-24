# Build, test and run

## Toolchain

`python tools/setup_toolchain.py` downloads every tool at the version pinned in [toolchain.json](../toolchain.json) into `.toolchain/`. Nothing is installed system-wide. The first run downloads about 1 GB.

| Tool | Version | Used for |
| --- | --- | --- |
| Emscripten SDK | 7.0.5 | Browser build |
| emdawnwebgpu | v20261105.214757 | WebGPU bindings (`webgpu.h`) |
| LLVM / Clang | 23.1.7 | Native build on Windows, clang-format, clang-tidy |
| CMake, Ninja | 4.5.1, 1.13.2 | Build |
| vcpkg | 2026.10.16 | C++ libraries, pinned by `builtin-baseline` in [vcpkg.json](../vcpkg.json) |

Native Windows builds also need the MSVC headers and libraries from Visual Studio 2022 Build Tools. On Linux, install `clang-23` from apt.llvm.org.

## Presets

Build one with `.\tools\build.ps1 <preset>`, adding `-Test` to run its tests.

| Preset | Purpose |
| --- | --- |
| `wasm-debug`, `wasm-release` | Browser build, written to `build/<preset>/dist` |
| `native-debug`, `native-release`, `native-relwithdebinfo` | Windows build and unit tests |
| `native-sanitizer` | Windows, AddressSanitizer and UndefinedBehaviorSanitizer |
| `linux-debug`, `linux-tsan` | Linux build; the second uses ThreadSanitizer |

## Run in a browser

```powershell
node tools/serve.mjs build/wasm-release/dist 8080
```

Use this server, not a generic one. WASM threads need `SharedArrayBuffer`, which browsers allow only on a cross-origin isolated page, so any host must send:

```http
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

## Settings

Settings go in the URL, for example `?hour=21&weather=storm`. The most useful:

| Setting | Values |
| --- | --- |
| `quality` | `auto` (default), `low`, `medium`, `high`, `ultra` |
| `hour`, `day-minutes` | Time of day at the start; real minutes per game day, where 0 stops the clock |
| `weather` | `auto` (default), `clear`, `cloudy`, `rain`, `storm`, `fog`, `heat`, `dust`, `blizzard` |
| `camera` | `follow` (default), or `fly` for a free camera without the game |
| `fresh=1` | Ignore the saved game |
| `figures=1` | Draw people as plain jointed figures, to test skeletons |
| `scans=0` | Leave out the scanned images and use computed patterns |
| `hud=1` | Show performance figures. F3 switches them while playing |

The full list is in [config.h](../engine/core/include/frontier/core/config.h).

`globalThis.frontier` in the browser console gives `telemetry()`, `status()` and `setPlayer(x, z)`, which moves the player.

## Scanned images and models

The files in [assets](../assets/README.md) are ready to use and are copied into the browser build. Run `tools/pack_assets.py` only to change them.

## Browser tests

```powershell
cd tests/browser
npm install
npx playwright install firefox
npx playwright test
```

This drives the installed Google Chrome and Playwright's Firefox against `build/wasm-release/dist`. Firefox opens a real window, because it has no WebGPU adapter in headless mode. Leave that window open: Firefox nearly stops drawing while it is minimised, and tests then time out. Set `FRONTIER_DIST` to test another build.

`FRONTIER_SOFTWARE_GPU=1` runs the tests in Chrome without a GPU, as CI does.

To take screenshots, start in `tests/browser` and give camera positions (`x,y,z,yaw,pitch`) or steps to play:

```powershell
node shot.mjs chrome town "camera=fly&hour=10" -75,3,0,-1.57,-0.05
```

## Emscripten flags

| Flag | Why |
| --- | --- |
| `--use-port=…emdawnwebgpu.port.py` | WebGPU bindings from the pinned Dawn package |
| `-pthread`, `PTHREAD_POOL_SIZE` | Job system workers. The pool is created before `main`, because the main thread cannot wait for a worker to start |
| `MODULARIZE`, `EXPORT_ES6`, `EXPORT_NAME` | The runtime loads as an ES module and adds no globals |
| `ENVIRONMENT=web,worker` | Leaves out Node and shell support code |
| `FILESYSTEM=0` | No emulated file system; smaller output |
| `INITIAL_MEMORY=64MB`, `MAXIMUM_MEMORY=1GB`, `ALLOW_MEMORY_GROWTH` | Memory budget. Firefox rejects WebGPU uploads from heaps above 2 GB, so the ceiling must stay below that |
| `-Wno-pthreads-mem-growth` | Silences a warning about slower JavaScript heap access when memory can grow. Hot code is in WASM and is not affected |
| `STACK_SIZE=1MB` | The default 64 KB is too small for engine code |
| `EXIT_RUNTIME=0` | The runtime stays alive after `main` returns, because the browser drives the frame loop |
| `ASSERTIONS=2`, `STACK_OVERFLOW_CHECK=2`, `-gsource-map` | Debug only |
| `--closure=1` | Release only; shrinks the JavaScript glue |

The browser build disables C++ exceptions and RTTI. Errors are returned as `frontier::Result`.
