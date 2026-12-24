// The page where the player makes their character. It only asks: what the choices mean is in
// character.js, and the wardrobe shows every change on the person in the world at once.
import {
  AGES, BEARDS, BROWS, BUILDS, DEFAULT, DYES, ETHNICITIES, EYES, FEATURES, GENDERS, HAIRS, HAIR_COLORS, HATS,
  OUTFITS, TONES, anotherFace, chooseEthnicity, surprise,
} from './character.js';

const byId = (id) => document.getElementById(id);
const CLOSE_SECTIONS = new Set(['face', 'hair']);

/** `wear` shows a character, `character` tells the current one, and `keep` stores the final one. */
export function createCreator(module, { wear, character, keep }) {
  let before = null;
  let after = null;
  let now = DEFAULT;
  let close = 0; // Follows `closeWanted` smoothly.
  let closeWanted = 0;
  const updates = []; // Bring the controls in line with `now`.
  const form = byId('choices');

  function apply(next) {
    now = next;
    for (const update of updates) update();
    wear(now);
  }
  const set = (changes) => apply({ ...now, ...changes });

  function element(tag, properties = {}, ...children) {
    const made = Object.assign(document.createElement(tag), properties);
    made.append(...children);
    return made;
  }

  function section(name, title) {
    const heading = element('h3', { textContent: title });
    const box = element('div', {}, heading);
    box.dataset.section = name;
    form.append(box);
    return box;
  }

  /** One choice out of several, as words or as colours. `chosen` gives the number of the current one. */
  function options(box, name, title, list, chosen, choose) {
    const row = element('div', { className: list[0].color ? 'options swatches' : 'options' });
    const inputs = list.map((item, i) => {
      const input = element('input', { type: 'radio', name, value: i });
      const label = item.name ?? item;
      const face = element('span', item.color ? { className: 'swatch', title: label } : { textContent: label });
      if (item.color) {
        face.style.setProperty('--color', item.color);
        input.setAttribute('aria-label', label);
      }
      input.addEventListener('change', () => choose(i));
      row.append(element('label', {}, input, face));
      return input;
    });
    const legend = element('legend', { textContent: typeof title === 'function' ? title() : title });
    const field = element('fieldset', {}, legend, row);
    box.append(field);
    updates.push(() => {
      const current = chosen();
      inputs.forEach((input, i) => { input.checked = i === current; });
      if (typeof title === 'function') legend.textContent = title();
    });
    return field;
  }

  function slider(box, title, low, high, read, write, words = null) {
    const input = element('input', { type: 'range', min: low, max: high, step: 1 });
    const output = element('output');
    input.addEventListener('input', () => write(Number(input.value)));
    box.append(element('label', { className: 'slider' }, element('span', { textContent: title }), input, output));
    updates.push(() => {
      input.value = Math.round(read());
      output.textContent = words ? words(Number(input.value)) : '';
    });
  }

  const percent = (box, title, key) => slider(box, title, -100, 100, () => now[key] * 100, (v) => set({ [key]: v / 100 }));
  const choice = (box, key, title, list) => options(box, key, title, list, () => now[key], (i) => set({ [key]: i }));
  const showOnly = (field, when) => updates.push(() => { field.hidden = !when(); });

  const body = section('body', 'Body');
  options(body, 'ethnicity', 'Ethnicity', ETHNICITIES, () => now.ethnicity, (i) => apply(chooseEthnicity(now, i)));
  choice(body, 'tone', 'Skin tone', TONES.map((color, i) => ({ name: `Skin tone ${i + 1} of ${TONES.length}`, color })));
  choice(body, 'gender', 'Gender', GENDERS);
  slider(body, 'Age', AGES.low, AGES.high, () => now.age, (age) => set({ age }), String);
  options(body, 'build', 'Body style', BUILDS,
    () => BUILDS.findIndex((b) => Math.abs(b.muscle - now.muscle) < 0.01 && Math.abs(b.weight - now.weight) < 0.01),
    (i) => set({ muscle: BUILDS[i].muscle, weight: BUILDS[i].weight }));
  percent(body, 'Muscle', 'muscle');
  percent(body, 'Weight', 'weight');
  percent(body, 'Height', 'height');

  const face = section('face', 'Face');
  const another = element('button', { type: 'button', className: 'wide', textContent: 'Another face' });
  another.addEventListener('click', () => apply(anotherFace(now)));
  face.append(another);
  FEATURES.forEach((title, i) => slider(face, title, -100, 100, () => now.face[i] * 100, (v) => {
    set({ face: now.face.map((old, k) => (k === i ? v / 100 : old)) });
  }));
  choice(face, 'eyes', 'Eyes', EYES);
  choice(face, 'brow', 'Eyebrows', BROWS);

  const hair = section('hair', 'Hair');
  choice(hair, 'hair', 'Hairstyle', HAIRS);
  choice(hair, 'hairColor', 'Hair colour', HAIR_COLORS);
  choice(hair, 'beard', 'Facial hair', BEARDS);

  const clothes = section('clothes', 'Clothing');
  choice(clothes, 'outfit', 'Outfit', OUTFITS);
  const suited = () => now.outfit >= 6;
  choice(clothes, 'top', () => (suited() ? 'Jacket' : now.outfit === 2 ? 'Jacket and shirt' : 'Shirt'), DYES);
  showOnly(choice(clothes, 'vest', 'Waistcoat', DYES), () => OUTFITS[now.outfit].vest === true);
  choice(clothes, 'bottom', () => OUTFITS[now.outfit].lower ?? 'Trousers', DYES);
  choice(clothes, 'shoes', 'Boots', DYES);
  choice(clothes, 'hat', 'Hat', HATS);
  showOnly(choice(clothes, 'hatColor', 'Hat colour', DYES), () => HATS[now.hat].piece !== null);
  choice(clothes, 'neck', 'Bandana', ['None', 'Tied at the neck']);
  showOnly(choice(clothes, 'neckColor', 'Bandana colour', DYES), () => now.neck === 1);

  // --- The view ---

  const isOpen = () => before !== null;
  const canvas = byId('frontier-canvas');

  function look() {
    const narrow = matchMedia('(max-width: 700px)').matches;
    const aspect = innerWidth / innerHeight;
    // The person stands in the middle of what the panel leaves free.
    const aside = narrow ? 0 : (byId('creator').offsetWidth / innerWidth) * aspect;
    return module._frontier_portrait(Number(byId('turn').value) * Math.PI / 180, close, aside);
  }

  function follow() {
    if (!isOpen()) return;
    close += (closeWanted - close) * 0.18;
    if (Math.abs(closeWanted - close) < 0.002) close = closeWanted;
    look();
    requestAnimationFrame(follow);
  }

  function setClose(on) {
    closeWanted = on ? 1 : 0;
    byId('closer').setAttribute('aria-pressed', String(on));
  }

  const turnBy = (degrees) => {
    const turned = Number(byId('turn').value) + degrees;
    byId('turn').value = ((turned + 540) % 360) - 180;
  };
  canvas.addEventListener('pointermove', (event) => {
    if (isOpen() && event.buttons === 1) turnBy(event.movementX * 0.5);
  });
  canvas.addEventListener('wheel', (event) => { if (isOpen()) setClose(event.deltaY < 0); }, { passive: true });
  byId('closer').addEventListener('click', () => setClose(closeWanted === 0));
  // Working on the face brings it closer.
  form.addEventListener('focusin', (event) => {
    setClose(CLOSE_SECTIONS.has(event.target.closest('[data-section]')?.dataset.section));
  });
  form.addEventListener('submit', (event) => event.preventDefault());

  function finish() {
    byId('creator').hidden = true;
    byId('turntable').hidden = true;
    document.body.classList.remove('posing');
    before = null;
    module._frontier_end_portrait();
    after?.();
  }

  byId('keep').addEventListener('click', (event) => {
    event.stopPropagation();
    keep(now);
    finish();
  });
  byId('undo').addEventListener('click', () => apply(before));
  byId('surprise').addEventListener('click', () => apply(surprise()));
  // Keys typed here are not for the game.
  for (const type of ['keydown', 'keyup']) {
    addEventListener(type, (event) => {
      if (!isOpen()) return;
      if (type === 'keydown' && event.code === 'Escape') byId('keep').click();
    });
  }

  return {
    isOpen,
    /** Returns false when this is no moment for it. `then` runs once the player is done. */
    open(then) {
      close = 0;
      byId('turn').value = 0;
      byId('creator').hidden = false; // Its width counts for the view.
      if (!look()) {
        byId('creator').hidden = true;
        return false;
      }
      now = character();
      before = now;
      after = then;
      setClose(false);
      for (const update of updates) update();
      byId('turntable').hidden = false;
      document.body.classList.add('posing');
      document.exitPointerLock?.();
      byId('creator-title').focus();
      requestAnimationFrame(follow);
      return true;
    },
  };
}
