#include "nx_settings.h"

#include "jfg_options.h"
#include "nx_bindings.h"
#include "nx_log.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

#ifndef NX_SETTINGS_PATH
#define NX_SETTINGS_PATH JFGNX_APP_DIR_SDMC "/nx_options.txt"
#endif

constexpr const char *SETTINGS_PATH = NX_SETTINGS_PATH;
constexpr int COUNT = static_cast<int>(nx::Setting::Count);
constexpr std::initializer_list<const char *> OFF_ON = {"Off", "On"};

// Order follows nx::Setting. No music/sfx, FOV, mouse_keyboard, or mouse_*.
const nx::SettingInfo SETTINGS[COUNT] = {
    {"Display", "aspect_ratio", "Aspect Ratio",
     "4:3 is the original framing, with black bars. 16:9 gameplay fills 1280x720 with extra world "
     "at the sides (no stretch); title and menus stay 4:3; HUD stays in the centre.",
     0, {"16:9", "4:3"}, 0, 0, 0, true},
    {"Display", "native_res", "Resolution",
     "Internal resolution. 1x is native N64 (320x240), the lightest option for heavy scenes. 2x is "
     "the default. 3x fills the height of the 720p screen. Applies after Restart.",
     1, {"1x (320x240)", "2x (640x480)", "3x (960x720)"}, 0, 0, 0, true},
    {"Display", "frame_rate", "Frame Rate",
     "60 interpolates an extra picture between the original 30 game ticks. 30 is the original rate, "
     "one picture per tick. Applies immediately. Heavy scenes drop the extra picture instead of hitching.",
     1, {"30", "60"}},
    {"Overlays", "show_fps", "Show FPS",
     "Presents per second (screen swaps), not game ticks, in the top left, plus CPU/GPU/EMC MHz from "
     "a 2 s sample (no extra clock IPC per frame). At Frame Rate 60, also shows pass 1 and pass 2 "
     "times (pass 2 at 0 means the extra picture was dropped) and last-second hold / wait / drop "
     "counts for the interpolated present.",
     0, OFF_ON},
    {"Audio", "master_volume", "Master Volume", "Volume of everything the game plays.", 100, {}, 0, 100, 5,
     false, "%"},
    {"Performance", "clock_profile", "Clock Profile",
     "Clocks while the game has focus. Console Default leaves Horizon clocks alone. Docked GPU "
     "(handheld) requests APM 0x00010001 (GPU 768 MHz) and retries if the SET fails; it does not "
     "raise CPU (~1020 MHz stock). Docked Profile 1 is a skip — GPU is already 768, not CPU 1785. "
     "Horizon OC and CPU Boost are no-ops; use sys-clk 1785/768/1600 on the title you Hold R on.",
     1, {"Console Default", "Docked GPU in Handheld", "Horizon OC Docked Clocks", "CPU Boost (Horizon OC)"}},
    {"Graphics", "vsync", "Vertical Sync",
     "Wait for the display before swapping. Off can raise presents when a frame is already late, with tearing. "
     "Applies after Restart.",
     0, OFF_ON, 0, 0, 0, true},
    {"Graphics", "copy_aux", "8-bit Shadows",
     "On keeps soft shadows at native 8-bit (less fill). Off draws them at the internal resolution (sharper, "
     "heavier). Applies after Restart.",
     1, OFF_ON, 0, 0, 0, true},
    {"Graphics", "backgrounds", "2D Backgrounds",
     "One piece is the faster GLideN64 path. Stripped is the desktop default. Applies after Restart.",
     0, {"One piece", "Stripped"}, 0, 0, 0, true},
    {"Graphics", "dither", "Dither",
     "Off skips quantize and blue-noise on RDRAM images. On is the desktop default. Applies after Restart.",
     1, OFF_ON, 0, 0, 0, true},
    {"Graphics", "clipping", "Software Clip",
     "Off skips GLideN64's CPU triangle clip path. On can cost in busy scenes. Applies after Restart.",
     0, OFF_ON, 0, 0, 0, true},
    {"Graphics", "legacy_blend", "Legacy Blend",
     "On uses the cheaper blender on Mesa. Off compiles more accurate blend shaders. Applies after Restart.",
     1, OFF_ON, 0, 0, 0, true},
    {"Graphics", "ignore_bg_filter", "Ignore BG Filter",
     "On skips texture filtering on background tiles. Applies after Restart.",
     1, OFF_ON, 0, 0, 0, true},
    {"Controls", "rumble", "Rumble", "Rumble strength.", 25, {}, 0, 100, 5, false, "%"},
    {"Controls", "dual_stick", "Dual Stick",
     "On: left stick runs relative to the camera; right stick orbits, and aims while ZL is held. Off: the "
     "1999 NSO map (right stick is C: jump, crouch, sidestep). Menus, character select, cutscenes, Floyd, "
     "and races stay on the original layout.",
     1, OFF_ON},
    {"Controls", "dual_layout", "Dual Layout",
     "Built-in Modern map instead of the Controller bindings tab: ZL aim, ZR fire, printed B jump, printed A "
     "crouch, L3 toggle sprint. Only used while Dual Stick is on.",
     1, OFF_ON},
    {"Controls", "swap_triggers", "Swap Triggers", "ZR aims and ZL fires.", 0, OFF_ON},
    {"Controls", "invert_camera_y", "Invert Camera Y",
     "Dual stick: right stick up lowers the camera instead of raising the view.", 0, OFF_ON},
    {"Controls", "invert_aim_y", "Invert Aim Y",
     "Dual stick: right stick up aims down (the original flight-stick style).", 0, OFF_ON},
    {"Controls", "sprint", "Sprint",
     "Press L3 to toggle faster running. Press again to stop. In the built-in Dual Layout, L3 then "
     "sprints instead of crouching; printed A still crouches.",
     1, OFF_ON},
    {"Controls", "sprint_speed", "Sprint Speed", "Ground speed while sprint is on, on top of Movement Speed.", 160,
     {}, 100, 200, 10, false, "%"},
    {"Controls", "move_speed", "Movement Speed", "How fast the character moves over the ground.", 110, {}, 50,
     200, 10, false, "%"},
    {"Controls", "normalize_diagonal", "Normalize Diagonal",
     "A diagonal run is no faster than running straight (the original game adds the two speeds).", 1, OFF_ON},
    {"Controls", "aim_even_speed", "Even Aim Walk",
     "While aiming, walk as fast sideways and backwards as forwards.", 1, OFF_ON},
    {"Controls", "camera_collision", "Camera Collision",
     "Dual stick: the camera stays inside the level instead of going through walls.", 1, OFF_ON},
    {"Controls", "camera_speed_h", "Camera Left/Right", "Dual stick: how fast the right stick turns the camera.",
     134, {}, 10, 200, 1, false, "%"},
    {"Controls", "camera_speed_v", "Camera Up/Down",
     "Dual stick: how fast the right stick moves the camera up and down.", 107, {}, 10, 200, 1, false, "%"},
    {"Controls", "camera_distance", "Camera Distance",
     "Dual stick: how far back the camera sits, as a share of the game's own distance. Lower is closer.", 100,
     {}, 50, 200, 10, false, "%"},
    {"Controls", "aim_shoulder", "Shoulder Aim",
     "While aiming, the view is from over the character's right shoulder.", 1, OFF_ON},
    {"Controls", "aim_centered", "Centered Reticle",
     "While aiming, the view turns at once and the reticle stays in the middle.", 1, OFF_ON},
    {"Controls", "aim_jump", "Jump While Aiming",
     "The jump button jumps while aiming instead of zooming. Zoom with the D-pad.", 1, OFF_ON},
    {"Controls", "aim_speed", "Aim Speed", "How fast the stick turns the view / moves the reticle while aiming.",
     100, {}, 10, 200, 10, false, "%"},
    {"Cheats", "god_mode", "God Mode",
     "The game's invulnerability cheat: shots and most hits do not take health. Falls and lava are "
     "put back if they still drop it. Not written into the game's save.",
     0, OFF_ON},
    {"Cheats", "infinite_ammo", "Infinite Ammo",
     "The game's unlimited-ammo cheat: firing does not spend ammo. Not written into the game's save.",
     0, OFF_ON},
    {"Cheats", "super_jump", "Super Jump",
     "Jumps go about two and a half times as high. Falling is unchanged. A long fall can still hurt "
     "unless God Mode is on. Not written into the game's save.",
     0, OFF_ON},
    {"Menu", "menu_theme", "Menu Theme", "Colors of this menu: orange or gray.", 0, {"Orange", "Gray"}},
    {"Menu", "menu_opacity", "Menu Opacity", "How much of the game shows through this menu: less is more.", 95,
     {}, 50, 100, 5, false, "%"},
    {"Menu", "menu_size", "Menu Size", "Size of the text and the boxes of this menu.", 1,
     {"Small", "Medium", "Large"}},
};
static_assert(sizeof(SETTINGS) / sizeof(SETTINGS[0]) == static_cast<size_t>(COUNT));
static_assert(static_cast<int>(nx::Setting::Resolution) + 1 == static_cast<int>(nx::Setting::FrameRate));
static_assert(static_cast<int>(nx::Setting::FrameRate) + 1 == static_cast<int>(nx::Setting::ShowFps));
static_assert(static_cast<int>(nx::Setting::ClockProfile) + 1 == static_cast<int>(nx::Setting::VerticalSync));
static_assert(static_cast<int>(nx::Setting::IgnoreBgFilter) + 1 == static_cast<int>(nx::Setting::Rumble));
static_assert(static_cast<int>(nx::Setting::Rumble) + 1 == static_cast<int>(nx::Setting::DualStick));
static_assert(static_cast<int>(nx::Setting::AimSpeed) + 1 == static_cast<int>(nx::Setting::GodMode));
static_assert(static_cast<int>(nx::Setting::InfiniteAmmo) + 1 == static_cast<int>(nx::Setting::SuperJump));
static_assert(static_cast<int>(nx::Setting::SuperJump) + 1 == static_cast<int>(nx::Setting::MenuTheme));

