// Touhou 14 for Nintendo Switch: native entry point.
//
// The TH14 runtime (eagler-touhou ports/th14) brings its own SDL3 host
// (Application.cpp): window, GL context, audio, joystick, touch and saves.
// The browser used to call its exports and run its frame loop; here main()
// does that: it moves into the game folder, initialises the runtime, starts
// its loop and runs one iteration per vsync.
#include "Host.hpp"
#include "Pad.hpp"
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef TH14_AUDIO_THREAD
#include <atomic>
#include <thread>
extern "C" void th14n_audio_pump();
#endif
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

extern "C" void th11_key(unsigned scan, unsigned down);

namespace th14n {
// th14-switch.log: lines are queued and written by a helper thread twice a
// second (each write to the SD card used to happen on the game thread, and
// the slow-frame lines of a lagging stage meant dozens of them a second).
// Small files (shaders.txt) go out the same way.
namespace {
std::FILE* log_file = nullptr;
std::mutex log_mutex;
std::condition_variable log_wake;
std::string log_queue;
std::vector<std::pair<std::string, std::string>> file_queue;
bool log_stopping = false, log_async = false;
std::thread log_thread;
void write_queued(std::unique_lock<std::mutex>& lock) {
    std::string lines;
    lines.swap(log_queue);
    auto files = std::move(file_queue);
    file_queue.clear();
    lock.unlock();
    if (log_file && !lines.empty()) { std::fwrite(lines.data(), 1, lines.size(), log_file); std::fflush(log_file); }
    for (const auto& [path, text] : files)
        if (std::FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(text.data(), 1, text.size(), f); std::fclose(f); }
    lock.lock();
}
void log_writer() {
    thread_setup(2, 1); // below the game threads: not urgent
    std::unique_lock<std::mutex> lock(log_mutex);
    while (!log_stopping) {
        log_wake.wait_for(lock, std::chrono::milliseconds(500));
        write_queued(lock);
    }
    write_queued(lock);
}
void log_start() {
    std::lock_guard<std::mutex> lock(log_mutex);
    log_thread = std::thread(log_writer);
    log_async = true;
}
void log_stop() {
    {
        std::lock_guard<std::mutex> lock(log_mutex);
        if (!log_async) return;
        log_async = false;
        log_stopping = true;
    }
    log_wake.notify_one();
    log_thread.join();
}
}
void log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    char line[512];
    const int stamp = std::snprintf(line, sizeof line, "[%8.3f] ", now_ms() / 1000.0);
    std::vsnprintf(line + stamp, sizeof line - size_t(stamp), format, args);
    va_end(args);
#ifndef __SWITCH__
    std::fprintf(stderr, "%s\n", line);
#endif
    std::lock_guard<std::mutex> lock(log_mutex);
    if (log_async) { log_queue += line; log_queue += '\n'; }
    else if (log_file) { std::fprintf(log_file, "%s\n", line); std::fflush(log_file); }
}
void write_file_later(const char* path, const std::string& text) {
    std::lock_guard<std::mutex> lock(log_mutex);
    file_queue.emplace_back(path, text);
    log_wake.notify_one();
}

// Frame timing, summed over windows of 120 frames: the whole frame (game
// update, drawing, audio pump, buffer swap) and the part outside the swap.
// Frames over 60 ms are listed one by one.
namespace {
struct FrameWindow {
    unsigned frames = 0, late = 0;
    double total = 0, cpu = 0, swap = 0, worst = 0, worst_cpu = 0;
} window;
unsigned window_first = 0, frames_seen = 0, hitches = 0;
struct RenderStats { unsigned calls, batches, uploadBytes, readBytes, frames, presentations, bufferReplacements, bufferSubUpdates,
    vertexUploadBytes, directBytes, copiedBytes, layoutSetups, textureBinds, framebufferBinds, programCompiles, genericBatches, resamples; };
RenderStats render_last{};
}
}
extern "C" const th14n::RenderStats* sdl_stats();
namespace th14n {
void frame_report(bool ok, double milliseconds, unsigned ticks) {
    if (!ok) log("frame: the game stopped");
    const double swap = take_swap_time(), cpu = milliseconds - swap;
    ++frames_seen;
    window.frames++;
    window.total += milliseconds; window.cpu += cpu; window.swap += swap;
    if (milliseconds > 20) ++window.late;
    if (milliseconds > window.worst) window.worst = milliseconds;
    if (cpu > window.worst_cpu) window.worst_cpu = cpu;
    if (milliseconds > 60 && hitches < 200) {
        ++hitches;
        log("hitch: %.1f ms (swap %.1f ms), %u ticks, phase %u, resource %s", milliseconds, swap, ticks, th11_phase(), th11_last_resource());
    }
    if (window.frames < 120) return;
    const RenderStats* r = sdl_stats();
    const RenderStats now = r ? *r : RenderStats{};
    const unsigned n = window.frames;
    if (window.late || frames_seen % 1800 < 120)
        log("frames %u-%u, phase %u: %u over 20 ms; frame avg %.1f max %.1f ms; outside swap avg %.1f max %.1f ms; swap avg %.1f ms; "
            "per frame %u draws, %u batches (%u general), %u texture binds, %u target binds",
            window_first, window_first + n - 1, th11_phase(), window.late, window.total / n, window.worst, window.cpu / n, window.worst_cpu,
            window.swap / n, (now.calls - render_last.calls) / n, (now.batches - render_last.batches) / n,
            (now.genericBatches - render_last.genericBatches) / n, (now.textureBinds - render_last.textureBinds) / n,
            (now.framebufferBinds - render_last.framebufferBinds) / n);
    render_last = now;
    window_first += n;
    window = FrameWindow{};
}
}
using namespace th14n;

