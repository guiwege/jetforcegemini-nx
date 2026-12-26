#include "input.hpp"

#include "input/input.hpp"
#include "jfg_hooks.h"
#include "nx_bindings.h"
#include "nx_log.hpp"
#include "nx_menu.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace {

constexpr float AXIS_MAX = 32767.0f;
constexpr float STICK_DEADZONE = 0.10f;
// Re-armed on every VI while the game keeps rumble on, so a short duration
// stops it promptly (same as Goemon/DK64; no PC ramp of 1e6 ms).
constexpr uint32_t RUMBLE_PULSE_MS = 100;

std::atomic<SDL_GameController*> current_controller{nullptr};
std::atomic<bool> rumble_on{false};

std::mutex pad_mutex;
NxPad pad_snapshot{};
NxStartFilter start_filter; // game thread only (get_n64_input)

float read_axis(SDL_GameController* controller, SDL_GameControllerAxis axis) {
    const float value = SDL_GameControllerGetAxis(controller, axis) / AXIS_MAX;
    return std::fabs(value) < STICK_DEADZONE ? 0.0f : value;
}

NxPad read_controller(SDL_GameController* controller) {
    struct Binding {
        SDL_GameControllerButton button;
        uint32_t nx;
    };
    static constexpr Binding bindings[] = {
        {SDL_CONTROLLER_BUTTON_A, NX_A},
        {SDL_CONTROLLER_BUTTON_B, NX_B},
        {SDL_CONTROLLER_BUTTON_X, NX_X},
        {SDL_CONTROLLER_BUTTON_Y, NX_Y},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, NX_L},
        {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, NX_R},
        {SDL_CONTROLLER_BUTTON_START, NX_PLUS},
        {SDL_CONTROLLER_BUTTON_BACK, NX_MINUS},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, NX_UP},
        {SDL_CONTROLLER_BUTTON_DPAD_DOWN, NX_DOWN},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, NX_LEFT},
        {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, NX_RIGHT},
        {SDL_CONTROLLER_BUTTON_LEFTSTICK, NX_LSTICK},
        {SDL_CONTROLLER_BUTTON_RIGHTSTICK, NX_RSTICK},
    };
    NxPad pad;
    for (const Binding& binding : bindings) {
        if (SDL_GameControllerGetButton(controller, binding.button)) {
            pad.buttons |= binding.nx;
        }
    }
    // ZL/ZR are analog axes in SDL.
    pad.zl = std::max(0.0f, read_axis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
    pad.zr = std::max(0.0f, read_axis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    if (pad.zl > 0.5f) {
        pad.buttons |= NX_ZL;
    }
    if (pad.zr > 0.5f) {
        pad.buttons |= NX_ZR;
    }
    // SDL's Y axes point down; N64 Y points up. Do not negate again for jfg_dual_stick.
    pad.lx = read_axis(controller, SDL_CONTROLLER_AXIS_LEFTX);
    pad.ly = -read_axis(controller, SDL_CONTROLLER_AXIS_LEFTY);
    pad.rx = read_axis(controller, SDL_CONTROLLER_AXIS_RIGHTX);
    pad.ry = -read_axis(controller, SDL_CONTROLLER_AXIS_RIGHTY);
    return pad;
}

// Dual-stick Modern layout (PC Xbox map, SDL positions). Printed Switch:
// south B jumps, east A crouches, ZL aims, ZR fires, L3 toggles sprint.
uint16_t modern_n64_buttons(const NxPad& pad) {
    struct Entry {
        uint32_t nx;
        uint16_t n64;
        bool skip_if_sprint;
    };
    static constexpr Entry layout[] = {
        {NX_ZL, 0x0010, false},     // aim (N64 R)
        {NX_ZR, 0x2000, false},     // fire (N64 Z)
        {NX_A, 0x0008, false},      // south: jump (C-Up)
        {NX_B, 0x0004, false},      // east: crouch (C-Down)
        {NX_LSTICK, 0x0004, true},  // L3 crouch unless sprint takes it
        {NX_Y, 0x8000, false},      // north: next weapon (N64 A)
        {NX_R, 0x8000, false},
        {NX_X, 0x4000, false},      // west: previous weapon (N64 B)
        {NX_L, 0x4000, false},
        {NX_RSTICK, 0x0020, false}, // N64 L
        {NX_MINUS, 0x0020, false},
        {NX_PLUS, 0x1000, false},   // Start (NxStartFilter already applied)
        {NX_UP, 0x0800, false},
        {NX_DOWN, 0x0400, false},
        {NX_LEFT, 0x0200, false},
        {NX_RIGHT, 0x0100, false},
    };
    const bool sprint = jfg_sprint_enabled() != 0;
    uint16_t buttons = 0;
    for (const Entry& entry : layout) {
        if (sprint && entry.skip_if_sprint) {
            continue;
        }
        if (pad.buttons & entry.nx) {
            buttons |= entry.n64;
        }
    }
    return buttons;
}

// Physical pad bits for mods (JFG_PAD_* in the PC API): Xbox positions, same as NX_*.
uint32_t jfg_pad_bits(const NxPad& pad) {
    struct Map {
        uint32_t nx;
        uint32_t jfg;
    };
    static constexpr Map map[] = {
        {NX_A, 0x0001},
        {NX_B, 0x0002},
        {NX_X, 0x0004},
        {NX_Y, 0x0008},
        {NX_L, 0x0010},
        {NX_R, 0x0020},
        {NX_ZL, 0x0040},
        {NX_ZR, 0x0080},
        {NX_LSTICK, 0x0100},
        {NX_RSTICK, 0x0200},
        {NX_MINUS, 0x0400},
        {NX_PLUS, 0x0800},
        {NX_UP, 0x1000},
        {NX_DOWN, 0x2000},
        {NX_LEFT, 0x4000},
        {NX_RIGHT, 0x8000},
    };
    uint32_t bits = 0;
    for (const Map& entry : map) {
        if (pad.buttons & entry.nx) {
            bits |= entry.jfg;
        }
    }
    return bits;
}

NxPad copy_snapshot() {
    std::lock_guard lock{pad_mutex};
    return pad_snapshot;
}

void adopt_controller(SDL_GameController* pad) {
    if (pad == nullptr) {
        nx_log("GameControllerOpen failed: %s", SDL_GetError());
        return;
    }
    current_controller.store(pad);
    const char* name = SDL_GameControllerName(pad);
    nx_log("opened GameController: %s", name != nullptr ? name : "(unnamed)");
    char* mapping = SDL_GameControllerMapping(pad);
    if (mapping != nullptr) {
        nx_log("mapping: %s", mapping);
        SDL_free(mapping);
    }
}

} // namespace

