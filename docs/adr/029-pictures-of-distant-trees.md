# ADR-029: Pictures of distant trees

**Status:** accepted

## Context

Trees further away than 120 m were smooth green shapes of about 200 triangles. They stood out in every wide view, and forests looked like toys. Detailed trees at that distance would cost millions of triangles.

## Decision

- **Pictures.** A script renders the detailed oak and pine from eight sides into one image, with colour, cut-out shape and surface direction. How much sky reaches each part of the crown is included in the colour.
- **One card per tree.** The card turns to the viewer and shows the side nearest to the viewing direction. It is an eight-sided outline close to the tree's shape, so few see-through pixels are drawn.
- **Lit in the game.** The surface directions in the image let sun, sky and fog work as on near trees, at any hour.
- **Shadows.** The simple solid shape still casts the shadow. The card stands in the middle of that shape, so its own shadow lookup is moved 8 m towards the sun.
- **Same trees.** A small program writes the game's own tree meshes for the script. The pictures must be made again when those meshes or the foliage image change.

## Consequences

- Distant trees need 6 triangles instead of about 200.
- The image arrays have one more layer, which costs 7 MB of graphics memory and a download of about 270 KB.
- The card always stands upright. Seen from high above, a tree would look flat, which the player cannot do today.
- The shown side switches in steps of 45 degrees. At this distance the change is small.
