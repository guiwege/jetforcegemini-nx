#ifndef JFGNX_PERF_HPP
#define JFGNX_PERF_HPP

// APM Docked GPU in handheld while the game has focus (GPU 768 MHz).
// Released on HOME / overlay (OnFocusState) and on platform_exit.
// No Clock Profile menu, no Horizon OC, no CpuBoost.

void jfgnx_perf_start();
void jfgnx_perf_update();
void jfgnx_perf_stop();

#endif
