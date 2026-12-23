// Keeps one saved game in IndexedDB. Every failure is harmless: the game simply starts fresh.
const DATABASE = 'frontier';
const STORE = 'saves';
const SLOT = 'current';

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
export async function loadSave() {
  try {
    const text = await withStore('readonly', (store) => store.get(SLOT));
    return typeof text === 'string' && text.length > 0 ? text : null;
  } catch (error) {
    console.warn('Saved game could not be read:', error);
    return null;
  }
}

/** Returns false when the browser would not store it, for example in private browsing. */
export async function storeSave(text) {
  try {
    await withStore('readwrite', (store) => store.put(text, SLOT));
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
