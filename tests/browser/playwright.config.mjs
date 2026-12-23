import { defineConfig } from '@playwright/test';

// FRONTIER_DIST picks the build under test. In CI, FRONTIER_SOFTWARE_GPU=1 selects Chromium's
// software adapter, because hosted runners have no GPU.
const dist = process.env.FRONTIER_DIST ?? '../../build/wasm-release/dist';
const port = Number(process.env.FRONTIER_PORT ?? 8123);
const software = process.env.FRONTIER_SOFTWARE_GPU === '1';

export default defineConfig({
  testDir: '.',
  outputDir: 'results',
  timeout: 60_000,
  expect: { timeout: 20_000 },
  workers: 1, // Tests share one GPU, and frame timing is part of what they check.
  reporter: [['list'], ['html', { open: 'never', outputFolder: 'report' }]],
  use: { baseURL: `http://localhost:${port}`, viewport: { width: 1280, height: 720 } },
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
        channel: software ? 'chromium' : 'chrome',
        launchOptions: {
          args: software
            ? [
                '--enable-unsafe-webgpu', '--enable-features=Vulkan', '--use-vulkan=swiftshader',
                '--use-webgpu-adapter=swiftshader',
                // Without a display, presenting through a Vulkan surface stalls after two frames.
                '--disable-vulkan-surface',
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
