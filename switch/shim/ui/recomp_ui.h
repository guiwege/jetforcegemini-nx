#ifndef __RECOMP_UI__
#define __RECOMP_UI__

// Overlay of PC src/ui/recomp_ui.h. That header pulls RmlUi and the launcher.
// This NRO has no launcher; Configuration.error_handling.message_box logs.

namespace recompui {

void get_window_size(int& width, int& height);
void message_box(const char* msg);
void hide_all_contexts();

} // namespace recompui

#endif
