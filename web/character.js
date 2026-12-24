// Everything the player can choose about their character, and what each choice means for the body
// (PlayerShape in player_body.h) and its images (player_images.js). No choice rules out another.

const rgb = (hex) => [1, 3, 5].map((i) => {
  const s = parseInt(hex.slice(i, i + 2), 16) / 255;
  return s <= 0.04045 ? s / 12.92 : ((s + 0.055) / 1.055) ** 2.4;
});

/**
 * Starting points. Each mixes MakeHuman's three sets of features (African, Asian, European), says
 * how far people vary around that mix, and which skin tones, from 0 to 9, are offered first.
 */
export const ETHNICITIES = [
  { name: 'Black or African', mix: [1, 0, 0], vary: 0.22, tones: [6, 7, 8, 9, 5], photo: 0, hair: [0, 1] },
  { name: 'East Asian', mix: [0, 1, 0], vary: 0.18, tones: [1, 2, 0, 3, 4], photo: 1, hair: [0, 1] },
  { name: 'Southeast Asian', mix: [0.14, 0.78, 0.08], vary: 0.2, tones: [3, 4, 2, 5, 6], photo: 1, hair: [0, 1] },
  { name: 'South Asian', mix: [0.22, 0.18, 0.6], vary: 0.2, tones: [5, 4, 6, 3, 7], photo: 2, hair: [0, 1] },
  { name: 'Middle Eastern or North African', mix: [0.14, 0.06, 0.8], vary: 0.2, tones: [3, 2, 4, 5, 1], photo: 2, hair: [0, 1, 2] },
  { name: 'Indigenous American', mix: [0.06, 0.62, 0.32], vary: 0.2, tones: [4, 3, 5, 6, 2], photo: 1, hair: [0, 1] },
  { name: 'Latino or Hispanic', mix: [0.16, 0.3, 0.54], vary: 0.3, tones: [3, 2, 4, 1, 5, 6], photo: 2, hair: [0, 1, 2] },
  { name: 'Pacific Islander', mix: [0.36, 0.52, 0.12], vary: 0.2, tones: [5, 4, 6, 3, 7], photo: 1, hair: [0, 1] },
  { name: 'White or European', mix: [0, 0, 1], vary: 0.14, tones: [1, 0, 2, 3], photo: 2, hair: [2, 1, 3, 4, 0] },
  { name: 'Mixed', mix: [0.36, 0.3, 0.34], vary: 0.4, tones: [3, 4, 5, 2, 6, 7, 1], photo: 2, hair: [0, 1, 2] },
];

