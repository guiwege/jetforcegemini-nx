#ifndef JFGNX_PERF_HPP
#define JFGNX_PERF_HPP

// Clock profiles while the game has focus. nx::Setting::ClockProfile:
// 0 ConsoleDefault (no APM), 1 DockedGpu (default, handheld APM 768 MHz),
// 2 HorizonOcDocked / 3 CpuBoost are stored but not applied (no Horizon OC IPC).
// Clocks are released on HOME / overlay (OnFocusState) and on platform_exit.
// Phase 8 pin / VI vsync / APM Docked GPU path are unchanged.

void jfgnx_perf_start();
void jfgnx_perf_update();
void jfgnx_perf_stop();

#endif
