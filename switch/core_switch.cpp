// Minimal mupen64plus "core" for statically linked GLideN64.
// PluginStartup does dlsym(NULL, "VidExt_SetVideoMode") / Config* / PluginGetVersion;
// Horizon has no .so loader, so dlsym below answers from a table.
// Config is in-memory (ConfigSaveFile is a no-op; no GLideN64.ini on SD).

#include "core_switch.hpp"

#include "nx_log.hpp"
#include "nx_menu.h"
#include "nx_settings.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

#include <SDL.h>

#include "m64p_common.h"
#include "m64p_config.h"
#include "m64p_types.h"
#include "m64p_vidext.h"

SDL_Window *jfgnx_window = nullptr;

// Empty until gliden64_jfg.cpp supplies a strong Combiner flush.
extern "C" __attribute__((weak)) void jfgnx_gliden64_save_shaders() {}

namespace {

constexpr const char *kDataDir = JFGNX_APP_DIR_SDMC;
constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;

struct Param {
    m64p_type type = M64TYPE_INT;
    int int_value = 0;
    float float_value = 0.0f;
    std::string string_value;
};

using Section = std::map<std::string, Param>;

std::map<std::string, Section> &sections() {
    static std::map<std::string, Section> store;
    return store;
}

Section *as_section(m64p_handle handle) {
    return static_cast<Section *>(handle);
}

const Param *find_param(m64p_handle handle, const char *name) {
    Section *section = as_section(handle);
    auto it = section->find(name);
    return it == section->end() ? nullptr : &it->second;
}

void set_param(m64p_handle handle, const char *name, const Param &param, bool only_if_absent) {
    Section *section = as_section(handle);
    if (only_if_absent && section->count(name) != 0) {
        return;
    }
    (*section)[name] = param;
}

Param int_param(int value) {
    Param p;
    p.type = M64TYPE_INT;
    p.int_value = value;
    return p;
}

Param bool_param(bool value) {
    Param p;
    p.type = M64TYPE_BOOL;
    p.int_value = value ? 1 : 0;
    return p;
}

SDL_GLContext gl_context = nullptr;
int swap_interval = 1;

} // namespace

