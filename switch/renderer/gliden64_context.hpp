#ifndef JFGNX_GLIDEN64_CONTEXT_HPP
#define JFGNX_GLIDEN64_CONTEXT_HPP

// RendererContext over statically linked GLideN64 (Mesa/EGL, GL 3.3 core on
// the gfx thread). PluginStartup / InitiateGFX / RomOpen run in the ctor.
// One ProcessDList per send_dl (no interpolation second pass).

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
};

std::unique_ptr<ultramodern::renderer::RendererContext> create_render_context(
    uint8_t *rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode);

} // namespace jfgnx

#endif
