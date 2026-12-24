# Towards a photorealistic look

Direction, chosen on 24 December 2026: photorealistic, using free libraries only.

## Where it stands

Step 0 is done: lighting, contact shading, haze, bloom and computed surface patterns ([ADR-024](adr/024-light-effects-and-surface-patterns.md)). Before and after, from the same camera positions:

![Town and prairie](evidence/visuals/before-after-town-and-prairie.jpg)
![Canyon and woodland](evidence/visuals/before-after-canyon-and-woodland.jpg)

It is still clearly stylised. People look like mannequins, trees are simple shapes and nothing uses a photograph.

## Ranked plan

| Rank | Step | Why here | Main cost |
| --- | --- | --- | --- |
| 1 | Scanned materials for ground, wood, roofs, rock and bark | Covers most of every frame | The renderer must learn to load images, build mipmaps and compress them |
| 2 | People: realistic bodies, clothes and recorded movement | The mannequins are the first thing a viewer notices | Model loading, skinned meshes and animation blending |
| 3 | Real plants: leaf and grass images on simple shapes | Trees and grass fill the countryside | Preparing light versions; most library trees are far too heavy |
| 4 | Lighting from a photographed sky, and temporal anti-aliasing | Ties scanned surfaces together and stops shimmer | Graphics time |
| 5 | Horse with a real gait | On screen for most of the game | Finding one that is both free and good |
| 6 | Town buildings rebuilt with modelled trim, doors and interiors behind glass | Flat boxes show once the wood looks real | Modelling time |

Finish the town and the road out of it first, then widen.

## Free sources checked

Players can download every file a browser game uses, so a licence must allow that.

| Source | Licence | Use |
| --- | --- | --- |
| [Poly Haven](https://polyhaven.com/license) | CC0: any use, no credit needed | Materials, rocks, shrubs, crates, barrels, skies |
| [MakeHuman](https://en.wikipedia.org/wiki/MakeHuman) | Exports from an official build are reported as CC0; confirm before use | Bodies |
| [Cinevva animations](https://app.cinevva.com/tools/animations) | Listed as CC0; confirm before use | Human movement |
| [Mixamo](https://helpx.adobe.com/en/creative-cloud/faq/mixamo-faq.html) | Royalty free in games, but raw files may not be passed on | Avoid unless Adobe's terms clearly cover browser games |
| [WildMesh horse demo](https://sketchfab.com/3d-models/horse-realistic-3d-model-demo-free-65d6a70a6721495f938c93e80a5998e4) | Listed as CC BY: credit required; confirm before use | The only free, realistic, animated horse found so far |

Poly Haven's pine and fir trees are 464 to 913 MB each at the smallest size, and the pine has 17 million polygons. They can only be used as a source for much lighter versions.

## Limits

- Free libraries cover places well and people poorly. Characters and the horse will stay furthest from the target.
- Every megabyte is downloaded before play. Aim for under 60 MB in total.
- The frame budget is 16.7 ms. About 5 ms of graphics time is left in the heaviest scene tested.
