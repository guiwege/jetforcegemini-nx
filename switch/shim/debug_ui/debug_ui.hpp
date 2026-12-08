#pragma once

// Overlay of src/debug_ui/debug_ui.hpp. Fase 1 has no F9 ImGui overlay.
// jfg_controls.cpp only asks whether the game currently owns input.

namespace dino::debug_ui {

inline bool is_open() { return false; }
inline bool game_has_input() { return true; }
inline bool want_capture_keyboard() { return false; }

} // namespace dino::debug_ui
