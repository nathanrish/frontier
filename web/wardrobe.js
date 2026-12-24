// Dresses the player's body in the engine to match the chosen character. Changes can come faster
// than files and images do: only the latest one counts.
import { lookOf, partKeys, piecesOf, shapeOf } from './character.js';

export function createWardrobe(module, character) {
  let wanted = character;
  let engine = null;
  let worn = [];
  const shown = { body: '', head: '' }; // What the images now show.
  let shaped = '';
  let working = null;

  function shape(of) {
    const numbers = shapeOf(of);
    engine.give(new Uint8Array(numbers.buffer), (pointer) => {
      module._frontier_shape_player(pointer, numbers.length);
      return true;
    });
  }

  /** Gets everything first, and then changes the body and its images in one go. */
  async function change(to) {
    const pieces = piecesOf(to);
    const files = await Promise.all(pieces.map((file, slot) => (
      file === null || file === worn[slot] ? null : engine.ask({ file }))));
    const keys = partKeys(to);
    const parts = engine.ready() ? Object.keys(keys).filter((part) => keys[part] !== shown[part]) : [];
    const images = await Promise.all(parts.map((part) => engine.ask({ part, look: lookOf(to) })));
    const moved = pieces.some((file, slot) => file !== worn[slot]);
    pieces.forEach((file, slot) => {
      if (file === worn[slot]) return;
      const bytes = files[slot]?.bytes ?? new Uint8Array(0);
      const fits = engine.give(bytes, (pointer, size) => module._frontier_dress_player(slot, pointer, size));
      if (!fits) throw new Error(`${file} was not accepted`);
      worn[slot] = file;
    });
    const numbers = shapeOf(to).join();
    if (moved || numbers !== shaped) shape(to);
    shaped = numbers;
    // After a lost graphics device this fails. All images then come again anyway.
    parts.forEach((part, i) => { if (engine.setPart(part, images[i])) shown[part] = keys[part]; });
  }

  async function catchUp() {
    for (let done = null; done !== wanted;) {
      done = wanted;
      await change(done);
    }
  }

  function update() {
    working ??= catchUp().finally(() => { working = null; });
    return working;
  }

  return {
    async start(withEngine) {
      engine = withEngine;
      await engine.load('player/shape.bin', module._frontier_set_player_body);
      worn = Array(6).fill(null);
      await update();
    },
    /** For loading all images: what the body or the head should show. */
    look(part) {
      shown[part] = partKeys(wanted)[part];
      return lookOf(wanted);
    },
    refresh: update,
    wear(next) {
      wanted = next;
      // What cannot be loaded leaves the character as it was.
      return engine ? update().catch((error) => console.warn(`The character was not changed: ${error.message}`)) : Promise.resolve();
    },
    character: () => wanted,
  };
}
