#ifndef JFGNX_PERF_HPP
#define JFGNX_PERF_HPP

#include <cstdint>

// Clock profiles while the game has focus. nx::Setting::ClockProfile:
// 0 ConsoleDefault (no APM), 1 DockedGpu (default, handheld APM 768 MHz; CPU
// stays ~1020 unless sys-clk), 2 HorizonOcDocked / 3 CpuBoost are stored but
// not applied (no Horizon OC IPC). A failed handheld APM SET is not stored as
// applied and is retried. Clocks are released on HOME / overlay (OnFocusState)
// and on platform_exit. Phase 8 pin / VI vsync / APM Docked GPU path unchanged.
// clkrst GET (CpuBus / GPU / EMC) is sampled at most every 2 s. Never SET.
// jfgnx_perf_clocks_mhz reads that cache (heartbeat + Show FPS overlay).

void jfgnx_perf_start();
void jfgnx_perf_update();
void jfgnx_perf_stop();
void jfgnx_perf_clocks_mhz(uint32_t *cpu, uint32_t *gpu, uint32_t *emc);

#endif
