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

  /** Places a mark on the compass strip, which shows 75 degrees either side of straight ahead. */
  function place(mark, bearing, heading, clamp) {
    let offset = between(bearing, heading);
    if (clamp) offset = Math.max(-72, Math.min(72, offset));
    mark.hidden = Math.abs(offset) > 75;
    mark.style.left = `${50 + (offset / 75) * 50}%`;
  }

  let toastTimer = 0;
  return {
    show(status) {
      byId('play').hidden = false;
      marks.forEach((mark, i) => place(mark, i * 45, status.heading, false));
      goal.hidden = status.markerBearing === undefined;
      if (!goal.hidden) place(goal, status.markerBearing, status.heading, true);
      const distance = status.markerDistance;
      setText(byId('objective'), status.objective);
      setText(byId('distance'), distance === undefined ? '' : `${Math.round(distance / 5) * 5} m`);
      setText(byId('prompt-text'), status.prompt);
      byId('prompt').hidden = status.prompt === '';
      setText(byId('speaker'), status.speaker);
      setText(byId('line'), status.line);
      byId('speech').hidden = status.line === '';
    },
    toast(text) {
      setText(byId('toast'), text);
      byId('toast').classList.add('shown');
      clearTimeout(toastTimer);
      toastTimer = setTimeout(() => byId('toast').classList.remove('shown'), 2600);
    },
  };
}
