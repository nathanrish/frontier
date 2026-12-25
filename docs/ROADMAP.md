# Roadmap

The handover defines M0 and describes success as "a playable, visually compelling, streamed open-world slice in a browser". It mentions M1 but defines nothing after M0. The milestones below fill that gap. They follow the handover's subsystem list and take the riskiest unknowns first.

| Milestone | Goal | Done when | Status |
| --- | --- | --- | --- |
| **M0** Execution path | C++ to WASM to WebGPU, with the engine foundation | All 12 handover criteria pass | Done, see [M0 acceptance](M0_ACCEPTANCE.md) |
| **M1** World | Streamed procedural terrain, sky, sun shadows, instanced vegetation, adaptive quality | The player can fly across several kilometres while chunks load and unload in the background, with bounded memory | Done |
| **M2** Physics and character | Jolt Physics on WASM, entity system, third-person character on the terrain | The character walks, runs, jumps and collides in both browsers | Done |
| **M3** Living world | Time of day, weather, a hand-placed settlement, wildlife, townsfolk, a horse to ride | Creatures and people act on their own, and the horse can be ridden | Done |
| **M4** Playable slice | Interaction, a short objective, sound, saving, on-screen guidance | A new player can start, finish the objective, leave, and come back to their progress | Done |
| **M5** Ambush at the ford | Gunfight on foot and horseback, tumbling bodies, dynamite, a chase, and a choice that changes the ending | The mission can be won and lost in both browsers | Done |
| **M6** Extreme weather | Temperature by place, hour and day; snow, heat, dust storms, blizzards and lightning that act on the player and on loose things | Every kind can be met or picked in both browsers, and the ambush can still be won | Done |
| **M7** The hunt | A second mission that follows from the choice at the ford: tracks in a blizzard, a camp to surprise, an avalanche to set off, and a second choice | It can be finished after each ending of the first mission, also from an older saved game | Done |
| **M8** The last train | A third mission in the desert: a chase on horseback in a dust storm, a fight on a moving train, a brake to reach before a mined bridge, and a third choice | It can be finished after every ending of the first two missions; being too late wrecks the train and starts the chase again | Done |

A milestone counts as done when its tests pass in both Firefox and Chrome. The tests play the whole story by key press, natively and in both browsers. In the browsers they move the player between places instead of riding the whole way.

Screenshots: [riding out](evidence/slice/chrome-riding.jpg), [sunset](evidence/slice/firefox-sunset.jpg), [night](evidence/slice/firefox-night.jpg), [storm at the wagon](evidence/slice/chrome-storm.jpg).

## Not done

- No person has playtested it yet. Pacing, camera feel and sound have been judged only by tests and screenshots.
- The look is still stylised. The plan for photorealism is in [VISUALS.md](VISUALS.md).
- Speed is measured on one laptop with an integrated Intel GPU, where it holds 60 frames a second at 1280 x 720.
- There are no building interiors, and no controller or touch input. See [ADR-022](adr/022-game-content.md).
- The native build does not draw. See [ADR-017](adr/017-native-build-does-not-render.md).
- Hosting has not been chosen. Any host must send the two headers described in [BUILD.md](BUILD.md).
