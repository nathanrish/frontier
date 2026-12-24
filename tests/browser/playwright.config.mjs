import { defineConfig } from '@playwright/test';

// FRONTIER_DIST picks the build under test. In CI, FRONTIER_SOFTWARE_GPU=1 selects Chromium's
// software adapter and a small window, because hosted runners have no GPU. Those runs check
// behaviour, not speed. Use Windows for them: Chromium on Linux stops presenting after two frames
// when it has neither a GPU nor a display.
const dist = process.env.FRONTIER_DIST ?? '../../build/wasm-release/dist';
const port = Number(process.env.FRONTIER_PORT ?? 8123);
const software = process.env.FRONTIER_SOFTWARE_GPU === '1';

export default defineConfig({
  testDir: '.',
  outputDir: 'results',
  timeout: software ? 400_000 : 120_000,
  expect: { timeout: software ? 100_000 : 20_000 },
  workers: 1, // Tests share one GPU, and frame timing is part of what they check.
  reporter: [['list'], ['html', { open: 'never', outputFolder: 'report' }]],
  use: { baseURL: `http://localhost:${port}`, viewport: software ? { width: 320, height: 180 } : { width: 1280, height: 720 } },
  webServer: {
    command: `node ../../tools/serve.mjs ${dist} ${port}`,
    url: `http://localhost:${port}/index.html`,
    reuseExistingServer: false,
  },
  projects: [
    {
      name: 'chrome',
      use: {
        browserName: 'chromium',
        channel: 'chrome',
        launchOptions: {
          args: software
            ? [
                '--enable-unsafe-webgpu',
                '--use-webgpu-adapter=swiftshader',
                // Chrome must draw the page itself in software too. Without these two, it keeps
                // losing the WebGPU device on a machine with no GPU, and then stops drawing.
                '--use-angle=swiftshader',
                '--enable-unsafe-swiftshader',
                '--disable-gpu-watchdog', // It mistakes slow drawing for a hang.
              ]
            : [],
        },
      },
    },
    {
      name: 'firefox',
      use: {
        browserName: 'firefox',
        headless: false, // Firefox has no WebGPU adapter in headless mode.
        launchOptions: { firefoxUserPrefs: { 'dom.webgpu.enabled': true } },
      },
    },
  ],
});
