#pragma once

#include "nx_pad.hpp"

#include <SDL.h>

namespace jfgnx {

// Joy-Con / Pro are already attached when SDL_Init returns, before DEVICEADDED
// events are queued. Open the first GameController for pad 0.
void input_open_existing();

// SDL_CONTROLLERDEVICEADDED / REMOVED on the gfx thread (owns the event queue).
// REMOVED stores nullptr without SDL_GameControllerClose — the game thread may
// be reading the handle.
void input_handle_event(const SDL_Event& event);

// Last poll_inputs snapshot (game thread).
NxPad copy_pad_snapshot();

// Raw SDL pad (no Start filter) for NX Options on the gfx thread.
void input_read_pad(NxPad* pad);

} // namespace jfgnx
