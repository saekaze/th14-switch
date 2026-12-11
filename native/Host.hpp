#pragma once
#include "shim/emscripten.h"
#include <functional>
#include <string>

namespace th14n {
using FrameCallback = EM_BOOL (*)(double, void*);
double now_ms();
// Runs due scheduled work and one iteration of the runtime's frame loop.
// Returns false once the runtime has stopped asking for frames.
bool run_frame(double time);
bool frames_active();
// Size of the current EGL draw surface (the real window backbuffer).
bool drawable_size(int& width, int& height);
// Diagnostics: presents so far, the last GL error seen at present, and a
// request to save the game surface and the screen at the next present.
// Runs body(begin, end) over bands of [0, count) on the calling thread and up
// to two helper threads on the free cores; one band when count < 2 * grain.
void parallel_ranges(unsigned count, unsigned grain, const std::function<void(unsigned, unsigned)>& body);
// Moves the calling thread to a core (Switch) and sets its priority to the
// game thread's plus priority_delta (negative: higher); audio threads use
// core 1, one step up.
void thread_setup(int core, int priority_delta);
void thread_record_game_priority();
void audio_thread_setup();
// Time spent in the buffer swap since the last call (ms).
double take_swap_time();
unsigned presents();
// Timers the runtime scheduled: still pending / run so far.
unsigned timers_pending();
unsigned timers_run();
unsigned gl_error();
void request_capture(unsigned frame);
// main.cpp: per-frame report from the runtime (ticks run, CPU time).
void frame_report(bool ok, double milliseconds, unsigned ticks);
// main.cpp: a line in th14-switch.log; a small file written by the log thread.
void log(const char* format, ...);
void write_file_later(const char* path, const std::string& text);
// ProgramCache.cpp: drawing states in use; new often-drawn ones are saved
// for the next start's warm-up, and with report a summary line is logged.
void program_keys_review(bool report);
}

// Exports of the upstream Application.cpp used by main.cpp.
extern "C" {
int th11_initialize();
int th11_save_scores();
const char* th11_error();
void th11_loop_start();
void th11_loop_stop();
unsigned th11_frame();
unsigned th11_phase();
const char* th11_last_resource();
}
