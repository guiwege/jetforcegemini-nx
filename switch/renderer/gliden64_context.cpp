#include "gliden64_context.hpp"

#include "core_switch.hpp"
#include "jfg_game.h"
#include "jfg_hooks.h"
#include "jfg_rt64.h"
#include "librecomp/addresses.hpp"
#include "nx_log.hpp"
#include "nx_settings.h"
#include "perf.hpp"
#include "recomp.h"
#include "ultramodern/ultramodern.hpp"

#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstring>

#include <SDL.h>

extern "C" uint32_t jfgnx_take_dl_command_count();
extern "C" uint32_t jfgnx_gliden64_combiner_count();
extern "C" uint32_t jfgnx_main_tick_count();
extern "C" uint32_t jfgnx_last_rcp_type();
extern "C" bool jfgnx_rcp_is_side_task();
extern "C" void jfgnx_interp_frame_begin(bool wanted);
extern "C" void jfgnx_rt64ex_save_state();
extern "C" void jfgnx_rt64ex_restore_state();
extern "C" bool jfgnx_interp_begin_second_pass(uint32_t first_pass_us, bool wanted);
extern "C" void jfgnx_interp_end_second_pass();
extern "C" bool jfgnx_interp_present_in_between(uint32_t origin);
extern "C" void jfgnx_interp_present_done();
extern "C" int jfg_widescreen_active(void);
extern "C" bool jfgnx_vi_buffer_info(uint32_t origin, uint32_t *start, uint32_t *width,
                                    uint32_t *height);

void jfgnx_cpu_layer_fill_present(uint32_t origin, bool in_between) {
    RT64JfgPresentInfo &info = rt64_jfg_present_info;
    uint32_t start = 0, width = 0, height = 0;
    if (!jfgnx_vi_buffer_info(origin, &start, &width, &height)) {
        info = RT64JfgPresentInfo{};
        return;
    }
    info.fbAddress = start;
    info.fbWidth = width != 0 ? width : 320;
    info.fbHeight = height != 0 ? height : 240;
    info.frameWeight = in_between ? 0.5f : 1.0f;
    info.weight = info.frameWeight;
    if (jfg_widescreen_active() != 0) {
        info.viewX = 0.0f;
        info.viewY = 0.0f;
        info.viewWidth = 1280.0f;
        info.viewHeight = 720.0f;
    } else {
        info.viewX = 160.0f;
        info.viewY = 0.0f;
        info.viewWidth = 960.0f;
        info.viewHeight = 720.0f;
    }
}
extern "C" bool jfgnx_front_buffer_redrawn(uint32_t origin);
extern "C" void jfgnx_interp_pass2_done(uint32_t us);
extern "C" void jfgnx_interp_begin_side_task();
extern "C" void jfgnx_interp_end_side_task();
extern "C" void jfgnx_interp_note_side_skip();
// Strong definition: n64modernruntime.patch (events.cpp, Switch).
extern "C" bool jfgnx_claim_screen_update();

// Last display list's pass times in microseconds (pass 2 is 0 when the in-between)
// was dropped). The FPS overlay reads these.
std::atomic<uint32_t> jfgnx_pass1_us{0};
std::atomic<uint32_t> jfgnx_pass2_us{0};
// Lifetime hold count; wait/drop/over/blits live in gliden64_rt64ex.cpp.
extern std::atomic<uint32_t> jfgnx_interp_holds;
extern std::atomic<uint32_t> jfgnx_interp_waits;
extern std::atomic<uint32_t> jfgnx_interp_dropped;
extern std::atomic<uint32_t> jfgnx_interp_last_over;
extern std::atomic<uint32_t> jfgnx_interp_overs;
extern std::atomic<uint32_t> jfgnx_interp_copy_blits;
extern std::atomic<uint32_t> jfgnx_aux_creates;
extern std::atomic<uint32_t> jfgnx_aux_destroys;
extern std::atomic<uint32_t> jfgnx_p2_skip_jumped;
extern std::atomic<uint32_t> jfgnx_p2_skip_hold;
extern std::atomic<uint32_t> jfgnx_p2_skip_twins;
extern std::atomic<uint32_t> jfgnx_p2_skip_side;
extern std::atomic<uint32_t> jfgnx_p2_skip_work;

#define M64P_PLUGIN_PROTOTYPES 1
#include "m64p_common.h"
#include "m64p_plugin.h"
#include "m64p_types.h"

