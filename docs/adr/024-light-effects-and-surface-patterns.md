# ADR-024: Light effects and computed surface patterns

Status: accepted

## Context

The first version lit bare, flat-coloured shapes. Nothing sat firmly on the ground, shaded walls went black, and wood, stone and leaves all looked like the same plastic.

## Decision

- **Light effects.** After the scene pass, a half-size pass works out contact shading from the depth buffer and sunlight scattered by hazy air from the shadow maps. A blur that respects depth edges cleans it up, and a full-size pass adds it to the scene. Bloom follows, in five steps down and four up.
- **Surface patterns.** Each vertex carries a kind of surface (wood, shingle, stone, leaf, cloth, hide, glass, bark) in the spare byte of its normal. The shader computes a pattern, a small relief and a roughness from it. There are no image files.
- **Lighting.** Surfaces have roughness and a sun highlight, reflect a simple sky, and receive sunlight bounced off the ground.
- **Shapes.** Trees and shrubs near the camera have separate leaves or boughs, grass is thicker, and rounded parts are smooth-shaded. The widest shadow cascade uses the simple tree shapes.
- **Quality tiers.** The low tier has neither light effects nor patterns. Other tiers show patterns out to 30, 60 or 90 metres.

## Consequences

- At high quality and 1280 x 720 on the development laptop, graphics time is typically 5 to 11 ms a frame, up from 3 to 7 ms. Occasional readings reach 15 to 26 ms.
- Patterns fade with distance because computed detail has no mipmaps and would shimmer.
- Patterns are a stopgap. [ADR-025](025-scanned-materials-and-models.md) adds scanned materials; the patterns remain for surfaces without a scan and while the scans load.
