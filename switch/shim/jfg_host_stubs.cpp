// Symbols the host allowlist still calls that live in denylist TUs
// (Lua / RmlUi / launcher / music / pack install / F9 tick / overlay) on PC.

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "jfg_api.h"
#include "jfg_game.h"
#include "jfg_hooks.h"
#include "jfg_options.h"
#include "jfg_port.h"
#include "nx_log.hpp"
#include "nx_settings.h"

void jfg_note_code_mods(); // jfg_mods.cpp (C++ linkage)
extern "C" void jfg_locale_tick(recomp_context* ctx);
extern "C" void jfg_register_music_mods(void) {}  // jfg_music.cpp (denylist)
extern "C" void jfg_register_script_mods(void) {} // jfg_lua.cpp (denylist)

namespace jfg::overlay {
void register_api() {}
void frame_done() {}
float overlay_width() {
    return 320.0f;
}
} // namespace jfg::overlay

namespace jfg {

bool g_story_skip_pending = false;
bool g_reset_pending = false;
bool g_reset_press_start = false;

void launch_tick(recomp_context*) {}
void music_tick(recomp_context*) {}
void lua_tick(recomp_context*) {}
bool lua_overlay_text(std::string&, float&) {
    return false;
}
void music_force(const std::string&, const std::string&) {}

void request_warp(int level, int character, int entrance, int) {
    g.warp_level = level;
    g.warp_character = character;
    g.warp_entrance = entrance;
    g.pending_warp = true;
}

void delete_replaced_packs() {}

bool start_new_player_profile() {
    return false;
}
void profile_autosave() {}
void debug_profile_tick() {}
void tools_game_tick(recomp_context*) {}

void overlay_set_image(int, int, int, std::vector<uint32_t>) {}
void overlay_draw(int, float, float, float, float, uint32_t) {}
void overlay_size_now(float* out) {
    if (out == nullptr) {
        return;
    }
    out[0] = 320.0f;
    out[1] = 240.0f;
}

// jfg_music.cpp (denylist). Wrappers in jfg_api / jfg_diagnostics still call these.
void sound_replaced_play(recomp_context*, uint32_t, uint32_t, bool, bool, float, float, float) {}
void sound_replaced_stop(uint32_t) {}

} // namespace jfg

namespace {
// One per main-loop tick (entry of func_80044FAC). Frame Rate 30 uses it to
// present one picture per game tick instead of one per display list.
std::atomic<uint32_t> g_jfgnx_main_ticks{0};

// A cheat checkbox drives one of the game's own u8 flags: forced to 1 every tick
// while ticked, cleared once on untick. Same as PC jfg_tick.cpp.
void apply_flag(bool want, bool& applied, uint32_t addr) {
    if (want) {
        jfg::wr8(addr, 1);
        applied = true;
    } else if (applied) {
        jfg::wr8(addr, 0);
        applied = false;
    }
}
} // namespace

extern "C" uint32_t jfgnx_main_tick_count() {
    return g_jfgnx_main_ticks.load(std::memory_order_relaxed);
}

extern "C" void jfg_debug_frame(uint8_t* rdram, recomp_context* ctx) {
    jfg::g_rdram = rdram;
    g_jfgnx_main_ticks.fetch_add(1, std::memory_order_relaxed);
    {
        uint32_t n = 0;
        static std::atomic<uint32_t> hits{0};
        if (nx_log_nth(hits, &n)) {
            nx_log("jfg_debug_frame #%u (MAIN tick)", n);
        }
    }
    static bool noted = false;
    if (!noted) {
        noted = true;
        jfg_note_code_mods();
    }
    jfg::api::fire(rdram, ctx, jfg::api::Event::GameTick, (int32_t)jfg::rd32(jfg::ADDR_delayDat));
    jfg::api::mod_camera_tick();
    jfg::jfg_camera_restore();
    jfg::load_options();
    // nx_options.txt wins over jfg_port_options.txt in CWD. Do not save the
    // NX menu into that file.
    jfg::g.widescreen = nx::widescreen();
    nx::apply_jfg_controls_from_nx();
    jfg::g.invulnerable = nx::get(nx::Setting::GodMode) != 0;
    jfg::g.infinite_ammo = nx::get(nx::Setting::InfiniteAmmo) != 0;
    jfg::g.super_jump = nx::get(nx::Setting::SuperJump) != 0;
    apply_flag(jfg::g.invulnerable, jfg::g.applied_invulnerable, jfg::ADDR_invulnerabilityCheat);
    apply_flag(jfg::g.infinite_ammo, jfg::g.applied_ammo, jfg::ADDR_DebugAmmoFlag);
    jfg::update_dump_folder();
    jfg::apply_no_lod(ctx);
    jfg::apply_weapons();
    jfg::auto_save_tick(ctx);
    jfg::gameplay_tick();
    jfg::tribal_saves_tick();
    jfg::weapons::tick(ctx);
    jfg_locale_tick(ctx);
    jfg::worldmap_tick();
}

extern "C" int jfg_launch_arg(int, char**, int*) {
    return 0;
}

extern "C" int jfg_launch_ready(bool* skip_launcher) {
    if (skip_launcher) {
        *skip_launcher = true;
    }
    return 1;
}

extern "C" void jfg_tools_ui_frame(void) {}
extern "C" void jfg_tools_key(int, int, int) {}

// GLideN64 keeps the 3D image in a GPU FBO (copyToRDRAM=0). rainDraw / fxOutputLines
// write the rain and reticles into RDRAM, which trips VI CFB and blit-replaces the
// FBO with rain-on-black. Capture those pixels, restore RDRAM, and overlay them
// on present — the same path Smooth Motion uses on PC. Always on: Frame Rate 30
// has the same CFB hole.
extern "C" int jfg_renderer_adds_frames(void) {
    return 1;
}
