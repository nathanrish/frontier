# ADR-027: Realistic people from MakeHuman and recorded movement

**Status:** accepted

## Context

People were mannequins made of rigid parts. The direction is photorealistic, with free libraries only, and players can download every file. [ADR-026](026-skeletons-and-skinning.md) already bends meshes on the GPU.

## Decision

- **A small cast.** Six people are prepared ahead of time: the rider, the marshal, two men and two women. Townsfolk share the last four, and each gets a different height and shade of cloth.
- **Sources.** Bodies, hair and clothes come from MakeHuman (CC0). Movement comes from the CMU motion database, which needs a credit. [assets](../../assets/README.md) lists both.
- **Prepared offline.** A script fits clothes to each body, removes hidden skin, paints dust and wear, and cuts the mesh to about 13,000 triangles, with a version of about 3,000 for people more than 22 m away.
- **Images.** People use nine more layers of the existing image arrays, so all surfaces still share one set of bindings. A mesh corner names its layer, how far the cloth can be dyed, and whether it is skin.
- **Skin.** Light wraps slightly past the edge of the shade, more in red than in blue. This costs a few instructions and no extra pass.
- **Movement.** Clips hold only joint turns and the height of the hips, so one set fits every body.
- **Actions.** Aiming, firing, reloading, crouching, being hit and giving up are worked out on top of the recorded movement. Arms and legs bend to reach a place, so a revolver points exactly where it is aimed and feet stay down. A falling body takes its limbs from the physics.
- **Fallback.** The mannequins stay in the code. They show until the files have arrived, and when they cannot be used.

## Consequences

- The game downloads about 4 MB more, and uses about 63 MB more graphics memory.
- In town, people cost 0.3 to 0.6 ms of graphics time more than plain figures in Chrome on the development laptop.
- Faces do not move yet: no blinking and no speech.
- Skirts follow the legs through skin weights. They do not swing.
