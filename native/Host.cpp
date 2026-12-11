// Native definitions of the browser hooks the TH14 runtime calls (the
// declarations come from native/shim/emscripten.h and the EM_JS lines in the
// upstream sources). The frame loop the runtime asks the browser for is kept
// here and driven once per vsync by main.cpp.
#include "Host.hpp"
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <cstdio>
#include <cstring>
#include <vector>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace th14n {
namespace {
unsigned present_count = 0, capture_frame = 0;
unsigned last_gl_error = 0;
bool capture_pending = false;

// 24-bit BMP of a bottom-up RGBA read-back (diagnostic captures).
void write_bmp(const char* name, int w, int h, const std::vector<unsigned char>& rgba) {
    std::FILE* f = std::fopen(name, "wb");
    if (!f) return;
    const int row = (w * 3 + 3) & ~3;
    const unsigned size = 54u + unsigned(row) * unsigned(h);
    unsigned char header[54] = {'B', 'M'};
    const auto put = [&](int at, unsigned v, int n) { for (int i = 0; i < n; ++i) header[at + i] = (unsigned char)(v >> (8 * i)); };
    put(2, size, 4); put(10, 54, 4); put(14, 40, 4); put(18, unsigned(w), 4); put(22, unsigned(h), 4);
    put(26, 1, 2); put(28, 24, 2); put(34, size - 54, 4);
    std::fwrite(header, 1, 54, f);
    std::vector<unsigned char> image(size_t(row) * h, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const unsigned char* p = &rgba[(size_t(y) * w + x) * 4];
            unsigned char* q = &image[size_t(y) * row + size_t(x) * 3];
            q[0] = p[2]; q[1] = p[1]; q[2] = p[0];
        }
    std::fwrite(image.data(), 1, image.size(), f);
    std::fclose(f);
}
void capture(const char* kind, int w, int h) {
    std::vector<unsigned char> pixels(size_t(w) * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    char name[64];
    std::snprintf(name, sizeof name, "diag_%s_%05u.bmp", kind, capture_frame);
    write_bmp(name, w, h, pixels);
}
FrameCallback frame_callback = nullptr;
void* frame_data = nullptr;
struct Scheduled { void (*callback)(void*); void* data; double due; };
std::vector<Scheduled> scheduled;
double loop_time = 0;
unsigned scheduled_runs = 0;
const Uint64 start_ticks = SDL_GetTicksNS();
}
double now_ms() { return double(SDL_GetTicksNS() - start_ticks) / 1e6; }

bool run_frame(double time) {
    // Timers: work the runtime scheduled with a delay runs before the frame,
    // like browser timers that expired before requestAnimationFrame fires.
    // Due times are on the same clock as the frame times passed in here (the
    // fixed 60 Hz clock on the Switch), never the wall clock. Work that
    // becomes due while this runs (zero-delay chains) also runs now, within a
    // time budget, so a long chain cannot stall the frame.
    loop_time = time;
    const double budget_end = now_ms() + 8.0;
    for (size_t i = 0; i < scheduled.size();) {
        if (scheduled[i].due <= time) {
            const auto s = scheduled[i];
            scheduled.erase(scheduled.begin() + long(i));
            const double started = now_ms();
            s.callback(s.data);
            ++scheduled_runs;
            const double took = now_ms() - started;
            if (took > 25) log("slow timer: %.1f ms (resource %s)", took, th11_last_resource());
            if (now_ms() > budget_end) break;
            i = 0;
        } else ++i;
    }
    if (!frame_callback) return !scheduled.empty();
    const auto callback = frame_callback;
    if (!callback(time, frame_data) && frame_callback == callback) frame_callback = nullptr;
    return frame_callback != nullptr || !scheduled.empty();
}
bool frames_active() { return frame_callback != nullptr; }

// Audio threads: off the game thread's core, one step above its priority
// (Horizon does not share a core between threads of equal priority).
// Helper threads: off the game thread's core (Switch: the preferred core if
// the process may use it, else another free one), at the game thread's
// priority plus priority_delta (negative: higher). Horizon does not
// time-slice threads of equal priority on one core.
namespace {
#ifdef __SWITCH__
s32 game_priority = -1;
#endif
}
void thread_setup(int core, int priority_delta) {
#ifdef __SWITCH__
    u64 cores = 0;
    if (R_SUCCEEDED(svcGetInfo(&cores, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0))) {
        const int use = (core > 0 && (cores & (1u << core))) ? core : (cores & 4) ? 2 : (cores & 2) ? 1 : -1;
        if (use >= 0) svcSetThreadCoreMask(CUR_THREAD_HANDLE, use, 1u << use);
    }
    s32 base = game_priority;
    if (base < 0 && R_FAILED(svcGetThreadPriority(&base, CUR_THREAD_HANDLE))) base = 0x2C;
    const s32 target = base + priority_delta;
    if (target >= 0x20 && target <= 0x3B) svcSetThreadPriority(CUR_THREAD_HANDLE, u32(target));
#else
    (void)core; (void)priority_delta;
#endif
}
// main.cpp, on the game thread before any helper starts.
void thread_record_game_priority() {
#ifdef __SWITCH__
    if (R_FAILED(svcGetThreadPriority(&game_priority, CUR_THREAD_HANDLE))) game_priority = 0x2C;
#endif
}
void audio_thread_setup() { thread_setup(1, -1); }

namespace { double swap_ms = 0; }
double take_swap_time() { const double v = swap_ms; swap_ms = 0; return v; }

unsigned presents() { return present_count; }
unsigned timers_pending() { return unsigned(scheduled.size()); }
unsigned timers_run() { return scheduled_runs; }
unsigned gl_error() { return last_gl_error; }
void request_capture(unsigned frame) { capture_frame = frame; capture_pending = true; }

bool drawable_size(int& width, int& height) {
    EGLDisplay display = eglGetCurrentDisplay();
    EGLSurface surface = eglGetCurrentSurface(EGL_DRAW);
    EGLint w = 0, h = 0;
    if (display == EGL_NO_DISPLAY || surface == EGL_NO_SURFACE ||
        !eglQuerySurface(display, surface, EGL_WIDTH, &w) || !eglQuerySurface(display, surface, EGL_HEIGHT, &h) || w <= 0 || h <= 0) {
#ifdef __SWITCH__
        // The window surface is libnx's default window (1280x720).
        u32 nw = 0, nh = 0;
        if (R_SUCCEEDED(nwindowGetDimensions(nwindowGetDefault(), &nw, &nh)) && nw && nh) {
            width = int(nw); height = int(nh);
            return true;
        }
#endif
        return false;
    }
    width = w; height = h;
    return true;
}
} // namespace th14n

