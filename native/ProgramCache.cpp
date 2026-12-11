// Linked GL programs saved to the game folder (shaders.bin) and loaded back
// with glProgramBinary on later runs. The renderer builds one program per
// combination of drawing state the first time it is used; on the Switch's
// driver each build takes a long time, which showed as hitches in menus and
// stages. Entries are keyed by the shader sources and the GL driver strings,
// so a different driver or runtime version simply misses the cache.
#include <GLES3/gl3.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace th14n {
void warm_note(double took);
double now_ms();
void log(const char* format, ...);
void write_file_later(const char* path, const std::string& text);
namespace {
struct Entry { GLenum format; std::vector<unsigned char> data; };
std::unordered_map<std::uint64_t, Entry> entries;
std::string vertex_source;
bool loaded = false, supported = false;
const char* path = "shaders.bin";
const char magic[8] = {'T', 'H', '1', '4', 'S', 'C', '1', 0};

std::uint64_t fnv(std::uint64_t h, const std::string& s) {
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    return h;
}
std::uint64_t key(const std::string& fragment) {
    const auto str = [](GLenum name) { const char* v = reinterpret_cast<const char*>(glGetString(name)); return std::string(v ? v : ""); };
    std::uint64_t h = 1469598103934665603ull;
    h = fnv(h, str(GL_RENDERER)); h = fnv(h, str(GL_VERSION));
    h = fnv(h, vertex_source); h = fnv(h, std::string(1, '\0')); h = fnv(h, fragment);
    return h;
}
void load() {
    loaded = true;
    GLint formats = 0;
    glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
    supported = formats > 0;
    log("program cache: %d binary format(s)%s", formats, supported ? "" : ", disabled");
    if (!supported) return;
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return;
    char head[8];
    if (std::fread(head, 1, 8, f) == 8 && std::equal(head, head + 8, magic)) {
        for (;;) {
            std::uint64_t k; std::uint32_t format, size;
            if (std::fread(&k, 8, 1, f) != 1 || std::fread(&format, 4, 1, f) != 1 || std::fread(&size, 4, 1, f) != 1) break;
            if (size > (64u << 20)) break;
            Entry e{GLenum(format), std::vector<unsigned char>(size)};
            if (size && std::fread(e.data.data(), 1, size, f) != size) break;
            entries[k] = std::move(e);
        }
    }
    std::fclose(f);
    log("program cache: %u program(s) in %s", unsigned(entries.size()), path);
}
}

void program_cache_vertex(const std::string& source) { vertex_source = source; }

// Warm-up. The programs the game draws with most (shaders.txt, learned from
// earlier runs; a built-in list on the first run) are built first, then the
// runtime's own list while the whole warm-up stays under a time budget: on a
// slow driver the rest use the general program instead of a long start.
namespace {
double warm_spent = 0;
bool warm_stopped = false, warm_learned_phase = false;
unsigned warm_built = 0;
}
bool warm_allowed() {
    if (warm_stopped) return false;
    if (warm_spent > (warm_learned_phase ? 15000.0 : 2500.0)) { warm_stopped = !warm_learned_phase; return false; }
    return true;
}
void warm_phase(bool learned) { warm_learned_phase = learned; }
void warm_note(double took) { warm_spent += took; ++warm_built; }
void warm_done(size_t programs) {
    log("program warm-up: %u specialised program(s) in %.0f ms (%u built)%s", unsigned(programs), warm_spent, warm_built,
        warm_stopped ? ", the rest stopped by the time budget" : "");
}

