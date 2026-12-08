// Horizon stand-in for lib/rt64 JFG patches. TUs jfg_frame_rate / jfg_visuals /
// jfg_options / jfg_cpu_layer / jfg_interpolation / jfg_shadow_interp include
// jfg_rt64.h. GLideN64Context bumps rt64_jfg_screen_updates / screen_fb on
// update_screen; tag helpers are no-ops (no RT64 interpolation this phase).

#include "jfg_rt64.h"

std::atomic<uint32_t> rt64_jfg_screen_fb{0};
std::atomic<uint32_t> rt64_jfg_screen_updates{0};
std::atomic<uint32_t> rt64_jfg_present_count{0};
RT64JfgPresentInfo rt64_jfg_present_info{};
std::atomic<int> rt64_jfg_ssao{0};
std::atomic<float> rt64_jfg_ssao_strength{1.0f};
std::atomic<float> rt64_jfg_ssao_radius{150.0f};
std::atomic<int> rt64_jfg_bloom{0};
std::atomic<int> rt64_jfg_paused{0};
std::atomic<float> rt64_jfg_bloom_intensity{0.6f};
std::atomic<float> rt64_jfg_bloom_threshold{0.7f};
std::atomic<float> rt64_jfg_bloom_radius{6.0f};
std::atomic<float> rt64_jfg_fov_tan{0.0f};
std::atomic<int> rt64_jfg_fog{0};
std::atomic<int> rt64_jfg_fog_blocked{0};
std::atomic<uint32_t> rt64_jfg_fog_drawn{0};
std::atomic<uint32_t> rt64_jfg_fog_game_scenes{0};
std::atomic<float> rt64_jfg_fog_start{1500.0f};
std::atomic<float> rt64_jfg_fog_end{9000.0f};
std::atomic<float> rt64_jfg_fog_density{0.5f};
std::atomic<uint32_t> rt64_jfg_fog_color{0xA0B4C8u};
std::atomic<int> rt64_jfg_vignette{0};
std::atomic<float> rt64_jfg_vignette_strength{0.4f};
std::atomic<float> rt64_jfg_vignette_size{0.45f};

uint32_t rt64_jfg_matrix_check(const uint8_t* rdram, uint32_t address) {
    if (rdram == nullptr) {
        return 0;
    }
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < 64; i++) {
        hash = (hash ^ rdram[(address + i) & 0x00FFFFFFu]) * 16777619u;
    }
    return hash;
}

void rt64_jfg_tag_matrix(uint32_t address, uint32_t id, uint32_t check, const float* model) {
    (void)address;
    (void)id;
    (void)check;
    (void)model;
}

void rt64_jfg_tag_bone_buffer(uint32_t address, uint32_t id) {
    (void)address;
    (void)id;
}

void rt64_jfg_shadow_batch(uint32_t start, uint32_t end, float dUls, float dUlt) {
    (void)start;
    (void)end;
    (void)dUls;
    (void)dUlt;
}
