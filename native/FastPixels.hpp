// Faster CPU conversion for the renderer's texture uploads (portable/sdl/
// Renderer.cpp, Renderer::surface): the original tests the pixel format for
// every pixel. Same bytes out for the three common formats; any other format
// keeps the original loop (returns false).
#pragma once
#include <cstdint>

namespace th14n {
// kind: 1 BGRA8 -> RGBA8, 2 BGRX8 -> RGB8, 3 BGR8 -> RGB8.
inline bool fast_pixels(int kind, const std::uint8_t* data, std::uint32_t pitch, std::uint32_t width, std::uint32_t height, std::uint8_t* out) {
    if (kind < 1 || kind > 3) return false;
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* p = data + std::uint64_t(y) * pitch;
        if (kind == 1) {
            std::uint8_t* o = out + std::uint64_t(y) * width * 4;
            for (std::uint32_t x = 0; x < width; ++x, p += 4, o += 4) { o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; o[3] = p[3]; }
        } else {
            std::uint8_t* o = out + std::uint64_t(y) * width * 3;
            const std::uint32_t step = kind == 2 ? 4 : 3;
            for (std::uint32_t x = 0; x < width; ++x, p += step, o += 3) { o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; }
        }
    }
    return true;
}
}
