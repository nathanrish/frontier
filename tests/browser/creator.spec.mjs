// Makes a character through the page, and checks that the game keeps it.
import { expect, test } from '@playwright/test';
import { open, software, status, telemetry } from './helpers.mjs';

const PLAY = 'hour=10&weather=clear';
const character = (page) => page.evaluate(() => globalThis.frontier?.character());
const tap = (page, key) => page.keyboard.press(key, { delay: software ? 400 : 50 });
const pick = (page, group, name) =>
  page.locator('#choices fieldset', { hasText: group }).getByRole('radio', { name, exact: true }).check({ force: true });

/** Puts text where the character is stored. Leaves the page elsewhere on the same site. */
async function plantCharacter(page, text) {
  await page.evaluate(() => globalThis.frontier.saveNow()); // Creates the database.
  await page.route('**/plant', (route) => route.fulfill({
    contentType: 'text/html', body: '<!doctype html><link rel="icon" href="data:,">' }));
  await page.goto('/plant');
  await page.evaluate((stored) => new Promise((resolve, reject) => {
    const opening = indexedDB.open('frontier', 1);
    opening.onsuccess = () => {
      const writing = opening.result.transaction('saves', 'readwrite');
      writing.objectStore('saves').put(stored, 'character');
      writing.oncomplete = () => { opening.result.close(); resolve(); };
      writing.onerror = reject;
    };
    opening.onerror = reject;
  }), text);
}

test('makes a character, plays with it, and keeps it', async ({ page }) => {
  if (software) test.setTimeout(900_000); // It loads the game three times.
  const { problems } = await open(page, PLAY);
  await page.locator('#change').click();
  await expect(page.locator('#creator')).toBeVisible();
  await expect(page.locator('#title')).toBeHidden();

  await pick(page, 'Ethnicity', 'South Asian');
  await pick(page, 'Skin tone', 'Skin tone 6 of 10');
  await pick(page, 'Gender', 'Woman');
  await pick(page, 'Body style', 'Curvy');
  await page.getByRole('slider', { name: 'Age' }).fill('64');
  await page.locator('#choices fieldset', { hasText: 'Outfit' }).getByRole('radio').nth(4).check({ force: true });
  const made = await character(page);
  expect(made).toMatchObject({ ethnicity: 3, tone: 5, gender: 0, age: 64, outfit: 4 });

  await page.locator('#keep').click();
  await expect(page.locator('#creator')).toBeHidden();
  await expect(page.locator('#title')).toBeVisible();
  await page.locator('#start').click();
  await page.keyboard.down('KeyW');
  await expect.poll(async () => (await status(page)).speed).toBeGreaterThan(1);
  await page.keyboard.up('KeyW');

  // It stays through a reload, and when the story starts over.
  await page.evaluate(() => globalThis.frontier.saveNow());
  await page.reload();
  await expect(page.locator('#start')).toHaveText('Continue');
  expect(await character(page)).toEqual(made);
  await page.locator('#fresh').click();
  await expect(page.locator('#start')).toHaveText('Start');
  await expect.poll(() => character(page)).toEqual(made);
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('opens the creator in play, and takes changes back', async ({ page }) => {
  if (software) test.setTimeout(900_000);
  const { problems } = await open(page, PLAY);
  await page.locator('#start').click();
  const before = await character(page);
  await tap(page, 'KeyC');
  await expect(page.locator('#creator')).toBeVisible();
  await page.setViewportSize({ width: 640, height: 300 }); // Even a low window has room for the buttons.
  await page.locator('#creator-title').scrollIntoViewIfNeeded();
  await expect(page.locator('#keep')).toBeInViewport({ ratio: 1 });
  await page.locator('#surprise').click();
  await expect.poll(() => character(page)).not.toEqual(before);
  await page.locator('#undo').click();
  await expect.poll(() => character(page)).toEqual(before);

  // The world waits: keys here do not move the player.
  const stood = await status(page);
  await page.locator('#creator-title').focus();
  await page.keyboard.down('KeyW');
  await page.waitForTimeout(600);
  await page.keyboard.up('KeyW');
  const now = await status(page);
  expect(Math.hypot(now.x - stood.x, now.z - stood.z)).toBeLessThan(0.1);
  await tap(page, 'Escape');
  await expect(page.locator('#creator')).toBeHidden();
  await expect(page.locator('#title')).toBeHidden();
  expect(problems).toEqual([]);
});

test('starts with the usual character when the stored one is damaged', async ({ page }) => {
  const { problems } = await open(page, PLAY);
  const usual = await character(page);
  for (const damaged of ['{"age":', '{"age":"old","outfit":99,"face":[1e99],"mix":null}']) {
    await plantCharacter(page, damaged);
    await page.goto(`/index.html?${PLAY}`);
    await expect.poll(() => page.evaluate(() => globalThis.frontier?.scans())).toBe('ready');
    expect(Object.keys(await character(page)).sort()).toEqual(Object.keys(usual).sort());
    expect(await page.evaluate(async () => {
      const { mend } = await import('./character.js');
      const now = globalThis.frontier.character();
      return JSON.stringify(mend(now)) === JSON.stringify(now);
    })).toBe(true);
  }
  expect(problems).toEqual([]);
});
