#pragma once

// Overlay of PC src/input/input.hpp. That header pulls nlohmann JSON and the
// full PC binding UI. Fase 1 only needs the callbacks recomp::start takes
// (pad 0 connected, buttons 0) and the two helpers jfg_controls.cpp calls.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ultramodern/input.hpp"

namespace dino::input {

#define DEFINE_N64_BUTTON_INPUTS() \
    DEFINE_INPUT(A, 0x8000, "A", "Fire the current weapon. Confirms in the game's menus.") \
    DEFINE_INPUT(B, 0x4000, "B", "Jetpack.") \
    DEFINE_INPUT(Z, 0x2000, "Z", "Sniper zoom / first-person view.") \
    DEFINE_INPUT(START, 0x1000, "Start", "Pause and start the game.") \
    DEFINE_INPUT(L, 0x0020, "L", "Unused in the original game.") \
    DEFINE_INPUT(R, 0x0010, "R", "Aim. Hold to move the reticle with the stick; C-buttons then move the character.") \
    DEFINE_INPUT(C_UP, 0x0008, "C Up", "Jump. With R held, zoom the sniper scope or step forward.") \
    DEFINE_INPUT(C_LEFT, 0x0002, "C Left", "Sidestep left. With R held, move left.") \
    DEFINE_INPUT(C_DOWN, 0x0004, "C Down", "Crouch. With R held, move back.") \
    DEFINE_INPUT(C_RIGHT, 0x0001, "C Right", "Sidestep right. With R held, move right.") \
    DEFINE_INPUT(DPAD_UP, 0x0800, "D-Pad Up", "Unused in the original game.") \
    DEFINE_INPUT(DPAD_RIGHT, 0x0100, "D-Pad Right", "Unused in the original game.") \
    DEFINE_INPUT(DPAD_DOWN, 0x0400, "D-Pad Down", "Unused in the original game.") \
    DEFINE_INPUT(DPAD_LEFT, 0x0200, "D-Pad Left", "Unused in the original game.")

#define DEFINE_N64_AXIS_INPUTS() \
    DEFINE_INPUT(Y_AXIS_POS, 0, "Up", "Move forward.") \
    DEFINE_INPUT(Y_AXIS_NEG, 0, "Down", "Move back.") \
    DEFINE_INPUT(X_AXIS_NEG, 0, "Left", "Turn left.") \
    DEFINE_INPUT(X_AXIS_POS, 0, "Right", "Turn right.")

#define DEFINE_RECOMP_UI_INPUTS() \
    DEFINE_INPUT(TOGGLE_MENU, 0, "Toggle Menu", "Open or close NX Options.") \
    DEFINE_INPUT(ACCEPT_MENU, 0, "Accept (Menu)", "Confirm the focused item in NX Options.") \
    DEFINE_INPUT(APPLY_MENU, 0, "Apply (Menu)", "Apply pending NX Options.")

#define DEFINE_ALL_INPUTS() \
    DEFINE_N64_BUTTON_INPUTS() \
    DEFINE_N64_AXIS_INPUTS() \
    DEFINE_RECOMP_UI_INPUTS()

#define DEFINE_INPUT(name, value, readable, description) name,
enum class GameInput {
    DEFINE_ALL_INPUTS()
    COUNT,
    N64_BUTTON_START = A,
    N64_BUTTON_COUNT = C_RIGHT - N64_BUTTON_START + 1,
    N64_AXIS_START = Y_AXIS_POS,
    N64_AXIS_COUNT = X_AXIS_POS - N64_AXIS_START + 1,
};
#undef DEFINE_INPUT

struct InputField {
    uint32_t input_type = 0;
    int32_t input_id = 0;
    std::string to_string() const;
    auto operator<=>(const InputField& rhs) const = default;
};

void poll_inputs();
float get_input_analog(const InputField& field);
float get_input_analog(const std::span<const InputField> fields);
bool get_input_digital(const InputField& field);
bool get_input_digital(const std::span<const InputField> fields);
void get_gyro_deltas(float* x, float* y);
void get_mouse_deltas(float* x, float* y);
void get_right_analog(float* x, float* y);

enum class InputDevice {
    Controller,
    Keyboard,
    COUNT
};

void start_scanning_input(InputDevice device);
void stop_scanning_input();
void finish_scanning_input(InputField scanned_field);
void cancel_scanning_input();
void config_menu_set_cont_or_kb(bool cont_interacted);
InputField get_scanned_input();
int get_scanned_input_index();

struct ConnectedController {
    std::string name;
    int kind;
    bool n64;
};
std::vector<ConnectedController> get_connected_controllers();

struct DefaultN64Mappings {
    std::vector<InputField> a, b, l, r, z, start;
    std::vector<InputField> c_left, c_right, c_up, c_down;
    std::vector<InputField> dpad_left, dpad_right, dpad_up, dpad_down;
    std::vector<InputField> analog_left, analog_right, analog_up, analog_down;
    std::vector<InputField> toggle_menu, accept_menu, apply_menu;
};

inline const std::vector<InputField>& get_default_mapping_for_input(const DefaultN64Mappings&, GameInput) {
    static const std::vector<InputField> empty{};
    return empty;
}

extern const DefaultN64Mappings default_n64_keyboard_mappings;
extern const DefaultN64Mappings default_n64_controller_mappings;

constexpr size_t bindings_per_input = 2;

void set_rumble(int controller_num, bool rumble);
void update_rumble();
void handle_events();
void initialize_controllers();

ultramodern::input::connected_device_info_t get_connected_device_info(int controller_num);

int get_rumble_strength();
void set_rumble_strength(int strength);
int get_gyro_sensitivity();
int get_mouse_sensitivity();
int get_joystick_deadzone();
int get_joystick_range();
void set_gyro_sensitivity(int strength);
void set_mouse_sensitivity(int strength);
void set_joystick_deadzone(int deadzone);
void set_joystick_range(int range);
void apply_joystick_deadzone(float x_in, float y_in, float* x_out, float* y_out);
void set_right_analog_suppressed(bool suppressed);

enum class BackgroundInputMode {
    On,
    Off,
    OptionCount
};

BackgroundInputMode get_background_input_mode();
void set_background_input_mode(BackgroundInputMode mode);

bool game_input_disabled();
bool all_input_disabled();

size_t get_num_inputs();
const std::string& get_input_name(GameInput input);
const std::string& get_input_enum_name(GameInput input);
const std::string& get_input_description(GameInput input);
GameInput get_input_from_enum_name(std::string_view name);
InputField& get_input_binding(GameInput input, size_t binding_index, InputDevice device);
void set_input_binding(GameInput input, size_t binding_index, InputDevice device, InputField value);

// Pad 0 always reports connected (zeros if no SDL handle). Ports 1–3 empty.
bool get_n64_input(int controller_num, uint16_t* buttons_out, float* x_out, float* y_out);

} // namespace dino::input
