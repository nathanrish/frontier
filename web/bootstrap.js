// Minimal browser bootstrap (ADR-012): load the WASM runtime, pass it the URL settings, and show
// its telemetry and failures. All engine and game logic lives in C++.
const message = document.getElementById('message');
const hud = document.getElementById('hud');

function fail(text) {
  message.textContent = `FRONTIER could not start.\n${text}`;
  message.hidden = false;
}

function render(t) {
  const range = (p) => `${p.p50.toFixed(1)} / ${p.p95.toFixed(1)} / ${p.p99.toFixed(1)}`;
  hud.textContent = [
    `frame ms  ${range(t.frameMs)}`,
    `cpu ms    ${range(t.cpuMs)}`,
    `gpu ms    ${t.gpuMs ? range(t.gpuMs) : 'not measured'}`,
    `draws     ${t.drawCalls}   triangles ${(t.triangles / 1000).toFixed(0)}k`,
    `quality   ${t.quality} at ${(t.renderScale * 100).toFixed(0)}%   gpu ${(t.gpuBytes / 1048576).toFixed(0)} MB`,
    `chunks    ${t.game.chunksActive} active, ${t.game.chunksPending} pending`,
    `heap      ${(t.memory.heapBytes / 1048576).toFixed(0)} MB   workers ${t.workers}`,
    `surface   ${t.width} x ${t.height}`,
  ].join('\n');
}

async function start() {
  if (!globalThis.crossOriginIsolated) {
    fail('This page is not cross-origin isolated, which WASM threads need. The server must send '
      + 'the COOP and COEP headers described in docs/BUILD.md.');
    return;
  }
  const { default: createFrontier } = await import('./frontier.js');
  const settings = [...new URLSearchParams(location.search)]
    .filter(([key]) => key !== 'hud')
    .map(([key, value]) => `${key}=${value}`);
  const module = await createFrontier({
    arguments: settings,
    onAbort: (reason) => fail(String(reason)),
  });

  const telemetry = () => JSON.parse(module.UTF8ToString(module._frontier_telemetry()));
  // Diagnostics surface used by the browser tests and the console.
  globalThis.frontier = {
    telemetry,
    simulateDeviceLoss: () => module._frontier_simulate_device_loss(),
    setCamera: (x, y, z, yaw, pitch) => module._frontier_set_camera(x, y, z, yaw, pitch),
  };

  const showHud = new URLSearchParams(location.search).get('hud') !== '0';
  const poll = () => {
    const t = telemetry();
    if (t.state === 'failed') {
      hud.textContent = '';
      fail(t.lastError || 'Unknown error');
      return;
    }
    if (t.frames > 0) {
      message.hidden = true;
      if (showHud) render(t);
    }
    setTimeout(poll, 250);
  };
  poll();
}

start().catch((error) => fail(error?.message ?? String(error)));
