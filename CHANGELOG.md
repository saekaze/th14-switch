# Changelog

## 1.00b-r1

- First Switch release of Touhou 14 on the eagler-touhou TH14 runtime
  (`ports/th14` at the commit in `UPSTREAM_COMMIT`), compiled natively for
  ARM64 with its own SDL3 host on a libnx SDL3 backend.
- The game's 960x720 mode at the full screen height, pillarboxed.
- One game tick per vsync; no catch-up bursts after slow frames.
- Specialised drawing programs for the most-drawn states built at start
  (learned into `shaders.txt`); the vertex shader's float multiply without
  unrolled loops.
- `th14.dat` read on demand; `title.anm` unpacked ahead on another core;
  faster LZSS decoder and half-resolution texture filter, byte-identical to
  the originals (`scripts/run_tests.sh`).
- Audio mixed on its own core, music read ahead from `thbgm.dat`, three
  AUDOUT buffers kept queued (no crackle).
- Saves replace files the FAT-safe way; scores and settings are saved every
  30 s on the title screen and at exit.
- `th14-switch.log` records start-up, shader builds, frame timing in
  2-second windows and frames over 60 ms.