namespace {

// osSpTaskLoad leaves OSTask at the end of DMEM (16 words).
constexpr uint32_t kTaskDmemOffset = 0xFC0;
constexpr uint32_t kKsegMask = 0x1FFFFFFFu;
// GLideN64 reads HEADER[(0x20 + i) ^ 3] for per-game hacks.
// 20-byte cart internal name (space-padded); GLideN64 strips trailing spaces.
constexpr char kRomName[] = "JET FORCE GEMINI    ";
static_assert(sizeof(kRomName) == 21, "N64 internal name is 20 bytes plus NUL");

uint8_t dmem[0x1000];
uint8_t imem[0x1000];
uint8_t rom_header[0x40];
unsigned int mi_intr_reg;
unsigned int sp_status_reg;
unsigned int dpc_start_reg, dpc_end_reg, dpc_current_reg, dpc_status_reg;
unsigned int dpc_clock_reg, dpc_bufbusy_reg, dpc_pipebusy_reg, dpc_tmem_reg;
const unsigned int rdram_size = static_cast<unsigned int>(recomp::mem_size);

std::atomic<uint32_t> g_send_dl_count{0};
std::atomic<uint32_t> g_update_screen_count{0};
std::atomic<uint32_t> g_last_dl_cmds{0};
std::atomic<bool> g_pare{false};

// Diagnostic only: time between send_dl calls (game tick, not ProcessDList) and
// time inside UpdateScreen (present blit / swap / shader-storage save). Logged
// on the existing 2 s heartbeat; no overlay or menu change.
using SteadyClock = std::chrono::steady_clock;

uint64_t steady_us() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            SteadyClock::now().time_since_epoch()).count());
}

void note_max(std::atomic<uint32_t> &dst, uint32_t v) {
    uint32_t cur = dst.load(std::memory_order_relaxed);
    while (v > cur &&
           !dst.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {}
}

std::atomic<uint64_t> g_last_dl_end_us{0};
std::atomic<uint32_t> g_dl_gap_total_us{0};
std::atomic<uint32_t> g_dl_gap_max_us{0};
std::atomic<uint32_t> g_dl_gap_count{0};
std::atomic<uint32_t> g_scr_total_us{0};
std::atomic<uint32_t> g_scr_max_us{0};
std::atomic<uint32_t> g_scr_count{0};
std::atomic<uint32_t> g_osd_total_us{0};
std::atomic<uint32_t> g_osd_max_us{0};
std::atomic<uint32_t> g_osd_count{0};
std::atomic<uint32_t> g_swap_total_us{0};
std::atomic<uint32_t> g_swap_max_us{0};
std::atomic<uint32_t> g_shd_max_us{0};
// Worst DL in the window, not just the last one: a hidden 20-50 ms hitch
// between heartbeats was invisible when `p1`/`p2` only showed the last DL.
std::atomic<uint32_t> g_p1_max_us{0};
std::atomic<uint32_t> g_p2_max_us{0};
std::atomic<uint32_t> g_cmds_max{0};
// Time inside jfgnx_interp_frame_begin (previous_by_id / id_counts rebuild).
// If this stays small while p1max spikes, the std::maps are not the stutter.
std::atomic<uint32_t> g_interp_max_us{0};
// Present-path accounting for the 20-30 presents/s fight: total swaps (g_scr_count),
// in-between presents, cap skips and the allowed value seen per update_screen call.
std::atomic<uint32_t> g_ib_presents{0};
std::atomic<uint32_t> g_cap_skips{0};
std::atomic<uint32_t> g_allowed1{0};
std::atomic<uint32_t> g_allowed2{0};
// Frame Rate 30 tick gate: pictures skipped because this main-loop tick already
// presented one. Separate from g_cap_skips (per-display-list cap).
std::atomic<uint32_t> g_tick_skips{0};
// Clone / refract / blur DLs share the main DL's present budget.
std::atomic<bool> g_last_dl_is_side{false};

// Includes the present blit, SDL_GL_SwapWindow and the swap-time
// saveShadersStorageIfChanged.
void timed_update_screen() {
    const uint64_t start = steady_us();
    UpdateScreen();
    const uint32_t us = static_cast<uint32_t>(steady_us() - start);
    g_scr_total_us.fetch_add(us, std::memory_order_relaxed);
    g_scr_count.fetch_add(1, std::memory_order_relaxed);
    note_max(g_scr_max_us, us);
}

bool should_log_count(uint32_t n) {
    return n <= 8 || (n % 60) == 0;
}

uint32_t per_sec(uint32_t delta, uint32_t elapsed_ms) {
    return elapsed_ms > 0 ? (delta * 1000u) / elapsed_ms : 0;
}

int16_t rdram_s16(uint8_t *rdram, uint32_t addr) {
    return MEM_H(0, (gpr)(int32_t)addr);
}

unsigned vi_origin_reg() {
    const ultramodern::renderer::ViRegs *regs = ultramodern::renderer::get_vi_regs();
    return regs != nullptr ? regs->VI_ORIGIN_REG : 0;
}

void pare(const char *why) {
    if (g_pare.exchange(true)) {
        return;
    }
    nx_log("PARE: %s - stopping (not a black-screen success)", why);
    ultramodern::quit();
}

void check_interrupts() {}

void debug_callback(void *, int level, const char *message) {
    if (level > M64MSG_WARNING || message == nullptr) {
        return;
    }
    const bool unknown_ucode = std::strstr(message, "unknown ucode") != nullptr;
    const bool unknown_gbi = std::strstr(message, "UNKNOWN GBI") != nullptr;
    const bool pare_msg = std::strstr(message, "PARE:") != nullptr;
    // A missed G_ENDDL on 512 MiB RDRAM can emit millions of these; logging
    // each one stalls the gfx thread (looks like a freeze).
    if (unknown_gbi || unknown_ucode) {
        static uint32_t spam = 0;
        const uint32_t n = ++spam;
        if (n > 8 && (n % 1000) != 0) {
            if (unknown_ucode) {
                pare("unknown ucode");
            } else {
                pare("UNKNOWN GBI flood");
            }
            return;
        }
    }
    nx_log("[GLideN64] %s", message);
    if (unknown_ucode) {
        pare("unknown ucode");
    } else if (pare_msg) {
        pare("ucode is not F3DJFG / CRC 0xbde9d1fb");
    } else if (unknown_gbi) {
        static uint32_t gbi_seen = 0;
        if (++gbi_seen >= 8) {
            pare("UNKNOWN GBI flood");
        }
    }
}

void build_rom_header() {
    std::memset(rom_header, 0, sizeof(rom_header));
    for (size_t i = 0; i < sizeof(kRomName) - 1; i++) {
        rom_header[(0x20 + i) ^ 3] = static_cast<uint8_t>(kRomName[i]);
    }
}

uint32_t to_physical(int32_t address) {
    return static_cast<uint32_t>(address) & kKsegMask;
}

void fail_setup(ultramodern::renderer::SetupResult *setup_result, const char *what) {
    nx_log("GLideN64Context: %s failed", what);
    *setup_result = ultramodern::renderer::SetupResult::GraphicsDeviceNotFound;
}

// Desktop 3.3+ core only. Mesa GLES strings look like "OpenGL ES 2.0 Mesa …"
// or "OpenGL ES 3.2 Mesa …"; desktop is "3.3 (Core Profile) Mesa …".
bool gl_is_desktop_33_core(const char *version) {
    if (version == nullptr || version[0] == '\0') {
        return false;
    }
    if (std::strstr(version, "ES ") != nullptr || std::strstr(version, "ES-") != nullptr) {
        return false;
    }
    const char *p = version;
    while (*p != '\0' && (*p < '0' || *p > '9')) {
        ++p;
    }
    int major = 0;
    int minor = 0;
    if (std::sscanf(p, "%d.%d", &major, &minor) < 1) {
        return false;
    }
    return major > 3 || (major == 3 && minor >= 3);
}

bool log_gl_strings() {
    using GlGetStringFn = const unsigned char *(*)(unsigned int);
    auto glGetString = reinterpret_cast<GlGetStringFn>(SDL_GL_GetProcAddress("glGetString"));
    if (glGetString == nullptr) {
        nx_log("GLideN64Context: glGetString missing after RomOpen");
        return false;
    }
    constexpr unsigned kGlVendor = 0x1F00;
    constexpr unsigned kGlRenderer = 0x1F01;
    constexpr unsigned kGlVersion = 0x1F02;
    const char *vendor = reinterpret_cast<const char *>(glGetString(kGlVendor));
    const char *renderer = reinterpret_cast<const char *>(glGetString(kGlRenderer));
    const char *version = reinterpret_cast<const char *>(glGetString(kGlVersion));
    nx_log("GLideN64 GL_VENDOR=%s GL_RENDERER=%s GL_VERSION=%s", vendor != nullptr ? vendor : "?",
           renderer != nullptr ? renderer : "?", version != nullptr ? version : "?");
    return gl_is_desktop_33_core(version);
}

} // namespace