extern "C" {

m64p_error nx_ConfigOpenSection(const char *name, m64p_handle *handle) {
    *handle = &sections()[name];
    return M64ERR_SUCCESS;
}

// Clearing (not erasing) keeps handles GLideN64 already holds valid.
m64p_error nx_ConfigDeleteSection(const char *name) {
    sections()[name].clear();
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigSaveSection(const char *) {
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigSaveFile(void) {
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigSetDefaultInt(m64p_handle handle, const char *name, int value, const char *) {
    set_param(handle, name, int_param(value), true);
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigSetDefaultFloat(m64p_handle handle, const char *name, float value, const char *) {
    Param p;
    p.type = M64TYPE_FLOAT;
    p.float_value = value;
    set_param(handle, name, p, true);
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigSetDefaultBool(m64p_handle handle, const char *name, int value, const char *) {
    set_param(handle, name, bool_param(value != 0), true);
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigSetDefaultString(m64p_handle handle, const char *name, const char *value,
                                     const char *) {
    Param p;
    p.type = M64TYPE_STRING;
    p.string_value = value != nullptr ? value : "";
    set_param(handle, name, p, true);
    return M64ERR_SUCCESS;
}

int nx_ConfigGetParamInt(m64p_handle handle, const char *name) {
    const Param *p = find_param(handle, name);
    if (p == nullptr) {
        return 0;
    }
    return p->type == M64TYPE_FLOAT ? static_cast<int>(p->float_value) : p->int_value;
}

float nx_ConfigGetParamFloat(m64p_handle handle, const char *name) {
    const Param *p = find_param(handle, name);
    if (p == nullptr) {
        return 0.0f;
    }
    return p->type == M64TYPE_FLOAT ? p->float_value : static_cast<float>(p->int_value);
}

int nx_ConfigGetParamBool(m64p_handle handle, const char *name) {
    return nx_ConfigGetParamInt(handle, name) != 0;
}

const char *nx_ConfigGetParamString(m64p_handle handle, const char *name) {
    const Param *p = find_param(handle, name);
    return p == nullptr ? "" : p->string_value.c_str();
}

m64p_error nx_ConfigSetParameter(m64p_handle handle, const char *name, m64p_type type,
                                 const void *value) {
    Param p;
    p.type = type;
    if (type == M64TYPE_FLOAT) {
        p.float_value = *static_cast<const float *>(value);
    } else if (type == M64TYPE_STRING) {
        p.string_value = static_cast<const char *>(value);
    } else {
        p.int_value = *static_cast<const int *>(value);
    }
    set_param(handle, name, p, false);
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigGetParameter(m64p_handle handle, const char *name, m64p_type type, void *value,
                                 int max_size) {
    const Param *p = find_param(handle, name);
    if (p == nullptr) {
        return M64ERR_INPUT_NOT_FOUND;
    }
    if (type == M64TYPE_FLOAT) {
        *static_cast<float *>(value) = p->float_value;
    } else if (type == M64TYPE_STRING) {
        if (max_size <= 0) {
            return M64ERR_INPUT_INVALID;
        }
        std::strncpy(static_cast<char *>(value), p->string_value.c_str(),
                     static_cast<size_t>(max_size - 1));
        static_cast<char *>(value)[max_size - 1] = '\0';
    } else {
        *static_cast<int *>(value) = p->int_value;
    }
    return M64ERR_SUCCESS;
}

const char *nx_ConfigGetParameterHelp(m64p_handle, const char *) {
    return "";
}

// No per-game GLideN64.custom.ini: Switch seeds are applied in jfgnx_seed_gliden64_config.
// Config stays in-memory; the JFG copy-buffer profile is written there, not loaded from SD.
m64p_error nx_ConfigExternalOpen(const char *, m64p_handle *) {
    return M64ERR_FILES;
}

m64p_error nx_ConfigExternalClose(m64p_handle) {
    return M64ERR_SUCCESS;
}

m64p_error nx_ConfigExternalGetParameter(m64p_handle, const char *, const char *, char *, int) {
    return M64ERR_INPUT_NOT_FOUND;
}

const char *nx_ConfigGetSharedDataFilepath(const char *) {
    return kDataDir;
}

const char *nx_ConfigGetUserConfigPath(void) {
    return kDataDir;
}

const char *nx_ConfigGetUserDataPath(void) {
    return kDataDir;
}

const char *nx_ConfigGetUserCachePath(void) {
    return kDataDir;
}

m64p_error nx_VidExt_Init(void) {
    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_Quit(void) {
    if (gl_context != nullptr) {
        SDL_GL_DeleteContext(gl_context);
        gl_context = nullptr;
    }
    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_ListFullscreenModes(m64p_2d_size *modes, int *count) {
    if (*count >= 1) {
        modes[0].uiWidth = static_cast<unsigned>(kScreenWidth);
        modes[0].uiHeight = static_cast<unsigned>(kScreenHeight);
        *count = 1;
    }
    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_ListFullscreenRates(m64p_2d_size, int *count, int *rates) {
    if (*count >= 1) {
        rates[0] = 60;
        *count = 1;
    }
    return M64ERR_SUCCESS;
}

// Runs on ultramodern's gfx thread (RomOpen). The window already exists on the
// main thread; this is where the GL 3.3 core context is created (not ES 2.0).
m64p_error nx_VidExt_SetVideoMode(int width, int height, int, m64p_video_mode, m64p_video_flags) {
    if (jfgnx_window == nullptr) {
        nx_log("VidExt_SetVideoMode: jfgnx_window is null");
        return M64ERR_SYSTEM_FAIL;
    }

    if (gl_context == nullptr) {
        // GLideN64 already requested CORE 3.3 via VidExt_GL_SetAttribute; set
        // them again so a direct call still cannot fall back to ES 2.0.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

        gl_context = SDL_GL_CreateContext(jfgnx_window);
        if (gl_context == nullptr) {
            nx_log("VidExt_SetVideoMode: SDL_GL_CreateContext failed: %s", SDL_GetError());
            return M64ERR_SYSTEM_FAIL;
        }
    }

    if (SDL_GL_MakeCurrent(jfgnx_window, gl_context) != 0) {
        nx_log("VidExt_SetVideoMode: SDL_GL_MakeCurrent failed: %s", SDL_GetError());
        return M64ERR_SYSTEM_FAIL;
    }
    SDL_GL_SetSwapInterval(swap_interval);

    using GlGetStringFn = const unsigned char *(*)(unsigned int);
    auto glGetString =
        reinterpret_cast<GlGetStringFn>(SDL_GL_GetProcAddress("glGetString"));
    if (glGetString != nullptr) {
        constexpr unsigned kGlVendor = 0x1F00;
        constexpr unsigned kGlRenderer = 0x1F01;
        constexpr unsigned kGlVersion = 0x1F02;
        const char *vendor = reinterpret_cast<const char *>(glGetString(kGlVendor));
        const char *renderer = reinterpret_cast<const char *>(glGetString(kGlRenderer));
        const char *version = reinterpret_cast<const char *>(glGetString(kGlVersion));
        nx_log("VidExt GL %dx%d vendor=%s renderer=%s version=%s", width, height,
               vendor != nullptr ? vendor : "?", renderer != nullptr ? renderer : "?",
               version != nullptr ? version : "?");
    } else {
        nx_log("VidExt_SetVideoMode: context ready (%dx%d), glGetString missing", width, height);
    }

    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_SetVideoModeWithRate(int width, int height, int, int bpp, m64p_video_mode mode,
                                          m64p_video_flags flags) {
    return nx_VidExt_SetVideoMode(width, height, bpp, mode, flags);
}

m64p_error nx_VidExt_ResizeWindow(int, int) {
    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_SetCaption(const char *) {
    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_ToggleFullScreen(void) {
    return M64ERR_SUCCESS;
}

m64p_function nx_VidExt_GL_GetProcAddress(const char *name) {
    return reinterpret_cast<m64p_function>(SDL_GL_GetProcAddress(name));
}

m64p_error nx_VidExt_GL_SetAttribute(m64p_GLattr attr, int value) {
    switch (attr) {
        case M64P_GL_DOUBLEBUFFER:
            SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, value);
            break;
        case M64P_GL_BUFFER_SIZE:
            SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, value);
            break;
        case M64P_GL_DEPTH_SIZE:
            SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, value);
            break;
        case M64P_GL_RED_SIZE:
            SDL_GL_SetAttribute(SDL_GL_RED_SIZE, value);
            break;
        case M64P_GL_GREEN_SIZE:
            SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, value);
            break;
        case M64P_GL_BLUE_SIZE:
            SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, value);
            break;
        case M64P_GL_ALPHA_SIZE:
            SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, value);
            break;
        case M64P_GL_SWAP_CONTROL:
            swap_interval = value;
            break;
        case M64P_GL_MULTISAMPLEBUFFERS:
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, value);
            break;
        case M64P_GL_MULTISAMPLESAMPLES:
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, value);
            break;
        case M64P_GL_CONTEXT_MAJOR_VERSION:
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, value);
            break;
        case M64P_GL_CONTEXT_MINOR_VERSION:
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, value);
            break;
        case M64P_GL_CONTEXT_PROFILE_MASK:
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                                value == M64P_GL_CONTEXT_PROFILE_ES
                                    ? SDL_GL_CONTEXT_PROFILE_ES
                                    : value == M64P_GL_CONTEXT_PROFILE_COMPATIBILITY
                                          ? SDL_GL_CONTEXT_PROFILE_COMPATIBILITY
                                          : SDL_GL_CONTEXT_PROFILE_CORE);
            break;
        default:
            return M64ERR_INPUT_INVALID;
    }
    return M64ERR_SUCCESS;
}

m64p_error nx_VidExt_GL_GetAttribute(m64p_GLattr attr, int *value) {
    SDL_GLattr sdl_attr;
    switch (attr) {
        case M64P_GL_DOUBLEBUFFER:
            sdl_attr = SDL_GL_DOUBLEBUFFER;
            break;
        case M64P_GL_BUFFER_SIZE:
            sdl_attr = SDL_GL_BUFFER_SIZE;
            break;
        case M64P_GL_DEPTH_SIZE:
            sdl_attr = SDL_GL_DEPTH_SIZE;
            break;
        case M64P_GL_RED_SIZE:
            sdl_attr = SDL_GL_RED_SIZE;
            break;
        case M64P_GL_GREEN_SIZE:
            sdl_attr = SDL_GL_GREEN_SIZE;
            break;
        case M64P_GL_BLUE_SIZE:
            sdl_attr = SDL_GL_BLUE_SIZE;
            break;
        case M64P_GL_ALPHA_SIZE:
            sdl_attr = SDL_GL_ALPHA_SIZE;
            break;
        case M64P_GL_SWAP_CONTROL:
            *value = SDL_GL_GetSwapInterval();
            return M64ERR_SUCCESS;
        case M64P_GL_MULTISAMPLEBUFFERS:
            sdl_attr = SDL_GL_MULTISAMPLEBUFFERS;
            break;
        case M64P_GL_MULTISAMPLESAMPLES:
            sdl_attr = SDL_GL_MULTISAMPLESAMPLES;
            break;
        case M64P_GL_CONTEXT_MAJOR_VERSION:
            sdl_attr = SDL_GL_CONTEXT_MAJOR_VERSION;
            break;
        case M64P_GL_CONTEXT_MINOR_VERSION:
            sdl_attr = SDL_GL_CONTEXT_MINOR_VERSION;
            break;
        default:
            return M64ERR_INPUT_INVALID;
    }
    return SDL_GL_GetAttribute(sdl_attr, value) == 0 ? M64ERR_SUCCESS : M64ERR_SYSTEM_FAIL;
}

m64p_error nx_VidExt_GL_SwapBuffers(void) {
    // HOME never reaches RomClosed, so flush new combiner shaders to
    // sdmc:/switch/jetforcegemini-nx/shaders every ~10 s.
    using Clock = std::chrono::steady_clock;
    constexpr Uint64 kShaderSaveMs = 10000;
    static Uint64 shaders_saved_at = 0;
    uint32_t shd_us = 0;
    const Uint64 now = SDL_GetTicks64();
    if (now - shaders_saved_at >= kShaderSaveMs) {
        const auto t0 = Clock::now();
        jfgnx_gliden64_save_shaders();
        shaders_saved_at = now;
        shd_us = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count());
    }

    uint32_t osd_us = 0;
    uint32_t swap_us = 0;
    if (jfgnx_window != nullptr) {
        int width = kScreenWidth;
        int height = kScreenHeight;
        SDL_GetWindowSize(jfgnx_window, &width, &height);
        if (width <= 0 || height <= 0) {
            width = kScreenWidth;
            height = kScreenHeight;
        }
        const auto t1 = Clock::now();
        jfgnx_menu_on_swap(width, height);
        const auto t2 = Clock::now();
        SDL_GL_SwapWindow(jfgnx_window);
        const auto t3 = Clock::now();
        osd_us = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(t2 - t1).count());
        swap_us = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(t3 - t2).count());
    }
    jfgnx_note_present_split(shd_us, osd_us, swap_us);
    return M64ERR_SUCCESS;
}

