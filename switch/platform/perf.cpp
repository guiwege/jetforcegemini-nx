// APM Docked GPU in handheld with focus. Applied from the SDL event pump
// (jfgnx_perf_update in update_gfx). Released on focus loss or exit.
// Docked already runs at docked clocks — this only raises GPU in handheld.
// No nx_settings Clock Profile, no Horizon OC IPC, no CpuBoost.

#include "perf.hpp"

#include "nx_log.hpp"

#include <switch.h>

namespace {

constexpr u32 APM_DOCKED_GPU = 0x00010001;          // GPU 768 MHz
constexpr u32 APM_DOCKED_GPU_FALLBACK = 0x92220007; // GPU 460.8 MHz, RAM 1600 MHz

bool started = false;
bool focused = true;
bool applied = false;
bool apm_changed = false;
u32 apm_original = 0;
AppletHookCookie hook_cookie;

void apply_apm_docked_gpu() {
    Result rc = apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &apm_original);
    if (R_SUCCEEDED(rc)) {
        rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, APM_DOCKED_GPU);
        if (R_FAILED(rc)) {
            rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, APM_DOCKED_GPU_FALLBACK);
        }
        apm_changed = R_SUCCEEDED(rc);
    }
    nx_log("perf: apm docked GPU (0x%x)", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        nx_log("perf: in-process APM profile did not apply");
    }
}

void release() {
    if (apm_changed) {
        apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, apm_original);
        apm_changed = false;
    }
    applied = false;
}

// Gfx thread may not run again once the game is in the background, so clocks
// are released here on OnFocusState (HOME / overlay).
void on_applet_hook(AppletHookType type, void *) {
    if (type != AppletHookType_OnFocusState) {
        return;
    }
    focused = appletGetFocusState() == AppletFocusState_InFocus;
    if (!focused) {
        release();
    }
}

} // namespace

void jfgnx_perf_start() {
    if (started) {
        return;
    }
    started = true;
    focused = appletGetFocusState() == AppletFocusState_InFocus;
    apmInitialize();
    appletHook(&hook_cookie, on_applet_hook, nullptr);
}

void jfgnx_perf_update() {
    if (!started) {
        return;
    }
    const bool handheld = appletGetOperationMode() == AppletOperationMode_Handheld;
    const bool want = focused && handheld;
    if (want == applied) {
        return;
    }
    release();
    if (want) {
        apply_apm_docked_gpu();
        applied = true;
    }
}

void jfgnx_perf_stop() {
    if (!started) {
        return;
    }
    started = false;
    appletUnhook(&hook_cookie);
    release();
    apmExit();
}
