// N64 button → Switch source table for NX Options.
// The gfx thread writes (listen / Reset); get_n64_input on the game thread reads.
// Source ids are stable integers for nx_options.txt — not SDL bits mixed with analog.
#pragma once

#include "nx_pad.hpp"

#include <cstdint>

namespace nx::bindings {

// Two slots per N64 button (same as dino::input::bindings_per_input).
constexpr int kSlots = 2;
constexpr float kRStickThreshold = 0.5f;

// Order and N64 bits match DEFINE_N64_BUTTON_INPUTS in input/input.hpp.
enum class Button : uint8_t {
    A = 0,
    B,
    Z,
    Start,
    L,
    R,
    CUp,
    CLeft,
    CDown,
    CRight,
    DPadUp,
    DPadRight,
    DPadDown,
    DPadLeft,
    Count
};

constexpr int kButtonCount = static_cast<int>(Button::Count);

// Face values are SDL positions (see nx_pad.hpp): South is printed B, East A,
// West Y, North X. Minus is in the enum for completeness; listen does not bind it.
enum class Source : uint8_t {
    None = 0,
    South = 1,
    East = 2,
    West = 3,
    North = 4,
    L = 5,
    R = 6,
    ZL = 7,
    ZR = 8,
    Plus = 9,
    Minus = 10,
    DPadUp = 11,
    DPadDown = 12,
    DPadLeft = 13,
    DPadRight = 14,
    LStick = 15,
    RStick = 16,
    RStickLeft = 17,
    RStickRight = 18,
    RStickUp = 19,
    RStickDown = 20,
    Count = 21
};

inline bool valid(Source source) {
    return static_cast<uint8_t>(source) < static_cast<uint8_t>(Source::Count);
}

inline bool valid(Button button, int slot) {
    return static_cast<uint8_t>(button) < static_cast<uint8_t>(Button::Count) &&
           slot >= 0 && slot < kSlots;
}

// Printed Switch labels: South "B", East "A", West "Y", North "X". None is "—".
const char *name(Source source);

Source get(Button button, int slot);
void set(Button button, int slot, Source source);
Source default_source(Button button, int slot);
void reset();
// nx_options.txt key for this slot ("map_a", "map_a_2", ...).
const char *key(Button button, int slot);

// A slot fires its N64 bit when its source is held. C-buttons stay on the
// right stick unless skip_rstick_dirs (Dual Stick On, Dual Layout Off: analog).
uint16_t to_n64_buttons(const NxPad &pad, bool skip_rstick_dirs = false);

} // namespace nx::bindings
