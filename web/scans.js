// Loads the scanned surface images and models, and hands them to the engine one layer at a time.
// The game runs without them on computed patterns, so any failure here only costs looks.

const COLOR_BYTES = chainBytes(1024);
const DETAIL_BYTES = chainBytes(512);

/** Bytes of a square four-byte image with all its smaller copies. */
function chainBytes(size) {
  let bytes = 0;
  for (let edge = size; edge >= 1; edge /= 2) bytes += edge * edge * 4;
  return bytes;
}

/** `player` tells what the player's own body looks like: see createWardrobe in wardrobe.js. */
export function createScans(module, layers, player) {
  let state = 'loading';
  // Threads can grow the heap, so take a fresh view for every copy.
  const copy = (pointer, bytes) => new Uint8Array(module.wasmMemory.buffer).set(bytes, pointer);
  const pause = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });

  const worker = new Worker(new URL('./scan_worker.js', import.meta.url), { type: 'module' });
  const waiting = new Map();
  let requests = 0;
  worker.onmessage = ({ data }) => {
    const { resolve, reject } = waiting.get(data.id);
    waiting.delete(data.id);
    if (data.error) reject(new Error(data.error)); else resolve(data);
  };
  worker.onerror = (event) => {
    for (const { reject } of waiting.values()) reject(new Error(event.message || 'the image worker did not start'));
    waiting.clear();
  };
  const ask = (request) => new Promise((resolve, reject) => {
    const id = ++requests;
    waiting.set(id, { resolve, reject });
    worker.postMessage({ ...request, id });
  });

  /** Hands bytes to a function of the engine that takes a pointer and a size. */
  function give(bytes, accept) {
    const pointer = module._malloc(bytes.length);
    copy(pointer, bytes);
    const accepted = accept(pointer, bytes.length);
    module._free(pointer);
    return accepted;
  }

  async function load(file, accept, first = false) {
    const { bytes } = await ask({ file, first });
    if (!give(bytes, accept)) throw new Error(`${file} was not accepted`);
  }

  function setLayer(layer, { color, detail }) {
    const both = new Uint8Array(COLOR_BYTES + DETAIL_BYTES);
    both.set(color);
    both.set(detail, COLOR_BYTES);
    return give(both, (pointer) => module._frontier_set_scan(layer, pointer, pointer + COLOR_BYTES));
  }

  async function loadImages() {
    for (let layer = 0; layer < layers.length; ++layer) {
      const part = PLAYER_PARTS[layers[layer]];
      const images = await ask(part ? { part, look: player.look(part) } : { name: layers[layer] });
      // The graphics device can be lost at any time. Then the caller starts over.
      if (!setLayer(layer, images)) return;
    }
  }

  const engine = {
    ask,
    give,
    load,
    ready: () => state === 'ready',
    setPart: (part, images) => setLayer(layers.findIndex((name) => PLAYER_PARTS[name] === part), images),
  };

  async function run() {
    await load('models/scanned.bin', module._frontier_set_models, true);
    await load('models/people.bin', module._frontier_set_people);
    await player.start(engine);
    await load('models/horse.bin', module._frontier_set_horse);
    let failures = 0;
    for (;;) {
      if (module._frontier_wants_scans()) {
        state = 'loading';
        await loadImages();
        failures = module._frontier_wants_scans() ? failures + 1 : 0;
        if (failures === 3) throw new Error('the images could not be uploaded');
      } else if (module._frontier_has_scans()) {
        state = 'ready';
        await player.refresh(); // Something may have been chosen while the images were loading.
      }
      await pause(state === 'ready' ? 1000 : 50);
    }
  }
  run().catch((error) => {
    state = 'failed';
    worker.terminate();
    console.warn(`Scanned surfaces are off: ${error.message}`);
  });
  return { state: () => state };
}

const PLAYER_PARTS = { 'player-body': 'body', 'player-head': 'head' };

/** In the order of the image layers in renderer.h. */
export const SCAN_LAYERS = ['wood', 'roof', 'dirt', 'sand', 'grassland', 'woodland', 'rock', 'bark',
  'crate', 'barrel', 'boulder', 'foliage', 'grass',
  'player-body', 'person1', 'person2', 'person3', 'person4', 'person5', 'heads0', 'heads1', 'heads2',
  'trees', 'player-head'];
