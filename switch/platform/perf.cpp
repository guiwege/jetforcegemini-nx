// Clock profiles, applied from the SDL event pump (jfgnx_perf_update in
// update_gfx). Only while the game has focus; re-evaluated when the console is
// docked or undocked; released on focus loss or exit. GPU profiles raise clocks
// in handheld only — docked already runs at docked clocks.
//
// nx::get(ClockProfile): 0 ConsoleDefault (no APM), 1 DockedGpu (default, the
// official APM handheld GPU 768 MHz, with the same fallback as phase 8),
// 2 HorizonOcDocked / 3 CpuBoost stored but not applied (no Horizon OC IPC).
// Pin, VI vsync, ThreadedVideo, and CopyDepthToRDRAM are unchanged.

#include "perf.hpp"

#include "nx_log.hpp"
#include "nx_settings.h"

#include <switch.h>

namespace {

enum class Profile { ConsoleDefault, DockedGpu, HorizonOcDocked, CpuBoost };

Profile profile_from_setting(int value) {
    switch (value) {
        case 0:
            return Profile::ConsoleDefault;
        case 1:
            return Profile::DockedGpu;
        case 2:
            return Profile::HorizonOcDocked;
        case 3:
            return Profile::CpuBoost;
        default:
            return Profile::DockedGpu;
    }
}

constexpr u32 APM_DOCKED_GPU = 0x00010001;          // GPU 768 MHz
constexpr u32 APM_DOCKED_GPU_FALLBACK = 0x92220007; // GPU 460.8 MHz, RAM 1600 MHz

bool started = false;
bool focused = true;
Profile applied = Profile::ConsoleDefault;
bool applied_in_handheld = false;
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
    applied = Profile::ConsoleDefault;
}

void apply(Profile profile, bool handheld) {
    if (handheld && profile == Profile::DockedGpu) {
        apply_apm_docked_gpu();
    }
    if (profile == Profile::HorizonOcDocked || profile == Profile::CpuBoost) {
        nx_log("perf: Clock Profile %s is a no-op; use sys-clk 1785/768/1600",
               profile == Profile::CpuBoost ? "CPU Boost" : "Horizon OC");
    }
    applied = profile;
    applied_in_handheld = handheld;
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
    const Profile wanted =
        focused ? profile_from_setting(nx::get(nx::Setting::ClockProfile)) : Profile::ConsoleDefault;
    const bool handheld = appletGetOperationMode() == AppletOperationMode_Handheld;
    if (wanted == applied && handheld == applied_in_handheld) {
        return;
    }
    release();
    apply(wanted, handheld);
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