uint32_t nx_VidExt_GL_GetDefaultFramebuffer(void) {
    return 0;
}

m64p_error CorePluginGetVersion(m64p_plugin_type *type, int *version, int *api_version,
                                const char **name, int *caps) {
    if (type) {
        *type = M64PLUGIN_CORE;
    }
    if (version) {
        *version = 0x020600;
    }
    if (api_version) {
        *api_version = 0x020001;
    }
    if (name) {
        *name = "JetForceGeminiNX core";
    }
    if (caps) {
        *caps = 0;
    }
    return M64ERR_SUCCESS;
}

void *dlsym(void *, const char *name) {
    struct Entry {
        const char *name;
        void *fn;
    };
    static const Entry table[] = {
#define CORE_FN(fn) {#fn, reinterpret_cast<void *>(&nx_##fn)}
        CORE_FN(ConfigOpenSection),
        CORE_FN(ConfigDeleteSection),
        CORE_FN(ConfigSaveSection),
        CORE_FN(ConfigSaveFile),
        CORE_FN(ConfigSetDefaultInt),
        CORE_FN(ConfigSetDefaultFloat),
        CORE_FN(ConfigSetDefaultBool),
        CORE_FN(ConfigSetDefaultString),
        CORE_FN(ConfigGetParamInt),
        CORE_FN(ConfigGetParamFloat),
        CORE_FN(ConfigGetParamBool),
        CORE_FN(ConfigGetParamString),
        CORE_FN(ConfigSetParameter),
        CORE_FN(ConfigGetParameter),
        CORE_FN(ConfigGetParameterHelp),
        CORE_FN(ConfigExternalOpen),
        CORE_FN(ConfigExternalClose),
        CORE_FN(ConfigExternalGetParameter),
        CORE_FN(ConfigGetSharedDataFilepath),
        CORE_FN(ConfigGetUserConfigPath),
        CORE_FN(ConfigGetUserDataPath),
        CORE_FN(ConfigGetUserCachePath),
        CORE_FN(VidExt_Init),
        CORE_FN(VidExt_Quit),
        CORE_FN(VidExt_ListFullscreenModes),
        CORE_FN(VidExt_ListFullscreenRates),
        CORE_FN(VidExt_SetVideoMode),
        CORE_FN(VidExt_SetVideoModeWithRate),
        CORE_FN(VidExt_ResizeWindow),
        CORE_FN(VidExt_SetCaption),
        CORE_FN(VidExt_ToggleFullScreen),
        CORE_FN(VidExt_GL_GetProcAddress),
        CORE_FN(VidExt_GL_SetAttribute),
        CORE_FN(VidExt_GL_GetAttribute),
        CORE_FN(VidExt_GL_SwapBuffers),
        CORE_FN(VidExt_GL_GetDefaultFramebuffer),
#undef CORE_FN
        {"PluginGetVersion", reinterpret_cast<void *>(&CorePluginGetVersion)},
    };
    for (const Entry &entry : table) {
        if (std::strcmp(entry.name, name) == 0) {
            return entry.fn;
        }
    }
    nx_log("core symbol not provided: %s", name);
    return nullptr;
}

} // extern "C"

