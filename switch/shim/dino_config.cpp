#include "config/config.hpp"

#include "nx_log.hpp"

#include <filesystem>

namespace dino::config {
namespace {

int g_main_volume = 100;

std::filesystem::path try_dir(const char* path) {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    if (ec) {
        return {};
    }
    return path;
}

} // namespace

void load_config() {}
void save_config() {}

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
    g_main_volume = 100;
}

void set_main_volume(int volume) {
    g_main_volume = volume;
}

int get_main_volume() {
    return g_main_volume;
}

void open_quit_game_prompt(const std::string&) {}

} // namespace dino::config