namespace {
bool exists(const std::string& path) { return access(path.c_str(), F_OK) == 0; }

// Where th14.dat is: the NRO's own folder first, then the usual places.
std::string find_game_folder(int argc, char** argv) {
    if (argc > 1 && argv[1][0]) return argv[1];
    std::vector<std::string> candidates;
    if (argc > 0 && argv[0]) {
        std::string self = argv[0];
        const auto slash = self.find_last_of('/');
        if (slash != std::string::npos) candidates.push_back(self.substr(0, slash));
    }
#ifdef __SWITCH__
    for (const char* base : {"sdmc:/switch/touhou/", "sdmc:/", "sdmc:/switch/", "sdmc:/touhou/", "sdmc:/games/", "sdmc:/roms/"})
        for (const char* name : {"touhou14", "th14"}) candidates.push_back(std::string(base) + name);
#else
    candidates.push_back(".");
#endif
    for (const auto& c : candidates) if (exists(c + "/th14.dat")) return c;
    return candidates.empty() ? "." : candidates.front();
}

// Desktop test input: TH14_SCRIPT is a file of "frame scancode down" lines
// (DirectInput scancodes: 2c Z, 2d X, 2a Shift, 01 Esc, 1c Enter, c8/d0/cb/cd
// arrows), applied before that frame.
struct ScriptEvent { unsigned frame, scan, down; };
std::vector<ScriptEvent> load_script() {
    std::vector<ScriptEvent> events;
    const char* path = std::getenv("TH14_SCRIPT");
    if (!path) return events;
    if (std::FILE* f = std::fopen(path, "r")) {
        unsigned frame, scan, down;
        while (std::fscanf(f, "%u %x %u", &frame, &scan, &down) == 3) events.push_back({frame, scan, down});
        std::fclose(f);
    }
    return events;
}

void write_snapshot(unsigned frame) {
    int w = 0, h = 0;
    if (!drawable_size(w, h)) return;
    std::vector<unsigned char> pixels(size_t(w) * h * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    char name[64];
    std::snprintf(name, sizeof name, "snap_%05u.ppm", frame);
    if (std::FILE* f = std::fopen(name, "wb")) {
        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int y = h - 1; y >= 0; --y)
            for (int x = 0; x < w; ++x) std::fwrite(&pixels[(size_t(y) * w + x) * 4], 1, 3, f);
        std::fclose(f);
    }
}
}

// th14.cfg and scoreth14.dat (only written when they changed).
void save_progress(const char* when) {
    const double started = now_ms();
    if (!th11_save_scores()) log("saving scores and settings failed (%s): %s", when, th11_error());
    else if (now_ms() - started > 5) log("scores and settings saved (%s) in %.1f ms", when, now_ms() - started);
}

// Shown on the console when the game cannot start (no window exists yet).
void fatal(const char* format, const std::string& detail) {
    log(format, detail.c_str());
    log_stop();
#ifdef __SWITCH__
    consoleInit(nullptr);
    std::printf("Touhou 14\n\n");
    std::printf(format, detail.c_str());
    std::printf("\n\nPut th14.dat, thbgm.dat and msgothic.ttc in sdmc:/switch/touhou/touhou14/\n(next to touhou14.nro).\n\nPress + to exit.\n");
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
#endif
}

