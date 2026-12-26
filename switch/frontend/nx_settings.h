// NX Options persisted to sdmc:/switch/jetforcegemini-nx/nx_options.txt.
// Aspect ratio, resolution, and Graphics (GLideN64 seed) are snapshotted at
// startup; Frame Rate, volume, rumble, and pad controls apply immediately.
// Pad control defaults are the PC Modern profile without mouse_keyboard / mouse_*.
// Keys missing from an older nx_options.txt keep those defaults (Dual Stick On,
// Frame Rate 60, Graphics = the Tegra seed).
#pragma once

#include <initializer_list>

namespace nx {

enum class Setting {
    AspectRatio,
    Resolution,
    FrameRate,
    ShowFps,
    MasterVolume,
    ClockProfile,
    VerticalSync,
    CopyAux,
    Backgrounds,
    Dither,
    Clipping,
    LegacyBlend,
    IgnoreBgFilter,
    Rumble,
    DualStick,
    DualLayout,
    SwapTriggers,
    InvertCameraY,
    InvertAimY,
    Sprint,
    SprintSpeed,
    MoveSpeed,
    NormalizeDiagonal,
    AimEvenSpeed,
    CameraCollision,
    CameraSpeedH,
    CameraSpeedV,
    CameraDistance,
    AimShoulder,
    AimCentered,
    AimJump,
    AimSpeed,
    GodMode,
    InfiniteAmmo,
    SuperJump,
    MenuTheme,
    MenuOpacity,
    MenuSize,
    Count
};

struct SettingInfo {
    const char *section;
    const char *key; // name in nx_options.txt
    const char *label;
    const char *description;
    int default_value;
    // A choice setting stores the index of its choice; a number setting a value in [min, max].
    std::initializer_list<const char *> choices;
    int min = 0;
    int max = 0;
    int step = 0;
    bool needs_restart = false;
    const char *suffix = ""; // after a number value, e.g. "%"
};

const SettingInfo &info(Setting setting);
int get(Setting setting);
// Clamps to the setting's range. Pad control rows also copy into jfg::g.
void set(Setting setting, int value);
// Dual Stick … Aim Speed → jfg::g. mouse_keyboard stays off (no mouse/keyboard on NX).
void apply_jfg_controls_from_nx();
// Defaults, then the saved file: call once at startup, before the game reads any setting.
void load();
void save();
// Value at startup, for the settings that need a restart: what the renderer is actually using.
int at_startup(Setting setting);

// Choice index 0/1/2 = 1×/2×/3×. Older nx_options.txt stored 0=2×, 1=3× under
// the key "resolution"; load() remaps that before this is read.
inline int resolution_factor() {
    return at_startup(Setting::Resolution) + 1;
}

inline bool widescreen() {
    return at_startup(Setting::AspectRatio) == 0;
}

// Setting::FrameRate: 0 = 30 (original, one picture per tick), 1 = 60
// (interpolated extra picture). Default 60. Does not write jfg::g.frame_rate.
inline bool interpolating() {
    return get(Setting::FrameRate) == 1;
}

} // namespace nx
