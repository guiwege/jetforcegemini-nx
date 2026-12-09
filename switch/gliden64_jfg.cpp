// JFG wiring for statically linked GLideN64: 512 MiB segment resolve, combiner
// shader flush (HOME never reaches RomClosed), a 1-Gfx no-op for gEX 0x64, the
// adjust-screen gate for AspectRatio=3, and AR 1↔3 sync before ProcessDList.
// Interpolation (tags, second pass, FBO hold) lives in gliden64_rt64ex.cpp.

#include "Combiner.h"
#include "Config.h"
#include "DisplayWindow.h"
#include "GBI.h"
#include "Log.h"
#include "N64.h"
#include "RSP.h"
#include "gSP.h"

#include "nx_log.hpp"
#include "nx_settings.h"

extern "C" int jfg_widescreen_active(void);

namespace {

constexpr u32 kF3djfgCrc = 0xbde9d1fb;

// JFG HUD gEX is one Gfx (8 bytes), not MATRIXGROUP of two. Fase 3 does not
// emit 0x64 (widescreen=false); this keeps the DL in sync if one slips through.
void JFGNX_GexNoop(u32, u32) {}

} // namespace

void JFGNX_InstallGexNoop() {
    GBI.cmd[0x64] = JFGNX_GexNoop;
}

void JFGNX_OnMicrocode(u32 type, u32 crc) {
    const bool ok = (type == F3DJFG && crc == kF3djfgCrc);
    nx_log("GLideN64 microcode type=%u crc=0x%08x (%s)", type, crc, ok ? "F3DJFG" : "NOT F3DJFG");
    if (ok) {
        return;
    }
    // LOG_ERROR reaches the plugin debug callback, which PARE-stops the game.
    LOG(LOG_ERROR, "PARE: unexpected ucode type %u crc 0x%08x (want F3DJFG 0xbde9d1fb)", type, crc);
}

bool jfgnx_gliden_adjust_screen() {
    // DisplayWindow::isAdjustScreen() is true only in gameplay (mainGameMode==0),
    // so a title/front-end frame with AR already at 3 does not squash the oval.
    return jfg_widescreen_active() != 0;
}

void jfgnx_sync_gliden64_aspect() {
    // 4:3 stays at seeded AR=1. 16:9 uses AR=3 (adjust 4:3) only while
    // jfg_widescreen_active(); title/front-end stay AR=1 so the oval is not
    // stretched. reapplyAspect recreates the drawer — hitch once title↔game.
    if (!nx::widescreen()) {
        return;
    }
    const bool active = jfg_widescreen_active() != 0;
    const u32 want = active ? Config::aAdjust43 : Config::a43;
    if (config.frameBufferEmulation.aspect == want) {
        return;
    }
    config.frameBufferEmulation.aspect = want;
    dwnd().reapplyAspect();
    nx_log("GLideN64 aspect AR=%u", want);
}

u32 RSP_SegmentToPhysicalEx(u32 segaddr) {
    // Stock GLideN64 used (segaddr & RDRAMSize) as the segment offset. That only
    // strips the segment nibble when RDRAMSize is 8 MiB-1 (0x7FFFFF). With
    // 512 MiB, 0x06xxxxxx keeps bit 24 and vertices/textures are read from ~96 MiB
    // instead of segment[6] + 24-bit offset.
    //
    // The *offset* is 24-bit. The *resolved* address must not be: overlay/heap
    // at 0x81000000 stores physical 0x01000000 as the segment base, and
    // (0x01xxxxxx & 0x00FFFFFF) throws the DL back into the first 16 MiB.
    const u32 address = gSP.segment[(segaddr >> 24) & 0x0F] + (segaddr & 0x00FFFFFFu);
    return address & RDRAMSize;
}

extern "C" void jfgnx_gliden64_save_shaders() {
    static bool logged = false;
    CombinerInfo::get().saveShadersStorageIfChanged();
    if (!logged) {
        logged = true;
        nx_log("GLideN64 shader cache flush -> " JFGNX_APP_DIR_SDMC "/shaders");
    }
}