std::atomic<int> values[COUNT];
int startup_values[COUNT];

int index(nx::Setting setting) {
    return static_cast<int>(setting);
}

int clamp_value(const nx::SettingInfo &info, int value) {
    if (info.choices.size() > 0) {
        return std::clamp(value, 0, static_cast<int>(info.choices.size()) - 1);
    }
    return std::clamp(value, info.min, info.max);
}

void apply_defaults() {
    for (int i = 0; i < COUNT; i++) {
        values[i].store(SETTINGS[i].default_value, std::memory_order_relaxed);
        startup_values[i] = SETTINGS[i].default_value;
    }
}

// perf_update can run before load_config; ClockProfile default is Docked GPU (1).
[[maybe_unused]] const bool kDefaultsApplied = [] {
    apply_defaults();
    return true;
}();

} // namespace

const nx::SettingInfo &nx::info(Setting setting) {
    return SETTINGS[index(setting)];
}

int nx::get(Setting setting) {
    return values[index(setting)].load(std::memory_order_relaxed);
}

void nx::apply_jfg_controls_from_nx() {
    jfg::g.dual_stick = get(Setting::DualStick) != 0;
    jfg::g.dual_layout = get(Setting::DualLayout) != 0;
    jfg::g.swap_triggers = get(Setting::SwapTriggers) != 0;
    jfg::g.invert_camera_y = get(Setting::InvertCameraY) != 0;
    jfg::g.invert_aim_y = get(Setting::InvertAimY) != 0;
    jfg::g.sprint = get(Setting::Sprint) != 0;
    jfg::g.sprint_speed = get(Setting::SprintSpeed);
    jfg::g.move_speed = get(Setting::MoveSpeed);
    jfg::g.normalize_diagonal = get(Setting::NormalizeDiagonal) != 0;
    jfg::g.aim_even_speed = get(Setting::AimEvenSpeed) != 0;
    jfg::g.camera_collision = get(Setting::CameraCollision) != 0;
    jfg::g.camera_speed_h = get(Setting::CameraSpeedH);
    jfg::g.camera_speed_v = get(Setting::CameraSpeedV);
    jfg::g.camera_distance = get(Setting::CameraDistance);
    jfg::g.aim_shoulder = get(Setting::AimShoulder) != 0;
    jfg::g.aim_centered = get(Setting::AimCentered) != 0;
    jfg::g.aim_jump = get(Setting::AimJump) != 0;
    jfg::g.aim_speed = get(Setting::AimSpeed);
    // Modern-without-mouse: leftover jfg_port_options.txt must not turn these on.
    jfg::g.mouse_keyboard = false;
    jfg::g.sprint_aiming = false;
    jfg::g.sprint_swimming = false;
}