// Values GLideN64 must not pick by itself on a 720p Tegra X1 (ConfigSetDefault* keeps them).
void jfgnx_seed_gliden64_config() {
    m64p_handle general = nullptr;
    m64p_handle gliden = nullptr;
    nx_ConfigOpenSection("Video-General", &general);
    nx_ConfigOpenSection("Video-GLideN64", &gliden);
    set_param(general, "Fullscreen", bool_param(true), false);
    set_param(general, "ScreenWidth", int_param(kScreenWidth), false);
    set_param(general, "ScreenHeight", int_param(kScreenHeight), false);
    const bool vsync = nx::at_startup(nx::Setting::VerticalSync) != 0;
    set_param(general, "VerticalSync", bool_param(vsync), false);

    // 1× (320×240), 2× (640×480) or 3× (960×720). Applied at PluginStartup;
    // changing them in NX Options needs a Restart (UseNativeResolutionFactor is
    // not hot).
    // GLideN64 AspectRatio: 1 = force 4:3, 2 = force 16:9 (stretch), 3 = adjust 4:3.
    // Never seed 2. Boot is title, so seed 1 for both 4:3 and 16:9; AR=3 is
    // applied at runtime when jfg_widescreen_active() (permanent AR=3 stretched
    // the title oval). jfg_fov is the FOV slider, not this path.
    constexpr int kAspectForce43 = 1;
    const int native_res = nx::resolution_factor();
    const bool wide = nx::widescreen();
    set_param(gliden, "UseNativeResolutionFactor", int_param(native_res), false);
    set_param(gliden, "AspectRatio", int_param(kAspectForce43), false);
    set_param(gliden, "ThreadedVideo", bool_param(false), false);
    set_param(gliden, "txHiresEnable", bool_param(false), false);

    // Match GLideN64.custom.ini [JET FORCE GEMINI] without loading the file:
    // copyToRDRAM=0 (ctDisable), copyAuxToRDRAM=1, no copyFromRDRAM (default 0).
    // copyFrom overwrites a freshly drawn FBO with empty RDRAM on new CIs
    // (black 3rd logo / title / character select). ctSync's glReadPixels is
    // too slow on Mesa; the plugin turns copyTo off for 8-bit shadows.
    // Rain/reticles: jfg_renderer_adds_frames() is 1, so cpu_layer strips those
    // CPU writes out of RDRAM (stops VI CFB replacing the FBO) and overlays
    // them on present. Depth is not a CPU writeback (stock default is
    // cdSoftwareRender).
    constexpr int kCopyColorDisable = 0; // Config::ctDisable
    constexpr int kCopyDepthDisable = 0; // Config::cdDisable
    set_param(gliden, "EnableCopyColorToRDRAM", int_param(kCopyColorDisable), false);
    set_param(gliden, "EnableCopyColorFromRDRAM", bool_param(false), false);
    set_param(gliden, "EnableCopyDepthToRDRAM", int_param(kCopyDepthDisable), false);
    const bool copy_aux = nx::at_startup(nx::Setting::CopyAux) != 0;
    set_param(gliden, "EnableCopyAuxiliaryToRDRAM", bool_param(copy_aux), false);

    // Tegra through Mesa is a slow GL driver; desktop-GL defaults compile a
    // blender shader per cycle. NX Options → Graphics can turn Legacy Blend off.
    const bool legacy_blend = nx::at_startup(nx::Setting::LegacyBlend) != 0;
    set_param(gliden, "EnableLegacyBlending", bool_param(legacy_blend), false);
    set_param(gliden, "EnableHybridFilter", bool_param(false), false);
    set_param(gliden, "EnableInaccurateTextureCoordinates", bool_param(true), false);
    set_param(gliden, "EnableFragmentDepthWrite", bool_param(false), false);

    // LoadConfig keys (Passo 4). Defaults match the Tegra seed; Graphics rows
    // override. Goemon's EnableDitheringQuantization is a no-op — GetParam reads
    // DitheringQuantization. Clipping: seed both spellings. copyAux On keeps
    // 8-bit shadows at m_scale=1.
    const int backgrounds = nx::at_startup(nx::Setting::Backgrounds);
    const bool dither = nx::at_startup(nx::Setting::Dither) != 0;
    const bool ignore_bg = nx::at_startup(nx::Setting::IgnoreBgFilter) != 0;
    const bool clip = nx::at_startup(nx::Setting::Clipping) != 0;
    set_param(gliden, "BackgroundsMode", int_param(backgrounds), false);
    set_param(gliden, "DitheringQuantization", bool_param(dither), false);
    set_param(gliden, "RDRAMImageDitheringMode", int_param(dither ? 3 : 0), false);
    set_param(gliden, "txFilterIgnoreBG", bool_param(ignore_bg), false);
    set_param(gliden, "EnableClipping", bool_param(clip), false);
    set_param(gliden, "enableClipping", bool_param(clip), false);
    nx_log("GLideN64 seed [JET FORCE GEMINI] CopyColorToRDRAM=%d CopyColorFromRDRAM=%d "
           "CopyAuxToRDRAM=%d CopyDepthToRDRAM=%d ThreadedVideo=0 AspectRatio=1 nxAR=%s "
           "nativeRes=%d VerticalSync=%d LegacyBlend=%d HybridFilter=0 InaccurateTex=1 "
           "BG=%d DitherQ=%d RdramDither=%d txIgnoreBG=%d EnableClipping=%d enableClipping=%d",
           nx_ConfigGetParamInt(gliden, "EnableCopyColorToRDRAM"),
           nx_ConfigGetParamBool(gliden, "EnableCopyColorFromRDRAM"),
           nx_ConfigGetParamBool(gliden, "EnableCopyAuxiliaryToRDRAM"),
           nx_ConfigGetParamInt(gliden, "EnableCopyDepthToRDRAM"),
           wide ? "16:9" : "4:3", native_res, vsync ? 1 : 0, legacy_blend ? 1 : 0,
           nx_ConfigGetParamInt(gliden, "BackgroundsMode"),
           nx_ConfigGetParamBool(gliden, "DitheringQuantization"),
           nx_ConfigGetParamInt(gliden, "RDRAMImageDitheringMode"),
           nx_ConfigGetParamBool(gliden, "txFilterIgnoreBG"),
           nx_ConfigGetParamBool(gliden, "EnableClipping"),
           nx_ConfigGetParamBool(gliden, "enableClipping"));
}

int jfgnx_gliden64_map_int(const char *name) {
    m64p_handle gliden = nullptr;
    nx_ConfigOpenSection("Video-GLideN64", &gliden);
    return nx_ConfigGetParamInt(gliden, name);
}
