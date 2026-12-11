#pragma once
#include <SDL3_ttf/SDL_ttf.h>
#include <cstddef>

namespace th14n {
// The CP932 -> UTF-16 table (65536 little-endian u16) in a buffer the caller
// releases with SDL_free, like the web build's /fonts/cp932.bin.
void* cp932_table(std::size_t* length);
// Opens the primary font (MS Gothic, or Unifont for translations) and, when
// present, the secondary one as its fallback. Without msgothic.ttc the Switch
// build uses the console's Japanese system font instead.
// MS Gothic, or the console font without it (the native loading screen).
TTF_Font* open_ui_font(float height);
bool open_font_pair(const char* primary, const char* secondary, float height, TTF_Font*& font, TTF_Font*& fallback);
}
