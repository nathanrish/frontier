// Browser bootstrap (ADR-012): load the WASM runtime, pass it the URL settings, and connect it to
// the page. All engine and game logic lives in C++.
import { createAudio, SOUND_SLOTS } from './audio.js';
import { DEFAULT, parse } from './character.js';
import { createCreator } from './creator.js';
import { createInterface } from './interface.js';
import { deleteSave, loadCharacter, loadSave, storeCharacter, storeSave } from './saves.js';
import { createScans, SCAN_LAYERS } from './scans.js';
import { createWardrobe } from './wardrobe.js';

const byId = (id) => document.getElementById(id);
const query = new URLSearchParams(location.search);
const SAVE_EVERY_MS = 10_000;
const PAGE_SETTINGS = ['hud', 'scans']; // Not for the engine.

function fail(text) {
  byId('title').hidden = true;
  byId('message').textContent = `FRONTIER could not start.\n${text}`;
  byId('message').hidden = false;
}

function renderDiagnostics(t) {
  const range = (p) => `${p.p50.toFixed(1)} / ${p.p95.toFixed(1)} / ${p.p99.toFixed(1)}`;
  byId('hud').textContent = [
    `frame ms  ${range(t.frameMs)}`,
    `cpu ms    ${range(t.cpuMs)}`,
    `gpu ms    ${t.gpuMs ? range(t.gpuMs) : 'not measured'}`,
    `draws     ${t.drawCalls}   triangles ${(t.triangles / 1000).toFixed(0)}k`,
    `quality   ${t.quality} at ${(t.renderScale * 100).toFixed(0)}%   gpu ${(t.gpuBytes / 1048576).toFixed(0)} MB`,
    `chunks    ${t.game.chunksActive} active, ${t.game.chunksPending} pending`,
    `life      ${t.game.animals} animals, ${t.game.people} people, ${t.game.bodies} bodies`,
    `world     ${t.game.hour.toFixed(1)} h, ${t.game.weather}`,
    `heap      ${(t.memory.heapBytes / 1048576).toFixed(0)} MB   workers ${t.workers}`,
    `surface   ${t.width} x ${t.height}`,
  ].join('\n');
}

/** Saves now and then, after progress, and when the page is hidden. */
function keepSaved(module, status) {
  let stored = '';
  let progress = 0;
  const save = async () => {
    const text = module.UTF8ToString(module._frontier_save());
    if (text === '' || text === stored) return;
    stored = text;
    await storeSave(text);
  };
  setInterval(save, SAVE_EVERY_MS);
  setInterval(() => {
    const now = status().progress;
    if (now !== progress) save();
    progress = now;
  }, 500);
  document.addEventListener('visibilitychange', () => { if (document.hidden) save(); });
  return save;
}

/** The opening card. It goes away on the first click or key press. */
function showTitle(continuing, begin, change) {
  byId('start').textContent = continuing ? 'Continue' : 'Start';
  byId('fresh').hidden = !continuing;
  byId('fresh').addEventListener('click', async (event) => {
    event.stopPropagation();
    await deleteSave();
    query.set('fresh', '1');
    location.search = query;
  });
  byId('change').addEventListener('click', change);
  const dismiss = (event) => {
    if (event.target === byId('fresh') || event.target === byId('change')) return;
    // Enter and Tab on a button are for the button.
    if (event.type === 'keydown' && (event.code === 'Tab' || event.target instanceof HTMLButtonElement)) return;
    byId('title').hidden = true;
    removeEventListener('click', dismiss);
    removeEventListener('keydown', dismiss);
    byId('frontier-canvas').focus();
    // Refusing is fine: a later click on the view asks again.
    if (event.type === 'click') byId('frontier-canvas').requestPointerLock?.()?.catch?.(() => {});
    begin();
  };
  const show = () => {
    addEventListener('click', dismiss);
    addEventListener('keydown', dismiss);
    byId('title').hidden = false;
  };
  show();
  return {
    show,
    hide() {
      removeEventListener('click', dismiss);
      removeEventListener('keydown', dismiss);
      byId('title').hidden = true;
    },
  };
}

