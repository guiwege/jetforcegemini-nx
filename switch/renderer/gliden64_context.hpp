#ifndef JFGNX_GLIDEN64_CONTEXT_HPP
#define JFGNX_GLIDEN64_CONTEXT_HPP

// RendererContext over statically linked GLideN64 (Mesa/EGL, GL 3.3 core on
// the gfx thread). PluginStartup / InitiateGFX / RomOpen run in the ctor.
// Interpolated 60: pass 1 records matrices; pass 2 (when budget allows) lerps
// them. update_screen holds the front buffer so N+2 is not shown before N+1.

#include <cstdint>
#include <memory>

#include "ultramodern/renderer_context.hpp"

namespace jfgnx {

class GLideN64Context final : public ultramodern::renderer::RendererContext {
public:
    GLideN64Context(uint8_t *rdram, ultramodern::renderer::WindowHandle window, bool developer_mode);
    ~GLideN64Context() override;

    bool valid() override;
    bool update_config(const ultramodern::renderer::GraphicsConfig &old_config,
                       const ultramodern::renderer::GraphicsConfig &new_config) override;
    void enable_instant_present() override;
    void send_dl(const OSTask *task) override;
    void update_screen() override;
    void shutdown() override;
    uint32_t get_display_framerate() const override;
    float get_resolution_scale() const override;

private:
    uint8_t *rdram_ = nullptr;
    ultramodern::renderer::WindowHandle window_ = nullptr;
    bool developer_mode_ = false;
    bool valid_ = false;
    bool plugin_started_ = false;
    bool rom_open_ = false;
    // 3 held VIs max, so single-buffered scenes drop to 15 Hz at worst; a real
    // RDP freeze would avoid it.
    static constexpr uint32_t MAX_HELD_PRESENTS = 3;
    uint32_t presented_origin_ = 0;
    uint32_t held_presents_ = 0;
    // Swaps already issued for g_send_dl_count. Leftover VIs of the same picture
    // must not call UpdateScreen or the overlay stays at 60 (Goemon counts swaps).
    uint32_t presents_dl_index_ = 0;
    uint32_t presents_this_dl_ = 0;
    // Frame Rate 30: one picture per main-loop tick (JFG submits two DLs per
    // tick). 0xFFFFFFFF = no tick presented yet. last_present_us_ is the stall
    // guard that keeps a late VI from freezing the image.
    uint32_t last_present_tick_ = 0xFFFFFFFFu;
    uint64_t last_present_us_ = 0;
};

std::unique_ptr<ultramodern::renderer::RendererContext> create_render_context(
    uint8_t *rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode);

} // namespace jfgnx

#endif
