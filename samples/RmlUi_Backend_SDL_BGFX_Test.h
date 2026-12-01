#pragma once

#include <rmlui_bgfx/config.hpp>
#include <rmlui_bgfx/render_interface.hpp>

#include <bgfx/bgfx.h>

#include <cstdint>
#include <vector>

namespace BackendTest {

struct Screenshot {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t pitch = 0;
    bgfx::TextureFormat::Enum format = bgfx::TextureFormat::Count;
    bool y_flip = false;
    std::vector<std::uint8_t> pixels;
};

void ResetScreenshot();
[[nodiscard]] bool TakeScreenshot(Screenshot& out);
[[nodiscard]] rmlui_bgfx::SurfaceMetrics GetSurfaceMetrics();
[[nodiscard]] std::unique_ptr<rmlui_bgfx::RenderInterface>
CreateOffscreenRenderer(rmlui_bgfx::SurfaceMetrics surface, rmlui_bgfx::ViewRange views,
                        rmlui_bgfx::RenderPath path, bgfx::FrameBufferHandle framebuffer);

} // namespace BackendTest
