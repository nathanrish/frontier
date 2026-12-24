# ADR-031: Weather that comes from place and time

**Status:** accepted. Extends the weather of [ADR-022](022-game-content.md).

**Decision**

- One temperature, in `climate`, ties the weather together. It depends on height, desert or green country, the hour, a warm or cold spell that drifts from day to day, and the weather itself. The mountains here are small, so it falls by a degree every 9 m.
- That temperature decides what falls and what is likely: rain or snow, dust storms on hot dry ground, scorching heat by day, blizzards where it is cold.
- Snow lies above one height, the snow line. Falling snow lowers it and warmth raises it, so snow settles from the mountains down and melts back up. The shaders whiten whatever faces up above that line, which needs no new material and no memory of places.
- Weather acts on the player. Wind pushes, snow slows, and heat and cold wear them down until they find water, a fire or milder ground. Health stops falling well short of death.
- Gales roll loose crates and barrels, and lightning throws and breaks what it hits, through the same code as explosions. Both are far stronger than real ones, on purpose, as in [ADR-030](030-gunfight-and-tumbling-bodies.md).
- The player can move on to the next kind of weather at any time with T, whatever the place and hour.

**Consequences**

- During the ambush extreme weather does not start by itself, does not slow the player and does not move the gang's cover, so the fight stays as it was tuned.
- Saves have version 3, with the day added. Older versions still load. The snow line is not saved: it is worked out again from the weather.
- All ground at one height has the same snow, whichever way a slope faces.
