#pragma once
#include <cstdint>

namespace th14n {
// Switch controllers, read once per frame by main.cpp before the game ticks.
// Pad button numbers (the game's Key Config): 0 B, 1 A, 2 L/ZL, 3 R/ZR, 4 +,
// 5 X, 6 Y - the same layout as the other Touhou Switch ports.
void pad_init();
void pad_poll();
// Fills the game's DirectInput-style button array (128 = down) and the stick
// (-1000..1000; the D-pad wins); returns the pressed buttons as a bit mask.
std::uint32_t pad_sample(std::uint8_t* buttons, std::uint32_t count, std::int32_t& x, std::int32_t& y);
}
