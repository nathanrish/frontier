# ADR-023: The page draws text, makes sound and stores saves

**Status:** accepted, M4

**Decision**

- Text and prompts are HTML over the canvas. The page asks the game for its state about twelve times a second.
- Sound is synthesised with Web Audio from noise and tones. The game supplies levels (wind, rain) and counters (footsteps, thunder); the page turns them into sound.
- The saved game is a short versioned text that C++ writes and checks. JavaScript only stores it in IndexedDB. A save that fails any check is ignored, and the game starts fresh.
- Saving happens every ten seconds, after progress, and when the page is hidden.

**Consequences**

- Text is sharp at any render scale, can be read by assistive technology, and needs no font rendering in the engine.
- There are no audio files to download or license, and the sound is correspondingly plain.
- Saves belong to one browser on one computer. Clearing site data removes them.
