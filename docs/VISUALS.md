# Towards a photorealistic look

Direction, chosen on 24 December 2026: photorealistic, using free libraries only.

## Where it stands

Four steps are done:

- **Step 0:** lighting, contact shading, haze, bloom and computed surface patterns ([ADR-024](adr/024-light-effects-and-surface-patterns.md)). Images: [town and prairie](evidence/visuals/before-after-town-and-prairie.jpg), [canyon and woodland](evidence/visuals/before-after-canyon-and-woodland.jpg).
- **Step 1:** scanned ground, wood, roofs, rock, bark, crates, barrels and boulders, with leaves and grass cut from images ([ADR-025](adr/025-scanned-materials-and-models.md)).
- **Step 2:** six realistic people with clothes, hair and recorded movement ([ADR-027](adr/027-realistic-people.md)).
- **Step 3:** a horse shaped in code, whose hooves stay planted at a walk, trot and gallop ([ADR-028](adr/028-a-horse-shaped-in-code.md)).

Step 1 in Firefox. "Before" is the end of step 0:

![Town and prairie](evidence/visuals/scans-town-and-prairie.jpg)
![Canyon and woodland](evidence/visuals/scans-canyon-and-woodland.jpg)

Since then the mountains have sharp ridges, bare rock, and snow only where it can lie, and oaks have uneven crowns on visible branches. Both are made in code:

![Mountains and oaks](evidence/visuals/mountains-and-oaks.jpg)

Step 2, bottom left in Chrome and the rest in Firefox:

![People](evidence/visuals/people.jpg)

Step 3 in Chrome:

![Horse](evidence/visuals/horse.jpg)

Distant trees in Firefox, before and after:

![Distant trees](evidence/visuals/distant-trees.jpg)

Oaks and pines in several shapes, in Chrome:

![Varied trees](evidence/visuals/varied-trees.jpg)

The player makes their own character ([ADR-032](adr/032-a-character-of-ones-own.md)). These came from the "Surprise me" button:

![Characters](evidence/visuals/characters.jpg)

Oaks come in three shapes and pines in two. Faces do not move yet, deer are still made of rigid parts, and the cacti have no scans.

## Ranked plan

| Rank | Step | Why here | Main cost |
| --- | --- | --- | --- |
| 5 | Lighting from a photographed sky, and temporal anti-aliasing | Ties scanned surfaces together and stops shimmer | Graphics time |
| 6 | Town buildings rebuilt with modelled trim, doors and interiors behind glass | Flat boxes show once the wood looks real | Modelling time |

Finish the town and the road out of it first, then widen.

## Free sources checked

Players can download every file a browser game uses, so a licence must allow that.

| Source | Licence | Use |
| --- | --- | --- |
| [Poly Haven](https://polyhaven.com/license) | CC0: any use, no credit needed | Materials, rocks, shrubs, crates, barrels, skies |
| [MakeHuman](https://github.com/makehumancommunity/mpfb2/blob/master/LICENSE.md) | CC0 for the body and most packs; a few pieces name other licences in their own files | Bodies, clothes, hair |
| [CMU motion database](https://mocap.cs.cmu.edu/) | Free, also in products that are sold; credit requested; not to be sold on its own | Human movement |
| [Mixamo](https://helpx.adobe.com/en/creative-cloud/faq/mixamo-faq.html) | Royalty free in games, but raw files may not be passed on | Avoid unless Adobe's terms clearly cover browser games |
| [WildMesh horse demo](https://sketchfab.com/3d-models/horse-realistic-3d-model-demo-free-65d6a70a6721495f938c93e80a5998e4) | Listed as CC BY: credit required; confirm before use | An animated horse, not used |
| [Horse Rigged All Gaits](https://blendswap.com/blend/28627) | Listed as CC0 | A horse with walk, trot, canter and gallop, about 600 MB, for Blender. Not downloaded |

Poly Haven's pine and fir trees are 464 to 913 MB each at the smallest size, and the pine has 17 million polygons. They can only be used as a source for much lighter versions.

## Limits

- Free libraries cover places well and people poorly. Characters and animals will stay furthest from the target.
- Every megabyte is downloaded before play. Aim for under 60 MB in total.
- The frame budget is 16.7 ms. On the development laptop at high quality and 1280 x 720, typical graphics time is 6 to 12 ms in Firefox and 6 to 15 ms in Chrome, up from 5 to 11 ms before step 1. People add 0.3 to 0.6 ms in town. Prairie and woodland are the heaviest, and Chrome sometimes lowers its resolution there. Later steps need savings first.
