# ADR-033: Pipelines prepared in the background

**Status:** accepted. Extends the start-up of [ADR-020](020-renderer-structure.md).

**Context**

A browser compiles every GPU pipeline before the first frame can be shown. Firefox compiles our 19 one after another, which took about 5 s on an idle computer and more on a busy one. The engine used to count frames as drawn meanwhile, while the page stood still. No single shader is to blame: emptying the largest functions one at a time saved little.

**Decision**

- Pipelines are created with the asynchronous call. The device counts those that are not ready, and the engine neither simulates nor draws until none are left.
- The page shows how many are ready. Images and models load in the meantime.
- A shader that does not compile stops the engine with a message. Any other failure counts as a lost device, which is rebuilt a limited number of times.
- The engine logs each step of starting: adapter, device, pipelines and first frame. Browser tests print those with their times when a page does not start.

**Consequences**

- Chrome compiles in parallel this way, and starts about 3 s sooner. Firefox takes about as long as before, but the page stays responsive.
- After a lost device the game stands still until the pipelines are ready again.
- A new pipeline makes every start in Firefox longer, by 0.2 s on average.
