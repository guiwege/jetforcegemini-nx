#include "input/input.hpp"

#include "input.hpp"
#include "nx_menu.h"
#include "nx_settings.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

// poll_inputs / get_n64_input / set_rumble / update_rumble /
// get_connected_device_info live in switch/platform/input.cpp.

namespace dino::input {
namespace {

int g_gyro_sensitivity = 50;
int g_mouse_sensitivity = 50;
int g_joystick_deadzone = 5;
int g_joystick_range = 100;
BackgroundInputMode g_background_input = BackgroundInputMode::On;
InputField g_bindings[static_cast<size_t>(GameInput::COUNT)][bindings_per_input]{};
const std::string g_empty_name;

#define DEFINE_INPUT(name, value, readable, description) readable,
const std::vector<std::string> kInputNames = {DEFINE_ALL_INPUTS()};
#undef DEFINE_INPUT

#define DEFINE_INPUT(name, value, readable, description) #name,
const std::vector<std::string> kInputEnumNames = {DEFINE_ALL_INPUTS()};
#undef DEFINE_INPUT

#define DEFINE_INPUT(name, value, readable, description) description,
const std::vector<std::string> kInputDescriptions = {DEFINE_ALL_INPUTS()};
#undef DEFINE_INPUT

const std::string& name_at(const std::vector<std::string>& names, GameInput input) {
    const size_t idx = static_cast<size_t>(input);
    return idx < names.size() ? names[idx] : g_empty_name;
}

} // namespace

const DefaultN64Mappings default_n64_keyboard_mappings{};
const DefaultN64Mappings default_n64_controller_mappings{};

std::string InputField::to_string() const {
    return {};
}

float get_input_analog(const InputField&) {
    return 0.0f;
}

float get_input_analog(const std::span<const InputField>) {
    return 0.0f;
}

bool get_input_digital(const InputField&) {
    return false;
}

bool get_input_digital(const std::span<const InputField>) {
    return false;
}

void get_gyro_deltas(float* x, float* y) {
    if (x) {
        *x = 0.0f;
    }
    if (y) {
        *y = 0.0f;
    }
}

void get_mouse_deltas(float* x, float* y) {
    if (x) {
        *x = 0.0f;
    }
    if (y) {
        *y = 0.0f;
    }
}

void get_right_analog(float* x, float* y) {
    float rx = 0.0f;
    float ry = 0.0f;
    if (!jfgnx_menu_owns_pad()) {
        const NxPad pad = jfgnx::copy_pad_snapshot();
        rx = pad.rx;
        ry = pad.ry;
    }
    if (x) {
        *x = rx;
    }
    if (y) {
        *y = ry;
    }
}

void start_scanning_input(InputDevice) {}
void stop_scanning_input() {}
void finish_scanning_input(InputField) {}
void cancel_scanning_input() {}
void config_menu_set_cont_or_kb(bool) {}

InputField get_scanned_input() {
    return {};
}

int get_scanned_input_index() {
    return -1;
}

std::vector<ConnectedController> get_connected_controllers() {
    return {{"Switch Controller", 3, false}};
}

void handle_events() {}
void initialize_controllers() {}

int get_rumble_strength() {
    return nx::get(nx::Setting::Rumble);
}
void set_rumble_strength(int strength) {
    nx::set(nx::Setting::Rumble, strength);
}
int get_gyro_sensitivity() {
    return g_gyro_sensitivity;
}
int get_mouse_sensitivity() {
    return g_mouse_sensitivity;
}
int get_joystick_deadzone() {
    return g_joystick_deadzone;
}
int get_joystick_range() {
    return g_joystick_range;
}
void set_gyro_sensitivity(int strength) {
    g_gyro_sensitivity = strength;
}
void set_mouse_sensitivity(int strength) {
    g_mouse_sensitivity = strength;
}
void set_joystick_deadzone(int deadzone) {
    g_joystick_deadzone = deadzone;
}
void set_joystick_range(int range) {
    g_joystick_range = range;
}
void apply_joystick_deadzone(float x_in, float y_in, float* x_out, float* y_out) {
    if (x_out) {
        *x_out = x_in;
    }
    if (y_out) {
        *y_out = y_in;
    }
}
void set_right_analog_suppressed(bool) {}

BackgroundInputMode get_background_input_mode() {
    return g_background_input;
}
void set_background_input_mode(BackgroundInputMode mode) {
    g_background_input = mode;
}

bool game_input_disabled() {
    return jfgnx_menu_owns_pad();
}
bool all_input_disabled() {
    return false;
}

size_t get_num_inputs() {
    return static_cast<size_t>(GameInput::COUNT);
}

const std::string& get_input_name(GameInput input) {
    return name_at(kInputNames, input);
}
const std::string& get_input_enum_name(GameInput input) {
    return name_at(kInputEnumNames, input);
}
const std::string& get_input_description(GameInput input) {
    return name_at(kInputDescriptions, input);
}
GameInput get_input_from_enum_name(std::string_view name) {
    auto it = std::find(kInputEnumNames.begin(), kInputEnumNames.end(), name);
    if (it == kInputEnumNames.end()) {
        return GameInput::COUNT;
    }
    return static_cast<GameInput>(it - kInputEnumNames.begin());
}

InputField& get_input_binding(GameInput input, size_t binding_index, InputDevice) {
    const size_t idx = static_cast<size_t>(input);
    const size_t bind = binding_index < bindings_per_input ? binding_index : 0;
    if (idx >= static_cast<size_t>(GameInput::COUNT)) {
        static InputField empty;
        return empty;
    }
    return g_bindings[idx][bind];
}

void set_input_binding(GameInput input, size_t binding_index, InputDevice device, InputField value) {
    get_input_binding(input, binding_index, device) = value;
}

} // namespace dino::input
