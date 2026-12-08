// Horizon NRO entry for Jet Force Gemini (Família A / VibinToast).
// Boot is recomp::start(const Configuration&), not Goemon's start(Version, WindowHandle, …).
// USA only this phase. GLideN64Context on the gfx thread (GL 3.3 core via VidExt).

#include <SDL.h>

#include "audio.hpp"        // SDL push 48 kHz F32, 1024 frames, L/R swap
#include "config/config.hpp"
#include "core_switch.hpp"
#include "input.hpp"        // jfgnx::input_open_existing / input_handle_event
#include "input/input.hpp"  // dino::input ultramodern callbacks
#include "jfg_hooks.h"
#include "librecomp/addresses.hpp"
#include "librecomp/game.hpp"
#include "nx_init.hpp"
#include "nx_log.hpp"
#include "nx_menu.h"
#include "perf.hpp"
#include "vsync.hpp"
#include "overlays.hpp"
#include "recomp_ui.h"
#include "rsp.hpp"
#include "gliden64_context.hpp"
#include "threads.hpp"
#include "ultramodern/ultramodern.hpp"

#include <cctype>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>

#ifndef JFGNX_SWITCH_VERSION
#define JFGNX_SWITCH_VERSION "0.1.0"
#endif

extern "C" void recomp_entrypoint(uint8_t* rdram, recomp_context* ctx);
gpr get_entrypoint_address();
extern "C" void jfg_check_mod_replacements(void);
extern "C" void jfg_locale_start(void);

namespace {

constexpr std::u8string_view kGameId = u8"jfg-us";
constexpr uint64_t kRomXxh3 = 0x44830C263C2DE108ull;
constexpr char kRomSha1[] = "493ced9008dbe932d6e91179b68e8630cf23a023";
constexpr char kInternalName[] = "JET FORCE GEMINI    ";
constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;

SDL_Window* g_window = nullptr;

void custom_recomp_entrypoint(uint8_t* rdram, recomp_context* ctx) {
    nx_log("Initialized RDRAM at %p (jfg-us entry 0x%08X)",
           static_cast<void*>(rdram), static_cast<unsigned>(get_entrypoint_address()));
    jfg_apply_asset_mods();
    jfg_check_mod_replacements();
    jfg_locale_start();
    recomp_entrypoint(rdram, ctx);
}

// JFG's osCreateThread starts every thread with SR_FR (64-bit FPU, independent odd
// registers) and clears it only for negative ids (the audio thread). The runtime
// replaces osCreateThread, so the same rule has to live here.
void custom_thread_create_callback(uint8_t* rdram, recomp_context* ctx) {
    PTR(OSThread) self = ultramodern::this_thread();
    const OSId id = (self == NULLPTR) ? static_cast<OSId>(-1) : TO_PTR(OSThread, self)->id;
    const char* name = "other";
    switch (id) {
        case 1: name = "IDLE"; break;
        case 3: name = "MAIN"; break;
        case 4: name = "AUDIO"; break;
        case 5: name = "SCHED"; break;
        default: break;
    }
    nx_log("thread create id=%d (%s)", static_cast<int>(id), name);
    const bool fr = (self == NULLPTR) || (id >= 0);
    if (fr) {
        ctx->f_odd = &ctx->f1.u32l;
        ctx->mips3_float_mode = true;
        ctx->status_reg |= 0x04000000u; // SR_FR
    }
}

recomp::GameEntry make_game_entry() {
    return recomp::GameEntry{
        .rom_hash = kRomXxh3,
        .internal_name = kInternalName,
        .game_id = std::u8string{kGameId},
        .mod_game_id = "jet-force-gemini",
        .save_type = recomp::SaveType::Flashram, // 128 KiB
        .is_enabled = true,
        .decompression_routine = jfg_prelink_rom,
        .has_compressed_code = true,
        .entrypoint_address = get_entrypoint_address(),
        .entrypoint = custom_recomp_entrypoint,
        .thread_create_callback = custom_thread_create_callback,
        .on_init_callback = jfg_on_init,
    };
}

bool is_rom_extension(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext == ".z64" || ext == ".n64" || ext == ".v64";
}

const char* rom_error_name(recomp::RomValidationError err) {
    switch (err) {
        case recomp::RomValidationError::Good:
            return "ok";
        case recomp::RomValidationError::FailedToOpen:
            return "failed to open";
        case recomp::RomValidationError::NotARom:
            return "not an N64 ROM";
        case recomp::RomValidationError::IncorrectRom:
            return "wrong game";
        case recomp::RomValidationError::NotYet:
            return "dump not yet supported";
        case recomp::RomValidationError::IncorrectVersion:
            return "wrong version / not NTSC-U";
        default:
            return "other error";
    }
}

void log_expected_rom() {
    nx_log("expected NTSC-U: internal name \"%s\"", kInternalName);
    nx_log("  XXH3 0x%016llX  SHA-1 %s",
           static_cast<unsigned long long>(kRomXxh3), kRomSha1);
    nx_log("  cart dump ~32 MiB; do not use a decompressed codegen dump");
}

enum class RomStatus {
    Ok,
    Missing,
    WrongVersion,
};

RomStatus ensure_rom(const std::filesystem::path& app_dir) {
    std::u8string game_id{kGameId};
    recomp::check_all_stored_roms();
    if (recomp::is_rom_valid(game_id)) {
        nx_log("stored ROM jfg-us.z64 is valid");
        return RomStatus::Ok;
    }

    bool saw_candidate = false;
    bool saw_wrong = false;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(app_dir, ec)) {
        if (ec || !entry.is_regular_file()) {
            continue;
        }
        const std::filesystem::path path = entry.path();
        if (!is_rom_extension(path)) {
            continue;
        }
        saw_candidate = true;
        std::error_code size_ec;
        const auto size = std::filesystem::file_size(path, size_ec);
        nx_log("validating ROM %s (%llu bytes)",
               path.filename().string().c_str(),
               size_ec ? 0ull : static_cast<unsigned long long>(size));
        const recomp::RomValidationError err = recomp::select_rom(path, game_id);
        nx_log("ROM %s: %s", path.filename().string().c_str(), rom_error_name(err));
        if (err == recomp::RomValidationError::Good) {
            recomp::check_all_stored_roms();
            if (recomp::is_rom_valid(game_id)) {
                return RomStatus::Ok;
            }
            nx_log("select_rom accepted %s but stored ROM is not marked valid",
                   path.filename().string().c_str());
            saw_wrong = true;
            continue;
        }
        if (err == recomp::RomValidationError::IncorrectVersion ||
            err == recomp::RomValidationError::IncorrectRom ||
            err == recomp::RomValidationError::NotYet ||
            err == recomp::RomValidationError::NotARom) {
            saw_wrong = true;
        }
    }