namespace jfgnx {

void input_open_existing() {
    const int n = SDL_NumJoysticks();
    for (int i = 0; i < n; ++i) {
        if (SDL_IsGameController(i)) {
            adopt_controller(SDL_GameControllerOpen(i));
            return;
        }
    }
}

void input_handle_event(const SDL_Event& event) {
    if (event.type == SDL_CONTROLLERDEVICEADDED && current_controller.load() == nullptr) {
        adopt_controller(SDL_GameControllerOpen(event.cdevice.which));
    } else if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
        SDL_GameController* controller = current_controller.load();
        if (controller != nullptr &&
            SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == event.cdevice.which) {
            // Drop the handle without Close: the game thread may be reading it.
            current_controller.store(nullptr);
        }
    }
}

NxPad copy_pad_snapshot() {
    return copy_snapshot();
}

void input_read_pad(NxPad* pad) {
    if (pad == nullptr) {
        return;
    }
    *pad = NxPad{};
    SDL_GameController* controller = current_controller.load();
    if (controller != nullptr) {
        *pad = read_controller(controller);
    }
}

} // namespace jfgnx

namespace dino::input {

void poll_inputs() {
    // Snapshot on the game thread (osContStartReadData) so GetButton is not
    // concurrent with the gfx thread's SDL_PollEvent.
    NxPad pad{};
    SDL_GameController* controller = current_controller.load();
    if (controller != nullptr) {
        pad = read_controller(controller);
    }
    std::lock_guard lock{pad_mutex};
    pad_snapshot = pad;
}

bool get_n64_input(int controller_num, uint16_t* buttons_out, float* x_out, float* y_out) {
    // Pad 0 always reports connected (zeros if no SDL handle). Returning false
    // marks CONT_NO_RESPONSE_ERROR and the title screen treats the port as empty.
    if (controller_num != 0) {
        return false;
    }
    NxPad pad = copy_snapshot();
    uint16_t buttons = 0;
    float lx = 0.0f;
    float ly = 0.0f;
    if (jfgnx_menu_owns_pad()) {
        // Keep the Start filter in sync so −+ does not replay Start after the menu closes.
        (void)start_filter.apply(pad.buttons, SDL_GetTicks64());
        jfg_dual_stick_release();
        jfg_sprint_input(0);
        jfg_pad_state(0, 0.0f, 0.0f);
    } else {
        pad.buttons = start_filter.apply(pad.buttons, SDL_GetTicks64());
        lx = pad.lx;
        ly = pad.ly;
        const bool dual_stick = jfg_dual_stick_active() != 0;
        if (dual_stick && jfg_dual_stick_layout() != 0) {
            buttons = modern_n64_buttons(pad);
        } else if (dual_stick) {
            // Bindings, but the right stick is analog — ignore RStick→C slots.
            buttons = nx::bindings::to_n64_buttons(pad, true);
        } else {
            buttons = nx::bindings::to_n64_buttons(pad);
        }
        jfg_sprint_input((pad.buttons & NX_LSTICK) != 0);
        jfg_pad_state(jfg_pad_bits(pad), pad.zl, pad.zr);
        if (dual_stick) {
            // NX ry is already up-positive (read_controller negates SDL).
            jfg_dual_stick(&buttons, &lx, &ly, pad.rx, pad.ry);
        } else {
            jfg_input_toggles(&buttons);
            if (jfg_invert_aim_normal(buttons) != 0) {
                ly = -ly;
            }
        }
    }
    if (buttons_out) {
        *buttons_out = buttons;
    }
    if (x_out) {
        *x_out = lx;
    }
    if (y_out) {
        *y_out = ly;
    }
    return true;
}

void set_rumble(int controller_num, bool on) {
    if (controller_num == 0) {
        rumble_on.store(on);
    }
}

void update_rumble() {
    SDL_GameController* controller = current_controller.load();
    if (controller != nullptr && rumble_on.load()) {
        const Uint16 s = static_cast<Uint16>(get_rumble_strength() * 0xFFFF / 100);
        SDL_GameControllerRumble(controller, s, s, RUMBLE_PULSE_MS);
    }
}

ultramodern::input::connected_device_info_t get_connected_device_info(int controller_num) {
    using ultramodern::input::Device;
    using ultramodern::input::Pak;
    if (controller_num == 0) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            nx_log("get_connected_device_info port 0: Controller, RumblePak");
        }
        return {Device::Controller, Pak::RumblePak};
    }
    return {Device::None, Pak::None};
}

} // namespace dino::input
