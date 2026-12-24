import { expect, test } from '@playwright/test';
import { frames, open, settle, software, telemetry, waitForFrames } from './helpers.mjs';

/** Decodes a screenshot inside the page and summarises its colours. */
async function colours(page, png) {
  return page.evaluate(async (base64) => {
    const blob = await (await fetch(`data:image/png;base64,${base64}`)).blob();
    const bitmap = await createImageBitmap(blob);
    const canvas = new OffscreenCanvas(bitmap.width, bitmap.height);
    const context = canvas.getContext('2d');
    context.drawImage(bitmap, 0, 0);
    const { data } = context.getImageData(0, 0, bitmap.width, bitmap.height);
    const pixel = (x, y) => {
      const i = (Math.floor(y * bitmap.height) * bitmap.width + Math.floor(x * bitmap.width)) * 4;
      return [data[i], data[i + 1], data[i + 2]];
    };
    const buckets = new Set();
    for (let i = 0; i < data.length; i += 4 * 97) {
      buckets.add(`${data[i] >> 4},${data[i + 1] >> 4},${data[i + 2] >> 4}`);
    }
    return { distinct: buckets.size, sky: pixel(0.9, 0.04), centre: pixel(0.5, 0.45) };
  }, png.toString('base64'));
}

test('loads WASM, initialises WebGPU and renders the scene', async ({ page }, info) => {
  const { problems, logs } = await open(page, 'camera=fly&hud=0');
  expect(await page.evaluate(() => crossOriginIsolated)).toBe(true);

  const png = await page.screenshot();
  await info.attach('scene', { body: png, contentType: 'image/png' });
  const seen = await colours(page, png);
  expect(seen.distinct).toBeGreaterThan(12);
  expect(seen.sky[2]).toBeGreaterThan(seen.sky[0]); // Blue sky.
  expect(seen.centre).not.toEqual(seen.sky);

  const state = await telemetry(page);
  expect(state.state).toBe('running');
  expect(state.gpuErrors).toBe(0);
  expect(logs.some((line) => line.includes('[graphics] device ready'))).toBe(true);
  expect(problems).toEqual([]);
});

test('animates', async ({ page }) => {
  await open(page, 'camera=fly&hud=0');
  const first = await page.screenshot();
  await page.waitForTimeout(software ? 2000 : 500);
  expect((await page.screenshot()).equals(first)).toBe(false);
});

test('keyboard moves the camera and focus loss releases keys', async ({ page }) => {
  await open(page);
  const before = await telemetry(page);
  await page.keyboard.down('KeyW');
  await page.waitForTimeout(software ? 2500 : 600);
  const during = await telemetry(page);
  expect(during.camera.z).toBeLessThan(before.camera.z - (software ? 0.5 : 2));

  await page.evaluate(() => window.dispatchEvent(new FocusEvent('blur')));
  await page.waitForTimeout(software ? 1500 : 100);
  const released = await telemetry(page);
  await page.waitForTimeout(software ? 1500 : 300);
  expect((await telemetry(page)).camera.z).toBeCloseTo(released.camera.z, 3);
  await page.keyboard.up('KeyW');
});

test('dragging the pointer turns the camera', async ({ page }) => {
  await open(page);
  const before = await telemetry(page);
  await page.mouse.move(200, 100);
  await page.mouse.down();
  await page.mouse.move(400, 180, { steps: 10 });
  await page.mouse.up();
  await page.waitForTimeout(software ? 1500 : 200);
  const after = await telemetry(page);
  expect(after.camera.yaw).toBeLessThan(before.camera.yaw - 0.3);
  expect(after.camera.pitch).toBeLessThan(before.camera.pitch - 0.1);
  expect(after.inputEvents).toBeGreaterThan(before.inputEvents);
});

