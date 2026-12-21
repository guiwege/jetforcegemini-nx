// Clock profiles, applied from the SDL event pump (jfgnx_perf_update in
// update_gfx). Only while the game has focus; re-evaluated when the console is
// docked or undocked; released on focus loss or exit. GPU profiles raise clocks
// in handheld only — docked already runs at docked clocks. Profile 1 does not
// raise CPU (stock ~1020 MHz); 1785/768/1600 is sys-clk on the Hold R title.
//
// nx::get(ClockProfile): 0 ConsoleDefault (no APM), 1 DockedGpu (default, the
// official APM handheld GPU 768 MHz, with the same fallback as phase 8),
// 2 HorizonOcDocked / 3 CpuBoost stored but not applied (no Horizon OC IPC).
// A failed handheld SET is not stored as applied; jfgnx_perf_update retries.
// Pin, VI vsync, ThreadedVideo, and CopyDepthToRDRAM are unchanged.
// clkrst is GET-only (CpuBus / GPU / EMC); never clkrstSetClockRate.

#include "perf.hpp"

#include "nx_log.hpp"
#include "nx_settings.h"

#include <atomic>
#include <chrono>
#include <cstdint>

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

using Clock = std::chrono::steady_clock;

bool started = false;
bool focused = true;
Profile applied = Profile::ConsoleDefault;
bool applied_in_handheld = false;
bool apm_changed = false;
u32 apm_original = 0;
AppletHookCookie hook_cookie;
bool clkrst_ready = false;
Clock::time_point last_clock_sample{};
Clock::time_point next_apply_retry{};
std::atomic<uint32_t> cpu_mhz{0};
std::atomic<uint32_t> gpu_mhz{0};
std::atomic<uint32_t> emc_mhz{0};

uint32_t module_mhz(PcvModuleId id) {
    ClkrstSession session{};
    Result rc = clkrstOpenSession(&session, id, 3);
    if (R_FAILED(rc)) {
        return 0;
    }
    u32 hz = 0;
    rc = clkrstGetClockRate(&session, &hz);
    clkrstCloseSession(&session);
    if (R_FAILED(rc) || hz == 0) {
        return 0;
    }
    return hz / 1000000u;
}

void sample_clocks() {
    if (!clkrst_ready) {
        return;
    }
    cpu_mhz.store(module_mhz(PcvModuleId_CpuBus), std::memory_order_relaxed);
    gpu_mhz.store(module_mhz(PcvModuleId_GPU), std::memory_order_relaxed);
    emc_mhz.store(module_mhz(PcvModuleId_EMC), std::memory_order_relaxed);
}

void sample_clocks_if_due() {
    const auto now = Clock::now();
    if (last_clock_sample != Clock::time_point{} &&
        now - last_clock_sample < std::chrono::seconds(2)) {
        return;
    }
    last_clock_sample = now;
    sample_clocks();
}

u32 current_apm_id() {
    u32 id = 0;
    apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &id);
    return id;
}

void apply_apm_docked_gpu(u32 *req_out, Result *rc_out, bool *fallback_out) {
    u32 req = APM_DOCKED_GPU;
    bool fallback = false;
    Result rc = apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &apm_original);
    if (R_SUCCEEDED(rc)) {
        rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, APM_DOCKED_GPU);
        if (R_FAILED(rc)) {
            req = APM_DOCKED_GPU_FALLBACK;
            fallback = true;
            rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, APM_DOCKED_GPU_FALLBACK);
        }
        apm_changed = R_SUCCEEDED(rc);
    }
    *req_out = req;
    *rc_out = rc;
    *fallback_out = fallback;
}

void log_apply(bool handheld, Profile profile, const char *action, u32 req, Result rc,
               int applied_flag, int fallback) {
    const u32 got = current_apm_id();
    nx_log("perf: handheld=%d profile=%d apply=%s apm_req=0x%x apm_got=0x%x rc=0x%x "
           "applied=%d apm_fallback=%d cpu=%u gpu=%u emc=%u mhz",
           handheld ? 1 : 0, static_cast<int>(profile), action, static_cast<unsigned>(req),
           static_cast<unsigned>(got), static_cast<unsigned>(rc), applied_flag, fallback,
           cpu_mhz.load(std::memory_order_relaxed), gpu_mhz.load(std::memory_order_relaxed),
           emc_mhz.load(std::memory_order_relaxed));
}

void release() {
    if (apm_changed) {
        apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, apm_original);
        apm_changed = false;
    }
    applied = Profile::ConsoleDefault;
}

void apply(Profile profile, bool handheld) {
    const char *action = "skip";
    u32 req = 0;
    Result rc = 0;
    bool fallback = false;
    if (handheld && profile == Profile::DockedGpu) {
        action = "set";
        apply_apm_docked_gpu(&req, &rc, &fallback);
    } else if (profile == Profile::HorizonOcDocked || profile == Profile::CpuBoost) {
        action = "noop";
        nx_log("perf: Clock Profile %s is a no-op; use sys-clk 1785/768/1600 on the Hold R title",
               profile == Profile::CpuBoost ? "CPU Boost" : "Horizon OC");
    }
    sample_clocks();
    const bool set_failed = handheld && profile == Profile::DockedGpu && !apm_changed;
    log_apply(handheld, profile, action, req, rc, set_failed ? 0 : 1, fallback ? 1 : 0);
    if (set_failed) {
        next_apply_retry = Clock::now() + std::chrono::seconds(2);
        applied = Profile::ConsoleDefault;
        applied_in_handheld = handheld;
        return;
    }
    next_apply_retry = {};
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
    const Result crc = clkrstInitialize();
    clkrst_ready = R_SUCCEEDED(crc);
    if (R_FAILED(crc)) {
        nx_log("perf: clkrstInitialize rc=0x%x", static_cast<unsigned>(crc));
    }
    sample_clocks();
    appletHook(&hook_cookie, on_applet_hook, nullptr);
}

void jfgnx_perf_update() {
    if (!started) {
        return;
    }
    sample_clocks_if_due();
    const Profile wanted =
        focused ? profile_from_setting(nx::get(nx::Setting::ClockProfile)) : Profile::ConsoleDefault;
    const bool handheld = appletGetOperationMode() == AppletOperationMode_Handheld;
    if (wanted == applied && handheld == applied_in_handheld) {
        return;
    }
    const bool retrying_failed_set =
        wanted == Profile::DockedGpu && handheld && applied != Profile::DockedGpu;
    if (retrying_failed_set && next_apply_retry != Clock::time_point{} &&
        Clock::now() < next_apply_retry) {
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
    if (clkrst_ready) {
        clkrstExit();
        clkrst_ready = false;
    }
    apmExit();
}

void jfgnx_perf_clocks_mhz(uint32_t *cpu, uint32_t *gpu, uint32_t *emc) {
    if (cpu != nullptr) {
        *cpu = cpu_mhz.load(std::memory_order_relaxed);
    }
    if (gpu != nullptr) {
        *gpu = gpu_mhz.load(std::memory_order_relaxed);
    }
    if (emc != nullptr) {
        *emc = emc_mhz.load(std::memory_order_relaxed);
    }
}
