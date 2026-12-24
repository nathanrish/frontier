# ADR-030: A gunfight with bodies that really fall

**Status:** accepted. Replaces the "no combat" part of [ADR-022](022-game-content.md).

**Decision**

- The way home leads through an ambush at the ford: three gunmen behind crates, a lookout on a tower, two riders and their leader, Silas Cole. When the others are down he runs, and the player rides him down and decides what becomes of him. The marshal's last scene depends on that choice.
- `Quest` holds the story rules, `Gunfight` everything that shoots and breaks, and `Game` joins the two. The first two know nothing of each other, so each is tested on its own.
- People and horses who fall become jointed Jolt bodies, starting in exactly the pose they were in and with the speed they had. On getting up they blend back. Blasts throw every body in reach, break wood and set off other powder.
- Bullets are rays, tested against the limbs as they are drawn. Standing people are not physics bodies, so a hit is where it looks to be.
- Physics is exaggerated on purpose: speeds after a blast are well above real ones, and time slows for a moment when someone is thrown. Forces and joints stay physical, so it still reads as weight.
- A fight is never saved. Saving during it stores the moment before it began, and falling returns the player there.
- The player's horse is never killed.

**Consequences**

- Riding around the ford is allowed. The marshal then has the original last scene.
- Saves have version 2, with Cole's fate added. Version 1 still loads.
- A native test fights the whole mission by aiming and shooting, and another stands still and loses.
