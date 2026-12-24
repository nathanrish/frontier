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

export function createScans(module, layers) {
  let state = 'loading';
  // Threads can grow the heap, so take a fresh view for every copy.
  const copy = (pointer, bytes) => new Uint8Array(module.wasmMemory.buffer).set(bytes, pointer);
  const pause = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });

  const worker = new Worker(new URL('./scan_worker.js', import.meta.url), { type: 'module' });
  const ask = (request) => new Promise((resolve, reject) => {
    worker.onmessage = ({ data }) => (data.error ? reject(new Error(data.error)) : resolve(data));
    worker.onerror = (event) => reject(new Error(event.message || 'the image worker did not start'));
    worker.postMessage(request);
  });

  async function loadModels(name, accept) {
    const { models } = await ask({ models: name });
    const pointer = module._malloc(models.length);
    copy(pointer, models);
    const accepted = accept(pointer, models.length);
    module._free(pointer);
    if (!accepted) throw new Error(`the ${name} model file was not accepted`);
  }

  async function loadImages() {
    const pointer = module._malloc(COLOR_BYTES + DETAIL_BYTES);
    try {
      for (let layer = 0; layer < layers.length; ++layer) {
        const { color, detail } = await ask({ name: layers[layer] });
        copy(pointer, color);
        copy(pointer + COLOR_BYTES, detail);
        // The graphics device can be lost at any time. Then the caller starts over.
        if (!module._frontier_set_scan(layer, pointer, pointer + COLOR_BYTES)) return;
      }
    } finally {
      module._free(pointer);
    }
  }

  async function run() {
    await loadModels('scanned', module._frontier_set_models);
    await loadModels('people', module._frontier_set_people);
    await loadModels('horse', module._frontier_set_horse);
    let failures = 0;
    for (;;) {
      if (module._frontier_wants_scans()) {
        state = 'loading';
        await loadImages();
        failures = module._frontier_wants_scans() ? failures + 1 : 0;
        if (failures === 3) throw new Error('the images could not be uploaded');
      } else if (module._frontier_has_scans()) {
        state = 'ready';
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

/** In the order of the image layers in renderer.h. */
export const SCAN_LAYERS = ['wood', 'roof', 'dirt', 'sand', 'grassland', 'woodland', 'rock', 'bark',
  'crate', 'barrel', 'boulder', 'foliage', 'grass',
  'person0', 'person1', 'person2', 'person3', 'person4', 'person5', 'heads0', 'heads1', 'heads2',
  'trees'];
