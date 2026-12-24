// Plays the game through the page, with real key presses and clicks.
import { expect, test } from '@playwright/test';
import { open, placePlayer, software, status, telemetry, waitForFrames } from './helpers.mjs';

const PLAY = 'hour=10&weather=clear';
const canvasClick = (page) => page.mouse.click(200, 120);

/** Presses a key long enough for the game to see it, even at a low frame rate. */
async function tap(page, key) {
  await page.keyboard.press(key, { delay: software ? 400 : 50 });
}

/** Presses E until the state matches; talking takes one press per line. */
async function pressUntil(page, key, done) {
  await expect.poll(async () => {
    if (done(await status(page))) return true;
    await tap(page, key);
    await page.waitForTimeout(software ? 800 : 120);
    return done(await status(page));
  }).toBe(true);
}

test('starts from the title card and walks', async ({ page }) => {
  const { problems } = await open(page, PLAY);
  await expect(page.locator('#title')).toBeVisible();
  await expect(page.locator('#start')).toHaveText('Start');
  await expect(page.locator('#objective')).toContainText('Marshal Crane');
  await page.locator('#start').click();
  await expect(page.locator('#title')).toBeHidden();
  await expect.poll(() => page.evaluate(() => globalThis.frontier.audioState())).toBe('running');

  const before = await status(page);
  expect(before.grounded).toBe(true);
  await page.keyboard.down('KeyW');
  await expect.poll(async () => {
    const now = await status(page);
    return Math.hypot(now.x - before.x, now.z - before.z);
  }).toBeGreaterThan(3);
  await page.keyboard.up('KeyW');
  await expect.poll(async () => (await status(page)).speed).toBeLessThan(0.2);
  expect(await page.evaluate(() => globalThis.frontier.sound()[6])).toBeGreaterThan(1); // Steps.
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('talks, mounts, rides, and continues after a reload', async ({ page }) => {
  const { problems } = await open(page, PLAY);
  await canvasClick(page);
  await placePlayer(page, -4.4, -9.2);
  await expect(page.locator('#prompt')).toContainText('Speak with the marshal');
  await tap(page, 'KeyE');
  await expect(page.locator('#speaker')).toHaveText('Marshal Crane');
  await expect(page.locator('#line')).not.toBeEmpty();
  await pressUntil(page, 'KeyE', (now) => now.stage === 1);
  await expect(page.locator('#objective')).toContainText('mail wagon');

  await placePlayer(page, -60, 3);
  await pressUntil(page, 'KeyE', (now) => now.mounted);
  await page.keyboard.down('ShiftLeft');
  await page.keyboard.down('KeyW');
  await expect.poll(async () => (await status(page)).speed).toBeGreaterThan(8);
  await page.keyboard.up('KeyW');
  await page.keyboard.up('ShiftLeft');
  await expect.poll(async () => (await status(page)).speed).toBeLessThan(0.5);

  const left = await status(page);
  await page.evaluate(() => globalThis.frontier.saveNow());
  await page.reload();
  await expect(page.locator('#start')).toHaveText('Continue');
  await expect.poll(async () => (await status(page)).placed).toBe(true);
  const back = await status(page);
  expect(back.stage).toBe(1);
  expect(back.mounted).toBe(true);
  expect(Math.hypot(back.x - left.x, back.z - left.z)).toBeLessThan(1);

  await page.locator('#fresh').click();
  await expect(page.locator('#title')).toBeVisible();
  await expect(page.locator('#start')).toHaveText('Start');
  await expect.poll(async () => (await status(page)).stage).toBe(0);
  expect(problems).toEqual([]);
});

test('draws people bent by their skeletons', async ({ page }) => {
  const { problems } = await open(page, `${PLAY}&figures=1`);
  await page.locator('#start').click();
  await page.keyboard.down('KeyW');
  await expect.poll(async () => (await status(page)).speed).toBeGreaterThan(1);
  await page.keyboard.up('KeyW');
  await page.evaluate(() => globalThis.frontier.simulateDeviceLoss());
  await expect.poll(async () => (await telemetry(page)).deviceRecoveries).toBe(1);
  const { frames } = await telemetry(page);
  await waitForFrames(page, frames + 3);
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('finds the wagon and brings the mail home', async ({ page }) => {
  const { problems } = await open(page, `${PLAY}&fresh=1`);
  await canvasClick(page);
  await placePlayer(page, -4.4, -9.2);
  await pressUntil(page, 'KeyE', (now) => now.stage === 1);
  await placePlayer(page, 765, -430);
  await expect.poll(async () => (await status(page)).stage).toBe(2);
  // The marker always points at the nearest piece, so follow it from piece to piece.
  for (let piece = 1; piece <= 4; piece += 1) {
    const { x, z, markerBearing, markerDistance } = await status(page);
    const angle = (markerBearing * Math.PI) / 180;
    await placePlayer(page, x + Math.sin(angle) * markerDistance, z - Math.cos(angle) * markerDistance);
    await expect(page.locator('#prompt')).toContainText('Pick up');
    const { mail } = await status(page);
    await pressUntil(page, 'KeyE', (now) => now.mail !== mail);
  }
  expect((await status(page)).stage).toBe(3);
  await placePlayer(page, -4.4, -9.2);
  await pressUntil(page, 'KeyE', (now) => now.stage === 4);
  await expect(page.locator('#objective')).toContainText('mail is home');
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('keeps the game going through GPU device loss', async ({ page }) => {
  await open(page, `${PLAY}&fresh=1`);
  await canvasClick(page);
  await placePlayer(page, -4.4, -9.2);
  await pressUntil(page, 'KeyE', (now) => now.stage === 1);
  await page.evaluate(() => globalThis.frontier.simulateDeviceLoss());
  await expect.poll(async () => (await telemetry(page)).deviceRecoveries).toBe(1);
  const { frames } = await telemetry(page);
  await expect.poll(async () => (await telemetry(page)).frames).toBeGreaterThan(frames + 3);
  expect((await status(page)).stage).toBe(1);
  expect((await telemetry(page)).gpuErrors).toBe(0);
});

test('ignores a damaged save', async ({ page }) => {
  await open(page, PLAY);
  await page.evaluate(() => globalThis.frontier.saveNow()); // Creates the database.
  await page.goto('/style.css'); // Same site, but no running game to save over the damage.
  await page.evaluate(() => new Promise((resolve, reject) => {
    const opening = indexedDB.open('frontier', 1);
    opening.onsuccess = () => {
      const writing = opening.result.transaction('saves', 'readwrite');
      writing.objectStore('saves').put('frontier-save 1\nhour=nonsense', 'current');
      writing.oncomplete = () => { opening.result.close(); resolve(); };
      writing.onerror = reject;
    };
    opening.onerror = reject;
  }));
  await page.goto(`/index.html?${PLAY}`);
  await expect(page.locator('#start')).toHaveText('Start');
  await expect.poll(async () => (await status(page)).placed).toBe(true);
  expect((await status(page)).stage).toBe(0);
});
