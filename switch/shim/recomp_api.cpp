// PC src/recomp_api pieces the generated C and host wrappers still call.
// general_api.cpp stays out (RmlUi / RT64). Crash-stack enter/exit are no-ops.

#include <cstdint>

#include "input/input.hpp"
#include "librecomp/helpers.hpp"
#include "recomp.h"
#include "ultramodern/ultramodern.hpp"

extern "C" void recomp_enter_function(const char* name, gpr address) {
    (void)name;
    (void)address;
}

extern "C" void recomp_exit_function(void) {}

extern "C" uint32_t recomp_osAiGetLength() {
    return ultramodern::get_remaining_audio_bytes();
}

extern "C" void __osSpSetStatus_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}

namespace {
constexpr int32_t PfsErrNoPack = 1;
}

extern "C" void osPfsIsPlug_recomp(uint8_t* rdram, recomp_context* ctx) {
    const gpr pattern = _arg<1, PTR(u8)>(rdram, ctx);
    uint8_t bits = 0;
    for (int i = 0; i < 4; i++) {
        const auto info = dino::input::get_connected_device_info(i);
        if (info.connected_device == ultramodern::input::Device::Controller &&
            info.connected_pak != ultramodern::input::Pak::None) {
            bits |= uint8_t(1u << i);
        }
    }
    MEM_B(0, pattern) = int8_t(bits);
    _return<int32_t>(ctx, 0);
}

extern "C" void osPfsInit_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<int32_t>(ctx, PfsErrNoPack);
}

extern "C" void __osContRamRead_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<int32_t>(ctx, PfsErrNoPack);
}

extern "C" void __osContRamWrite_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<int32_t>(ctx, PfsErrNoPack);
}

extern "C" void __osGetId_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<int32_t>(ctx, PfsErrNoPack);
}

extern "C" void __osPfsGetStatus_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<int32_t>(ctx, PfsErrNoPack);
}

extern "C" void __osPfsSelectBank_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<int32_t>(ctx, PfsErrNoPack);
}

extern "C" void __osSiGetAccess_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}

extern "C" void __osSiRelAccess_recomp(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}
