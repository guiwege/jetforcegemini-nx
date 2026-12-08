#include "rsp.hpp"

#include <cinttypes>

#include "ultramodern/ultra64.h"
#include "librecomp/rsp.hpp"

#ifdef __SWITCH__
#include "nx_log.hpp"
#endif

extern RspUcodeFunc aspMain;

namespace dino::runtime {

static RspExitReason empty_rsp_task(uint8_t*, uint32_t) {
    return RspExitReason::Broke;
}

#ifdef __SWITCH__
// H6 stubbed every M_AUDTASK because the first boot looked like aspMain never
// returned. That was while get_frames_remaining was a dummy 1024 (Phase 1/5
// stub), so the ABI3 list was stale. SDL now reports the real queue; nxlink
// shows 1.7–4k Acmd bytes per task. Skip only empty lists, same as PC.
static RspExitReason aspMain_nx(uint8_t* rdram, uint32_t ucode_addr) {
    static uint32_t n = 0;
    const uint32_t i = ++n;
    const bool log = i <= 4 || (i % 120) == 0;
    if (log) {
        nx_log("aspMain enter #%u", i);
    }
    const RspExitReason reason = aspMain(rdram, ucode_addr);
    if (log) {
        nx_log("aspMain exit #%u reason=%d", i, static_cast<int>(reason));
    }
    return reason;
}
#endif

RspUcodeFunc* get_rsp_microcode(const OSTask* task) {
    switch (task->t.type) {
    case M_AUDTASK:
        // Rare's audio code (found in Diddy Kong Racing, the base project) occasionally submits an audio task
        // with no commands so the scheduler can keep its normal completion flow. The retail RSP has
        // no work to perform; entering the generated ABI3 interpreter would
        // instead read a stale command and jump through an empty table slot.
        if (task->t.data_size == 0) {
            return empty_rsp_task;
        }
#ifdef __SWITCH__
        return aspMain_nx;
#else
        return aspMain;
#endif
    default:
        fprintf(stderr, "Unknown task: %" PRIu32 "\n", task->t.type);
        return nullptr;
    }
}

}
