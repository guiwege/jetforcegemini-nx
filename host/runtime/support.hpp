#ifndef __JFG_SUPPORT_H__
#define __JFG_SUPPORT_H__

// Stub of PC src/runtime/support.hpp. jfg_locale_files.cpp includes this
// relatively as ../runtime/support.hpp. Asset files live next to the NRO
// folder on SD; there is no PC "assets/" bundle on Horizon.

#include <filesystem>
#include <functional>
#include <list>
#include <optional>

#include "config/config.hpp"

namespace dino::runtime {

inline std::filesystem::path get_program_path() {
    return dino::config::get_app_folder_path();
}

inline std::filesystem::path get_asset_path(const char* asset) {
    return get_program_path() / (asset != nullptr ? asset : "");
}

inline void open_file_dialog(std::function<void(bool, const std::filesystem::path&)> callback) {
    if (callback) {
        callback(false, {});
    }
}

inline void open_file_dialog_multiple(std::function<void(bool, const std::list<std::filesystem::path>&)> callback) {
    if (callback) {
        callback(false, {});
    }
}

inline void show_error_message_box(const char* title, const char* message) {
    (void)title;
    (void)message;
}

} // namespace dino::runtime

#endif
