#ifndef JFGNX_NX_INIT_H
#define JFGNX_NX_INIT_H

#include <cstdint>

namespace jfgnx {

// Create sdmc:/switch/jetforcegemini-nx, shaders/, and saves/, install a terminate
// handler, and log applet type / RAM / nv transfermem. Safe to call more than
// once. Also runs from a constructor so main.cpp can skip an explicit call.
void platform_init();
void platform_exit();

bool is_application_mode();

// InfoType_CoreMask from platform_init. Application is typically 0xF (cores
// 0–3); Album/applet is 0x7 (0–2). 0 means not sampled yet.
void set_core_mask(uint64_t mask);
uint64_t core_mask();

} // namespace jfgnx

#endif
