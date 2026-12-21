#include "nx_init.hpp"
#include "nx_log.hpp"
#include "perf.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>

#include <switch.h>

extern "C" u32 __nx_nv_transfermem_size;

namespace jfgnx {
namespace {

bool g_inited = false;
u64 g_heap_size_at_init = 0;
std::atomic<uint64_t> g_core_mask{0};

const char *applet_type_name(AppletType t) {
    switch (t) {
        case AppletType_None:
            return "None";
        case AppletType_Default:
            return "Default";
        case AppletType_Application:
            return "Application";
        case AppletType_SystemApplet:
            return "SystemApplet";
        case AppletType_LibraryApplet:
            return "LibraryApplet";
        case AppletType_OverlayApplet:
            return "OverlayApplet";
        case AppletType_SystemApplication:
            return "SystemApplication";
        default:
            return "unknown";
    }
}

[[noreturn]] void terminate_handler() {
    nx_log("std::terminate");
    if (std::exception_ptr ep = std::current_exception()) {
        try {
            std::rethrow_exception(ep);
        } catch (const std::exception &e) {
            nx_log("  exception: %s", e.what());
        } catch (...) {
            nx_log("  exception: (unknown type)");
        }
    } else {
        nx_log("  no current_exception (abort / data abort / uncaught in another thread)");
    }
    nx_log_flush();
    // Give nxlink a moment to drain before the process is torn down.
    svcSleepThread(2000000000ULL);
    std::abort();
}

} // namespace

bool is_application_mode() {
    const AppletType t = appletGetAppletType();
    return t == AppletType_Application || t == AppletType_SystemApplication;
}

void set_core_mask(uint64_t mask) {
    g_core_mask.store(mask, std::memory_order_release);
}

uint64_t core_mask() {
    return g_core_mask.load(std::memory_order_acquire);
}

void platform_init() {
    if (g_inited) {
        return;
    }
    g_inited = true;

    std::error_code ec;
    std::filesystem::create_directories(JFGNX_APP_DIR_SDMC, ec);
    if (ec) {
        std::filesystem::create_directories(JFGNX_APP_DIR_UNIX, ec);
    }
    // GLideN64 writes combiner binaries under <cache>/shaders/ (HOME never hits RomClosed).
    std::filesystem::create_directories(JFGNX_APP_DIR_SDMC "/shaders", ec);
    if (ec) {
        std::filesystem::create_directories(JFGNX_APP_DIR_UNIX "/shaders", ec);
    }
    // FlashRAM blob lives under saves/ (read_save_file also creates the parent).
    std::filesystem::create_directories(JFGNX_APP_DIR_SDMC "/saves", ec);
    if (ec) {
        std::filesystem::create_directories(JFGNX_APP_DIR_UNIX "/saves", ec);
    }
    nx_log_ensure_file();

    std::set_terminate(terminate_handler);

    const AppletType t = appletGetAppletType();
    u64 used = 0;
    u64 total = 0;
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);

    nx_log("applet type: %s (%d) — %s", applet_type_name(t), static_cast<int>(t),
           is_application_mode()
               ? "title override / application (full RAM)"
               : "applet (~400 MB). Hold R on a game from HOME, not Album.");
    nx_log("memory: used %llu MiB / total %llu MiB",
           static_cast<unsigned long long>(used / (1024ull * 1024ull)),
           static_cast<unsigned long long>(total / (1024ull * 1024ull)));
    nx_log("nxlink stdout: %s", nx_log_nxlink_connected() ? "connected" : "not connected");
    nx_log("nv transfermem: %u MiB",
           static_cast<unsigned>(__nx_nv_transfermem_size / (1024u * 1024u)));
    u64 coremask = 0;
    svcGetInfo(&coremask, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0);
    nx_log("coremask=0x%llx cores=%d%d%d%d",
           static_cast<unsigned long long>(coremask),
           static_cast<int>((coremask >> 0) & 1ull),
           static_cast<int>((coremask >> 1) & 1ull),
           static_cast<int>((coremask >> 2) & 1ull),
           static_cast<int>((coremask >> 3) & 1ull));
    set_core_mask(coremask);
    svcGetInfo(&g_heap_size_at_init, InfoType_HeapRegionSize, CUR_PROCESS_HANDLE, 0);
}

void platform_exit() {
    jfgnx_perf_stop();
    u64 heap_now = 0;
    svcGetInfo(&heap_now, InfoType_HeapRegionSize, CUR_PROCESS_HANDLE, 0);
    nx_log("platform_exit heap %llu MiB -> %llu MiB",
           static_cast<unsigned long long>(heap_now / (1024ull * 1024ull)),
           static_cast<unsigned long long>(g_heap_size_at_init / (1024ull * 1024ull)));
    if (g_heap_size_at_init != 0 && heap_now > g_heap_size_at_init) {
        void *addr = nullptr;
        const Result rc = svcSetHeapSize(&addr, g_heap_size_at_init);
        nx_log("svcSetHeapSize rc=0x%x", rc);
    }
}

} // namespace jfgnx

// libnx: userAppInit (nxlink + SD log) then __libc_init_array. Logging is
// already live here so the applet warning hits the file before main().
__attribute__((constructor)) static void jfgnx_platform_ctor() {
    jfgnx::platform_init();
}
