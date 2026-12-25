# ADR-035: A train to stand on

**Status:** accepted. Extends the fights of [ADR-030](030-gunfight-and-tumbling-bodies.md) and the story of [ADR-034](034-a-second-story.md).

**Context**

Both earlier fights happen on ground that stays where it is. The third mission takes place on a train that moves through a dust storm, with the player, the guards, crates and powder barrels on top of it. It also has to follow from what became of Cole and Tully.

**Decision**

- The railway is a set of pure functions of position, like the road. The terrain is levelled beside it and cut by a dry gorge, so the ground, the plants and the track always agree. The line never turns back on itself, which keeps the lookup simple.
- Each car is a kinematic body that follows the rails from bogie to bogie. Physics carries whatever stands on it. The player is not attached to the train.
- A person has a speed of their own and the speed of what carries them. In the air they keep the second one, so a jump on a moving roof lands where it should. If it differs by more than 6 m/s from the ground they land on, they fall.
- The horse runs along beside the train and can be mounted again after a fall. The train is slower than a gallop on purpose.
- Gusts push on the roofs, but never during a jump.
- The bridge is made of the same loose timbers as the lookout tower. When it is gone, each car becomes an ordinary body as it passes the edge.
- The train and the bridge follow from the stage of the story, so neither is saved. Saved games have version 5, with what became of Hollis Vane. Versions 1 to 4 still load.
- What the player did before decides who is on board: Tully guards the train if he was left in the storm, two guards stay away if he was arrested and talked, and Cole rides along if he is alive and was caught or let go.

**Consequences**

- The camera now also avoids the train, which has bodies that move but cannot be pushed.
- Whoever stands on the train while its car goes over the edge has to start the chase again.
- The train cannot run backwards or on another line.
