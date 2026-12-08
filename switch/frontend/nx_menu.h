// NX Options overlay: −+ opens it, drawn in VidExt_GL_SwapBuffers on the gfx
// thread. While it owns the pad the game sees a neutral controller.
#pragma once

// argv[0] from main, for Restart Game (envSetNextLoad).
extern const char *jfgnx_program_path;

bool jfgnx_menu_owns_pad();
void jfgnx_menu_on_swap(int width, int height);
