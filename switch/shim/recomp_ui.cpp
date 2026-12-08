#include "recomp_ui.h"

#include "nx_log.hpp"

namespace recompui {

void get_window_size(int& width, int& height) {
    width = 1280;
    height = 720;
}

void message_box(const char* msg) {
    nx_log("[message_box] %s", msg != nullptr ? msg : "");
}

void hide_all_contexts() {}

} // namespace recompui