export const GENDERS = [
  { name: 'Woman', sex: 0 }, { name: 'Nonbinary', sex: 0.5 }, { name: 'Man', sex: 1 },
];
export const BUILDS = [
  { name: 'Slim', muscle: -0.35, weight: -0.7 },
  { name: 'Average', muscle: 0, weight: 0 },
  { name: 'Athletic', muscle: 0.7, weight: -0.1 },
  { name: 'Curvy', muscle: -0.1, weight: 0.4 },
  { name: 'Broad', muscle: 0.75, weight: 0.5 },
  { name: 'Heavy', muscle: 0, weight: 0.9 },
];
export const TONES = ['#dfbba6', '#d6a98c', '#d09c79', '#be8861', '#a9734e', '#925f3f', '#7a4c32', '#633c29', '#4d2f22', '#3a251d'];
export const HAIR_COLORS = [
  { name: 'Black', color: '#1d1815' }, { name: 'Dark brown', color: '#34231a' }, { name: 'Brown', color: '#58391f' },
  { name: 'Auburn', color: '#6e2f18' }, { name: 'Blond', color: '#a97f47' }, { name: 'Copper', color: '#8c4b2b' },
  { name: 'Grey', color: '#87827c' }, { name: 'White', color: '#cfc9c0' },
];
/** `piece` is the number of the file, or null for none. */
export const HAIRS = [
  { name: 'Shaved', piece: null }, { name: 'Cropped', piece: null, cropped: 1 },
  { name: 'Short', piece: 1 }, { name: 'Swept', piece: 0 }, { name: 'Parted', piece: 3 }, { name: 'Tidy', piece: 2 },
  { name: 'Afro', piece: 4 }, { name: 'Loose bob', piece: 5 }, { name: 'Straight bob', piece: 6 },
  { name: 'Braid', piece: 7 }, { name: 'Ponytail', piece: 8 }, { name: 'Long', piece: 9 },
];
export const BEARDS = [
  { name: 'None', piece: null, stubble: 0 }, { name: 'Stubble', piece: null, stubble: 0.9 },
  { name: 'Moustache', piece: 0, stubble: 0.35 }, { name: 'Short beard', piece: 1, stubble: 0.7 },
  { name: 'Full beard', piece: 2, stubble: 0.8 },
];
export const BROWS = ['Strong', 'Arched', 'Straight'];
export const EYES = [
  { name: 'Dark brown', color: '#4a2413' }, { name: 'Hazel', color: '#8a5a22' }, { name: 'Green', color: '#4b7040' },
  { name: 'Grey', color: '#8d9696' }, { name: 'Blue', color: '#4a76a0' }, { name: 'Blue green', color: '#5b9a94' },
];
export const OUTFITS = [
  { name: 'Waistcoat', vest: true }, { name: 'Overalls' }, { name: 'Trail jacket' }, { name: 'Work shirt' },
  { name: 'Blouse and long skirt', lower: 'Skirt' }, { name: 'Blouse and riding boots' },
  { name: 'Town suit' }, { name: 'Travelling suit' },
];
export const HATS = [
  { name: 'None', piece: null }, { name: 'Cattleman', piece: 0 }, { name: 'Straw', piece: 1 }, { name: 'Felt', piece: 2 },
];
export const DYES = [
  { name: 'Cream', color: '#cfc4a8' }, { name: 'Sand', color: '#a8906a' }, { name: 'Rust', color: '#8c4326' },
  { name: 'Wine', color: '#5e2126' }, { name: 'Mustard', color: '#a37a2c' }, { name: 'Moss', color: '#55592f' },
  { name: 'Sage', color: '#7c866a' }, { name: 'Denim', color: '#46586f' }, { name: 'Indigo', color: '#2a3148' },
  { name: 'Brown', color: '#573a26' }, { name: 'Slate', color: '#4b4a49' }, { name: 'Black', color: '#262220' },
];
export const FEATURES = ['Jaw', 'Chin', 'Cheekbones', 'Nose width', 'Nose length', 'Lips', 'Brow'];
export const AGES = { low: 20, high: 80 };

/** The rider the game has always had. */
export const DEFAULT = Object.freeze({
  ethnicity: 8, mix: [0, 0, 1], tone: 2, gender: 2, age: 38, muscle: 0.35, weight: -0.1, height: 0.25,
  face: [0, 0, 0, 0, 0, 0, 0], hair: 2, hairColor: 1, beard: 1, brow: 0, eyes: 3,
  outfit: 0, top: 0, bottom: 9, vest: 9, shoes: 9, hat: 1, hatColor: 9, neck: 1, neckColor: 2,
});

const LISTS = {
  ethnicity: ETHNICITIES, tone: TONES, gender: GENDERS, hair: HAIRS, hairColor: HAIR_COLORS, beard: BEARDS,
  brow: BROWS, eyes: EYES, outfit: OUTFITS, top: DYES, bottom: DYES, vest: DYES, shoes: DYES, hat: HATS,
  hatColor: DYES, neck: [0, 1], neckColor: DYES,
};

const within = (value, low, high, otherwise) => (
  typeof value === 'number' && Number.isFinite(value) ? Math.min(high, Math.max(low, value)) : otherwise);

/** A character that can be used, from anything at all. What makes no sense becomes the default. */
export function mend(saved) {
  const from = saved !== null && typeof saved === 'object' ? saved : {};
  const out = { ...DEFAULT };
  for (const [key, list] of Object.entries(LISTS)) {
    if (Number.isInteger(from[key]) && from[key] >= 0 && from[key] < list.length) out[key] = from[key];
  }
  out.age = Math.round(within(from.age, AGES.low, AGES.high, DEFAULT.age));
  for (const key of ['muscle', 'weight', 'height']) out[key] = within(from[key], -1, 1, DEFAULT[key]);
  out.face = DEFAULT.face.map((zero, i) => within(from.face?.[i], -1, 1, zero));
  const mix = DEFAULT.mix.map((_, i) => within(from.mix?.[i], 0, 1, 0));
  out.mix = mix.some((share) => share > 0) ? mix : [...ETHNICITIES[out.ethnicity].mix];
  return out;
}

