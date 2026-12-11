// Music straight from thbgm.dat.
//
// The web build converts thbgm.dat into one Ogg file per track and the
// runtime opens "/music/<track>.ogg" with miniaudio. Here those names are
// served by a miniaudio VFS instead: each one is a WAV file made of a 44-byte
// header followed by the track's PCM slice of thbgm.dat, at the offset and
// size given by the game's own thbgm.fmt. The decoder then sees exactly the
// retail PCM (same frame count, loop points and Continue offsets).
//
// Included by Th14MusicStream.hpp after the miniaudio implementation.
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace th14n {
// Host.cpp: moves the calling thread to a core (Switch) and changes its priority.
void thread_setup(int core, int priority_delta);
double now_ms();
void log(const char* format, ...);

// Read-ahead for one open track. A loader thread (core 2) keeps the next ~12 s
// of the track and the first ~1.5 s after its loop point in memory, so the
// mixer, which runs on the audio thread with the audio lock held, copies from
// memory instead of waiting for the SD card. Opening a track and seeking in
// it read the block at the new position on the calling thread first (one
// 64 KB read); a range that is still not in memory is read directly, as before.
class BgmCache {
public:
    static constexpr std::uint32_t block = 64 * 1024, ahead = 32, pinned = 4;
    BgmCache(std::uint32_t offset, std::uint32_t size, std::uint32_t loop) : offset(offset), size(size) {
        blocks = (size + block - 1) / block;
        where.assign(blocks, -1);
        for (std::uint32_t b = loop / block; b < blocks && b < loop / block + pinned; ++b) pins.push_back(b);
        slots.resize(ahead + pinned + 4);
        for (auto& slot : slots) slot.data.reset(new std::uint8_t[block]);
        loader = std::thread([this] { run(); });
    }
    ~BgmCache() {
        { std::lock_guard<std::mutex> lock(mutex); stop = true; }
        wake.notify_one();
        loader.join();
    }
    // Makes sure the block holding `position` (track PCM bytes) is in memory,
    // reading it on the calling thread if needed.
    void prime(std::uint64_t position, std::FILE* file) {
        std::unique_lock<std::mutex> lock(mutex);
        const std::uint32_t b = std::uint32_t(position / block);
        if (b >= blocks) return;
        if (b != reader) { reader = b; wake.notify_one(); }
        if (where[b] >= 0 || loading(b)) return;
        const int s = free_slot();
        if (s < 0) return;
        load(lock, s, b, file);
    }
    // Copies from memory what it can of [position, position + bytes) (track
    // PCM bytes) and returns how much.
    size_t copy(std::uint64_t position, std::uint8_t* out, size_t bytes) {
        std::lock_guard<std::mutex> lock(mutex);
        const std::uint32_t at = std::uint32_t(position / block);
        if (at != reader) { reader = at; wake.notify_one(); }
        size_t done = 0;
        while (done < bytes) {
            const std::uint64_t p = position + done;
            const std::uint32_t b = std::uint32_t(p / block), within = std::uint32_t(p % block);
            if (b >= blocks || where[b] < 0) break;
            const Slot& slot = slots[size_t(where[b])];
            if (within >= slot.bytes) break;
            const size_t take = std::min<size_t>(bytes - done, slot.bytes - within);
            std::memcpy(out + done, slot.data.get() + within, take);
            done += take;
        }
        return done;
    }
private:
    struct Slot { std::int64_t block = -1; std::uint32_t bytes = 0; bool loading = false; std::unique_ptr<std::uint8_t[]> data; };
    std::uint32_t offset, size, blocks = 0, reader = 0;
    std::vector<std::uint32_t> pins;
    std::vector<int> where;       // block -> slot holding it (loaded), or -1
    std::vector<Slot> slots;
    std::mutex mutex;
    std::condition_variable wake;
    std::thread loader;
    bool stop = false;

    bool is_pinned(std::int64_t b) const { for (auto p : pins) if (p == b) return true; return false; }
    bool loading(std::int64_t b) const { for (const auto& s : slots) if (s.loading && s.block == b) return true; return false; }
    bool wanted_block(std::int64_t b) const { return b >= 0 && b < std::int64_t(blocks) && where[size_t(b)] < 0 && !loading(b); }
    // The next block to load: the two after the reader, the loop start, then
    // the rest of the ~12 s ahead.
    std::int64_t wanted() const {
        for (std::uint32_t b = reader; b < reader + 2; ++b) if (wanted_block(b)) return b;
        for (auto p : pins) if (wanted_block(p)) return p;
        for (std::uint32_t b = reader; b < reader + ahead; ++b) if (wanted_block(b)) return b;
        return -1;
    }
    int free_slot() const {
        int best = -1;
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto& slot = slots[i];
            if (slot.loading) continue;
            if (slot.block < 0) return int(i);
            if (is_pinned(slot.block) || (slot.block >= reader && slot.block < std::int64_t(reader) + ahead)) continue;
            if (best < 0) best = int(i);
        }
        return best;
    }
    // Reads block b into slot s; the lock is released during the read.
    bool load(std::unique_lock<std::mutex>& lock, int s, std::uint32_t b, std::FILE* file) {
        Slot& slot = slots[size_t(s)];
        if (slot.block >= 0) where[size_t(slot.block)] = -1;
        slot.block = b; slot.bytes = 0; slot.loading = true;
        const std::uint32_t n = std::min<std::uint32_t>(block, size - b * block);
        lock.unlock();
        const bool ok = std::fseek(file, long(offset + b * block), SEEK_SET) == 0 && std::fread(slot.data.get(), 1, n, file) == n;
        lock.lock();
        slot.loading = false;
        if (!ok) { slot.block = -1; return false; }
        slot.bytes = n;
        where[b] = s;
        return true;
    }
    void run() {
        thread_setup(2, -1);
        std::FILE* file = std::fopen("thbgm.dat", "rb");
        if (file) std::setvbuf(file, nullptr, _IONBF, 0);
        std::unique_lock<std::mutex> lock(mutex);
        while (!stop && file) {
            const std::int64_t b = wanted();
            const int s = b < 0 ? -1 : free_slot();
            if (b < 0 || s < 0) { wake.wait(lock); continue; }
            if (!load(lock, s, std::uint32_t(b), file)) break;
        }
        lock.unlock();
        if (file) std::fclose(file);
    }
};

