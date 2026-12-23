# ADR-021: Jolt Physics and EnTT behind narrow interfaces

**Status:** accepted, M2

**Decision**

- `PhysicsWorld` wraps Jolt and `EntityWorld` wraps EnTT. No other module includes either library.
- Characters use Jolt's virtual character: a capsule moved by code, not a rigid body. The horse uses the same class with other settings.
- The ground near the player and the horse is a set of height fields, streamed separately from the visible terrain but sampled from the same `TerrainField`.
- Gravity is 18 m/s², about twice the real value. Jumps at real gravity feel slow with a third-person camera.
- Physics runs on the main thread. The scene has fewer than a hundred moving bodies, so threads would cost more than they save.

**Consequences**

- Either library can be replaced without touching game code.
- The simulation holds the player still while the ground beneath them loads, instead of letting them fall.
- Trees, rocks and buildings are solid. Townsfolk and animals push the player aside as circles, and are not physics bodies.
