// Takes screenshots of the game for review. Usage:
//   node shot.mjs <chrome|firefox> <out-prefix> "<query>" [x,y,z,yaw,pitch ...]
// Each pose moves the free camera, so pass camera=fly in the query.
import { spawn } from 'node:child_process';
import { chromium, firefox } from '@playwright/test';

const [browserName = 'chrome', prefix = 'shot', query = '', ...poses] = process.argv.slice(2);
const dist = process.env.FRONTIER_DIST ?? '../../build/wasm-release/dist';
const port = Number(process.env.FRONTIER_PORT ?? 8199);
const server = spawn(process.execPath, ['../../tools/serve.mjs', dist, String(port)]);
const browser = browserName === 'firefox'
  ? await firefox.launch({ headless: false, firefoxUserPrefs: { 'dom.webgpu.enabled': true } })
  : await chromium.launch({ channel: 'chrome', args: (process.env.CHROME_ARGS ?? '').split(' ').filter(Boolean) });
try {
  const page = await browser.newPage({ viewport: { width: Number(process.env.W ?? 1280), height: Number(process.env.H ?? 720) } });
  const seen = new Set(); // Per-frame errors repeat; show each once.
  page.on('console', (m) => {
    const text = m.text().slice(0, 600);
    if (!['error', 'warning'].includes(m.type()) || seen.has(text) || seen.size > 12) return;
    seen.add(text);
    console.log(text);
  });
  page.on('pageerror', (e) => console.log('exception', e.message));
  await page.goto(`http://localhost:${port}/index.html?${query}`);
  const settle = () => page.waitForFunction(() => {
    const t = globalThis.frontier?.telemetry();
    return t && (t.state === 'failed' || (t.frames > 30 && t.game.chunksPending === 0));
  }, null, { timeout: 40_000 });
  await page.waitForFunction(() => globalThis.frontier);
  for (const [i, pose] of (poses.length ? poses : ['']).entries()) {
    if (pose) await page.evaluate((p) => globalThis.frontier.setCamera(...p), pose.split(',').map(Number));
    await page.waitForTimeout(400);
    await settle();
    await page.waitForTimeout(Number(process.env.WAIT ?? 700));
    await page.screenshot({ path: `${prefix}${i}.png` });
  }
  console.log(JSON.stringify(await page.evaluate(() => globalThis.frontier.telemetry())));
} catch (error) {
  console.log(String(error).slice(0, 500));
} finally {
  await browser.close();
  server.kill();
}
