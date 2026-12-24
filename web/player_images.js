// Mixes the two images of the player's body from pictures of light and shade, and the colours the
// player chose. Runs in the image worker. The areas match tools/pack_player.py.
const SIZE = 1024;
const CLOTH = [0, 0, 768, 800];
const HAT = [0, 800, 512, 224];
const SCARF = [512, 800, 256, 224];
const BODY_SKIN = [768, 0, 256, 1024];
const FACE = [0, 0, 768, 1024];
const HAIR = [768, 0, 256, 704];
const BEARD = [768, 704, 256, 320];
const EYES = [476, 0, 153, 1024];

const BRASS = [0.34, 0.24, 0.12];
const DUST = [0.27, 0.185, 0.115];
const CREAM = [0.42, 0.36, 0.28];
const EYE = 1;
const LASH = 2;

/** `read(path, width, height)` gives pixels, and `tables` how light and stored values relate. */
export function createPlayerImages(read, { toLinear, toSrgb }) {
  const encode = (light) => toSrgb[Math.min(4096, Math.max(0, Math.round(light * 4096)))];
  const picture = (name, [, , width, height]) => read(`player/${name}.jpg`, width, height);
  const marksOf = (name, [, , width, height]) => read(`player/${name}-marks.png`, width, height);

  /** Paints one area: red is light, green the share of the second colour, `colors` one per region. */
  function dye(out, [left, top, width, height], shade, marks, colors, second, lit = false) {
    for (let y = 0; y < height; ++y) {
      for (let x = 0; x < width; ++x) {
        const from = (y * width + x) * 4;
        const to = ((top + y) * SIZE + left + x) * 4;
        const light = (shade[from] / 255) ** 2 * 2.6;
        const share = shade[from + 1] / 255;
        const color = colors[marks ? Math.round(marks[from + 1] / 50) : 0] ?? BRASS;
        for (let k = 0; k < 3; ++k) {
          out[to + k] = encode(light * color[k] * (1 - share) + share * second[k] * (lit ? light : 1));
        }
        out[to + 3] = marks ? marks[from] : 255;
      }
    }
  }

  /** The skin of the whole body, face first, in a tone. */
  const skinOf = (look) => read(`player/skin${look.skin}-shade.jpg`, SIZE, SIZE);

  async function bodyColor(look) {
    const [shade, marks, hat, scarf, skin] = await Promise.all([
      picture(`outfit${look.outfit}-shade`, CLOTH), marksOf(`outfit${look.outfit}`, CLOTH),
      look.hat === null ? null : picture(`hat${look.hat}-shade`, HAT),
      look.neck ? picture('scarf0-shade', SCARF) : null, skinOf(look)]);
    const out = new Uint8ClampedArray(SIZE * SIZE * 4).fill(255);
    dye(out, CLOTH, shade, marks, [look.top, look.bottom, look.vest, look.shoes, BRASS], DUST);
    if (hat) dye(out, HAT, hat, null, [look.hatColor], DUST);
    if (scarf) dye(out, SCARF, scarf, null, [look.neckColor], CREAM, true);
    const [left, , width, height] = BODY_SKIN;
    for (let y = 0; y < height; ++y) {
      for (let x = left; x < left + width; ++x) {
        const at = (y * SIZE + x) * 4;
        for (let k = 0; k < 3; ++k) out[at + k] = encode(toLinear[skin[at + k]] * 2.5 * look.tone[k]);
      }
    }
    return out;
  }

  async function headColor(look) {
    const [skin, marks, brows, growth, eyes, hair, hairMarks, beard, beardMarks] = await Promise.all([
      skinOf(look), marksOf('face', FACE), read('player/brows.png', FACE[2], FACE[3]),
      picture('face-hair', FACE), read('player/eyes.jpg', EYES[2] * 6, EYES[3]),
      look.hair === null ? null : picture(`hair${look.hair}-shade`, HAIR),
      look.hair === null ? null : marksOf(`hair${look.hair}`, HAIR),
      look.beard === null ? null : picture(`beard${look.beard}-shade`, BEARD),
      look.beard === null ? null : marksOf(`beard${look.beard}`, BEARD)]);
    const out = new Uint8ClampedArray(SIZE * SIZE * 4).fill(255);
    const [, , width, height] = FACE;
    const blood = Math.min(1, look.tone[0] * 2); // A flush shows less on deep skin.
    const flush = [0.10 * blood, 0.24 * blood, 0.26 * blood];
    for (let y = 0; y < height; ++y) {
      for (let x = 0; x < width; ++x) {
        const at = (y * SIZE + x) * 4;
        const from = (y * width + x) * 4;
        const kind = Math.round(marks[from + 1] / 50);
        if (kind === LASH) {
          out.set([3, 2, 2, marks[from]], at);
          continue;
        }
        if (kind === EYE) {
          const eye = (y * EYES[2] * 6 + look.eyes * EYES[2] + x - EYES[0]) * 4;
          out.set(eyes.subarray(eye, eye + 3), at);
          continue;
        }
        const brow = brows[from + look.brow] / 255 * 0.9;
        const stubble = growth[from] / 255 * look.stubble;
        const scalp = growth[from + 1] / 255 * look.cropped;
        const ruddy = growth[from + 2] / 255;
        for (let k = 0; k < 3; ++k) {
          let light = toLinear[skin[at + k]] * 2.5 * look.tone[k] * (1 - ruddy * flush[k]);
          light += (look.hairColor[k] * 0.7 - light) * stubble * 0.6;
          light += (look.hairColor[k] * 0.8 - light) * scalp * 0.85;
          light += (look.hairColor[k] * 0.75 - light) * brow;
          out[at + k] = encode(light);
        }
      }
    }
    if (hair) dye(out, HAIR, hair, hairMarks, [look.hairColor], DUST);
    if (beard) dye(out, BEARD, beard, beardMarks, [look.hairColor], DUST);
    return out;
  }

  /** Copies pieces of relief next to each other, at half the size of the colours. */
  async function detail(pieces) {
    const edge = SIZE / 2;
    const out = new Uint8ClampedArray(edge * edge * 4).fill(255);
    await Promise.all(pieces.map(async ([name, area, column = 0, whole = area[2]]) => {
      const [left, top, width, height] = area.map((v) => v / 2);
      const source = await read(`player/${name}-detail.jpg`, whole / 2, height);
      for (let y = 0; y < height; ++y) {
        const from = (y * whole / 2 + column / 2) * 4;
        out.set(source.subarray(from, from + width * 4), ((top + y) * edge + left) * 4);
      }
    }));
    return out;
  }

  return {
    async body(look) {
      const pieces = [[`outfit${look.outfit}`, CLOTH], [`skin${look.skin}`, BODY_SKIN, FACE[2], SIZE]];
      if (look.hat !== null) pieces.push([`hat${look.hat}`, HAT]);
      if (look.neck) pieces.push(['scarf0', SCARF]);
      const [color, relief] = await Promise.all([bodyColor(look), detail(pieces)]);
      return { color, detail: relief, cutout: false };
    },
    async head(look) {
      const pieces = [[`skin${look.skin}`, FACE, 0, SIZE]];
      if (look.hair !== null) pieces.push([`hair${look.hair}`, HAIR]);
      if (look.beard !== null) pieces.push([`beard${look.beard}`, BEARD]);
      const [color, relief] = await Promise.all([headColor(look), detail(pieces)]);
      return { color, detail: relief, cutout: true };
    },
  };
}