inline std::vector<std::uint8_t>& bgm_formats() { static std::vector<std::uint8_t> formats; return formats; }
inline void set_bgm_formats(const std::vector<std::uint8_t>& formats) { bgm_formats() = formats; }

struct BgmFile {
    std::FILE* file = nullptr;
    std::uint32_t offset = 0, size = 0;
    std::uint64_t position = 0;
    long file_position = -1;
    std::uint8_t header[44]{};
    std::unique_ptr<BgmCache> cache;
};

inline std::uint32_t bgm_word(const std::uint8_t* p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
inline std::uint16_t bgm_half(const std::uint8_t* p) { std::uint16_t v; std::memcpy(&v, p, 2); return v; }

// "/music/th14_01.ogg" (or .flac) -> the thbgm.fmt record of "th14_01.wav".
inline const std::uint8_t* bgm_record(const char* path) {
    std::string name = path ? path : "";
    const auto slash = name.find_last_of('/');
    if (slash != std::string::npos) name.erase(0, slash + 1);
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos) return nullptr;
    name.resize(dot);
    name += ".wav";
    const auto& f = bgm_formats();
    for (std::size_t n = 0; n + 52 <= f.size(); n += 52)
        if (std::strncmp(reinterpret_cast<const char*>(f.data() + n), name.c_str(), 16) == 0) return f.data() + n;
    return nullptr;
}