void jfgnx_note_present_split(uint32_t shader_save_us, uint32_t osd_us, uint32_t swap_us) {
    g_osd_total_us.fetch_add(osd_us, std::memory_order_relaxed);
    g_osd_count.fetch_add(1, std::memory_order_relaxed);
    note_max(g_osd_max_us, osd_us);
    g_swap_total_us.fetch_add(swap_us, std::memory_order_relaxed);
    note_max(g_swap_max_us, swap_us);
    note_max(g_shd_max_us, shader_save_us);
}

namespace jfgnx {

GLideN64Context::GLideN64Context(uint8_t *rdram, ultramodern::renderer::WindowHandle window,
                                 bool developer_mode)
    : rdram_(rdram), window_(window), developer_mode_(developer_mode), valid_(false) {
    chosen_api = ultramodern::renderer::GraphicsApi::Auto;
    setup_result = ultramodern::renderer::SetupResult::GraphicsDeviceNotFound;

    nx_log("GLideN64Context: rdram=%p window=%p developer=%d RDRAM_SIZE=%u MiB",
           static_cast<void *>(rdram_), static_cast<void *>(window_), developer_mode_ ? 1 : 0,
           rdram_size / (1024u * 1024u));

    if (rdram_ == nullptr) {
        fail_setup(&setup_result, "GLideN64Context rdram null");
        return;
    }

    build_rom_header();

    if (PluginStartup(nullptr, nullptr, debug_callback) != M64ERR_SUCCESS) {
        fail_setup(&setup_result, "PluginStartup");
        return;
    }
    plugin_started_ = true;
    // create_window already seeded before PluginStartup (ConfigSetDefault is
    // only-if-absent). Seed again after: a version mismatch can
    // ConfigDeleteSection, and RomOpen's Config_LoadConfig must see the JFG
    // copy-buffer / AspectRatio 1 and nativeRes 1|2|3.
    jfgnx_seed_gliden64_config();

    ultramodern::renderer::ViRegs *vi = ultramodern::renderer::get_vi_regs();
    if (vi == nullptr) {
        fail_setup(&setup_result, "get_vi_regs");
        return;
    }

    GFX_INFO info{};
    info.HEADER = rom_header;
    info.RDRAM = rdram_;
    info.DMEM = dmem;
    info.IMEM = imem;
    info.MI_INTR_REG = &mi_intr_reg;
    info.DPC_START_REG = &dpc_start_reg;
    info.DPC_END_REG = &dpc_end_reg;
    info.DPC_CURRENT_REG = &dpc_current_reg;
    info.DPC_STATUS_REG = &dpc_status_reg;
    info.DPC_CLOCK_REG = &dpc_clock_reg;
    info.DPC_BUFBUSY_REG = &dpc_bufbusy_reg;
    info.DPC_PIPEBUSY_REG = &dpc_pipebusy_reg;
    info.DPC_TMEM_REG = &dpc_tmem_reg;
    info.VI_STATUS_REG = &vi->VI_STATUS_REG;
    info.VI_ORIGIN_REG = &vi->VI_ORIGIN_REG;
    info.VI_WIDTH_REG = &vi->VI_WIDTH_REG;
    info.VI_INTR_REG = &vi->VI_INTR_REG;
    info.VI_V_CURRENT_LINE_REG = &vi->VI_V_CURRENT_LINE_REG;
    info.VI_TIMING_REG = &vi->VI_TIMING_REG;
    info.VI_V_SYNC_REG = &vi->VI_V_SYNC_REG;
    info.VI_H_SYNC_REG = &vi->VI_H_SYNC_REG;
    info.VI_LEAP_REG = &vi->VI_LEAP_REG;
    info.VI_H_START_REG = &vi->VI_H_START_REG;
    info.VI_V_START_REG = &vi->VI_V_START_REG;
    info.VI_V_BURST_REG = &vi->VI_V_BURST_REG;
    info.VI_X_SCALE_REG = &vi->VI_X_SCALE_REG;
    info.VI_Y_SCALE_REG = &vi->VI_Y_SCALE_REG;
    info.CheckInterrupts = check_interrupts;
    info.version = 2;
    info.SP_STATUS_REG = &sp_status_reg;
    info.RDRAM_SIZE = &rdram_size;

    if (!InitiateGFX(info)) {
        fail_setup(&setup_result, "InitiateGFX");
        return;
    }

    if (!RomOpen()) {
        fail_setup(&setup_result, "RomOpen");
        return;
    }
    rom_open_ = true;
    // Config_LoadConfig has copied the in-memory map into config.*.
    jfgnx_log_effective_gliden64_config();
    if (!log_gl_strings()) {
        RomClosed();
        rom_open_ = false;
        fail_setup(&setup_result, "GL_VERSION is ES 2 / not 3.3+ core");
        pare("GL_VERSION is ES 2 / not 3.3+ core");
        return;
    }

    setup_result = ultramodern::renderer::SetupResult::Success;
    valid_ = true;
    nx_log("GLideN64Context ctor ok (live RDRAM %u MiB, HEADER \"%s\")",
           rdram_size / (1024u * 1024u), kRomName);
}

GLideN64Context::~GLideN64Context() {
    shutdown();
}

bool GLideN64Context::valid() {
    return valid_;
}

bool GLideN64Context::update_config(const ultramodern::renderer::GraphicsConfig &,
                                    const ultramodern::renderer::GraphicsConfig &) {
    return true;
}

void GLideN64Context::enable_instant_present() {}

void GLideN64Context::send_dl(const OSTask *task) {
    struct SendDlBusy {
        SendDlBusy() {
            const uint64_t now = steady_us();
            const uint64_t prev = g_last_dl_end_us.load(std::memory_order_relaxed);
            if (prev != 0 && now > prev) {
                const uint32_t gap = static_cast<uint32_t>(now - prev);
                g_dl_gap_total_us.fetch_add(gap, std::memory_order_relaxed);
                g_dl_gap_count.fetch_add(1, std::memory_order_relaxed);
                note_max(g_dl_gap_max_us, gap);
            }
            jfg_send_dl_begin();
        }
        ~SendDlBusy() {
            jfg_send_dl_end();
            g_last_dl_end_us.store(steady_us(), std::memory_order_relaxed);
        }
    } send_dl_busy;

    if (!valid_ || g_pare.load() || task == nullptr) {
        uint32_t n = 0;
        static std::atomic<uint32_t> hits{0};
        if (nx_log_nth(hits, &n)) {
            nx_log("send_dl early-return #%u valid=%d pare=%d task=%d", n, valid_ ? 1 : 0,
                   g_pare.load() ? 1 : 0, task == nullptr ? 0 : 1);
        }
        return;
    }

    const OSTask_s &t = task->t;
    const uint32_t words[16] = {
        t.type,
        t.flags,
        to_physical(t.ucode_boot),
        t.ucode_boot_size,
        to_physical(t.ucode),
        t.ucode_size,
        to_physical(t.ucode_data),
        t.ucode_data_size,
        to_physical(t.dram_stack),
        t.dram_stack_size,
        to_physical(t.output_buff),
        to_physical(t.output_buff_size),
        to_physical(t.data_ptr),
        t.data_size,
        to_physical(t.yield_data_ptr),
        t.yield_data_size,
    };
    std::memcpy(&dmem[kTaskDmemOffset], words, sizeof(words));
    // HALT | BROKE | TASKDONE, required by GFX_INFO v2 before ProcessDList.
    sp_status_reg = 0x0203;

    const uint32_t n = ++g_send_dl_count;
    const uint32_t phys = to_physical(t.data_ptr);
    if (phys >= 0x800000u) {
        static bool logged_ext = false;
        if (!logged_ext) {
            logged_ext = true;
            nx_log("send_dl #%u first extended DL phys=0x%08" PRIx32 " ucode=0x%08" PRIx32,
                   n, phys, static_cast<uint32_t>(t.ucode));
        }
    }
    if (n == 1) {
        nx_log("send_dl #%u type=%" PRIu32 " ucode=0x%08" PRIx32 " data_ptr=0x%08" PRIx32
               " phys=0x%08" PRIx32 " data_size=%" PRIu32 " (expect F3DJFG CRC 0xbde9d1fb)",
               n, t.type, static_cast<uint32_t>(t.ucode), static_cast<uint32_t>(t.data_ptr), phys,
               t.data_size);
        for (uint32_t i = 0; i < 6 && (phys + i * 8 + 8) <= rdram_size; i++) {
            uint32_t w0 = 0;
            uint32_t w1 = 0;
            std::memcpy(&w0, rdram_ + phys + i * 8, 4);
            std::memcpy(&w1, rdram_ + phys + i * 8 + 4, 4);
            nx_log("  Gfx[%u] w0=0x%08X w1=0x%08X op=0x%02X", i, w0, w1, w0 >> 24);
        }
    }

    jfgnx_sync_gliden64_aspect();
    using Clock = std::chrono::steady_clock;
    const auto pass1_start = Clock::now();
    // Pass-2 in-betweens are a 60 Hz pair the eye (and phone) see as flicker
    // on the title, idle, and strafe. The 30 fps Switch capture of the real
    // tick was the image that looked right. Draw and present that tick only
    // until the pair is a monotonic 0.5→1.0.
    constexpr bool kPresentInBetween = false;
    const bool interpolating = nx::interpolating() && kPresentInBetween;
    const uint32_t rcp_type = jfgnx_last_rcp_type();
    const bool side_task = jfgnx_rcp_is_side_task();
    g_last_dl_is_side.store(side_task, std::memory_order_relaxed);
    if (!side_task) {
        // New interpolated tick. Reset here, not only in update_screen: a clone
        // DL is submitted before the next VI, so update_screen would see
        // g_last_dl_is_side and skip the reset, leaving presents_this_dl_ >= 2
        // and the cap stuck at 30 presents/s (in-between only).
        presents_this_dl_ = 0;
        presents_dl_index_ = n;
    }

    uint32_t pass1_us = 0;
    if (side_task) {
        // Clone / refract / blur are extra DLs of the same tick. Treat them as
        // draws only: no matrix swap, no camera_prev, no pass 2, sticky p2.
        jfgnx_interp_begin_side_task();
        ProcessDList();
        jfgnx_interp_end_side_task();
        pass1_us = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - pass1_start).count());
        jfgnx_pass1_us.store(pass1_us, std::memory_order_relaxed);
        note_max(g_p1_max_us, pass1_us);
        jfgnx_interp_note_side_skip();
    } else {
        const auto interp_start = Clock::now();
        jfgnx_interp_frame_begin(interpolating);
        note_max(g_interp_max_us, static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - interp_start).count()));
        jfgnx_rt64ex_save_state();
        ProcessDList();
        pass1_us = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - pass1_start).count());
        jfgnx_pass1_us.store(pass1_us, std::memory_order_relaxed);
        note_max(g_p1_max_us, pass1_us);
        // Keep the last completed pass 2 visible while this DL's pass 1 runs.
        // update_screen's present cap uses it; resetting to 0 here made allowed=1
        // during pass 1 and cut the in-between present on the next VI. It is set
        // to 0 below only when the pass-2 gate rejects this DL.
    }

    const uint32_t cmds = jfgnx_take_dl_command_count();
    g_last_dl_cmds.store(cmds, std::memory_order_relaxed);
    note_max(g_cmds_max, cmds);
    if (n == 1) {
        nx_log("ProcessDList #1 cmds=%u pass1_us=%u rcp=%u", cmds, pass1_us, rcp_type);
    }

    if (g_pare.load()) {
        valid_ = false;
        nx_log("ProcessDList PARE after send_dl #%u (%u ms)", n, pass1_us / 1000u);
        return;
    }

    if (!side_task) {
        if (jfgnx_interp_begin_second_pass(pass1_us, interpolating)) {
            // Present the pass-1 FBO (real) and skip queued VIs so pass 2's
            // in-between is not swapped in the same refresh. Slot 0 already
            // has the copy; the FBO still holds the real image.
            if (jfgnx_claim_screen_update()) {
                update_screen();
            }
            const auto pass2_start = Clock::now();
            jfgnx_rt64ex_restore_state();
            sp_status_reg = 0x0203;
            ProcessDList();
            jfgnx_interp_end_second_pass();
            const uint32_t pass2_us = static_cast<uint32_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - pass2_start).count());
            jfgnx_pass2_us.store(pass2_us, std::memory_order_relaxed);
            note_max(g_p2_max_us, pass2_us);
            jfgnx_interp_pass2_done(pass2_us);

            if (g_pare.load()) {
                valid_ = false;
                nx_log("ProcessDList PARE after send_dl #%u pass2 (%u ms)", n, pass2_us / 1000u);
                return;
            }
        } else {
            jfgnx_pass2_us.store(0, std::memory_order_relaxed);
        }
    }

    const uint32_t ms = pass1_us / 1000u;
    const int level = static_cast<int>(rdram_s16(rdram_, jfg::ADDR_currentLevel));
    const unsigned origin = vi_origin_reg();
    static int last_level = 0x7fff;
    const bool level_changed = level != last_level;
    last_level = level;
    // First 8, every 60th, each level change, or a DL slow enough to feed the
    // Rare watchdog (~183 ms / 11 retraces).
    if (should_log_count(n) || level_changed || ms >= 50) {
        nx_log("send_dl #%u ProcessDList %u ms p1=%u p2=%u cmds=%u over=%u interpolating=%d "
               "level=%d VI_ORIGIN=0x%08x rcp=%u",
               n, ms, pass1_us, jfgnx_pass2_us.load(std::memory_order_relaxed), cmds,
               jfgnx_interp_last_over.load(std::memory_order_relaxed), nx::interpolating() ? 1 : 0,
               level, origin, rcp_type);
    }
}

