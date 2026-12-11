#include "Fonts.hpp"
#include <SDL3/SDL.h>
#include <cstdint>
#include <cstring>
#include <unistd.h>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace th14n {
namespace {
const std::uint16_t cp932[65536] = {
#include "cp932_table.inc"
};
bool exists(const char* path) { return access(path, F_OK) == 0; }

// MS Gothic is the font the game was made for; on the console, the system's
// Japanese font (Nintendo's standard shared font) stands in when it is absent.
// Font files are read into memory once: FreeType reads a font in many small
// pieces, and the game opens MS Gothic once per text size, which took tens of
// seconds from the SD card.
const std::vector<unsigned char>* font_file(const char* path) {
    static std::unordered_map<std::string, std::vector<unsigned char>> files;
    auto it = files.find(path);
    if (it != files.end()) return it->second.empty() ? nullptr : &it->second;
    std::vector<unsigned char>& data = files[path];
    if (std::FILE* f = std::fopen(path, "rb")) {
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (size > 0) {
            data.resize(size_t(size));
            if (std::fread(data.data(), 1, data.size(), f) != data.size()) data.clear();
        }
        std::fclose(f);
    }
    return data.empty() ? nullptr : &data;
}
TTF_Font* open_font(const char* path, float height) {
    if (const auto* data = font_file(path)) {
        SDL_IOStream* io = SDL_IOFromConstMem(data->data(), data->size());
        return io ? TTF_OpenFontIO(io, true, height) : nullptr;
    }
#ifdef __SWITCH__
    if (std::strcmp(path, "msgothic.ttc") == 0) {
        static bool loaded = false;
        static PlFontData data{};
        if (!loaded) {
            loaded = R_SUCCEEDED(plInitialize(PlServiceType_User)) &&
                     R_SUCCEEDED(plGetSharedFontByType(&data, PlSharedFontType_Standard));
            if (!loaded) return nullptr;
        }
        SDL_IOStream* io = SDL_IOFromConstMem(data.address, data.size);
        return io ? TTF_OpenFontIO(io, true, height) : nullptr;
    }
#endif
    return nullptr;
}
}

TTF_Font* open_ui_font(float height) { return open_font("msgothic.ttc", height); }

void* cp932_table(std::size_t* length) {
    void* copy = SDL_malloc(sizeof cp932);
    if (!copy) return nullptr;
    std::memcpy(copy, cp932, sizeof cp932);
    *length = sizeof cp932;
    return copy;
}

bool open_font_pair(const char* primary, const char* secondary, float height, TTF_Font*& font, TTF_Font*& fallback) {
    font = open_font(primary, height);
    fallback = open_font(secondary, height);
    if (!font) { font = fallback; fallback = nullptr; }
    if (!font) return false;
    if (fallback && !TTF_AddFallbackFont(font, fallback)) { TTF_CloseFont(fallback); fallback = nullptr; }
    return true;
}
}