inline ma_result bgm_open(ma_vfs*, const char* path, ma_uint32 mode, ma_vfs_file* out) {
    if (!out) return MA_INVALID_ARGS;
    *out = nullptr;
    if (mode & MA_OPEN_MODE_WRITE) return MA_ACCESS_DENIED;
    const auto* r = bgm_record(path);
    if (!r) return MA_DOES_NOT_EXIST;
    const std::uint16_t channels = bgm_half(r + 34), align = bgm_half(r + 44), bits = bgm_half(r + 46);
    const std::uint32_t rate = bgm_word(r + 36), offset = bgm_word(r + 16), size = bgm_word(r + 28), loop = bgm_word(r + 24);
    std::FILE* file = std::fopen("thbgm.dat", "rb");
    if (!file) return MA_DOES_NOT_EXIST;
    auto* b = new BgmFile;
    b->file = file; b->offset = offset; b->size = size;
    b->cache.reset(new BgmCache(offset, size, loop < size ? loop : 0));
    b->cache->prime(0, file);
    b->file_position = -1;
    auto* w = b->header;
    const auto put32 = [&](int at, std::uint32_t v) { std::memcpy(w + at, &v, 4); };
    const auto put16 = [&](int at, std::uint16_t v) { std::memcpy(w + at, &v, 2); };
    std::memcpy(w, "RIFF", 4); put32(4, 36 + size); std::memcpy(w + 8, "WAVEfmt ", 8);
    put32(16, 16); put16(20, 1); put16(22, channels); put32(24, rate); put32(28, rate * align);
    put16(32, align); put16(34, bits); std::memcpy(w + 36, "data", 4); put32(40, size);
    *out = b;
    return MA_SUCCESS;
}
inline ma_result bgm_open_w(ma_vfs*, const wchar_t*, ma_uint32, ma_vfs_file*) { return MA_NOT_IMPLEMENTED; }
inline ma_result bgm_close(ma_vfs*, ma_vfs_file file) {
    auto* b = static_cast<BgmFile*>(file);
    if (b) { b->cache.reset(); if (b->file) std::fclose(b->file); delete b; }
    return MA_SUCCESS;
}
inline ma_result bgm_read(ma_vfs*, ma_vfs_file file, void* dst, size_t bytes, size_t* read) {
    auto* b = static_cast<BgmFile*>(file);
    auto* out = static_cast<std::uint8_t*>(dst);
    const std::uint64_t total = 44ull + b->size;
    size_t done = 0;
    while (done < bytes && b->position < total) {
        if (b->position < 44) {
            const size_t n = size_t(std::min<std::uint64_t>(44 - b->position, bytes - done));
            std::memcpy(out + done, b->header + b->position, n);
            done += n; b->position += n;
            continue;
        }
        const size_t n = size_t(std::min<std::uint64_t>(total - b->position, bytes - done));
        if (b->cache) {
            const size_t cached = b->cache->copy(b->position - 44, out + done, n);
            done += cached; b->position += cached;
            if (cached == n) continue;
        }
        // Not in memory yet: read it here (counted in the log when slow).
        const size_t rest = size_t(std::min<std::uint64_t>(total - b->position, bytes - done));
        const long at = long(b->offset + (b->position - 44));
        const double started = now_ms();
        if (b->file_position != at && std::fseek(b->file, at, SEEK_SET) != 0) { b->file_position = -1; break; }
        const size_t got = std::fread(out + done, 1, rest, b->file);
        b->file_position = at + long(got);
        const double took = now_ms() - started;
        static unsigned slow_reads = 0;
        if (took > 8 && slow_reads < 40) { ++slow_reads; log("music read from SD on the audio thread: %u bytes in %.1f ms", unsigned(rest), took); }
        done += got; b->position += got;
        if (got != rest) break;
    }
    if (read) *read = done;
    return done == 0 && bytes != 0 ? MA_AT_END : MA_SUCCESS;
}
inline ma_result bgm_write(ma_vfs*, ma_vfs_file, const void*, size_t, size_t*) { return MA_ACCESS_DENIED; }
inline ma_result bgm_seek(ma_vfs*, ma_vfs_file file, ma_int64 offset, ma_seek_origin origin) {
    auto* b = static_cast<BgmFile*>(file);
    const std::int64_t total = 44ll + b->size;
    std::int64_t base = origin == ma_seek_origin_start ? 0 : origin == ma_seek_origin_current ? std::int64_t(b->position) : total;
    const std::int64_t next = base + offset;
    if (next < 0 || next > total) return MA_INVALID_ARGS;
    b->position = std::uint64_t(next);
    if (b->cache && b->position >= 44 && b->position < std::uint64_t(total)) { b->cache->prime(b->position - 44, b->file); b->file_position = -1; }
    return MA_SUCCESS;
}
inline ma_result bgm_tell(ma_vfs*, ma_vfs_file file, ma_int64* cursor) {
    *cursor = ma_int64(static_cast<BgmFile*>(file)->position);
    return MA_SUCCESS;
}
inline ma_result bgm_info(ma_vfs*, ma_vfs_file file, ma_file_info* info) {
    info->sizeInBytes = 44ull + static_cast<BgmFile*>(file)->size;
    return MA_SUCCESS;
}
inline ma_vfs* bgm_vfs() {
    static ma_vfs_callbacks callbacks{bgm_open, bgm_open_w, bgm_close, bgm_read, bgm_write, bgm_seek, bgm_tell, bgm_info};
    return &callbacks;
}
inline ma_result open_music(std::string& path, const ma_decoder_config& config, ma_decoder& decoder) {
    return ma_decoder_init_vfs(bgm_vfs(), path.c_str(), &config, &decoder);
}
} // namespace th14n