int main(int argc, char** argv) {
    const std::string folder = find_game_folder(argc, argv);
    if (chdir(folder.c_str()) != 0) std::fprintf(stderr, "cannot enter %s\n", folder.c_str());
    thread_record_game_priority();
    log_file = std::fopen("th14-switch.log", "w");
    log_start();
#ifdef __SWITCH__
    // The runtime's own messages (loading steps, shader errors) go to a file
    // next to the saves.
    std::freopen("th14-console.log", "w", stdout);
    std::freopen("th14-errors.log", "w", stderr);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
#endif
    log("Touhou 14 for Switch: game folder %s", folder.c_str());
    if (!exists("th14.dat")) { fatal("th14.dat not found in %s", folder); return 1; }
    // The title music is played from it: without it the game stops there.
    if (!exists("thbgm.dat")) { fatal("thbgm.dat not found in %s", folder); return 1; }

    pad_init();
    log("initialising");
    if (!th11_initialize()) { fatal("The game could not start: %s", th11_error()); return 1; }
    log("initialised");
    {
        const auto str = [](GLenum name) { const char* v = reinterpret_cast<const char*>(glGetString(name)); return v ? v : "?"; };
        int w = 0, h = 0;
        drawable_size(w, h);
        log("GL: %s | %s | %s | surface %dx%d", str(GL_VERSION), str(GL_RENDERER), str(GL_SHADING_LANGUAGE_VERSION), w, h);
    }
#ifdef TH14_AUDIO_THREAD
    // Mixing runs here, every 4 ms, so a slow game frame cannot starve the
    // audio queue (the runtime's own per-frame pump also stays harmless).
    std::atomic<bool> audio_running{true};
    std::thread audio_thread([&] { audio_thread_setup(); while (audio_running.load()) { th14n_audio_pump(); SDL_Delay(4); } });
#endif
    th11_loop_start();
    if (!frames_active()) {
        log("the runtime did not start its frame loop: %s", th11_error());
        log_stop();
#ifdef TH14_AUDIO_THREAD
        audio_running = false;
        audio_thread.join();
#endif
        return 1;
    }

    const char* frames_env = std::getenv("TH14_FRAMES");
    const unsigned frame_limit = frames_env ? unsigned(std::strtoul(frames_env, nullptr, 10)) : 0;
    const char* snap_env = std::getenv("TH14_SNAP_EVERY");
    const unsigned snap_every = snap_env ? unsigned(std::strtoul(snap_env, nullptr, 10)) : 0;
    // One game tick per vsync: the runtime is handed a clock that advances
    // exactly one 60 Hz frame per loop, so a slow frame never triggers
    // catch-up ticks afterwards. Desktop runs use the real clock unless
    // TH14_FIXED_CLOCK is set (repeatable tests).
#ifdef __SWITCH__
    const bool fixed_clock = true;
#else
    const bool fixed_clock = std::getenv("TH14_FIXED_CLOCK") != nullptr;
#endif
    const auto script = load_script();
    size_t next_event = 0;

    for (unsigned frame = 0;; ++frame) {
        while (next_event < script.size() && script[next_event].frame <= frame) {
            th11_key(script[next_event].scan, script[next_event].down);
            ++next_event;
        }
        pad_poll();
        const double time = fixed_clock ? frame * (1000.0 / 60.0) : now_ms();
        if (!run_frame(time)) break;
        if (snap_every && frame % snap_every == 0) write_snapshot(frame);
        if (frame_limit && frame + 1 >= frame_limit) break;
        // Status lines and captures of the game surface / screen (diagnostics).
        if ((frame < 1200 && frame % 120 == 0) || frame % 1800 == 0)
            log("status: frame %u, game frame %u, phase %u, presents %u, timers %u run / %u pending, GL error 0x%x, resource %s",
                frame, th11_frame(), th11_phase(), presents(), timers_run(), timers_pending(), gl_error(), th11_last_resource());
        if (frame == 300 || frame == 900 || frame == 1800) request_capture(frame);
        if (frame % 600 == 599) program_keys_review(frame % 3600 == 3599);
        // Scores and settings: the browser build saves every 30 s and when the
        // page is left. Here every 30 s on the title screen (phase 0, so a
        // write to the SD card never lands in gameplay) and at exit.
        if (frame % 1800 == 1799 && th11_phase() == 0) save_progress("title screen");
    }
    log("exit: %s", th11_error());
#ifdef TH14_AUDIO_THREAD
    audio_running = false;
    audio_thread.join();
#endif
    th11_loop_stop();
    save_progress("exit");
    program_keys_review(true);
    log_stop();
    if (log_file) std::fclose(log_file);
    return 0;
}
