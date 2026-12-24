// Downloads and decodes surface images away from the main thread, and makes their smaller copies.
import { createPlayerImages } from './player_images.js';

const COLOR_SIZE = 1024;
const DETAIL_SIZE = 512;
const CUTOUTS = new Set(['foliage', 'grass', 'trees', 'heads0', 'heads1', 'heads2']);
const SEE_THROUGH = new Set([...CUTOUTS, 'person1', 'person2', 'person3', 'person4', 'person5']);

const files = new Map(); // Kept compressed, for when the graphics device has to be rebuilt.

async function fetchFile(path) {
  if (!files.has(path)) {
    const response = await fetch(new URL(`./assets/${path}`, import.meta.url));
    if (!response.ok) throw new Error(`${path}: HTTP ${response.status}`);
    files.set(path, await response.blob());
  }
  return files.get(path);
}

function canvasOf(width, height = width) {
  const canvas = new OffscreenCanvas(width, height);
  return canvas.getContext('2d', { willReadFrequently: true });
}

/** Some privacy settings add noise to pixels read from a canvas, which would ruin the images. */
function checkCanvas() {
  const context = canvasOf(16);
  context.fillStyle = 'rgb(64, 128, 192)';
  context.fillRect(0, 0, 16, 16);
  const { data } = context.getImageData(0, 0, 16, 16);
  for (let i = 0; i < data.length; i += 4) {
    if (data[i] !== 64 || data[i + 1] !== 128 || data[i + 2] !== 192) {
      throw new Error('this browser does not allow exact canvas reads');
    }
  }
}

async function pixels(path, width, height = width) {
  const bitmap = await createImageBitmap(await fetchFile(path),
    { colorSpaceConversion: 'none', premultiplyAlpha: 'none' });
  if (bitmap.width !== width || bitmap.height !== height) throw new Error(`${path}: unexpected size`);
  const context = canvasOf(width, height);
  context.drawImage(bitmap, 0, 0);
  bitmap.close();
  return context.getImageData(0, 0, width, height).data;
}

const toLinear = Float32Array.from({ length: 256 }, (_, i) => {
  const s = i / 255;
  return s <= 0.04045 ? s / 12.92 : ((s + 0.055) / 1.055) ** 2.4;
});
const toSrgb = Uint8Array.from({ length: 4097 }, (_, i) => {
  const l = i / 4096;
  return Math.round(255 * (l <= 0.0031308 ? l * 12.92 : 1.055 * l ** (1 / 2.4) - 0.055));
});

/** Fraction of pixels that stay visible when alpha is multiplied by a factor. */
function coverage(image, factor) {
  let visible = 0;
  for (let i = 3; i < image.length; i += 4) visible += image[i] * factor >= 128 ? 1 : 0;
  return visible / (image.length / 4);
}

/** All sizes from the full image down to one pixel, one after the other. */
function mipChain(full, size, { srgb = false, cutout = false } = {}) {
  let total = 0;
  for (let edge = size; edge >= 1; edge /= 2) total += edge * edge * 4;
  const chain = new Uint8Array(total);
  chain.set(full);
  const wanted = cutout ? coverage(full, 1) : 0;
  let from = 0;
  let to = size * size * 4;
  for (let edge = size / 2; edge >= 1; edge /= 2) {
    const wide = edge * 2;
    for (let y = 0; y < edge; ++y) {
      for (let x = 0; x < edge; ++x) {
        const a = from + (y * 2 * wide + x * 2) * 4;
        const b = a + 4;
        const c = a + wide * 4;
        const d = c + 4;
        const out = to + (y * edge + x) * 4;
        for (let k = 0; k < 3; ++k) {
          chain[out + k] = srgb
            ? toSrgb[Math.round((toLinear[chain[a + k]] + toLinear[chain[b + k]]
              + toLinear[chain[c + k]] + toLinear[chain[d + k]]) * 1024)]
            : (chain[a + k] + chain[b + k] + chain[c + k] + chain[d + k] + 2) >> 2;
        }
        chain[out + 3] = (chain[a + 3] + chain[b + 3] + chain[c + 3] + chain[d + 3] + 2) >> 2;
      }
    }
    from = to;
    to += edge * edge * 4;
  }
  if (cutout) {
    // Averaging makes thin leaves fade away. Strengthen each size until as much stays visible.
    let start = size * size * 4;
    for (let edge = size / 2; edge >= 4; edge /= 2) {
      const level = chain.subarray(start, start + edge * edge * 4);
      let low = 1;
      let high = 8;
      for (let step = 0; step < 8; ++step) {
        const middle = (low + high) / 2;
        if (coverage(level, middle) < wanted) low = middle; else high = middle;
      }
      for (let i = 3; i < level.length; i += 4) level[i] = Math.min(255, level[i] * low);
      start += edge * edge * 4;
    }
  }
  return chain;
}

async function loadLayer(name) {
  const cutout = CUTOUTS.has(name);
  const [color, detail, alpha] = await Promise.all([
    pixels(`materials/${name}-color.jpg`, COLOR_SIZE),
    pixels(`materials/${name}-detail.jpg`, DETAIL_SIZE),
    SEE_THROUGH.has(name) ? pixels(`materials/${name}-alpha.png`, COLOR_SIZE) : null,
  ]);
  if (alpha) for (let i = 0; i < color.length; i += 4) color[i + 3] = alpha[i];
  return {
    color: mipChain(color, COLOR_SIZE, { srgb: true, cutout }),
    detail: mipChain(detail, DETAIL_SIZE),
  };
}

const player = createPlayerImages(pixels, { toLinear, toSrgb });

/** `part` is body or head, and `look` the colours and pieces from web/character.js. */
async function mixPlayer(part, look) {
  const mixed = await player[part](look);
  return {
    color: mipChain(mixed.color, COLOR_SIZE, { srgb: true, cutout: mixed.cutout }),
    detail: mipChain(mixed.detail, DETAIL_SIZE),
  };
}

globalThis.onmessage = async ({ data }) => {
  const { id } = data;
  try {
    if (data.file) {
      if (data.first) checkCanvas();
      const bytes = new Uint8Array(await (await fetchFile(data.file)).arrayBuffer());
      postMessage({ id, bytes }, [bytes.buffer]);
      return;
    }
    const { color, detail } = data.part ? await mixPlayer(data.part, data.look) : await loadLayer(data.name);
    postMessage({ id, color, detail }, [color.buffer, detail.buffer]);
  } catch (error) {
    postMessage({ id, error: error.message });
  }
};