// Program keys in use: batches drawn per key, and how many of them fell back
// to the general program. Keys drawn often go to shaders.txt (kept in the
// order they were first learned) for the next start's warm-up.
namespace {
using Key = std::array<unsigned, 10>;
std::map<Key, std::pair<std::uint64_t, std::uint64_t>> used; // batches, of which general
std::vector<Key> learned;
bool learned_loaded = false;
const char* keys_path = "shaders.txt";
// Title screen and stage 1 (desktop measurement): the first run builds these
// before the runtime's list.
const std::vector<Key> builtin_keys = {
    {1, 1, 0, 3, 3, 1, 0, 1, 0, 6}, {1, 0, 0, 3, 3, 1, 0, 1, 0, 6}, {1, 1, 0, 1, 1, 0, 0, 0, 0, 6},
    {3, 1, 0, 3, 3, 1, 2, 1, 2, 6}, {1, 0, 0, 1, 1, 0, 0, 0, 0, 6}, {1, 1, 0, 1, 1, 0, 2, 0, 2, 6},
    {3, 1, 1, 3, 3, 1, 2, 1, 2, 6},
};
void load_learned() {
    learned_loaded = true;
    if (std::FILE* f = std::fopen(keys_path, "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            if (line[0] == '#') continue;
            Key k{};
            unsigned n = 0;
            char* at = line;
            for (; n < 10; ++n) {
                char* end = nullptr;
                const unsigned long v = std::strtoul(at, &end, 10);
                if (end == at) break;
                k[n] = unsigned(v);
                at = end;
            }
            if (n == 10 && std::find(learned.begin(), learned.end(), k) == learned.end()) learned.push_back(k);
        }
        std::fclose(f);
        log("program keys: %u learned in %s", unsigned(learned.size()), keys_path);
        return;
    }
    learned = builtin_keys;
}
}
const std::vector<std::array<unsigned, 10>>& learned_program_keys() {
    if (!learned_loaded) load_learned();
    return learned;
}
void program_key_used(const unsigned* key, bool general) {
    Key k;
    std::copy(key, key + 10, k.begin());
    auto& c = used[k];
    ++c.first;
    if (general) ++c.second;
}
// Every few seconds from main.cpp: new often-drawn keys are added to
// shaders.txt; the log gets the keys still on the general program.
void program_keys_review(bool report) {
    if (!learned_loaded) load_learned();
    std::vector<std::pair<std::uint64_t, Key>> fresh;
    for (const auto& [k, c] : used)
        if (c.first >= 300 && std::find(learned.begin(), learned.end(), k) == learned.end()) fresh.push_back({c.first, k});
    if (!fresh.empty()) {
        std::sort(fresh.begin(), fresh.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& f : fresh) learned.push_back(f.second);
        std::string text = "# Touhou 14: drawing states built at start (learned while playing)\n";
        for (const auto& k : learned) {
            for (unsigned i = 0; i < 10; ++i) text += std::to_string(k[i]) + (i < 9 ? " " : "\n");
        }
        write_file_later(keys_path, text);
        log("program keys: %u new often-drawn state(s), %u in %s for the next start", unsigned(fresh.size()), unsigned(learned.size()), keys_path);
    }
    if (!report) return;
    std::uint64_t total = 0, general = 0;
    unsigned general_keys = 0;
    for (const auto& [k, c] : used) { total += c.first; general += c.second; if (c.second) ++general_keys; }
    log("program keys: %u in use, %llu batches, %llu on the general program (%u key(s))", unsigned(used.size()),
        (unsigned long long)total, (unsigned long long)general, general_keys);
}

// Called with a fresh program object: true when it was restored and linked.
bool program_cache_restore(GLuint program, const std::string& fragment) {
    if (!loaded) load();
    if (!supported) return false;
    auto it = entries.find(key(fragment));
    if (it == entries.end()) return false;
    glProgramBinary(program, it->second.format, it->second.data.data(), GLsizei(it->second.data.size()));
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) { entries.erase(it); return false; }
    return true;
}

// Called after a program was compiled and linked from source.
void program_cache_store(GLuint program, const std::string& fragment, double started) {
    if (!loaded) load();
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    const double took = now_ms() - started;
    warm_note(took);
    if (took > 10) log("program built in %.1f ms", took);
    if (!supported || !ok) return;
    GLint length = 0;
    glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
    if (length <= 0) return;
    Entry e{0, std::vector<unsigned char>(size_t(length))};
    GLsizei written = 0;
    glGetProgramBinary(program, length, &written, &e.format, e.data.data());
    if (written <= 0) return;
    e.data.resize(size_t(written));
    const std::uint64_t k = key(fragment);
    std::FILE* f = std::fopen(path, "r+b");
    if (!f) { f = std::fopen(path, "wb"); if (f) std::fwrite(magic, 1, 8, f); }
    else std::fseek(f, 0, SEEK_END);
    if (f) {
        const std::uint32_t format = e.format, size = std::uint32_t(e.data.size());
        std::fwrite(&k, 8, 1, f); std::fwrite(&format, 4, 1, f); std::fwrite(&size, 4, 1, f);
        std::fwrite(e.data.data(), 1, e.data.size(), f);
        std::fclose(f);
    }
    entries[k] = std::move(e);
}
}
