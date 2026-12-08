#pragma once

// Overlay of src/debug_ui/debug_ui.hpp. No F9 ImGui overlay on NX.
// jfg_controls.cpp asks whether the game currently owns input: false while
// NX Options holds the pad (−+), so dual-stick / mouse mods stay idle.

#include "nx_menu.h"

namespace dino::debug_ui {

inline bool is_open() { return false; }
inline bool game_has_input() { return !jfgnx_menu_owns_pad(); }
inline bool want_capture_keyboard() { return false; }

} // namespace dino::debug_ui