export function parse(text) {
  try {
    return mend(JSON.parse(text));
  } catch {
    return mend(null);
  }
}

const pick = (list, random) => list[Math.floor(random() * list.length)];

/** Another person with the same background: nobody looks like the average of a group. */
export function anotherFace(character, random = Math.random) {
  const { mix, vary } = ETHNICITIES[character.ethnicity];
  const moved = mix.map((share) => Math.max(0, share + (random() - 0.5) * 2 * vary));
  const total = moved.reduce((sum, share) => sum + share, 0);
  return {
    ...character,
    mix: moved.map((share) => share / total),
    face: FEATURES.map(() => Math.round((random() + random() - 1) * 90) / 100),
  };
}

export function chooseEthnicity(character, ethnicity, random = Math.random) {
  const chosen = { ...character, ethnicity, tone: ETHNICITIES[ethnicity].tones[0] };
  return anotherFace(chosen, random);
}

export function surprise(random = Math.random) {
  const index = (list) => Math.floor(random() * list.length);
  const ethnicity = index(ETHNICITIES);
  const { tones, hair } = ETHNICITIES[ethnicity];
  const gender = index(GENDERS);
  const age = Math.round(AGES.low + random() * (AGES.high - AGES.low));
  const build = pick(BUILDS, random);
  const aged = random() < (age - 40) / 40;
  return mend(anotherFace({
    ethnicity, gender, age,
    tone: pick(tones, random),
    muscle: build.muscle, weight: build.weight, height: Math.round((random() + random() - 1) * 80) / 100,
    hair: index(HAIRS), hairColor: aged ? 6 + index([0, 1]) : pick(hair, random),
    beard: gender === 0 ? 0 : index(BEARDS), brow: index(BROWS),
    eyes: pick(ethnicity === 8 ? [0, 1, 2, 3, 4, 5] : [0, 0, 1], random),
    outfit: index(OUTFITS), top: index(DYES), bottom: index(DYES), vest: index(DYES), shoes: pick([9, 11, 1], random),
    hat: index(HATS), hatColor: pick([1, 9, 10, 11], random), neck: index([0, 1]), neckColor: index(DYES),
  }, random));
}

/** The numbers of PlayerShape, in its order. */
export function shapeOf(character) {
  return new Float32Array([
    GENDERS[character.gender].sex, (character.age - AGES.low) / (AGES.high - AGES.low), ...character.mix,
    character.muscle, character.weight, character.height, ...character.face]);
}

/** What player_images.js needs to mix the images. */
export function lookOf(character) {
  const { photo } = ETHNICITIES[character.ethnicity];
  const age = character.age < 36 ? 0 : character.age < 58 ? 1 : 2;
  const sex = GENDERS[character.gender].sex > 0.5 ? 1 : 0;
  const hair = HAIRS[character.hair];
  const beard = BEARDS[character.beard];
  const dye = (index) => rgb(DYES[index].color);
  return {
    skin: photo * 6 + age * 2 + sex,
    tone: rgb(TONES[character.tone]),
    brow: character.brow, eyes: character.eyes, hairColor: rgb(HAIR_COLORS[character.hairColor].color),
    hair: hair.piece, cropped: hair.cropped ?? (hair.piece === null ? 0 : 0.7), beard: beard.piece, stubble: beard.stubble,
    outfit: character.outfit, top: dye(character.top), bottom: dye(character.bottom), vest: dye(character.vest),
    shoes: dye(character.shoes), hat: HATS[character.hat].piece, hatColor: dye(character.hatColor),
    neck: character.neck === 1, neckColor: dye(character.neckColor),
  };
}

/** The files to wear, in the order of PlayerBody::Slot. Null takes something off. */
export function piecesOf(character) {
  const look = lookOf(character);
  const file = (name, piece) => (piece === null ? null : `player/${name}${piece}.bin`);
  return [file('outfit', look.outfit), 'player/face.bin', file('hair', look.hair), file('beard', look.beard),
    file('hat', look.hat), look.neck ? 'player/scarf0.bin' : null];
}

/** Which images a change touches. */
export function partKeys(character) {
  const { skin, tone, outfit, top, bottom, vest, shoes, hat, hatColor, neck, neckColor, ...head } = lookOf(character);
  return {
    body: JSON.stringify([skin, tone, outfit, top, bottom, vest, shoes, hat, hatColor, neck, neckColor]),
    head: JSON.stringify([skin, tone, head]),
  };
}
