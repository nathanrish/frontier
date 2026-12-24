# ADR-026: Skeletons bend meshes on the GPU

**Status:** accepted

## Context

People are rigid parts posed by formulas. Realistic bodies need one continuous mesh that bends at the joints, and recorded movement instead of formulas.

## Decision

- **Skeleton.** A joint stores its place relative to its parent. The processor works out each pose and hands the renderer one 3x4 matrix per joint.
- **Bending.** The vertex shader blends up to four joints per vertex, for the picture and for shadows. After that, a body is shaded like any other object.
- **Data.** Joint matrices for all bodies go into one storage buffer, rewritten each frame. Each copy of a mesh carries the index of its first row, so people who share a mesh are one draw call. Skin weights are a separate vertex stream, so other meshes do not pay for them.
- **Movement.** A clip holds poses at even intervals. Clips are blended by weight. Walking and running are timed by the length of the step, not by the clock, so they stay in time with each other and with the ground.
- **Test figure.** `figures=1` draws every person as a plain jointed figure made in code. It uses the whole path, with no downloaded files. The normal game does not change yet.

## Consequences

- The frame budget for joints is 1 MB, which is about 1,300 of these figures.
- Blending four joints pinches sharp bends slightly, most visibly at the shoulders.
- Compression and streaming of clips are left until there are enough of them to matter.