test('follows window resizes', async ({ page }) => {
  const { problems } = await open(page);
  for (const size of [{ width: 800, height: 600 }, { width: 1024, height: 500 }]) {
    await page.setViewportSize(size);
    const scale = await page.evaluate(() => devicePixelRatio);
    await expect.poll(async () => (await telemetry(page)).width).toBe(Math.round(size.width * scale));
    const now = await telemetry(page);
    expect(now.height).toBe(Math.round(size.height * scale));
    await waitForFrames(page, now.frames + frames(12));
  }
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('recovers from GPU device loss', async ({ page }) => {
  await open(page);
  const before = await telemetry(page);
  await page.evaluate(() => globalThis.frontier.simulateDeviceLoss());
  await expect.poll(async () => (await telemetry(page)).deviceRecoveries).toBe(1);
  await waitForFrames(page, before.frames + frames(60));
  const after = await telemetry(page);
  expect(after.state).toBe('running');
  expect(after.gpuErrors).toBe(0);
  // The new device has the world again, not just an empty frame.
  await settle(page);
  expect((await telemetry(page)).game.chunksActive).toBeGreaterThan(20);
  expect((await colours(page, await page.screenshot())).distinct).toBeGreaterThan(12);
});

test('loads the scanned surfaces again after GPU device loss', async ({ page }) => {
  const { problems } = await open(page);
  const scans = () => page.evaluate(() => globalThis.frontier.scans());
  expect(await scans()).toBe('ready');
  const before = (await telemetry(page)).gpuBytes;
  await page.evaluate(() => globalThis.frontier.simulateDeviceLoss());
  await expect.poll(async () => (await telemetry(page)).deviceRecoveries).toBe(1);
  // Graphics memory returns to its old size only with every image uploaded again.
  await expect.poll(async () => {
    const { gpuBytes, game } = await telemetry(page);
    return game.chunksPending === 0 && await scans() === 'ready' && gpuBytes > before * 0.95;
  }).toBe(true);
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('runs without the scanned surfaces', async ({ page }) => {
  const requested = [];
  page.on('request', (request) => requested.push(request.url()));
  const { problems } = await open(page, 'camera=fly&scans=0');
  expect(await page.evaluate(() => globalThis.frontier.scans())).toBe('off');
  expect(requested.filter((url) => url.includes('/assets/'))).toEqual([]);
  expect((await telemetry(page)).gpuErrors).toBe(0);
  expect(problems).toEqual([]);
});

test('keeps going when an image is missing', async ({ page }) => {
  await page.route('**/assets/materials/rock-color.jpg', (route) => route.abort());
  await page.goto(`/index.html?camera=fly${software ? '&quality=low' : ''}`);
  await expect.poll(() => page.evaluate(() => globalThis.frontier?.scans())).toBe('failed');
  await settle(page);
  const { frames: drawn } = await telemetry(page);
  await waitForFrames(page, drawn + 3);
  expect((await telemetry(page)).gpuErrors).toBe(0);
});

test('reports telemetry, worker threads and stable memory', async ({ page }, info) => {
  await open(page);
  await waitForFrames(page, frames(300));
  const start = await telemetry(page);
  await waitForFrames(page, start.frames + frames(300));
  const end = await telemetry(page);
  await info.attach('telemetry', { body: JSON.stringify(end, null, 2), contentType: 'application/json' });
  console.log(`${info.project.name}: frame ${JSON.stringify(end.frameMs)} cpu ${JSON.stringify(end.cpuMs)}`
    + ` gpu ${JSON.stringify(end.gpuMs)} heap ${end.memory.heapBytes} adapter "${end.adapter}"`);
  expect(end.workers).toBeGreaterThan(0);
  expect(end.jobs).toBeGreaterThan(0);
  expect(end.frameMs.p50).toBeGreaterThan(0);
  expect(end.memory.heapBytes).toBe(start.memory.heapBytes);
  expect(end.memory.engineBytes).toBe(start.memory.engineBytes);
});

test('streams the world around a moving camera and gives memory back', async ({ page }) => {
  const { problems } = await open(page);
  const start = await telemetry(page);
  for (const [x, z] of [[900, -400], [-900, 600], [1700, 1500], [start.camera.x, start.camera.z]]) {
    await page.evaluate((p) => globalThis.frontier.setCamera(p[0], 12, p[1], 0, 0), [x, z]);
    await waitForFrames(page, (await telemetry(page)).frames + 3);
    await settle(page);
    const now = await telemetry(page);
    expect(now.game.chunksActive).toBeGreaterThan(20);
    expect(now.gpuErrors).toBe(0);
  }
  const end = await telemetry(page);
  if (end.quality === start.quality) {
    expect(end.gpuBytes).toBeLessThan(start.gpuBytes * 1.6);
  }
  expect(problems).toEqual([]);
});

test('explains a missing WebGPU implementation', async ({ page }) => {
  await page.addInitScript(() => {
    Object.defineProperty(Navigator.prototype, 'gpu', { get: () => undefined });
    delete Navigator.prototype.gpu;
  });
  await page.goto('/index.html');
  await expect(page.locator('#message')).toContainText('could not start');
  await expect(page.locator('#message')).toContainText('gpu-unavailable');
});

test('explains a missing GPU adapter', async ({ page }) => {
  await page.addInitScript(() => {
    GPU.prototype.requestAdapter = async () => null;
  });
  await page.goto('/index.html');
  await expect(page.locator('#message')).toContainText('requestAdapter returned null');
});

test('rejects a bad setting with a readable message', async ({ page }) => {
  await page.goto('/index.html?workers=lots');
  await expect(page.locator('#message')).toContainText('workers must be an integer');
});