void nx::set(Setting setting, int value) {
    values[index(setting)].store(clamp_value(info(setting), value), std::memory_order_relaxed);
    // Dual Stick Off in the menu must hit NSO on the input thread without Restart.
    if (setting >= Setting::DualStick && setting <= Setting::AimSpeed) {
        apply_jfg_controls_from_nx();
    }
}

int nx::at_startup(Setting setting) {
    return startup_values[index(setting)];
}

// "key = value" lines; unknown keys and malformed lines are skipped, out-of-range values clamped.
// map_* is the remap table (defaults, then the file). face_buttons is read only to migrate
// files that have no map_*: non-zero flips the default N64 A/B sources (printed B↔Y).
void nx::load() {
    apply_defaults();
    nx::bindings::reset();
    bool found = false;
    bool saw_map = false;
    bool saw_native_res = false;
    int legacy_resolution = -1;
    int face_buttons = 0;
    if (FILE *file = std::fopen(SETTINGS_PATH, "r")) {
        found = true;
        char line[128];
        while (std::fgets(line, sizeof(line), file) != nullptr) {
            char key[64];
            char text[16];
            if (std::sscanf(line, " %63[a-z0-9_] = %15s", key, text) != 2) {
                continue;
            }
            char *end = nullptr;
            const long value = std::strtol(text, &end, 10);
            if (end == text) {
                continue;
            }
            for (int i = 0; i < COUNT; i++) {
                if (std::strcmp(key, SETTINGS[i].key) == 0) {
                    set(static_cast<Setting>(i), static_cast<int>(std::clamp(value, -1000L, 1000L)));
                    if (i == static_cast<int>(Setting::Resolution)) {
                        saw_native_res = true;
                    }
                }
            }
            // Pre-1x files: resolution 0 = 2x, 1 = 3x. native_res 0/1/2 = 1x/2x/3x.
            if (std::strcmp(key, "resolution") == 0) {
                legacy_resolution = static_cast<int>(value);
            }
            if (std::strcmp(key, "face_buttons") == 0) {
                face_buttons = static_cast<int>(value);
            }
            if (std::strncmp(key, "map_", 4) != 0) {
                continue;
            }
            saw_map = true;
            for (int b = 0; b < nx::bindings::kButtonCount; b++) {
                for (int slot = 0; slot < nx::bindings::kSlots; slot++) {
                    const auto button = static_cast<nx::bindings::Button>(b);
                    if (std::strcmp(key, nx::bindings::key(button, slot)) != 0) {
                        continue;
                    }
                    if (value >= 0 && value < static_cast<long>(nx::bindings::Source::Count)) {
                        nx::bindings::set(button, slot, static_cast<nx::bindings::Source>(value));
                    }
                }
            }
        }
        std::fclose(file);
    }
    if (!saw_native_res && legacy_resolution >= 0) {
        set(Setting::Resolution, legacy_resolution + 1);
    }
    if (!saw_map && face_buttons != 0) {
        using nx::bindings::Button;
        for (int slot = 0; slot < nx::bindings::kSlots; slot++) {
            const nx::bindings::Source a = nx::bindings::default_source(Button::A, slot);
            const nx::bindings::Source b = nx::bindings::default_source(Button::B, slot);
            nx::bindings::set(Button::A, slot, b);
            nx::bindings::set(Button::B, slot, a);
        }
    }
    for (int i = 0; i < COUNT; i++) {
        startup_values[i] = values[i].load(std::memory_order_relaxed);
    }
    nx_log("nx_settings: %s %s", SETTINGS_PATH, found ? "loaded" : "missing, using defaults");
}

