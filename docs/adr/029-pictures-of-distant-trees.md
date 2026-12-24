# ADR-029: Pictures of distant trees

**Status:** accepted

## Context

Trees further away than 120 m were smooth green shapes of about 200 triangles. They stood out in every wide view, and forests looked like toys. Detailed trees at that distance would cost millions of triangles.

## Decision

- **Pictures.** A script renders every detailed tree from eight sides into one image of 128 pixels per side, with colour, cut-out shape and surface direction. How much sky reaches each part of the crown is included in the colour.
- **One card per tree.** The card turns to the viewer and shows the side nearest to the viewing direction. Its outline follows the tree's width at each height, so few see-through pixels are drawn.
- **Shapes.** Oaks come in three shapes and pines in two, each with its own meshes and row of pictures. The place of a tree decides its shape, so adding shapes moves no tree. Shapes only differ in looks: the solid trunk is the same.
- **Lit in the game.** The surface directions in the image let sun, sky and fog work as on near trees, at any hour.
- **Shadows.** The simple solid shape still casts the shadow. The card stands in the middle of that shape, so its own shadow lookup is moved 8 m towards the sun.
- **Same trees.** A small program writes the game's own tree meshes for the script. The pictures must be made again when those meshes or the foliage image change.

## Consequences

- Distant trees need 12 triangles instead of about 200.
- Each further shape adds draw calls, because every shape is drawn separately in each block. The image has room for three more.
- The image arrays have one more layer, which costs 7 MB of graphics memory and a download of about 230 KB.
- The card always stands upright. Seen from high above, a tree would look flat, which the player cannot do today.
- The shown side switches in steps of 45 degrees. At this distance the change is small.
