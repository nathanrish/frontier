# ADR-020: Forward HDR renderer with streamed cells

**Status:** accepted, M1

**Decision**

- One forward pass into a 16-bit float target, then one post pass (upscale, edge smoothing, tone mapping) at full window size. The scene target can shrink under load while text and the page stay sharp.
- Sun shadows use three cascades side by side in one depth texture. WebGPU cannot sample depth array layers through the RHI's simple texture model, and an atlas needs only one pass.
- Terrain is a pure function of position. Chunks are 128 m, share one vertex grid across four levels of detail, and hide cracks with skirts. A coarse mesh of the whole map covers the distance.
- One generic `CellStreamer` runs terrain, grass and later physics. Cells build on background workers, and the main thread only uploads, at most two per frame.
- Solid objects never depend on the quality setting. Only decoration thins out, so gameplay is the same on every machine.
- All art is generated in code. There are no downloaded models, textures or sounds. Changed for images and models by [ADR-025](025-scanned-materials-and-models.md).

**Consequences**

- No asset pipeline or licences to manage, and the first load is small. The look is stylised low-poly.
- At most eight small lights without shadows shine at once, for lamps and fires. Glowing windows are only a bright material.
- The terrain cannot be edited by hand except through `TerrainField`.
