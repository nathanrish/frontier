// Shared by the browser tests.
import { expect } from '@playwright/test';

// The software GPU used in CI may draw only one or two frames a second, so tests
// wait for fewer of them, and for longer.
export const software = process.env.FRONTIER_SOFTWARE_GPU === '1';
export const frames = (count) => (software ? Math.ceil(count / 20) : count);

export const telemetry = (page) => page.evaluate(() => globalThis.frontier.telemetry());

/** A timeout shows whether the page was hidden, since browsers stop drawing hidden pages. */
export async function waitForFrames(page, count) {
  await expect.poll(() => page.evaluate((wanted) => {
    const now = globalThis.frontier?.telemetry();
    const drawn = now?.frames ?? 0;
    return {
      enough: drawn >= wanted, drawn, state: now?.state, hidden: document.hidden, focused: document.hasFocus(),
      scans: globalThis.frontier?.scans(),
    };
  }, count)).toMatchObject({ enough: true });
}

/** Waits until everything around the camera is loaded. A timeout shows whether frames still ran. */
export async function settle(page) {
  await expect.poll(async () => {
    const { state, frames: drawn, jobs, game } = await telemetry(page);
    const { hidden, scans } = await page.evaluate(() => ({ hidden: document.hidden, scans: globalThis.frontier.scans() }));
    return { pending: game.chunksPending, scansLoading: scans === 'loading', state, drawn, jobs, hidden };
  }).toMatchObject({ pending: 0, scansLoading: false });
}

/** Opens the game, waits for it to render, and collects anything the page reports as an error. */
export async function open(page, query = 'camera=fly') {
  const problems = [];
  const logs = [];
  page.on('pageerror', (error) => problems.push(`exception: ${error.message}`));
  page.on('console', (message) => {
    logs.push(message.text());
    if (message.type() === 'error') problems.push(`console: ${message.text()}`);
  });
  await page.goto(`/index.html?${query}${software ? '&quality=low' : ''}`);
  await waitForFrames(page, 5);
  await settle(page);
  await waitForFrames(page, frames(30));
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
