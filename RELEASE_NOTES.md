<img width="256" height="256" alt="Touhou 14" src="https://raw.githubusercontent.com/saekaze/th14-switch/main/platform/switch/icon.jpg" />

## Touhou 14 — 1.00b-r1 (first release)

A Nintendo Switch port of Touhou 14: Double Dealing Character v1.00b, built on the TH14 C++ runtime from [eagler-touhou](https://github.com/Ritosa2333/eagler-touhou) (Ritosa2333 and contributors), compiled natively for ARM64.

* 🧊 **Full speed on stock clocks:** stage 1 on Lunatic holds 60 fps, one game tick per screen refresh.
* 🔊 Music and sound effects without crackle; BGM streamed from `thbgm.dat` with the original loop points.
* 🖥 The game's own 960×720 mode at the full screen height, with black bars at the sides.
* 🎮 Remappable controls through Option → Key Config (defaults match the other ports).
* 📁 Recommended folder: `sd:/switch/touhou/touhou14/`, next to the other ports.

Put `touhou14.nro`, `th14.dat`, `thbgm.dat` and `msgothic.ttc` (ver 1.00b) in the folder and launch from hbmenu. Starting takes about 12 seconds: the drawing programs the game uses most are built behind the loading screen. If it runs out of memory from the album, start hbmenu by holding **R** while launching a game.

Controls: B shoot/confirm, A bomb/cancel, L/ZL focus, R/ZR skip dialogue, + pause; rebindable in Option → Key Config.
