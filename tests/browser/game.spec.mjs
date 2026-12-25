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

/** Replaces the stored game. Leaves the page elsewhere on the same site. */
async function plantSave(page, text) {
  await page.evaluate(() => globalThis.frontier.saveNow()); // Creates the database.
  // No running game here to save over it. The icon stops the browser asking for a missing one.
  await page.route('**/plant', (route) => route.fulfill({
    contentType: 'text/html', body: '<!doctype html><link rel="icon" href="data:,">' }));
  await page.goto('/plant');
  await page.evaluate((save) => new Promise((resolve, reject) => {
    const opening = indexedDB.open('frontier', 1);
    opening.onsuccess = () => {
      const writing = opening.result.transaction('saves', 'readwrite');
      writing.objectStore('saves').put(save, 'current');
      writing.oncomplete = () => { opening.result.close(); resolve(); };
      writing.onerror = reject;
    };
    opening.onerror = reject;
  }), text);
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

/** Continues from a save with some of its values replaced. */
async function openFrom(page, wanted) {
  const { problems } = await open(page, PLAY);
  const fresh = await page.evaluate(() => globalThis.frontier.save());
  const text = fresh.split('\n').map((line) => {
    const [key] = line.split('=');
    return key in wanted ? `${key}=${wanted[key]}` : line;
  }).join('\n');
  await plantSave(page, text);
  await page.goto(`/index.html?${PLAY}`);
  await expect(page.locator('#start')).toHaveText('Continue');
  await expect.poll(async () => (await status(page)).placed).toBe(true);
  return problems;
}

/** On the road home, about 10 m before the ambush. At one frame a second the ride is slow. */
const openAtFord = (page) => openFrom(page, { stage: 3, mail: 15, mounted: 1, 'player.x': 325, 'player.z': 30, 'player.yaw': 1.57, 'horse.x': 325, 'horse.z': 30, 'horse.yaw': 1.57 });

test('follows the letters to the mine, and brings the slope down on it', async ({ page }) => {
  test.setTimeout(software ? 900_000 : 240_000);
  const patient = { timeout: software ? 400_000 : 60_000 };
  const problems = await openFrom(page, { stage: 9, mail: 15, fate: 1, letters: 2, mounted: 0,
    'player.x': -1681.6, 'player.z': -65.6, 'horse.x': -1676, 'horse.z': -60 });
  await page.locator('#start').click();
  await expect(page.locator('#prompt')).toContainText('Pick up', patient);
  await tap(page, 'KeyE');
  await expect.poll(async () => (await status(page)).stage, patient).toBe(10);
  await expect(page.locator('#speaker')).toHaveText('Ruth Cole');
  await expect(page.locator('#fight')).toBeHidden();
  await page.evaluate(() => globalThis.frontier.setPlayer(-1678.5, -66.2));
  await expect(page.locator('#prompt')).toContainText('Light the fire', patient);
  await tap(page, 'KeyE');
  await expect(page.locator('#prompt')).not.toContainText('Light the fire');

  await page.evaluate(() => globalThis.frontier.setPlayer(-1812, 58)); // Beside the powder.
  await expect.poll(async () => (await status(page)).stage, patient).toBe(11);
  await expect(page.locator('#fight')).toBeVisible();
  expect((await status(page)).outlaws).toBe(5);
  await expect.poll(async () => (await status(page)).placed, patient).toBe(true);
  await tap(page, 'KeyG');
  await expect.poll(async () => (await status(page)).slid, patient).toBe(true);
  await expect.poll(async () => (await status(page)).outlaws, patient).toBeLessThan(5);
  expect(problems).toEqual([]);
});

test('jumps from the horse onto the moving train', async ({ page }) => {
  test.setTimeout(software ? 900_000 : 240_000);
  const patient = { timeout: software ? 400_000 : 60_000 };
  const problems = await openFrom(page, { stage: 16, mail: 15, fate: 2, letters: 3, tully: 2, mounted: 1,
    'player.x': 856.5, 'player.z': -222, 'player.yaw': 3.14, 'horse.x': 856.5, 'horse.z': -222, 'horse.yaw': 3.14 });
  await page.locator('#start').click();
  await expect.poll(async () => (await status(page)).stage, patient).toBe(17);
  await expect(page.locator('#prompt')).toContainText('Jump aboard', patient);
  await tap(page, 'KeyE');
  await expect.poll(async () => (await status(page)).stage, patient).toBe(18);
  await expect.poll(async () => (await status(page)).aboard, patient).toBe(true);
  await expect(page.locator('#fight')).toBeVisible();
  const { z, bridge, outlaws } = await status(page);
  expect(bridge).toBe(true);
  expect(outlaws).toBe(7); // Five guards, Tully who came down from the mountain, and Vane.
  // Standing still, and moving all the same.
  await expect.poll(async () => (await status(page)).z, patient).toBeGreaterThan(z + 3);
  expect(problems).toEqual([]);
});

test('is ambushed at the ford, shoots back, and starts over after falling', async ({ page }) => {
  test.setTimeout(software ? 900_000 : 240_000);
  const problems = await openAtFord(page);
  await page.locator('#start').click();
  await expect.poll(async () => (await status(page)).outlaws).toBe(7);
  await page.keyboard.down('KeyW');
  await expect.poll(async () => (await status(page)).stage).toBe(5);
  await page.keyboard.up('KeyW');
  await expect(page.locator('#speaker')).toHaveText('Silas Cole');
  await expect(page.locator('#fight')).toBeVisible();

  await page.keyboard.down('KeyQ');
  await expect.poll(async () => (await status(page)).aiming).toBe(true);
  await expect(page.locator('#crosshair')).toBeVisible();
  await tap(page, 'KeyF');
  await expect.poll(async () => (await status(page)).loaded).toBe(5);
  await page.keyboard.up('KeyQ');
  await tap(page, 'KeyR');
  await expect.poll(async () => (await status(page)).loaded).toBe(6);
  await tap(page, 'KeyG');
  await expect.poll(async () => (await status(page)).sticks).toBe(2);
  await expect.poll(() => page.evaluate(() => globalThis.frontier.sound()[14])).toBeGreaterThan(0); // The blast.

  // Waiting in the open ends badly.
  const patient = { timeout: software ? 600_000 : 120_000 };
  await expect.poll(async () => (await status(page)).health, patient).toBe(0);
  await expect.poll(async () => (await status(page)).health, patient).toBe(100);
  expect((await status(page)).outlaws).toBe(7);
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('lets the player change the weather, down to snow in town', async ({ page }) => {
  await open(page, `${PLAY}&fresh=1`);
  await canvasClick(page);
  const before = await status(page);
  expect(before.snowLine).toBeGreaterThan(before.y + 50);
  await expect(page.locator('#degrees')).toHaveText(/^-?\d+°C$/);
  for (let i = 1; i <= 7; i += 1) {
    await pressUntil(page, 'KeyT', (now) => now.weatherChanges >= i);
  }
  await expect.poll(async () => (await status(page)).weather).toBe('blizzard');
  await expect.poll(async () => (await status(page)).temperature).toBeLessThan(-2);
  await expect(page.locator('#sky')).toHaveText('Blizzard');
  expect((await status(page)).snowLine).toBeLessThan(before.snowLine);
  expect((await telemetry(page)).gpuErrors).toBe(0);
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
  await plantSave(page, 'frontier-save 1\nhour=nonsense');
  await page.goto(`/index.html?${PLAY}`);
  await expect(page.locator('#start')).toHaveText('Start');
  await expect.poll(async () => (await status(page)).placed).toBe(true);
  expect((await status(page)).stage).toBe(0);
});
