// Draws what the game reports over the canvas: objective, compass, prompts and speech. It decides
// nothing; every word about the world comes from C++ (frontier_status).
const byId = (id) => document.getElementById(id);
const POINTS = ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'];

function setText(element, text) {
  if (element.textContent !== text) element.textContent = text;
}

/** Signed difference between two bearings, -180 to 180. */
const between = (a, b) => ((a - b + 540) % 360) - 180;

export function createInterface() {
  const marks = POINTS.map((label) => {
    const mark = document.createElement('span');
    mark.textContent = label;
    byId('compass').append(mark);
    return mark;
  });
  const goal = document.createElement('span');
  goal.className = 'goal';
  goal.textContent = '◆';
  byId('compass').append(goal);

  const threat = document.createElement('span');
  threat.className = 'threat';
  threat.textContent = '●';
  byId('compass').append(threat);

  /** Places a mark on the compass strip, which shows 75 degrees either side of straight ahead. */
  function place(mark, bearing, heading, clamp) {
    let offset = between(bearing, heading);
    if (clamp) offset = Math.max(-72, Math.min(72, offset));
    mark.hidden = Math.abs(offset) > 75;
    mark.style.left = `${50 + (offset / 75) * 50}%`;
  }

  const CHAMBERS = 6;
  const chambers = Array.from({ length: CHAMBERS }, () => byId('ammo').appendChild(document.createElement('i')));
  let previous = null;

  /** Health, revolver and crosshair, shown only while they matter. */
  function showFight(status) {
    const hurt = 1 - status.health / 100;
    byId('fight').hidden = !(status.drawn || hurt > 0 || status.stage >= 5);
    byId('health').firstElementChild.style.width = `${status.health}%`;
    byId('health').setAttribute('aria-valuenow', Math.round(status.health));
    byId('ammo').hidden = !status.armed;
    byId('ammo').setAttribute('aria-label', status.reloading ? 'Reloading' : `${status.loaded} of ${CHAMBERS} shots loaded`);
    byId('ammo').classList.toggle('reloading', status.reloading);
    chambers.forEach((chamber, i) => chamber.classList.toggle('full', i < status.loaded));
    setText(byId('sticks'), status.sticks > 0 ? `Dynamite ${status.sticks}` : '');
    byId('crosshair').hidden = !(status.aiming || status.drawn) || status.down;
    byId('crosshair').classList.toggle('steady', status.aiming);
    byId('hurt').style.opacity = Math.min(1, hurt * 0.9);
    if (previous && status.hits > previous.hits) flash(byId('crosshair'), 'hit', 160);
    if (previous && status.hurts > previous.hurts) flash(byId('hurt'), 'struck', 180);
    previous = status;
  }

  function flash(element, name, milliseconds) {
    element.classList.add(name);
    setTimeout(() => element.classList.remove(name), milliseconds);
  }

  let changes = null;
  /** Temperature and sky, and the edges of the view closing in with heat or cold. */
  function showWeather(status) {
    setText(byId('degrees'), `${Math.round(status.temperature)}°C`);
    setText(byId('sky'), status.weatherTitle);
    byId('strain').classList.toggle('cold', status.freezing);
    byId('strain').style.opacity = status.strain;
    if (changes !== null && status.weatherChanges > changes) toast(status.weatherTitle);
    changes = status.weatherChanges;
  }

  let toastTimer = 0;
  function toast(text) {
    setText(byId('toast'), text);
    byId('toast').classList.add('shown');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => byId('toast').classList.remove('shown'), 2600);
  }
  return {
    show(status) {
      byId('play').hidden = false;
      marks.forEach((mark, i) => place(mark, i * 45, status.heading, false));
      goal.hidden = status.markerBearing === undefined;
      if (!goal.hidden) place(goal, status.markerBearing, status.heading, true);
      threat.hidden = status.threatBearing === undefined;
      if (!threat.hidden) place(threat, status.threatBearing, status.heading, true);
      const distance = status.markerDistance;
      setText(byId('objective'), status.objective);
      setText(byId('distance'), distance === undefined ? '' : `${Math.round(distance / 5) * 5} m`);
      setText(byId('prompt-text'), status.prompt);
      byId('prompt').hidden = status.prompt === '';
      setText(byId('choice-text'), status.choice);
      byId('choice').hidden = status.choice === '';
      showFight(status);
      showWeather(status);
      setText(byId('speaker'), status.speaker);
      setText(byId('line'), status.line);
      byId('speech').hidden = status.line === '';
    },
    toast,
  };
}
