// Native stand-in for <emscripten.h>: the TH14 runtime is built for the
// browser; on the Switch (and the Linux test build) the few browser hooks it
// uses are implemented in native/Host.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
#define TH14N_C extern "C"
#else
#define TH14N_C
#endif
#define EMSCRIPTEN_KEEPALIVE __attribute__((used))
typedef int EM_BOOL;
#define EM_TRUE 1
#define EM_FALSE 0
typedef intptr_t EMSCRIPTEN_WEBGL_CONTEXT_HANDLE;
// EM_JS / EM_ASYNC_JS bodies are JavaScript: keep only the declaration; the
// native definition lives in Host.cpp.
#define EM_JS(ret, name, params, ...) TH14N_C ret name params
#define EM_ASYNC_JS(ret, name, params, ...) TH14N_C ret name params
#define EM_ASM(...) ((void)0)
TH14N_C double emscripten_get_now(void);
TH14N_C void emscripten_sleep(unsigned int ms);
TH14N_C size_t emscripten_get_heap_size(void);
TH14N_C EMSCRIPTEN_WEBGL_CONTEXT_HANDLE emscripten_webgl_get_current_context(void);
TH14N_C EM_BOOL emscripten_webgl_enable_extension(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE, const char*);
TH14N_C EM_BOOL emscripten_is_webgl_context_lost(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE);
TH14N_C void emscripten_request_animation_frame_loop(EM_BOOL (*callback)(double, void*), void* data);
TH14N_C void emscripten_set_main_loop(void (*)(void), int, int);
static inline void emscripten_runtime_keepalive_push(void) {}
static inline void emscripten_runtime_keepalive_pop(void) {}
