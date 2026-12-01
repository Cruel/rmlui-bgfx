#pragma once

#define RMLUI_BGFX_HAS_FRAME_CONTINUATION 1
#define RMLUI_BGFX_HAS_EXTERNAL_PASS_RESERVATION 1
#define RMLUI_BGFX_HAS_FRAME_RESULT 1

#include <rmlui_bgfx/config.hpp>

#include <RmlUi/Core/RenderInterface.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace rmlui_bgfx {

enum class FrameResultCode {
    Incomplete,
    Success,
    ViewRangeExhausted,
    RenderingFailed,
};

struct FrameResult {
    FrameResultCode code = FrameResultCode::Incomplete;
    std::string message;

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return code == FrameResultCode::Success;
    }
};

class RenderInterface final : public Rml::RenderInterface {
public:
    explicit RenderInterface(RendererConfig config);
    ~RenderInterface() override;

    explicit operator bool() const;

    void resize(const SurfaceMetrics& surface);
    void resize(const SurfaceMetrics& surface, FramebufferViewport viewport);
    void begin_frame();
    void begin_frame_continuation();
    // Reserve and configure one pass from this renderer's view range for application-owned
    // drawing. With `continue_view_range=true`, the reservation advances the same scheduler used
    // by surrounding RmlUi context segments, so external work can be sequenced between complete
    // RmlUi submissions without knowing their internal pass count.
    [[nodiscard]] std::optional<bgfx::ViewId> reserve_external_pass(bool continue_view_range);
    void end_frame();
    // CPU submission result, not GPU completion. Failures survive continuation segments;
    // begin_frame() or reserve_external_pass(false) starts a new result.
    [[nodiscard]] FrameResult frame_result() const;
    [[nodiscard]] std::uint64_t frame_index() const;
    void set_perf_logging_enabled(bool enabled);
    void set_base_direct_compatibility(bool enabled);
    void set_output_framebuffer(bgfx::FrameBufferHandle framebuffer);

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& texture_dimensions,
                                   const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source,
                                       Rml::Vector2i source_dimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;
    void SetTransform(const Rml::Matrix4f* transform) override;

    void EnableClipMask(bool enable) override;
    void RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry,
                          Rml::Vector2f translation) override;
    Rml::LayerHandle PushLayer() override;
    void CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination,
                         Rml::BlendMode blend_mode,
                         Rml::Span<const Rml::CompiledFilterHandle> filters) override;
    void PopLayer() override;
    Rml::TextureHandle SaveLayerAsTexture() override;
    Rml::CompiledFilterHandle SaveLayerAsMaskImage() override;
    Rml::CompiledFilterHandle CompileFilter(const Rml::String& name,
                                            const Rml::Dictionary& parameters) override;
    void ReleaseFilter(Rml::CompiledFilterHandle filter) override;
    Rml::CompiledShaderHandle CompileShader(const Rml::String& name,
                                            const Rml::Dictionary& parameters) override;
    void RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry,
                      Rml::Vector2f translation, Rml::TextureHandle texture) override;
    void ReleaseShader(Rml::CompiledShaderHandle shader) override;

private:
    void begin_frame_impl(bool reset_pass_scheduler);
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace rmlui_bgfx