// Written next to the file, then renamed over it, so a full card or a power cut never leaves it truncated.
// The SD card's FAT rename does not replace an existing file. Settings first, then map_*; face_buttons is not written.
void nx::save() {
    const std::string temporary = std::string(SETTINGS_PATH) + ".tmp";
    FILE *file = std::fopen(temporary.c_str(), "w");
    bool written = file != nullptr;
    for (int i = 0; written && i < COUNT; i++) {
        written = std::fprintf(file, "%s = %d\n", SETTINGS[i].key,
                               values[i].load(std::memory_order_relaxed)) > 0;
    }
    for (int b = 0; written && b < nx::bindings::kButtonCount; b++) {
        for (int slot = 0; written && slot < nx::bindings::kSlots; slot++) {
            const auto button = static_cast<nx::bindings::Button>(b);
            written = std::fprintf(file, "%s = %d\n", nx::bindings::key(button, slot),
                                   static_cast<int>(nx::bindings::get(button, slot))) > 0;
        }
    }
    if (file != nullptr && std::fclose(file) != 0) {
        written = false;
    }
    if (!written || (std::remove(SETTINGS_PATH) != 0 && errno != ENOENT) ||
        std::rename(temporary.c_str(), SETTINGS_PATH) != 0) {
        nx_log("nx_settings: cannot write %s", SETTINGS_PATH);
        std::remove(temporary.c_str());
        return;
    }
    nx_log("nx_settings: saved %s", SETTINGS_PATH);
}
