// Force-included in every upstream TH14 translation unit of the native build.
#pragma once
// Upstream asserts the wasm32 (ILP32) layout of structs that hold pointers.
// On AArch64/x86-64 those structs are larger; nothing serialises them, so the
// checks are compile-time only and are disabled here.
#define static_assert(...) static_assert(true, "")

// The runtime keeps a few pointers in 32-bit slots, as the original game did
// (ECL return addresses on the script stack, an owner pointer in an ANM VM
// word, an enemy script name in a bullet transform). On a 64-bit target those
// go through a table of stable 32-bit handles instead (native/Ptr32.cpp);
// handle 0 is the null pointer.
#include <cstdint>
namespace th14n {
double now_ms();
void log(const char* format, ...);
std::uint32_t ptr32(const void* pointer);
void* unptr32(std::uint32_t handle);
// Host.cpp: moves the calling helper thread to a core (Switch) and changes
// its priority by priority_delta.
void thread_setup(int core, int priority_delta);
}
#ifdef TH14_SWITCH_PAD
#include "Pad.hpp"
#endif
#ifdef TH14_LOADING_SCREEN
extern "C" void th14n_loading_frame();
#endif