void GLideN64Context::update_screen() {
    if (!valid_ || g_pare.load()) {
        return;
    }

    const uint32_t n = ++g_update_screen_count;
    const ultramodern::renderer::ViRegs *regs = ultramodern::renderer::get_vi_regs();
    const unsigned origin = regs != nullptr ? regs->VI_ORIGIN_REG : 0;

    // Vanilla 30 fps does not wait on these, but host TUs still read them.
    rt64_jfg_screen_fb.store(origin, std::memory_order_release);
    rt64_jfg_screen_updates.fetch_add(1, std::memory_order_acq_rel);

    {
        static auto last = std::chrono::steady_clock::now();
        static uint32_t last_dl = 0;
        static uint32_t last_us = 0;
        static uint32_t last_holds = 0;
        static uint32_t last_waits = 0;
        static uint32_t last_drops = 0;
        static uint32_t last_overs = 0;
        static uint32_t last_blits = 0;
        static uint32_t last_auxc = 0;
        static uint32_t last_auxd = 0;
        static uint32_t last_combiners = 0;
        static uint32_t last_main = 0;
        const auto now = std::chrono::steady_clock::now();
        if (n == 1 || now - last >= std::chrono::seconds(2)) {
            const uint32_t elapsed_ms = static_cast<uint32_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count());
            const uint32_t dl = g_send_dl_count.load(std::memory_order_relaxed);
            const uint32_t holds = jfgnx_interp_holds.load(std::memory_order_relaxed);
            const uint32_t waits = jfgnx_interp_waits.load(std::memory_order_relaxed);
            const uint32_t drops = jfgnx_interp_dropped.load(std::memory_order_relaxed);
            const uint32_t overs = jfgnx_interp_overs.load(std::memory_order_relaxed);
            const uint32_t blits = jfgnx_interp_copy_blits.load(std::memory_order_relaxed);
            const uint32_t auxc = jfgnx_aux_creates.load(std::memory_order_relaxed);
            const uint32_t auxd = jfgnx_aux_destroys.load(std::memory_order_relaxed);
            const uint32_t dl_d = dl - last_dl;
            const uint32_t us_d = n - last_us;
            const uint32_t ticks_s = elapsed_ms >= 1000u ? per_sec(dl_d, elapsed_ms) : 0u;
            const uint32_t screens_s = elapsed_ms >= 1000u ? per_sec(us_d, elapsed_ms) : 0u;
            const uint32_t gap_total = g_dl_gap_total_us.exchange(0, std::memory_order_relaxed);
            const uint32_t gap_count = g_dl_gap_count.exchange(0, std::memory_order_relaxed);
            const uint32_t gap_max = g_dl_gap_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t scr_total = g_scr_total_us.exchange(0, std::memory_order_relaxed);
            const uint32_t scr_count = g_scr_count.exchange(0, std::memory_order_relaxed);
            const uint32_t scr_max = g_scr_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t gap_avg = gap_count ? gap_total / gap_count : 0;
            const uint32_t scr_avg = scr_count ? scr_total / scr_count : 0;
            const uint32_t scr_s = elapsed_ms >= 1000u ? per_sec(scr_count, elapsed_ms) : 0u;
            const uint32_t ib = g_ib_presents.exchange(0, std::memory_order_relaxed);
            const uint32_t cap = g_cap_skips.exchange(0, std::memory_order_relaxed);
            const uint32_t a1 = g_allowed1.exchange(0, std::memory_order_relaxed);
            const uint32_t a2 = g_allowed2.exchange(0, std::memory_order_relaxed);
            const uint32_t p1max = g_p1_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t p2max = g_p2_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t imax = g_interp_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t cmdsmax = g_cmds_max.exchange(0, std::memory_order_relaxed);
            const uint32_t tcap = g_tick_skips.exchange(0, std::memory_order_relaxed);
            const uint32_t osd_total = g_osd_total_us.exchange(0, std::memory_order_relaxed);
            const uint32_t osd_count = g_osd_count.exchange(0, std::memory_order_relaxed);
            const uint32_t osd_max = g_osd_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t swap_total = g_swap_total_us.exchange(0, std::memory_order_relaxed);
            const uint32_t swap_max = g_swap_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t shdsave = g_shd_max_us.exchange(0, std::memory_order_relaxed);
            const uint32_t osd_avg = osd_count ? osd_total / osd_count : 0;
            const uint32_t swap_avg = osd_count ? swap_total / osd_count : 0;
            const uint32_t p2j = jfgnx_p2_skip_jumped.exchange(0, std::memory_order_relaxed);
            const uint32_t p2h = jfgnx_p2_skip_hold.exchange(0, std::memory_order_relaxed);
            const uint32_t p2t = jfgnx_p2_skip_twins.exchange(0, std::memory_order_relaxed);
            const uint32_t p2s = jfgnx_p2_skip_side.exchange(0, std::memory_order_relaxed);
            const uint32_t p2w = jfgnx_p2_skip_work.exchange(0, std::memory_order_relaxed);
            const uint32_t rcp = jfgnx_last_rcp_type();
            const uint32_t main_ticks = jfgnx_main_tick_count();
            const uint32_t main_d = main_ticks - last_main;
            const uint32_t main_s = elapsed_ms >= 1000u ? per_sec(main_d, elapsed_ms) : 0u;
            uint32_t cpu_mhz = 0;
            uint32_t gpu_mhz = 0;
            uint32_t emc_mhz = 0;
            jfgnx_perf_clocks_mhz(&cpu_mhz, &gpu_mhz, &emc_mhz);
            const uint32_t combiners = jfgnx_gliden64_combiner_count();
            const uint32_t newc =
                (last_combiners == 0 || combiners < last_combiners) ? 0 : combiners - last_combiners;
            last_combiners = combiners;
            nx_log("gfx heartbeat send_dl=%u (%u/s) update_screen=%u (%u/s) interpolating=%d "
                   "p1=%u p2=%u cmds=%u over=%u hold+=%u wait+=%u drop+=%u overs+=%u blits+=%u "
                   "auxc+=%u auxd+=%u dlgapavg=%u dlgapmax=%u scravg=%u scrmax=%u "
                   "scr/s=%u ib+=%u cap+=%u a1+=%u a2+=%u p1max=%u p2max=%u imax=%u "
                   "cmdsmax=%u newc+=%u tcap+=%u osdavg=%u osdmax=%u swapavg=%u swapmax=%u "
                   "shdsave=%u cpu=%u gpu=%u emc=%u mhz main/s=%u rcp=%u side+=%u "
                   "p2j+=%u p2h+=%u p2t+=%u p2w+=%u",
                   dl, ticks_s, n, screens_s,
                   nx::interpolating() ? 1 : 0, jfgnx_pass1_us.load(std::memory_order_relaxed),
                   jfgnx_pass2_us.load(std::memory_order_relaxed),
                   g_last_dl_cmds.load(std::memory_order_relaxed),
                   jfgnx_interp_last_over.load(std::memory_order_relaxed), holds - last_holds,
                   waits - last_waits, drops - last_drops, overs - last_overs, blits - last_blits,
                   auxc - last_auxc, auxd - last_auxd, gap_avg, gap_max, scr_avg, scr_max,
                   scr_s, ib, cap, a1, a2, p1max, p2max, imax, cmdsmax, newc, tcap, osd_avg,
                   osd_max, swap_avg, swap_max, shdsave, cpu_mhz, gpu_mhz, emc_mhz, main_s, rcp,
                   p2s, p2j, p2h, p2t, p2w);
            last = now;
            last_dl = dl;
            last_us = n;
            last_main = main_ticks;
            last_holds = holds;
            last_waits = waits;
            last_drops = drops;
            last_overs = overs;
            last_blits = blits;
            last_auxc = auxc;
            last_auxd = auxd;
        }
    }

    if (should_log_count(n)) {
        const unsigned width = regs != nullptr ? regs->VI_WIDTH_REG : 0;
        const unsigned status = regs != nullptr ? regs->VI_STATUS_REG : 0;
        const unsigned hstart = regs != nullptr ? regs->VI_H_START_REG : 0;
        const unsigned vstart = regs != nullptr ? regs->VI_V_START_REG : 0;
        const unsigned xscale = regs != nullptr ? regs->VI_X_SCALE_REG : 0;
        const unsigned yscale = regs != nullptr ? regs->VI_Y_SCALE_REG : 0;
        const int level = static_cast<int>(rdram_s16(rdram_, jfg::ADDR_currentLevel));
        nx_log("update_screen #%u level=%d VI_ORIGIN=0x%08x VI_WIDTH=%u STATUS=0x%08x H_START=0x%08x "
               "V_START=0x%08x X_SCALE=0x%08x Y_SCALE=0x%08x",
               n, level, origin, width, status, hstart, vstart, xscale, yscale);
    }

    const uint32_t dl = g_send_dl_count.load(std::memory_order_relaxed);
    if (dl != presents_dl_index_) {
        presents_dl_index_ = dl;
        // Side DLs share the main tick's budget. The counter is zeroed when the
        // main send_dl starts; a clone here must not start a new budget.
        if (!g_last_dl_is_side.load(std::memory_order_relaxed)) {
            presents_this_dl_ = 0;
        }
    }

    // JFG starts frame N+2 in the buffer still on screen and relies on the RDP
    // freeze (not emulated) to hold it back, so re-presenting that buffer would
    // show N+2 before N+1: back-and-forth jitter in motion. Keep the image on
    // screen instead; the VI moves to the other buffer next. Bounded so a
    // single-buffered scene still refreshes.
    if (jfgnx_interp_present_in_between(origin)) {
        jfgnx_cpu_layer_fill_present(origin, true);
        timed_update_screen();
        jfgnx_interp_present_done();
        held_presents_ = 0;
        presented_origin_ = origin;
        presents_this_dl_++;
        g_ib_presents.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (origin == presented_origin_ && held_presents_ < MAX_HELD_PRESENTS &&
        jfgnx_front_buffer_redrawn(origin)) {
        held_presents_++;
        jfgnx_interp_holds.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // Goemon's overlay counts VidExt swaps. After this tick's real picture (and
    // the in-between, if pass 2 kept it) leftover VIs would swap the same image
    // and pin the counter at 60 even when the extra picture was dropped.
    const uint32_t allowed =
        (nx::interpolating() && jfgnx_pass2_us.load(std::memory_order_relaxed) != 0) ? 2u : 1u;
    if (allowed >= 2u) {
        g_allowed2.fetch_add(1, std::memory_order_relaxed);
    } else {
        g_allowed1.fetch_add(1, std::memory_order_relaxed);
    }
    if (presents_this_dl_ >= allowed) {
        g_cap_skips.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // Frame Rate 30: one picture per main-loop tick. JFG submits two DLs per
    // tick, and the per-DL cap above let both present (~35-37/s). If a late VI
    // has not presented for >50 ms, let it through instead of freezing.
    if (!nx::interpolating()) {
        const uint32_t tick = jfgnx_main_tick_count();
        const uint64_t now = steady_us();
        const bool stalled = last_present_us_ != 0 && (now - last_present_us_) > 50000;
        if (last_present_tick_ != 0xFFFFFFFFu && tick == last_present_tick_ && !stalled) {
            g_tick_skips.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        last_present_tick_ = tick;
        last_present_us_ = now;
    }
    held_presents_ = 0;
    presented_origin_ = origin;
    jfgnx_cpu_layer_fill_present(origin, false);
    timed_update_screen();
    presents_this_dl_++;
}

void GLideN64Context::shutdown() {
    valid_ = false;
    if (rom_open_) {
        RomClosed();
        rom_open_ = false;
    }
    if (plugin_started_) {
        PluginShutdown();
        plugin_started_ = false;
        nx_log("GLideN64Context shutdown (send_dl=%u update_screen=%u)", g_send_dl_count.load(),
               g_update_screen_count.load());
    }
}

uint32_t GLideN64Context::get_display_framerate() const {
    return 60;
}

float GLideN64Context::get_resolution_scale() const {
    return 1.0f;
}

std::unique_ptr<ultramodern::renderer::RendererContext> create_render_context(
    uint8_t *rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode) {
    nx_log("create_render_context rdram=%p window=%p (GLideN64Context)",
           static_cast<void *>(rdram), static_cast<void *>(window_handle));
    return std::make_unique<GLideN64Context>(rdram, window_handle, developer_mode);
}

} // namespace jfgnx
