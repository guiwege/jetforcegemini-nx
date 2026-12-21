#ifndef JFGNX_CORE_SWITCH_HPP
#define JFGNX_CORE_SWITCH_HPP

#include <cstdint>

// Mupen64plus "core" surface that GLideN64 looks up with dlsym(NULL, …) at
// PluginStartup. Horizon cannot load .so files; switch/shim/dlfcn.c is weak
// and this translation unit supplies the strong table (Config*, VidExt_*,
// PluginGetVersion).

struct SDL_Window;

// Owned by main: SDL_WINDOW_OPENGL 1280×720, created without a GL context.
// VidExt_SetVideoMode creates the 3.3 core context on the gfx thread.
extern SDL_Window *jfgnx_window;

// Write Switch-safe Video-General / Video-GLideN64 values so GLideN64's
// ConfigSetDefault* leaves them alone. Call before PluginStartup.
void jfgnx_seed_gliden64_config();

// In-memory Video-GLideN64 key (0 if absent). LoadConfig reads enableClipping,
// not EnableClipping.
int jfgnx_gliden64_map_int(const char *name);

// Once after RomOpen / Config_LoadConfig: log live config.* (not the seed line).
void jfgnx_log_effective_gliden64_config();

// gfx thread: AR=1 vs AR=3 from jfg_widescreen_active(); call before ProcessDList.
void jfgnx_sync_gliden64_aspect();

// VidExt swap split (microseconds) for the gfx heartbeat: shader save, OSD/ImGui,
// SDL_GL_SwapWindow. scravg/scrmax stays the full UpdateScreen total.
void jfgnx_note_present_split(uint32_t shader_save_us, uint32_t osd_us, uint32_t swap_us);

#endif
