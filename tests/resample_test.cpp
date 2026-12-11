// Checks native/FastResample.inc against the original triangle filter
// (ImageResample.cpp's triangle_filtered, kept as the reference path) on every
// half-resolution texture of a th14.dat: both precisions, normal and low
// colour, at several display widths (960 is the Switch's). Prints timings.
// Usage: resample_test path/to/th14.dat [display widths, default 960 640 800 1200]
#include "Archive.hpp"
#include "TextureImage.hpp"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace th11;
namespace th11 { extern bool th14n_resample_reference; }
namespace th14n {
double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void log(const char*, ...) {}
void thread_setup(int, int) {}
}

template<class T> static T rd(const u8* p) { T v; std::memcpy(&v, p, sizeof v); return v; }

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 2;
    std::vector<u8> data;
    { std::fseek(f, 0, SEEK_END); data.resize(size_t(std::ftell(f))); std::fseek(f, 0, SEEK_SET); if (std::fread(data.data(), 1, data.size(), f) != data.size()) return 2; std::fclose(f); }
    Archive archive;
    if (!archive.open(data.data(), u32(data.size()), 14)) { std::puts("archive open failed"); return 2; }
    std::vector<AnmTexture> textures;
    for (u32 i = 0; i < archive.entries.size(); ++i) {
        const auto& e = archive.entries[i];
        if (e.name.size() < 4 || e.name.compare(e.name.size() - 4, 4, ".anm")) continue;
        std::vector<u8> anm;
        if (!archive.read(i, anm)) { std::printf("read failed: %s\n", e.name.c_str()); return 2; }
        u32 base = 0;
        for (;;) {
            if (base + 64 > anm.size()) break;
            const u8* h = anm.data() + base;
            const u32 stride = rd<u32>(h + 36);
            const u32 size = stride ? stride : u32(anm.size()) - base;
            if (h[32] && h[34]) {
                const u32 tex = rd<u32>(h + 28);
                AnmTexture t;
                t.name = e.name;
                t.kind = AnmTexture::Kind::Embedded;
                t.width = rd<u16>(h + 10); t.height = rd<u16>(h + 12); t.format = rd<u16>(h + 14);
                t.half_resolution = true;
                t.pixel_format = rd<u16>(h + tex + 6); t.pixel_width = rd<u16>(h + tex + 8); t.pixel_height = rd<u16>(h + tex + 10);
                const u32 bytes = rd<u32>(h + tex + 12);
                t.pixels.assign(h + tex + 16, h + tex + 16 + bytes);
                textures.push_back(std::move(t));
            }
            if (!stride || base + size >= anm.size()) break;
            base += size;
        }
    }
    unsigned compared = 0, mismatches = 0, failures = 0;
    double ref_ms = 0, fast_ms = 0;
    unsigned long long pixels960 = 0;
    std::vector<u32> widths;
    for (int i = 2; i < argc; ++i) widths.push_back(u32(std::strtoul(argv[i], nullptr, 10)));
    if (widths.empty()) widths = {960u, 640u, 800u, 1200u};
    for (const u32 width : widths) {
        for (const bool high : {false, true}) for (const bool low : {false, true}) {
            for (const auto& t : textures) {
                TextureImage a, b;
                th14n_resample_reference = true;
                const double t0 = th14n::now_ms();
                const bool ra = a.load(t, low, high, width);
                const double t1 = th14n::now_ms();
                th14n_resample_reference = false;
                const bool rb = b.load(t, low, high, width);
                const double t2 = th14n::now_ms();
                ++compared;
                if (width == 960 && !low) { ref_ms += t1 - t0; fast_ms += t2 - t1; if (!high) pixels960 += u64(t.pixel_width) * t.pixel_height; }
                if (!ra) ++failures;
                if (ra != rb || a.width != b.width || a.height != b.height || a.pitch != b.pitch || a.packed_format != b.packed_format || a.format != b.format || a.pixels != b.pixels) {
                    size_t diff = 0;
                    for (size_t k = 0; k < std::min(a.pixels.size(), b.pixels.size()); ++k) diff += a.pixels[k] != b.pixels[k];
                    if (++mismatches <= 20)
                        std::printf("MISMATCH %s %ux%u fmt %u width %u high %d low %d: ok %d/%d, %zu bytes differ\n", t.name.c_str(), t.pixel_width, t.pixel_height, t.pixel_format, width, high, low, ra, rb, diff);
                }
            }
        }
    }
    std::printf("%zu half-resolution textures, %u filter runs compared, %u mismatches, %u failed in both\n", textures.size(), compared, mismatches, failures);
    std::printf("width 960 (both precisions, normal colour): original %.0f ms, fast %.0f ms; %.1f Mpixel per pass\n", ref_ms, fast_ms, pixels960 / 1e6);
    return mismatches ? 1 : 0;
}
