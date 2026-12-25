// Shared by the browser tests.
import { expect } from '@playwright/test';

// The software GPU used in CI may draw only one or two frames a second, so tests
// wait for fewer of them, and for longer.
export const software = process.env.FRONTIER_SOFTWARE_GPU === '1';
export const frames = (count) => (software ? Math.ceil(count / 20) : count);

export const telemetry = (page) => page.evaluate(() => globalThis.frontier.telemetry());

/** Firefox stops drawing in a minimised window, but tells its test pages that they are visible. */
async function browserPace(page) {
  const count = await page.evaluate(() => new Promise((resolve) => {
    let calls = 0;
    const tick = () => { calls += 1; requestAnimationFrame(tick); };
    requestAnimationFrame(tick);
    setTimeout(() => resolve(calls), 3000);
  }));
  return `The browser offered ${count} frames in 3 s.${count < 10 && !software ? ' Was its window minimised?' : ''}`;
}

/**
 * A timeout shows how far the page got, and whether it was hidden, since browsers stop drawing
 * hidden pages. `logs` are the page's own messages, if the caller has them.
 */
export async function waitForFrames(page, count, logs = [], options = {}) {
  let last;
  try {
    await expect.poll(async () => {
      last = await page.evaluate(() => {
        const now = globalThis.frontier?.telemetry();
        return {
          drawn: now?.frames ?? 0, state: now?.state, pipelinesPending: now?.pipelinesPending, hidden: document.hidden, focused: document.hasFocus(),
          scans: globalThis.frontier?.scans(), message: document.getElementById('message')?.textContent,
        };
      });
      return last.drawn;
    }, options).toBeGreaterThanOrEqual(count);
  } catch (error) {
    throw new Error(`${count} frames were not drawn in time: ${JSON.stringify(last)}\n${await browserPace(page)}\n${logs.join('\n')}`, { cause: error });
  }
}

/** Waits until everything around the camera is loaded. A timeout shows whether frames still ran. */
export async function settle(page, logs = []) {
  const seen = [];
  try {
    await expect.poll(async () => {
      const { state, frames: drawn, frameMs, cpuMs, gpuMs, jobs, game } = await telemetry(page);
      const { hidden, scans } = await page.evaluate(() => ({ hidden: document.hidden, scans: globalThis.frontier.scans() }));
      seen.push({ at: Date.now(), pending: game.chunksPending, scans, state, drawn, jobs, hidden, frameMs, cpuMs, gpuMs });
      return game.chunksPending === 0 && scans !== 'loading';
    }).toBe(true);
  } catch (error) {
    const lines = seen.map(({ at, ...rest }) => `${at - seen[0].at} ms  ${JSON.stringify(rest)}`);
    throw new Error(`The surroundings did not load in time:\n${await browserPace(page)}\n${[...lines, ...logs].join('\n')}`, { cause: error });
  }
}

/** Opens the game, waits for it to render, and collects anything the page reports as an error. */
export async function open(page, query = 'camera=fly') {
  const problems = [];
  const logs = []; // Each starts with the time since the page was opened.
  const opened = Date.now();
  page.on('pageerror', (error) => problems.push(`exception: ${error.message}`));
  page.on('console', (message) => {
    logs.push(`${Date.now() - opened} ms  ${message.text()}`);
    if (message.type() === 'error') problems.push(`console: ${message.text()}`);
  });
  await page.goto(`/index.html?${query}${software ? '&quality=low' : ''}`);
  // Firefox compiles the pipelines one by one: 5 s on an idle computer, and far longer on a busy one.
  await waitForFrames(page, 5, logs, software ? {} : { timeout: 60_000 });
  await settle(page, logs);
  await waitForFrames(page, frames(30), logs);
  return { problems, logs };
}

/** Game state, or an empty object while the page is still loading. */
export const status = (page) => page.evaluate(() => globalThis.frontier?.status() ?? {});

/** Moves the player and waits until the ground there has loaded. */
export async function placePlayer(page, x, z) {
  await page.evaluate((at) => globalThis.frontier.setPlayer(...at), [x, z]);
  await expect.poll(async () => {
    const now = await status(page);
    return now.placed && Math.hypot(now.x - x, now.z - z) < 1;
  }).toBe(true);
}