    if (saw_wrong || saw_candidate) {
        return RomStatus::WrongVersion;
    }
    return RomStatus::Missing;
}

ultramodern::gfx_callbacks_t::gfx_data_t create_gfx() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // Positional Xbox layout, not printed Switch labels (south = NX_A / B printed).
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC) < 0) {
        nx_log("SDL_Init failed: %s", SDL_GetError());
        recompui::message_box("SDL_Init failed — see jetforcegemini.log");
        std::exit(EXIT_FAILURE);
    }
    nx_log("SDL Video Driver: %s", SDL_GetCurrentVideoDriver());
    jfgnx::input_open_existing();
    return {};
}

ultramodern::renderer::WindowHandle create_window(ultramodern::gfx_callbacks_t::gfx_data_t) {
    // Own NWindow (window_switch.c) so the VI thread can wait on this display's
    // vsync event. Ask vi before SDL_CreateWindow: the Event is bound to this
    // display. Size the buffers before SDL creates the EGL surface. The gfx
    // thread creates the GL 3.3 core context in VidExt_SetVideoMode.
    Result vsync_rc = 0;
    (void)jfgnx_vsync_event(&vsync_rc);
    jfgnx_window_set_size(kWindowWidth, kWindowHeight);

    g_window = SDL_CreateWindow("Jet Force Gemini NX", 0, 0, kWindowWidth, kWindowHeight,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_SHOWN);
    if (g_window == nullptr) {
        nx_log("SDL_CreateWindow failed: %s", SDL_GetError());
        ultramodern::error_handling::message_box("Failed to create window — see jetforcegemini.log");
        std::exit(EXIT_FAILURE);
    }
    jfgnx_window = g_window;
    nx_log("create_window: SDL_WINDOW_OPENGL %dx%d (GL context on gfx thread via VidExt)",
           kWindowWidth, kWindowHeight);
    // Before PluginStartup (gfx thread): ConfigSetDefault* must not overwrite these.
    jfgnx_seed_gliden64_config();
    return g_window;
}

void update_gfx(void*) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT || ev.type == SDL_APP_TERMINATING) {
            nx_log("HOME / SDL_QUIT, shutting down");
            ultramodern::quit();
        }
        // Plus is SDL_CONTROLLER_BUTTON_START on Horizon. It must not exit.
        jfgnx::input_handle_event(ev);
    }
    jfgnx_perf_update();
}

