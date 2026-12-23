# Roadmap

The handover defines M0 and describes success as "a playable, visually compelling, streamed open-world slice in a browser". It mentions M1 but defines nothing after M0. The milestones below fill that gap. They follow the handover's subsystem list and take the riskiest unknowns first.

| Milestone | Goal | Done when | Status |
| --- | --- | --- | --- |
| **M0** Execution path | C++ to WASM to WebGPU, with the engine foundation | All 12 handover criteria pass | Passing locally; CI evidence pending |
| **M1** World | Streamed procedural terrain, sky, sun shadows, instanced vegetation, adaptive quality | The player can fly across several kilometres while chunks load and unload in the background, with bounded memory | Passing locally in Firefox and Chrome |
| **M2** Physics and character | Jolt Physics on WASM, entity system, third-person character on the terrain | The character walks, runs, jumps and collides in both browsers | In progress |
| **M3** Living world | Time of day, weather, a hand-placed settlement, wildlife, townsfolk, a horse to ride | Creatures and people act on their own, and the horse can be ridden | Planned |
| **M4** Playable slice | Interaction, a short objective, sound, saving, on-screen guidance | A new player can start, finish the objective, leave, and come back to their progress | Planned |

Only one milestone is in progress at a time, and a milestone is done only when its tests pass in both Firefox and Chrome.