using namespace th14n;
extern "C" {
double emscripten_get_now(void) { return now_ms(); }
void emscripten_sleep(unsigned int ms) { if (ms) SDL_Delay(ms); }
size_t emscripten_get_heap_size(void) { return 0; }
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE emscripten_webgl_get_current_context(void) { return 1; }
EM_BOOL emscripten_webgl_enable_extension(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE, const char*) { return EM_FALSE; }
EM_BOOL emscripten_is_webgl_context_lost(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE) { return EM_FALSE; }
void emscripten_request_animation_frame_loop(EM_BOOL (*callback)(double, void*), void* data) {
    frame_callback = callback; frame_data = data;
}
void emscripten_set_main_loop(void (*)(void), int, int) {}

// Th14AsyncCallbacks.hpp: the browser's async runtime.
void th14_async_schedule_impl(void (*callback)(void*), void* data, int delay) {
    scheduled.push_back({callback, data, loop_time + (delay > 0 ? delay : 0)});
}
int th14_async_request_frames_impl(EM_BOOL (*callback)(double, void*), void* data) {
    frame_callback = callback; frame_data = data;
    return 1;
}

// Application.cpp
int th11_browser_keyboard(void) { return 0; }
unsigned th14_clock_ticks(void) { return unsigned(Uint64(now_ms())); }
void th11_reset_browser_keyboard(void) {}
void th11_browser_frame(int ok, double milliseconds, unsigned ticks) { frame_report(ok != 0, milliseconds, ticks); }
// Renderer.cpp: time spent in SDL_GL_SwapWindow.
void th14n_swap_time(double milliseconds) { swap_ms += milliseconds; }

// Renderer.cpp: the final blit of the game's screen surface (bound as the
// read framebuffer, the default framebuffer as draw). The 4:3 picture is
// scaled to the screen height, centred, with black bars at the sides.
void th14n_present_blit(int width, int height) {
    int w = width, h = height;
    th14n::drawable_size(w, h);
    int out_h = h, out_w = int((long long)out_h * width / height);
    if (out_w > w) { out_w = w; out_h = int((long long)out_w * height / width); }
    const int x = (w - out_w) / 2, y = (h - out_h) / 2;
    if (out_w != w || out_h != h) {
        // The renderer caches its own clear colour and write mask: restore them.
        GLfloat color[4]; GLboolean mask[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, color);
        glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(color[0], color[1], color[2], color[3]);
        glColorMask(mask[0], mask[1], mask[2], mask[3]);
    }
    const GLenum filter = out_w == width && out_h == height ? GL_NEAREST : GL_LINEAR;
    if (th14n::capture_pending) th14n::capture("game", width, height);
    glBlitFramebuffer(0, 0, width, height, x, y + out_h, x + out_w, y, GL_COLOR_BUFFER_BIT, filter);
    if (const GLenum e = glGetError()) th14n::last_gl_error = e;
    ++th14n::present_count;
    if (th14n::capture_pending) {
        // The screen after the blit; the renderer's read binding is restored.
        GLint read = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        th14n::capture("screen", w, h);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
        th14n::capture_pending = false;
    }
}

// Renderer.cpp: exact [0,1] depth like Direct3D when the driver has it.
int touhou_clip_control(void) {
    const char* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (!extensions || !std::strstr(extensions, "GL_EXT_clip_control")) return 0;
    using ClipControl = void (*)(GLenum, GLenum);
    auto clip = reinterpret_cast<ClipControl>(SDL_GL_GetProcAddress("glClipControlEXT"));
    if (!clip) return 0;
    clip(0x8CA1 /* GL_LOWER_LEFT_EXT */, 0x935F /* GL_ZERO_TO_ONE_EXT */);
    return 1;
}
}