void gfx_init_callback() {
    nx_log("gfx_init_callback (GLideN64Context on gfx thread)");
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 0 && argv != nullptr) {
        jfgnx_program_path = argv[0];
    }

    jfgnx::platform_init();
    nx_log("Jet Force Gemini NX %s", JFGNX_SWITCH_VERSION);
    jfgnx_perf_start();

    recomp::Version project_version{};
    if (!recomp::Version::from_string(JFGNX_SWITCH_VERSION, project_version)) {
        nx_log("Invalid version string: %s", JFGNX_SWITCH_VERSION);
        jfgnx::platform_exit();
        return EXIT_FAILURE;
    }

    const std::filesystem::path app_dir = dino::config::get_app_folder_path();
    nx_log("app dir: %s", app_dir.string().c_str());
    recomp::register_config_path(app_dir);

    const recomp::GameEntry game = make_game_entry();
    recomp::register_game(game);
    nx_log("registered game jfg-us Flashram entrypoint 0x%08X",
           static_cast<unsigned>(game.entrypoint_address));

    const RomStatus rom_status = ensure_rom(app_dir);
    if (rom_status != RomStatus::Ok) {
        if (rom_status == RomStatus::Missing) {
            const char* msg = "Copy the NTSC-U dump (.z64) to sdmc:/switch/jetforcegemini-nx/";
            nx_log("%s", msg);
            log_expected_rom();
            recompui::message_box(msg);
        } else {
            const char* msg = "wrong version / not NTSC-U";
            nx_log("%s", msg);
            log_expected_rom();
            recompui::message_box(msg);
        }
        jfgnx::platform_exit();
        return EXIT_FAILURE;
    }

    dino::runtime::register_overlays();
    dino::config::load_config();

    const recomp::rsp::callbacks_t rsp_callbacks{
        .get_rsp_microcode = dino::runtime::get_rsp_microcode,
    };

    const ultramodern::renderer::callbacks_t renderer_callbacks{
        .create_render_context = jfgnx::create_render_context,
    };

    const ultramodern::gfx_callbacks_t gfx_callbacks{
        .create_gfx = create_gfx,
        .create_window = create_window,
        .update_gfx = update_gfx,
    };

    const ultramodern::audio_callbacks_t audio_callbacks{
        .queue_samples = jfgnx::queue_samples,
        .get_frames_remaining = jfgnx::get_frames_remaining,
        .set_frequency = jfgnx::set_frequency,
    };

    const ultramodern::input::callbacks_t input_callbacks{
        .poll_input = dino::input::poll_inputs,
        .get_input = dino::input::get_n64_input,
        .set_rumble = dino::input::set_rumble,
        .get_connected_device_info = dino::input::get_connected_device_info,
    };

    const ultramodern::events::callbacks_t events_callbacks{
        .vi_callback = dino::input::update_rumble,
        .gfx_init_callback = gfx_init_callback,
    };

    const ultramodern::error_handling::callbacks_t error_handling_callbacks{
        .message_box = recompui::message_box,
    };

    const ultramodern::threads::callbacks_t threads_callbacks{
        .get_game_thread_name = dino::runtime::get_game_thread_name,
    };

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0 || !jfgnx::reset_audio(48000)) {
        nx_log("audio init failed: %s", SDL_GetError());
        jfgnx::platform_exit();
        return EXIT_FAILURE;
    }

    // This fork accepts start_game before start (launcher-skip hack). Do not
    // start from the first VI: dummy VI is installed inside vi_thread_func.
    std::u8string game_id{kGameId};
    nx_log("recomp::start_game jfg-us");
    recomp::start_game(game_id);

    nx_log("recomp::start Configuration requeue_si=false requeue_vi=true mem_size=%zu MiB allocation_size=%zu MiB",
           recomp::mem_size / (1024ull * 1024ull),
           recomp::allocation_size / (1024ull * 1024ull));

    const recomp::Configuration config{
        .project_version = project_version,
        .rsp_callbacks = rsp_callbacks,
        .renderer_callbacks = renderer_callbacks,
        .audio_callbacks = audio_callbacks,
        .input_callbacks = input_callbacks,
        .gfx_callbacks = gfx_callbacks,
        .events_callbacks = events_callbacks,
        .error_handling_callbacks = error_handling_callbacks,
        .threads_callbacks = threads_callbacks,
        .message_queue_control = {.requeue_si = false, .requeue_vi = true},
    };

    try {
        recomp::start(config);
        nx_log("recomp::start returned");
    } catch (const std::exception& e) {
        nx_log("recomp::start exception: %s", e.what());
        recompui::message_box(e.what());
        if (g_window != nullptr) {
            SDL_DestroyWindow(g_window);
            g_window = nullptr;
            jfgnx_window = nullptr;
        }
        SDL_Quit();
        jfgnx::platform_exit();
        return EXIT_FAILURE;
    }

    if (g_window != nullptr) {
        SDL_DestroyWindow(g_window);
        g_window = nullptr;
        jfgnx_window = nullptr;
    }
    SDL_Quit();
    jfgnx::platform_exit();
    nx_log("main returning");
    return EXIT_SUCCESS;
}
