# ADR-022: One town, one errand, no combat

**Status:** accepted, M3 and M4. Combat has since been added, see [ADR-030](030-gunfight-and-tumbling-bodies.md)

**Decision**

- The slice is one complete loop: meet the marshal, ride out, collect the lost mail, bring it home.
- There is no combat, no weapons and no building interiors. Each would need animation, AI and interface work comparable to everything else in the slice.
- People, animals and buildings are assembled from simple generated shapes, and move by code instead of recorded animation.
- The game reports what is happening as data (`StatusJson`, `SoundState`). It never talks to the page directly, so the whole story also runs, and is tested, without a browser.

**Consequences**

- A native test plays the story from start to end with key presses, in a few seconds.
- Doors are decoration. Townsfolk disappear through them at night.
