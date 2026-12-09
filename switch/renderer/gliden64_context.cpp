#include "gliden64_context.hpp"

#include "core_switch.hpp"
#include "jfg_game.h"
#include "jfg_hooks.h"
#include "jfg_rt64.h"
#include "librecomp/addresses.hpp"
#include "nx_log.hpp"
#include "recomp.h"
#include "ultramodern/ultramodern.hpp"

#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstring>

#include <SDL.h>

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
std::atomic<bool> g_pare{false};

bool should_log_count(uint32_t n) {
    return n <= 8 || (n % 60) == 0;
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
    // copy-buffer / AspectRatio 1 and nativeRes 2|3.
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
        SendDlBusy() { jfg_send_dl_begin(); }
        ~SendDlBusy() { jfg_send_dl_end(); }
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

    // One ProcessDList. No interpolation second pass, no RT64EX save/restore.
    jfgnx_sync_gliden64_aspect();
    const auto t0 = std::chrono::steady_clock::now();
    ProcessDList();
    const uint32_t ms = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
            .count());

    if (g_pare.load()) {
        valid_ = false;
        nx_log("ProcessDList PARE after send_dl #%u (%u ms)", n, ms);
        return;
    }

    const int level = static_cast<int>(rdram_s16(rdram_, jfg::ADDR_currentLevel));
    const unsigned origin = vi_origin_reg();
    static int last_level = 0x7fff;
    const bool level_changed = level != last_level;
    last_level = level;
    // First 8, every 60th, each level change, or a DL slow enough to feed the
    // Rare watchdog (~183 ms / 11 retraces).
    if (should_log_count(n) || level_changed || ms >= 50) {
        nx_log("send_dl #%u ProcessDList %u ms level=%d VI_ORIGIN=0x%08x", n, ms, level, origin);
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
        const auto now = std::chrono::steady_clock::now();
        if (n == 1 || now - last >= std::chrono::seconds(2)) {
            last = now;
            nx_log("gfx heartbeat send_dl=%u update_screen=%u", g_send_dl_count.load(), n);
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

    UpdateScreen();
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
    return 30;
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
