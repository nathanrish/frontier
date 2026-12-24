# ADR-032: A character of one's own

**Status:** accepted

## Context

The player chooses their character's ethnicity, body style, age, gender and clothing, and sees each change at once. Preparing every combination ahead of time, as [ADR-027](027-realistic-people.md) does for six people, would take thousands of files.

## Decision

- **One body that changes shape.** MakeHuman describes people as sums of 56 weighted shapes. [pack_player.py](../../tools/pack_player.py) reduces them to 20 combined changes, which stay within about 7 mm of the original. Seven more, made by the script, move jaw, chin, cheekbones, nose, lips and brow.
- **Everything follows the body.** Each corner of every outfit, hairstyle, beard and hat stores how those changes move it. The game adds them up and sends one new mesh to the GPU. The skeleton changes in the same way, so walking, riding, aiming and falling need no special cases.
- **Range.** Height covers 40% of MakeHuman's range, whose ends are 1.15 and 2.5 m. Weight goes up to 1.65 times its heaviest shape, which is only stout.
- **Colours are mixed in the page.** Images hold light and shade only. The image worker puts skin tone, hair colour and dyes in. This takes two of the image layers, one more than before.
- **No choice rules out another.** Every gender can wear every outfit, hairstyle and beard. Every ethnicity can have every skin tone.
- **Ethnicity is a starting point, not a mould.** Each one names a mix of features and how widely people vary around it. Choosing it again, or asking for another face, gives a different person. Skin tone, hair and every slider stay free.
- **Adults only.** Age runs from 20 to 80 years.
- **Its own place in storage.** The character is stored beside the saved game, not in it. Older saves load as before, and the character survives starting over. Stored values that make no sense fall back to the usual ones.
- **Not in a fight.** The creator opens from the title card or with C, but not while fighting, falling, swimming or talking.

## Consequences

- MakeHuman has only three sets of facial features: African, Asian and European. The other ethnicities are mixes of these, and cannot show everything that makes a face typical of a place.
- A player downloads about 2.4 MB for their own character. Each new piece they try adds 0.1 to 1 MB.
- Skin photographs change at 36 and 58 years. The shape of the body changes smoothly.
- The player has no light version for afar, because the camera stays close.
