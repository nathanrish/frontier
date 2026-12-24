# ADR-028: A horse shaped and moved by code

**Status:** accepted

## Context

The horse is on screen for most of the game, and was made of rigid parts whose hooves slid over the ground. No free horse that is realistic, light and ready for the web was found. The best candidate is a file of about 600 MB for Blender.

## Decision

- **Shape.** [shape_horse.py](../../tools/shape_horse.py) describes the body as rounded limbs and muscles that melt into each other, then turns that into triangles. Mane and tail are overlapping strips. Saddle, blanket, girth and bridle are laid onto the same shape. Coat, markings and leather are colours on the corners, with the scanned hide and cloth detail on top, so the horse adds no images.
- **File.** `horse.bin` has the layout of `people.bin`, without recorded clips. Both are read by the same checked reader.
- **Movement.** Nothing is recorded. Each hoof follows a path that stands still on the ground while it carries weight, and the joints above bend to reach it. Speed decides between walk, trot and gallop, how long the steps are, and how long each hoof stays down.
- **Fallback.** The horse of rigid parts stays in the code. It shows until the file has arrived, and when it cannot be used.

## Consequences

- The game downloads 0.5 MB more.
- Tests check that hooves stay on the ground, move with it, and never jump between gaits.
- Each hoof reaches for the ground under it, and the body leans with the hill. Tests check this up to 30 degrees and on the real map.
- Mane and reins follow the neck and do not swing.
- A better model can replace the shape without touching the movement, as long as it has the same joints.
