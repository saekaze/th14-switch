# Touhou 14: Double Dealing Character — Nintendo Switch Port
*(東方輝針城　～ Double Dealing Character.)*

![Platform](https://img.shields.io/badge/Platform-Nintendo%20Switch-e60012?style=for-the-badge&logo=nintendoswitch&logoColor=white)
![Status](https://img.shields.io/badge/Status-Playable-brightgreen?style=for-the-badge)
![License](https://img.shields.io/badge/Port%20Code-CC0%201.0-blue?style=for-the-badge)

A native homebrew port of ZUN's 2013 bullet hell **Touhou 14: Double Dealing Character** for the **Nintendo Switch** (Horizon OS).

This build runs the TH14 C++ runtime from [eagler-touhou](https://github.com/Ritosa2333/eagler-touhou) (`ports/th14`), compiled **natively for ARM64** (no wasm, no emulation) with the runtime's own SDL3 host on a libnx SDL3 backend and an OpenGL ES 3 context — no Linux, Box64 or Wine involved.

Companion to the [Touhou Switch ports](https://github.com/saekaze/touhou-switch), with the same `touhou14.nro` + `sd:/switch/touhou/touhou14/` layout.

---

## 🆕 First release (1.00b-r1)

* 🔨 **The whole game** from the eagler-touhou TH14 runtime: Reimu, Marisa and Sakuya with both of their shot types, Game Start, Extra Start, Practice, Spell Practice and replays.
* 🧊 **Full speed on stock clocks.** Stage 1 on Lunatic holds 60 fps: the drawing programs the game uses most are built behind the loading screen, and the game runs exactly one tick per screen refresh, so a slow frame never snowballs into catch-up ticks.
* 🔊 **Clean sound.** Music and sound effects play without crackle: three audio buffers stay queued and the music is read ahead from `thbgm.dat` on another CPU core.
* ⚡ **Faster loading.** The textures TH14 shrinks for its 960×720 mode are filtered on three cores, and the 46 MB title screen archive entry is unpacked ahead while the game starts.

---

## ✨ Key Features

* ⬛ **OLED-Friendly Pillarboxing:** the game draws its own 960×720 mode, shown at the full screen height with pure black bars.
* 🔊 **Full Audio:** sound effects plus BGM streamed out of your `thbgm.dat` (loop points from the game's own `thbgm.fmt` — no conversion step).
* 🎮 **Sane, Remappable Controls:** Joy-Con (handheld, grip, detached) and Pro Controller with the same default layout as every other Touhou Switch port (B shoot, A bomb, L/ZL focus, R/ZR skip, + pause); the in-game **Key Config** can rebind them.
* 🈂️ **Japanese Text Without Windows:** text is drawn from `msgothic.ttc`, read once and kept in memory; without it the console's own Japanese font is used.
* 🌏 **Language-Aware Title:** hbmenu shows `東方輝針城　～ Double Dealing Character.` on consoles set to 日本語 and the romanised title everywhere else.
* 💾 **Saves Next to the Data:** `th14.cfg`, `scoreth14.dat` and replays (`replay/`) are written into the SD folder the game loaded from, like the PC release.

---

## 📥 Installation Guide

> ⚠️ **Disclaimer:** In compliance with ZUN's guidelines and copyright law, this repository contains **ONLY the homebrew engine code**. No game assets are distributed. You must legally own a copy of *Touhou 14: Double Dealing Character v1.00b*.

### 1. SD Card File Structure

1. Ensure your Nintendo Switch is running custom firmware (Atmosphère CFW).
2. Download the latest `touhou14.nro` from the [Releases](../../releases) tab (or build from source).
3. Create the folder `sd:/switch/touhou/touhou14/` and copy the following into it:

```text
sd:/switch/touhou/touhou14/
    ├── touhou14.nro          # Nintendo Switch homebrew executable
    ├── th14.dat              # Main game archive (v1.00b)
    ├── thbgm.dat             # Background music archive
    └── msgothic.ttc          # MS Gothic (C:\Windows\Fonts) - menu and dialogue text
```

`thbgm.dat` is required (the title screen plays its music). `msgothic.ttc` is recommended; without it the text uses the console's Japanese font.

**Recommended place: `sd:/switch/touhou/touhou14/`.** Keeping every Touhou port in one `sd:/switch/touhou/` folder (`touhou6`, `touhou7`, `touhou8` …) is much tidier than a separate folder per game. Other places still work: the port first looks in its own folder (wherever the NRO is), then for a `touhou14` / `th14` folder in `switch/touhou/`, directly on the SD card, in `switch/`, `touhou/`, `games/` or `roms/`.

> 💡 If the game runs out of memory from the album, launch hbmenu through a game (hold **R** while starting any game) for full RAM.

### 2. Launching

Run `touhou14.nro` from the **Homebrew Menu (hbmenu)**, **Sphaira launcher**, or a home screen forwarder. If `th14.dat` or `thbgm.dat` is missing, the port says so and shows the folder it used.

Starting takes about 12 seconds to the title screen. The Switch's GL driver cannot keep compiled shaders between runs, so every start builds the drawing programs the game uses most (about 0.75 s each) behind the loading screen; without them the stages run at half speed. The port learns which ones you actually use and keeps that list in `shaders.txt`.

`th14-switch.log` is written next to the saves: it records start-up, the shader builds, the frame timing in 2-second windows and any frame that took longer than 60 ms.

---

## 🕹 Controls

| Nintendo Switch Button | Action |
| :--- | :--- |
| **Left Stick / D-Pad** | Character Movement |
| **B** | Shoot / Confirm |
| **A** | Bomb / Cancel |
| **L / ZL** | Focus (Precision Slow-Motion Movement) |
| **R / ZR** | Skip Dialogue |
| **+ (Plus)** | Pause / In-Game Menu (also Escape: back in menus) |

**The same default layout in every Touhou Switch port:** B shoots, A bombs, L/ZL focuses, R/ZR skips dialogue, + pauses. These are only defaults — the Switch buttons act as the game's own gamepad, so the in-game **Option → Key Config** can rebind them. The D-Pad and sticks only move. Key Config numbers: 0 B, 1 A, 2 L/ZL, 3 R/ZR, 4 +, 5 X, 6 Y.

---

## 🛠 Building from Source

### Automated Build (GitHub Actions)

Every push builds `touhou14.nro` in the `devkitpro/devkita64` container (`.github/workflows/build-switch.yml`). Tags (`v*`) also publish it as a release with a SHA-256 checksum.

### Local Build (Linux / macOS / WSL)

The TH14 runtime is not in this repository: `scripts/fetch_upstream.sh` downloads it from eagler-touhou at the commit pinned in `UPSTREAM_COMMIT` (only `ports/th14/runtimes` and the shared `common/` headers, Dear ImGui and licence it includes) and applies `scripts/apply_native.py` on top.

Switch (devkitPro with devkitA64, libnx, `switch-freetype`, `switch-harfbuzz`, `switch-libpng`, `switch-bzip2`, `switch-zlib`, `switch-mesa` and `switch-libdrm_nouveau`; CMake, Ninja, Python 3 and git):

```sh
./scripts/fetch_upstream.sh
./scripts/build_switch.sh        # SDL3 + SDL3_ttf for Switch into ext/, then build-switch/touhou14.nro
```

Linux test build (against a static SDL3 + SDL3_ttf, GLES3 and FreeType):

```sh
./scripts/fetch_upstream.sh
TH14_SDL3_PREFIX=/path/to/sdl3/prefix cmake -S . -B build -G Ninja && ninja -C build
SDL_VIDEO_DRIVER=offscreen ./build/touhou14 /path/to/game/folder
```

The Linux build can play itself for testing: `TH14_SCRIPT` (a file of `frame scancode down` lines, DirectInput scancodes in hex), `TH14_FRAMES`, `TH14_FIXED_CLOCK` (one tick per loop instead of the wall clock) and `TH14_SNAP_EVERY` (screenshots). `scripts/run_tests.sh path/to/th14.dat` checks the faster LZSS decoder and texture filter against the original code on every entry of a th14.dat.

---

## 📂 How It Works

* **Native build:** `scripts/apply_native.py` makes every change to the runtime as a checked text edit (each one names the text it replaces and how often it occurs, so an upstream change fails loudly). `native/Host.cpp` and `native/shim/` stand in for the browser: the frame loop, timers and the final blit.
* **One tick per vsync:** `native/main.cpp` hands the runtime a clock that advances exactly one 60 Hz frame per refresh and reads the controller with libnx.
* **64-bit:** the runtime keeps a few pointers in 32-bit slots, as the original game did; those go through a table of 32-bit handles (`native/Ptr32.cpp`).
* **Loading:** `th14.dat` is read on demand instead of all 90 MB at start (`native/ArchiveFile.inc`), `title.anm` is read and unpacked ahead on another core, and both the LZSS decoder (`native/FastLzss.hpp`) and D3DX's triangle filter for half-resolution textures (`native/FastResample.inc`: same sums in the same order, vectorised, over three cores) give byte-identical results to the originals.
* **Shaders:** the vertex shader's software float multiply without its unrolled loops, and the specialised programs for the most-drawn states built at start (`native/ProgramCache.cpp`, learned into `shaders.txt`).
* **Audio:** the mixer runs on its own core, music is read ahead from `thbgm.dat` (`native/BgmVfs.hpp`), and the SDL3 AUDOUT backend keeps three buffers queued (`platform/switch/sdl3-switch-audio.patch`).
* **Saves:** FAT-safe file replacement (the Switch's file system does not replace a file on rename); scores and settings are saved every 30 s on the title screen and at exit.

---

## 🤝 Credits & Acknowledgments

* **ZUN / Team Shanghai Alice** — original creator and developer of the Touhou Project series.
* **[Ritosa2333](https://github.com/Ritosa2333/eagler-touhou) and the eagler-touhou contributors** — the TH14 C++ runtime (MIT) this port is built on.
* **[neomody77/sdl3-switch](https://github.com/neomody77/sdl3-switch)** — the libnx video, audio and input backend for SDL3 that `platform/switch/sdl3-switch.patch` comes from.
* **Switchbrew & devkitPro Team** — the open-source `libnx` SDK and Switch toolchain.

**Licensing:** the Switch port code in this repository (`native/`, `scripts/`, `tests/`, build files) is CC0 1.0 (see `LICENSE`). The TH14 runtime is downloaded from eagler-touhou at build time and is under the **MIT** licence ([confirmed by Ritosa2333](https://github.com/Ritosa2333/th10/issues/3)), as is what `scripts/apply_native.py` changes in it (see [`LICENSE-Ritosa2333.txt`](LICENSE-Ritosa2333.txt), which also carries thprac's MIT licence for the practice panel built into the runtime). The SDL3 patches in `platform/switch/` follow SDL's zlib licence, and the libraries built in (SDL3, SDL3_ttf, Dear ImGui, miniaudio, FreeType, HarfBuzz, Mesa and the devkitPro libraries) keep their own licences.
