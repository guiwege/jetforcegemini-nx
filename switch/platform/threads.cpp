#include <cstdint>
#include <mutex>
#include <pthread.h>
#include <string>
#include <vector>

#include <switch.h>

#include "nx_init.hpp"
#include "nx_log.hpp"
#include "ultramodern/ultramodern.hpp"

// libnx default stacks are 128 KiB (newlib __syscall_thread_create). Recompiled
// N64 frames need about 1 MiB. std::thread cannot pass attributes, so the NRO
// is linked with -Wl,--wrap=pthread_create,--wrap=pthread_detach.
//
// pthread_detach is unsupported on libnx (ENOSYS); std::thread::detach would
// throw. Detached runtime threads live until process exit.
//
// libnx also starts every thread on core 0. SDL audio sharing that core with
// GLideN64 starved the mixer (~25.6k of 48k frames/s). Names from
// set_native_thread_name pick a core; main and the SDL audio thread stay on 0.
//
// Mapa A: Game Start / [Game]* / SP Task on core 1, Gfx on 2, VI+Timer on 3
// (Application coremask bit 3). Applet (~0x7, no core 3): VI+Timer on 0 so
// they do not share Gfx. Never pin VI to core 2. Mapa B (SP Task with VI) is
// a one-line change in core_for if A does not cut dlgapmax 100+ ms peaks.

namespace {
constexpr size_t kThreadStackSize = 1024 * 1024;
constexpr int kGfxCore = 2;
constexpr int kGameCore = 1;
constexpr int kViCore = 3;

// HOS: lower is more urgent. 0x2C is libnx's main thread; 0x3B is the default
// for new threads. Indexed by ultramodern::ThreadPriority (Low … Critical).
constexpr u32 kHosPriority[] = {0x3C, 0x3B, 0x30, 0x2D, 0x2C};

bool has_core(int core) {
    return (jfgnx::core_mask() & (1ull << core)) != 0;
}

int core_for(const std::string &name) {
    if (name == "Gfx Thread") {
        return kGfxCore;
    }
    if (name == "VI Thread" || name == "Timer Thread") {
        return has_core(kViCore) ? kViCore : 0;
    }
    if (name == "SP Task Thread") {
        // Mapa B: return has_core(kViCore) ? kViCore : 0;
        return kGameCore;
    }
    if (name == "Game Start Thread" || name.starts_with("[Game]")) {
        return kGameCore;
    }
    return -1;
}

void log_pin_once(const std::string &name, int core, Result rc, bool skipped) {
    static std::mutex mutex;
    static std::vector<std::string> seen;
    std::lock_guard lock(mutex);
    for (const std::string &logged : seen) {
        if (logged == name) {
            return;
        }
    }
    seen.push_back(name);
    if (skipped) {
        nx_log("thread pin name=%s core=%d skipped coremask=0x%llx", name.c_str(), core,
               static_cast<unsigned long long>(jfgnx::core_mask()));
        return;
    }
    nx_log("thread pin name=%s core=%d rc=0x%x", name.c_str(), core, static_cast<unsigned>(rc));
}

} // namespace

extern "C" {

int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                          void *(*start)(void *), void *arg);

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                          void *(*start)(void *), void *arg) {
    if (attr != nullptr) {
        return __real_pthread_create(thread, attr, start, arg);
    }

    pthread_attr_t sized;
    pthread_attr_init(&sized);
    pthread_attr_setstacksize(&sized, kThreadStackSize);
    const int result = __real_pthread_create(thread, &sized, start, arg);
    pthread_attr_destroy(&sized);
    return result;
}

int __wrap_pthread_detach(pthread_t thread) {
    (void)thread;
    return 0;
}

}

void ultramodern::set_native_thread_name(const std::string &name) {
    int core = core_for(name);
    if (core < 0) {
        return;
    }
    const uint64_t mask = jfgnx::core_mask();
    if (mask != 0 && (mask & (1ull << core)) == 0) {
        log_pin_once(name, core, 0, true);
        return;
    }
    Result rc = svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core);
    // Pin refused: keep the previous map (VI/Timer with Game on core 1).
    if (R_FAILED(rc) && core != kGameCore &&
        (name == "VI Thread" || name == "Timer Thread") &&
        (mask == 0 || (mask & (1ull << kGameCore)) != 0)) {
        nx_log("thread pin name=%s core=%d rc=0x%x fallback core=%d", name.c_str(), core,
               static_cast<unsigned>(rc), kGameCore);
        core = kGameCore;
        rc = svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core);
    }
    log_pin_once(name, core, rc, false);
}

void ultramodern::set_native_thread_priority(ultramodern::ThreadPriority pri) {
    const int level = static_cast<int>(pri);
    if (level < 0 || level >= static_cast<int>(sizeof(kHosPriority) / sizeof(kHosPriority[0]))) {
        return;
    }
    svcSetThreadPriority(CUR_THREAD_HANDLE, kHosPriority[level]);
}
