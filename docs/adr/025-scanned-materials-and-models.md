# ADR-025: Scanned materials and models

**Status:** accepted. Replaces "all art is generated in code" in [ADR-020](020-renderer-structure.md).

## Context

The chosen direction is photorealistic, using free libraries. Computed patterns ([ADR-024](024-light-effects-and-surface-patterns.md)) cannot reach it.

## Decision

- **Source.** Thirteen Poly Haven sets, all CC0, because players can download every file a browser game uses. [assets/README.md](../../assets/README.md) lists them.
- **Packing.** A script shrinks 40 MB of downloads to 5 MB, and its results are committed. A normal build needs neither the originals nor Python image libraries.
- **Two image arrays.** Every surface is one layer of a colour array and a detail array, so all objects still share one pipeline and one set of bindings.
- **Colour.** The shader divides each scan by its average colour and multiplies by the game's own colour. Painted houses keep their paint, and scanned surfaces match distant ones that have no scan.
- **Loading.** A web worker decodes the images and builds the smaller copies. The game starts at once on computed patterns and switches when every layer has arrived. If anything fails, or with `scans=0`, it stays on the patterns.
- **Plants.** Leaves and grass are images on flat cards, cut out by transparency, and they cast shadows in their own shape. Trees have three levels of detail: full cards, fewer cards, and the simple solid shape, which [ADR-029](029-pictures-of-distant-trees.md) replaces with a picture.
- **Props in blocks.** Trees, rocks and shrubs are drawn in 32 m blocks instead of 128 m chunks, so detail follows the camera closely. Statics are drawn nearest first, so hidden surfaces are not shaded.

## Consequences

- The images take about 91 MB of graphics memory because they are not compressed. Compressed formats (BC, ASTC) are the next step if more scans are added.
- At low quality, only the ground, plants, crates, barrels and boulders use scans. The adaptive quality setting still lowers resolution when a scene is too slow.
- Dense forest seen from inside is the most expensive view.
- A browser that adds noise to canvas reads, as some privacy settings do, would damage the images. The worker checks for this and leaves the scans off.
