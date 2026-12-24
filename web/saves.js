// Keeps one saved game, and the player's character, in IndexedDB. Every failure is harmless: the game simply starts fresh.
const DATABASE = 'frontier';
const STORE = 'saves';
const SLOT = 'current';
const CHARACTER = 'character'; // Apart from the game, so that it survives starting over.

function request(work) {
  return new Promise((resolve, reject) => {
    work.onsuccess = () => resolve(work.result);
    work.onerror = () => reject(work.error);
  });
}

async function withStore(mode, action) {
  const opening = indexedDB.open(DATABASE, 1);
  opening.onupgradeneeded = () => opening.result.createObjectStore(STORE);
  const database = await request(opening);
  try {
    return await request(action(database.transaction(STORE, mode).objectStore(STORE)));
  } finally {
    database.close();
  }
}

/** The saved text, or null. */
export const loadSave = () => read(SLOT);
export const loadCharacter = () => read(CHARACTER);

async function read(slot) {
  try {
    const text = await withStore('readonly', (store) => store.get(slot));
    return typeof text === 'string' && text.length > 0 ? text : null;
  } catch (error) {
    console.warn('Saved game could not be read:', error);
    return null;
  }
}

/** Returns false when the browser would not store it, for example in private browsing. */
export const storeSave = (text) => write(SLOT, text);
export const storeCharacter = (text) => write(CHARACTER, text);

async function write(slot, text) {
  try {
    await withStore('readwrite', (store) => store.put(text, slot));
    return true;
  } catch (error) {
    console.warn('Game could not be saved:', error);
    return false;
  }
}

export async function deleteSave() {
  try {
    await withStore('readwrite', (store) => store.delete(SLOT));
  } catch (error) {
    console.warn('Saved game could not be deleted:', error);
  }
}
