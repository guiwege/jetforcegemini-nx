#pragma once

#include <cstddef>
#include <cstdint>

namespace jfgnx {

// SDL push: 48 kHz F32 stereo, 1024-frame buffers, allowed_changes=0.
// Drop when queued_us > 250 ms at the output rate. ASP L/R swap on S16→F32.
void queue_samples(int16_t* audio_data, size_t sample_count);
size_t get_frames_remaining();
void set_frequency(uint32_t freq);
bool reset_audio(uint32_t output_freq);

} // namespace jfgnx
