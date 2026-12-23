# ADR-019: WASM threads are on by default

**Status:** Accepted · **Date:** 2026-12-23

**Context.** Streaming and simulation need worker threads. Browsers allow them only on cross-origin isolated pages (risk R-03).

**Decision.** The browser build uses up to four workers, created before `main`. The page explains the problem if isolation is missing. `FRONTIER_WASM_THREADS=OFF` builds a single-threaded version, in which jobs run inline.

**Consequences.** Any host must send the COOP and COEP headers in [BUILD.md](../BUILD.md). The main thread never blocks on a job: it helps run queued work while it waits.

**Validation.** The browser tests check that workers exist and complete jobs in both browsers.
