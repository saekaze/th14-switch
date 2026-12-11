// th14n::parallel_ranges (native/Host.hpp).
#include "Host.hpp"
#include <algorithm>
#include <functional>
#ifdef __SWITCH__
#include <switch.h>
#else
#include <pthread.h>
#endif

namespace th14n {
// Work split over the free cores: bands of [0, count) on the calling thread
// and up to two helper threads (Switch: cores 1 and 2 at the caller's
// priority; elsewhere plain threads). A helper that cannot be created runs
// its band on the calling thread instead.
namespace {
struct Band { const std::function<void(unsigned, unsigned)>* body; unsigned begin, end; };
#ifdef __SWITCH__
void band_entry(void* arg) { auto* b = static_cast<Band*>(arg); (*b->body)(b->begin, b->end); }
#else
void* band_entry(void* arg) { auto* b = static_cast<Band*>(arg); (*b->body)(b->begin, b->end); return nullptr; }
#endif
}
void parallel_ranges(unsigned count, unsigned grain, const std::function<void(unsigned, unsigned)>& body) {
    const unsigned parts = count >= grain * 3 ? 3 : count >= grain * 2 ? 2 : 1;
    if (parts == 1) { if (count) body(0, count); return; }
    const unsigned per = (count + parts - 1) / parts;
    Band bands[3];
    for (unsigned i = 0; i < parts; ++i) bands[i] = {&body, std::min(count, i * per), std::min(count, (i + 1) * per)};
    bool started[3] = {};
#ifdef __SWITCH__
    Thread threads[3];
    u64 cores = 0;
    s32 priority = 0x2C;
    if (R_FAILED(svcGetInfo(&cores, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0))) cores = 1;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    int free_cores[2], n_free = 0;
    for (int c : {2, 1}) if (cores & (1u << c)) free_cores[n_free++] = c;
    for (unsigned i = 1; i < parts; ++i) {
        if (int(i) > n_free) break;
        if (R_SUCCEEDED(threadCreate(&threads[i], band_entry, &bands[i], nullptr, 0x40000, priority, free_cores[i - 1]))) {
            if (R_SUCCEEDED(threadStart(&threads[i]))) started[i] = true;
            else threadClose(&threads[i]);
        }
    }
#else
    pthread_t threads[3];
    for (unsigned i = 1; i < parts; ++i) started[i] = pthread_create(&threads[i], nullptr, band_entry, &bands[i]) == 0;
#endif
    body(bands[0].begin, bands[0].end);
    for (unsigned i = 1; i < parts; ++i) {
        if (!started[i]) { if (bands[i].begin < bands[i].end) body(bands[i].begin, bands[i].end); continue; }
#ifdef __SWITCH__
        threadWaitForExit(&threads[i]);
        threadClose(&threads[i]);
#else
        pthread_join(threads[i], nullptr);
#endif
    }
}
}
