#ifndef JFGNX_NX_INIT_H
#define JFGNX_NX_INIT_H

namespace jfgnx {

// Create sdmc:/switch/jetforcegemini-nx, shaders/, and saves/, install a terminate
// handler, and log applet type / RAM / nv transfermem. Safe to call more than
// once. Also runs from a constructor so main.cpp can skip an explicit call.
void platform_init();
void platform_exit();

bool is_application_mode();

} // namespace jfgnx

#endif
