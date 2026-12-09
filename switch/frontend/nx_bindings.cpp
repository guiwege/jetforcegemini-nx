#include "nx_bindings.h"

#include "input/input.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>

namespace {

using nx::bindings::Button;
using nx::bindings::Source;
using nx::bindings::kButtonCount;
using nx::bindings::kRStickThreshold;
using nx::bindings::kSlots;

#define DEFINE_INPUT(name, value, readable, description) uint16_t(value##u),
constexpr uint16_t kN64Bits[] = {DEFINE_N64_BUTTON_INPUTS()};
#undef DEFINE_INPUT
static_assert(std::size(kN64Bits) == static_cast<size_t>(kButtonCount));

// Default NSO map (south = N64 A, west = N64 B), including R on R and ZR.
constexpr Source kDefaults[kButtonCount][kSlots] = {
    {Source::South, Source::None},       // A → south (printed B)
    {Source::West, Source::None},        // B → west (printed Y)
    {Source::ZL, Source::None},          // Z
    {Source::Plus, Source::None},        // Start
    {Source::L, Source::None},           // L
    {Source::R, Source::ZR},             // R → R and ZR
    {Source::RStickUp, Source::None},    // C-Up
    {Source::RStickLeft, Source::None},  // C-Left
    {Source::RStickDown, Source::None},  // C-Down
    {Source::RStickRight, Source::None}, // C-Right
    {Source::DPadUp, Source::None},
    {Source::DPadRight, Source::None},
    {Source::DPadDown, Source::None},
    {Source::DPadLeft, Source::None},
};

constexpr const char *kFileKeys[kButtonCount][kSlots] = {
    {"map_a", "map_a_2"},
    {"map_b", "map_b_2"},
    {"map_z", "map_z_2"},
    {"map_start", "map_start_2"},
    {"map_l", "map_l_2"},
    {"map_r", "map_r_2"},
    {"map_c_up", "map_c_up_2"},
    {"map_c_left", "map_c_left_2"},
    {"map_c_down", "map_c_down_2"},
    {"map_c_right", "map_c_right_2"},
    {"map_dpad_up", "map_dpad_up_2"},
    {"map_dpad_right", "map_dpad_right_2"},
    {"map_dpad_down", "map_dpad_down_2"},
    {"map_dpad_left", "map_dpad_left_2"},
};
static_assert(std::size(kFileKeys) == static_cast<size_t>(kButtonCount));

constexpr const char *kSourceNames[] = {
    "—",            // None
    "B",            // South
    "A",            // East
    "Y",            // West
    "X",            // North
    "L",            // L
    "R",            // R
    "ZL",           // ZL
    "ZR",           // ZR
    "+",            // Plus
    "-",            // Minus
    "D-Pad Up",     // DPadUp
    "D-Pad Down",   // DPadDown
    "D-Pad Left",   // DPadLeft
    "D-Pad Right",  // DPadRight
    "L-Stick",      // LStick click
    "R-Stick",      // RStick click
    "R-Stick Left", // RStickLeft
    "R-Stick Right",
    "R-Stick Up",
    "R-Stick Down",
};
static_assert(std::size(kSourceNames) == static_cast<size_t>(Source::Count));

// Digital Switch buttons; 0 for None and the four R-Stick directions.
constexpr uint32_t kNxBit[] = {
    0,         // None
    NX_A,      // South
    NX_B,      // East
    NX_X,      // West
    NX_Y,      // North
    NX_L,      // L
    NX_R,      // R
    NX_ZL,     // ZL
    NX_ZR,     // ZR
    NX_PLUS,   // Plus
    NX_MINUS,  // Minus
    NX_UP,     // DPadUp
    NX_DOWN,   // DPadDown
    NX_LEFT,   // DPadLeft
    NX_RIGHT,  // DPadRight
    NX_LSTICK, // LStick
    NX_RSTICK, // RStick
    0,         // RStickLeft
    0,         // RStickRight
    0,         // RStickUp
    0,         // RStickDown
};
static_assert(std::size(kNxBit) == static_cast<size_t>(Source::Count));

std::atomic<uint8_t> table[kButtonCount][kSlots];

int button_index(Button button) {
    return static_cast<int>(button);
}

void apply_defaults() {
    for (int i = 0; i < kButtonCount; i++) {
        for (int slot = 0; slot < kSlots; slot++) {
            table[i][slot].store(static_cast<uint8_t>(kDefaults[i][slot]), std::memory_order_relaxed);
        }
    }
}

[[maybe_unused]] const bool kDefaultsApplied = [] {
    apply_defaults();
    return true;
}();

Source rstick_dir(const NxPad &pad) {
    const float ax = std::fabs(pad.rx);
    const float ay = std::fabs(pad.ry);
    if (ax < kRStickThreshold && ay < kRStickThreshold) {
        return Source::None;
    }
    if (ax >= ay) {
        return pad.rx < 0.0f ? Source::RStickLeft : Source::RStickRight;
    }
    return pad.ry > 0.0f ? Source::RStickUp : Source::RStickDown;
}

bool source_active(Source source, const NxPad &pad) {
    const uint8_t id = static_cast<uint8_t>(source);
    if (id >= static_cast<uint8_t>(Source::Count)) {
        return false;
    }
    const uint32_t bit = kNxBit[id];
    if (bit != 0) {
        return (pad.buttons & bit) != 0;
    }
    if (source == Source::None) {
        return false;
    }
    return rstick_dir(pad) == source;
}

} // namespace

const char *nx::bindings::name(Source source) {
    if (!valid(source)) {
        return "";
    }
    return kSourceNames[static_cast<uint8_t>(source)];
}

Source nx::bindings::get(Button button, int slot) {
    if (!valid(button, slot)) {
        return Source::None;
    }
    return static_cast<Source>(table[button_index(button)][slot].load(std::memory_order_relaxed));
}

void nx::bindings::set(Button button, int slot, Source source) {
    if (!valid(button, slot)) {
        return;
    }
    if (!valid(source)) {
        source = Source::None;
    }
    table[button_index(button)][slot].store(static_cast<uint8_t>(source), std::memory_order_relaxed);
}

Source nx::bindings::default_source(Button button, int slot) {
    if (!valid(button, slot)) {
        return Source::None;
    }
    return kDefaults[button_index(button)][slot];
}

void nx::bindings::reset() {
    apply_defaults();
}

const char *nx::bindings::key(Button button, int slot) {
    if (!valid(button, slot)) {
        return "";
    }
    return kFileKeys[button_index(button)][slot];
}

uint16_t nx::bindings::to_n64_buttons(const NxPad &pad, bool skip_rstick_dirs) {
    uint16_t buttons = 0;
    for (int i = 0; i < kButtonCount; i++) {
        for (int slot = 0; slot < kSlots; slot++) {
            const auto source = static_cast<Source>(table[i][slot].load(std::memory_order_relaxed));
            if (skip_rstick_dirs && source >= Source::RStickLeft && source <= Source::RStickDown) {
                continue;
            }
            if (source_active(source, pad)) {
                buttons |= kN64Bits[i];
            }
        }
    }
    return buttons;
}