async function start() {
  if (!globalThis.crossOriginIsolated) {
    fail('This page is not cross-origin isolated, which WASM threads need. The server must send '
      + 'the COOP and COEP headers described in docs/BUILD.md.');
    return;
  }
  const { default: createFrontier } = await import('./frontier.js');
  const module = await createFrontier({
    arguments: [...query].filter(([key]) => !PAGE_SETTINGS.includes(key)).map(([key, value]) => `${key}=${value}`),
    onAbort: (reason) => fail(String(reason)),
  });
  const telemetry = () => JSON.parse(module.UTF8ToString(module._frontier_telemetry()));
  const status = () => JSON.parse(module.UTF8ToString(module._frontier_status()));
  const sound = () => {
    const at = module._frontier_sound() >> 2;
    return module.HEAPF32.slice(at, at + SOUND_SLOTS);
  };
  const restore = (text) => {
    const pointer = module.stringToNewUTF8(text);
    const accepted = Boolean(module._frontier_restore(pointer));
    module._free(pointer);
    return accepted;
  };
  const audio = createAudio(sound);

  const kept = await loadCharacter();
  const wardrobe = createWardrobe(module, kept === null ? DEFAULT : parse(kept));
  const scans = query.get('scans') === '0' ? { state: () => 'off' } : createScans(module, SCAN_LAYERS, wardrobe);

  // Diagnostics surface used by the browser tests and the console.
  globalThis.frontier = {
    telemetry,
    status,
    sound,
    audioState: audio.state,
    scans: scans.state,
    character: wardrobe.character,
    wear: wardrobe.wear,
    save: () => module.UTF8ToString(module._frontier_save()),
    simulateDeviceLoss: () => module._frontier_simulate_device_loss(),
    setCamera: (x, y, z, yaw, pitch) => module._frontier_set_camera(x, y, z, yaw, pitch),
    setPlayer: (x, z) => module._frontier_set_player(x, z),
  };

  // The right button aims, so it must not open a menu.
  byId('frontier-canvas').addEventListener('contextmenu', (event) => event.preventDefault());

  const creator = createCreator(module, {
    wear: wardrobe.wear,
    character: wardrobe.character,
    keep: (character) => storeCharacter(JSON.stringify(character)),
  });

  let diagnostics = query.get('hud') === '1';
  addEventListener('keydown', (event) => {
    if (event.code === 'F3') {
      event.preventDefault();
      diagnostics = !diagnostics;
      byId('hud').textContent = '';
    } else if (event.code === 'KeyM' && !event.repeat && !event.ctrlKey && !event.metaKey) {
      overlay.toast(audio.toggleMute() ? 'Sound off' : 'Sound on');
    } else if (event.code === 'KeyC' && playing && byId('title').hidden && !creator.isOpen()
      && !event.repeat && !event.ctrlKey && !event.metaKey) {
      openCreator(() => byId('frontier-canvas').focus());
    }
  });

  const overlay = createInterface();
  function openCreator(after) {
    if (scans.state() === 'off' || scans.state() === 'failed') {
      overlay.toast('The realistic people are not loaded');
    } else if (creator.open(after)) {
      return true;
    } else {
      overlay.toast('Not now');
    }
    return false;
  }
  const playing = telemetry().state !== 'failed' && !status().flying;
  if (playing) {
    const saved = query.has('fresh') ? null : await loadSave();
    query.delete('fresh'); // Once is enough: the next reload should continue.
    history.replaceState(null, '', `${location.pathname}${query.size ? `?${query}` : ''}`);
    const continuing = saved !== null && restore(saved);
    globalThis.frontier.saveNow = keepSaved(module, status);
    const title = showTitle(continuing, audio.start, () => { if (openCreator(title.show)) title.hide(); });
  } else {
    addEventListener('pointerdown', audio.start, { once: true });
  }

  let lastProgress = status().progress;
  const poll = () => {
    const t = telemetry();
    if (t.state === 'failed') {
      byId('hud').textContent = '';
      byId('play').hidden = true;
      fail(t.lastError || 'Unknown error');
      return;
    }
    if (t.frames === 0 && t.pipelines > 0) {
      byId('message').textContent = `Preparing the view: ${t.pipelines - t.pipelinesPending} of ${t.pipelines}`;
    }
    if (t.frames > 0) {
      byId('message').hidden = true;
      if (diagnostics) renderDiagnostics(t);
      if (playing) {
        overlay.show(t.game);
        if (creator.isOpen()) byId('play').hidden = true;
        if (t.game.progress > lastProgress) overlay.toast(t.game.objective);
        lastProgress = t.game.progress;
      }
    }
    setTimeout(poll, playing ? 80 : 250);
  };
  poll();
}

start().catch((error) => fail(error?.message ?? String(error)));
