#include "input.hpp"

#include "input/input.hpp"
#include "nx_log.hpp"

#include <SDL.h>

#include <atomic>
#include <cmath>
#include <mutex>

namespace {

constexpr float AXIS_MAX = 32767.0f;
constexpr float STICK_DEADZONE = 0.10f;
constexpr float C_STICK_THRESHOLD = 0.5f;
// Re-armed on every VI while the game keeps rumble on, so a short duration
// stops it promptly (same as Goemon/DK64; no PC ramp of 1e6 ms).
constexpr uint32_t RUMBLE_PULSE_MS = 100;
constexpr int RUMBLE_STRENGTH = 25; // percent; no menu in this phase

std::atomic<SDL_GameController*> current_controller{nullptr};
std::atomic<bool> rumble_on{false};

// libultra CONT_* bits (DEFINE_N64_BUTTON_INPUTS in input/input.hpp).
constexpr uint16_t N64_A = 0x8000;
constexpr uint16_t N64_B = 0x4000;
constexpr uint16_t N64_Z = 0x2000;
constexpr uint16_t N64_START = 0x1000;
constexpr uint16_t N64_DPAD_UP = 0x0800;
constexpr uint16_t N64_DPAD_DOWN = 0x0400;
constexpr uint16_t N64_DPAD_LEFT = 0x0200;
constexpr uint16_t N64_DPAD_RIGHT = 0x0100;
constexpr uint16_t N64_L = 0x0020;
constexpr uint16_t N64_R = 0x0010;
constexpr uint16_t N64_C_UP = 0x0008;
constexpr uint16_t N64_C_DOWN = 0x0004;
constexpr uint16_t N64_C_LEFT = 0x0002;
constexpr uint16_t N64_C_RIGHT = 0x0001;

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
    if (read_axis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 0.5f) {
        pad.buttons |= NX_ZL;
    }
    if (read_axis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 0.5f) {
        pad.buttons |= NX_ZR;
    }
    // SDL's Y axes point down; N64 Y points up.
    pad.lx = read_axis(controller, SDL_CONTROLLER_AXIS_LEFTX);
    pad.ly = -read_axis(controller, SDL_CONTROLLER_AXIS_LEFTY);
    pad.rx = read_axis(controller, SDL_CONTROLLER_AXIS_RIGHTX);
    pad.ry = -read_axis(controller, SDL_CONTROLLER_AXIS_RIGHTY);
    return pad;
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

// NSO map (positional Xbox layout, labels=0): south=A, west=B, ZL=Z, R|ZR=R,
// Plus=Start, C on the right stick (dominant axis, threshold 0.5).
uint16_t to_n64_buttons(const NxPad& pad) {
    uint16_t buttons = 0;
    if (pad.buttons & NX_A) {
        buttons |= N64_A;
    }
    if (pad.buttons & NX_X) {
        buttons |= N64_B;
    }
    if (pad.buttons & NX_ZL) {
        buttons |= N64_Z;
    }
    if (pad.buttons & NX_L) {
        buttons |= N64_L;
    }
    if (pad.buttons & (NX_R | NX_ZR)) {
        buttons |= N64_R;
    }
    if (pad.buttons & NX_PLUS) {
        buttons |= N64_START;
    }
    if (pad.buttons & NX_UP) {
        buttons |= N64_DPAD_UP;
    }
    if (pad.buttons & NX_DOWN) {
        buttons |= N64_DPAD_DOWN;
    }
    if (pad.buttons & NX_LEFT) {
        buttons |= N64_DPAD_LEFT;
    }
    if (pad.buttons & NX_RIGHT) {
        buttons |= N64_DPAD_RIGHT;
    }

    const float ax = std::fabs(pad.rx);
    const float ay = std::fabs(pad.ry);
    if (ax >= C_STICK_THRESHOLD || ay >= C_STICK_THRESHOLD) {
        if (ax >= ay) {
            buttons |= (pad.rx < 0.0f) ? N64_C_LEFT : N64_C_RIGHT;
        } else {
            buttons |= (pad.ry > 0.0f) ? N64_C_UP : N64_C_DOWN;
        }
    }
    return buttons;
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
    pad.buttons = start_filter.apply(pad.buttons, SDL_GetTicks64());
    if (buttons_out) {
        *buttons_out = to_n64_buttons(pad);
    }
    if (x_out) {
        *x_out = pad.lx;
    }
    if (y_out) {
        *y_out = pad.ly;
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
        const Uint16 s = static_cast<Uint16>(RUMBLE_STRENGTH * 0xFFFF / 100);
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
