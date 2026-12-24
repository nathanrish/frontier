# FRONTIER

An open-world game engine and proof of concept, written in C++23 and run in the browser through WebAssembly and WebGPU. It is inspired by immersive open-world western games and contains no content from other games. Its scanned materials come from Poly Haven, its people from MakeHuman and their recorded movement from the CMU motion database, all listed in [assets](assets/README.md).

![Riding out from Dry Creek](docs/evidence/slice/chrome-riding.jpg)

- **Where the project stands and what comes next:** [docs/ROADMAP.md](docs/ROADMAP.md)
- **Build, test and run:** [docs/BUILD.md](docs/BUILD.md)
- **Code layout and module rules:** [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- **Decisions made during the build:** [docs/adr](docs/adr)
- **Original plan:** [docs/handover](docs/handover/README.md)

## Quick start on Windows

You need Git, Python 3.11 or later, Node 20 or later, and Visual Studio 2022 Build Tools with the C++ workload. Everything else is pinned and downloaded into `.toolchain/`.

```powershell
python tools/setup_toolchain.py
.\tools\build.ps1 wasm-release
node tools/serve.mjs
```

Then open <http://localhost:8080> in Firefox or Chrome.

## Playing

Dry Creek's mail wagon never arrived. Talk to the marshal, ride out, and bring the letters home. It takes a few minutes, and progress is saved in the browser.

| Key | Action |
| --- | --- |
| W A S D, mouse | Move, look around |
| Shift | Run or gallop |
| Space | Jump |
| E | Talk, pick up, mount, dismount |
| H | Whistle for the horse |
| Right mouse or Q | Aim |
| Left mouse or F | Shoot |
| R | Reload |
| G | Throw dynamite |
| M | Sound on or off |
| Esc | Free the mouse |
