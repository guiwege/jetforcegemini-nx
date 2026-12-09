#include "config/config.hpp"

#include "jfg_options.h"
#include "nx_log.hpp"
#include "nx_settings.h"
#include "ultramodern/config.hpp"

#include <filesystem>

namespace dino::config {
namespace {

std::filesystem::path try_dir(const char* path) {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    if (ec) {
        return {};
    }
    return path;
}

} // namespace

void load_config() {
    nx::load();

    set_main_volume(nx::get(nx::Setting::MasterVolume));
    dino::input::set_rumble_strength(nx::get(nx::Setting::Rumble));

    ultramodern::renderer::GraphicsConfig gfx{};
    gfx.developer_mode = false;
    gfx.res_option = ultramodern::renderer::Resolution::Original;
    gfx.wm_option = ultramodern::renderer::WindowMode::Fullscreen;
    gfx.hr_option = ultramodern::renderer::HUDRatioMode::Original;
    gfx.api_option = ultramodern::renderer::GraphicsApi::Auto;
    // 16:9 = Expand + GLideN64 force 16:9 (AR=2). 4:3 = Original + force 4:3 (AR=1).
    // Never seed AspectRatio 3 (adjust): jfg_fov / camSetFOV already exist.
    gfx.ar_option = nx::widescreen() ? ultramodern::renderer::AspectRatio::Expand
                                    : ultramodern::renderer::AspectRatio::Original;
    gfx.msaa_option = ultramodern::renderer::Antialiasing::None;
    gfx.rr_option = ultramodern::renderer::RefreshRate::Original;
    gfx.hpfb_option = ultramodern::renderer::HighPrecisionFramebuffer::Off;
    gfx.rr_manual_value = 60;
    gfx.ds_option = 1;
    ultramodern::renderer::set_graphics_config(gfx);

    jfg::g.widescreen = nx::widescreen();
    nx::apply_jfg_controls_from_nx();

    nx_log("load_config: AR=%s nativeRes=%d (nx_options.txt)", nx::widescreen() ? "16:9" : "4:3",
           nx::resolution_factor());
}

void save_config() {
    nx::save();
}

bool running_on_steam_deck() {
    return false;
}

void reset_input_bindings() {}
void reset_cont_input_bindings() {}
void reset_kb_input_bindings() {}
void reset_single_input_binding(dino::input::InputDevice, dino::input::GameInput) {}

std::filesystem::path get_app_folder_path() {
    static const std::filesystem::path dir = [] {
        std::filesystem::path p = try_dir(JFGNX_APP_DIR_SDMC);
        if (p.empty()) {
            p = try_dir(JFGNX_APP_DIR_UNIX);
        }
        return p;
    }();
    return dir;
}

std::filesystem::path get_executable_folder_path() {
    return get_app_folder_path();
}

void reset_sound_settings() {
    set_main_volume(100);
}

void set_main_volume(int volume) {
    nx::set(nx::Setting::MasterVolume, volume);
}

int get_main_volume() {
    return nx::get(nx::Setting::MasterVolume);
}

void open_quit_game_prompt(const std::string&) {}

} // namespace dino::config
