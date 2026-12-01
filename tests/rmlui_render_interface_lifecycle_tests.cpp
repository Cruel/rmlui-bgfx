#include <rmlui_bgfx/render_interface.hpp>

#include "rmlui_bgfx_target_cache.hpp"

#include <RmlUi/Core/Dictionary.h>
#include <RmlUi/Core/Variant.h>
#include <bgfx/bgfx.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

class BgfxNoopScope {
public:
    BgfxNoopScope()
    {
        bgfx::Init init;
        init.type = bgfx::RendererType::Noop;
        init.swapChain.width = 64;
        init.swapChain.height = 64;
        init.reset = BGFX_RESET_NONE;
        m_initialized = bgfx::init(init);
    }

    ~BgfxNoopScope()
    {
        if (m_initialized) {
            bgfx::shutdown();
        }
    }

    [[nodiscard]] bool initialized() const noexcept { return m_initialized; }

private:
    bool m_initialized = false;
};

class NullShaderProvider final : public rmlui_bgfx::ShaderProvider {
public:
    [[nodiscard]] bgfx::ProgramHandle load_program(rmlui_bgfx::SystemProgram) override
    {
        return BGFX_INVALID_HANDLE;
    }
};

class NullTextureLoader final : public rmlui_bgfx::TextureLoader {
public:
    [[nodiscard]] bool load_rgba8(const char*, rmlui_bgfx::LoadedTexture&, std::string*) override
    {
        return false;
    }
};

class CapturingDiagnostics final : public rmlui_bgfx::Diagnostics {
public:
    void warning(std::string_view message) override { warnings.emplace_back(message); }
    void error(std::string_view message) override { errors.emplace_back(message); }

    std::vector<std::string> warnings;
    std::vector<std::string> errors;
};

class CountingMaterialShaderProvider final : public rmlui_bgfx::MaterialShaderProvider {
public:
    [[nodiscard]] rmlui_bgfx::RmlUiMaterialShaderHandle
    compile_decorator_shader(const rmlui_bgfx::RmlUiMaterialShaderRequest& request) override
    {
        ++compile_count;
        last_value = std::string(request.value);
        return rmlui_bgfx::RmlUiMaterialShaderHandle{++next_id};
    }

    void release_decorator_shader(rmlui_bgfx::RmlUiMaterialShaderHandle shader) override
    {
        released_ids.push_back(shader.id);
    }

    [[nodiscard]] bool
    submit_decorator_shader(rmlui_bgfx::RmlUiMaterialShaderHandle,
                            const rmlui_bgfx::RmlUiMaterialShaderDrawContext&) override
    {
        return false;
    }

    int compile_count = 0;
    uint64_t next_id = 0;
    std::string last_value;
    std::vector<uint64_t> released_ids;
};

[[nodiscard]] Rml::CompiledGeometryHandle make_quad(rmlui_bgfx::RenderInterface& renderer)
{
    std::array<Rml::Vertex, 4> vertices{};
    vertices[0].position = {0.0f, 0.0f};
    vertices[1].position = {8.0f, 0.0f};
    vertices[2].position = {8.0f, 8.0f};
    vertices[3].position = {0.0f, 8.0f};
    for (Rml::Vertex& vertex : vertices) {
        vertex.colour = Rml::ColourbPremultiplied(255, 255, 255, 255);
    }
    const std::array<int, 6> indices{0, 1, 2, 0, 2, 3};
    return renderer.CompileGeometry(Rml::Span<const Rml::Vertex>(vertices.data(), vertices.size()),
                                    Rml::Span<const int>(indices.data(), indices.size()));
}

} // namespace

TEST_CASE("RmlUi bgfx external pass reservations advance the shared view range")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    NullShaderProvider shaders;
    NullTextureLoader textures;
    CapturingDiagnostics diagnostics;

    rmlui_bgfx::RendererConfig config;
    config.surface = rmlui_bgfx::SurfaceMetrics{64, 64, 64, 64, 1.0f, 1.0f};
    config.views = rmlui_bgfx::ViewRange{40, 42};
    config.shaders = &shaders;
    config.textures = &textures;
    config.diagnostics = &diagnostics;

    rmlui_bgfx::RenderInterface renderer(config);

    const auto first = renderer.reserve_external_pass(false);
    const auto second = renderer.reserve_external_pass(true);
    const auto third = renderer.reserve_external_pass(true);
    const auto exhausted = renderer.reserve_external_pass(true);

    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(third);
    CHECK(*first == 40);
    CHECK(*second == 41);
    CHECK(*third == 42);
    CHECK_FALSE(exhausted);
    using rmlui_bgfx::FrameResultCode;
    CHECK(renderer.frame_result().code == FrameResultCode::ViewRangeExhausted);
    CHECK_FALSE(renderer.frame_result().message.empty());

    const auto reset = renderer.reserve_external_pass(false);
    REQUIRE(reset);
    CHECK(*reset == 40);
    CHECK(renderer.frame_result().code == FrameResultCode::Incomplete);
}

TEST_CASE("RmlUi bgfx frame results preserve failure across continuation segments")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());
    NullShaderProvider shaders;
    NullTextureLoader textures;
    CapturingDiagnostics diagnostics;

    const auto path = GENERATE(rmlui_bgfx::RenderPath::Reference,
                               rmlui_bgfx::RenderPath::Optimized);
    using rmlui_bgfx::FrameResultCode;
    rmlui_bgfx::RendererConfig config;
    config.surface = {64, 64, 64, 64, 1.0f, 1.0f};
    config.views = {40, 41};
    config.shaders = &shaders;
    config.textures = &textures;
    config.diagnostics = &diagnostics;
    config.render_path = path;
    config.reference_msaa_samples = 0;
    config.preserve_backbuffer = true;
    rmlui_bgfx::RenderInterface renderer(config);

    REQUIRE(renderer.reserve_external_pass(false));
    REQUIRE(renderer.reserve_external_pass(true));
    renderer.begin_frame_continuation();
    renderer.end_frame();
    const auto failure = renderer.frame_result();
    CHECK(failure.code == FrameResultCode::ViewRangeExhausted);
    CHECK_FALSE(failure.message.empty());

    renderer.begin_frame_continuation();
    renderer.end_frame();
    CHECK(renderer.frame_result().code == failure.code);
    CHECK(renderer.frame_result().message == failure.message);

    bgfx::frame();
    renderer.begin_frame();
    CHECK(renderer.frame_result().code == FrameResultCode::Incomplete);
    // Missing system programs are a rendering failure rather than successful publication.
    renderer.end_frame();
    CHECK(renderer.frame_result().code == FrameResultCode::RenderingFailed);
    CHECK_FALSE(renderer.frame_result().message.empty());
    // The caller's captured result remains valid after reset.
    CHECK(failure.code == FrameResultCode::ViewRangeExhausted);
}

TEST_CASE("RmlUi target cache layer metadata generations are stable across compatible reuse")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    rmlui_bgfx::BgfxTargetCache target_cache;
    const rmlui_bgfx::RenderBounds first_bounds{{0.0f, 0.0f, 16.0f, 16.0f}, {0, 0, 16, 16}};
    REQUIRE(target_cache.ensure_layer_target(1, first_bounds, bgfx::TextureFormat::D24S8, 0));

    const rmlui_bgfx::LayerRecord* first = target_cache.layer(1);
    REQUIRE(first != nullptr);
    CHECK(first->target_lifetime == rmlui_bgfx::TargetLifetime::Viewport);
    CHECK(first->target_generation != 0);
    CHECK(first->color_format == bgfx::TextureFormat::RGBA8);
    CHECK(first->depth_stencil_format == bgfx::TextureFormat::D24S8);
    CHECK(first->texture_width == 16);
    CHECK(first->texture_height == 16);
    const uint64_t first_generation = first->target_generation;

    const rmlui_bgfx::RenderBounds moved_bounds{{4.0f, 8.0f, 16.0f, 16.0f}, {4, 8, 16, 16}};
    REQUIRE(target_cache.ensure_layer_target(1, moved_bounds, bgfx::TextureFormat::D24S8, 0));

    const rmlui_bgfx::LayerRecord* reused = target_cache.layer(1);
    REQUIRE(reused != nullptr);
    CHECK(reused->target_generation == first_generation);
    CHECK(reused->bounds.framebuffer.x == 4);
    CHECK(reused->bounds.framebuffer.y == 8);

    target_cache.resize({64, 64, 64, 64, 1.0f, 1.0f});
    REQUIRE(target_cache.ensure_layer_target(1, first_bounds, bgfx::TextureFormat::D24S8, 0));
    const rmlui_bgfx::LayerRecord* recreated = target_cache.layer(1);
    REQUIRE(recreated != nullptr);
    CHECK(recreated->target_generation > first_generation);
}

TEST_CASE("RmlUi target cache postprocess lifetimes split viewport and frame targets")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    rmlui_bgfx::BgfxTargetCache target_cache;
    const rmlui_bgfx::SurfaceMetrics surface{64, 64, 64, 64, 1.0f, 1.0f};
    const rmlui_bgfx::FbRect bounded_bounds{4, 8, 20, 12};

    rmlui_bgfx::RenderTargetRecord* bounded =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Secondary,
                                                bounded_bounds, surface);
    REQUIRE(bounded != nullptr);
    CHECK(bounded->kind == rmlui_bgfx::PostprocessTargetKind::Secondary);
    CHECK(bounded->lifetime == rmlui_bgfx::TargetLifetime::Frame);
    CHECK_FALSE(bounded->full_frame);
    CHECK(bounded->generation != 0);
    CHECK(bounded->bounds.x == 4);
    CHECK(bounded->bounds.y == 8);
    CHECK(bounded->texture_width == 20);
    CHECK(bounded->texture_height == 12);
    const uint64_t bounded_generation = bounded->generation;

    rmlui_bgfx::RenderTargetRecord* bounded_reused =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Secondary,
                                                {10, 16, 20, 12}, surface);
    REQUIRE(bounded_reused != nullptr);
    CHECK(bounded_reused->generation == bounded_generation);
    CHECK(bounded_reused->bounds.x == 10);
    CHECK(bounded_reused->bounds.y == 16);

    rmlui_bgfx::RenderTargetRecord* full_frame =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Primary,
                                                {0, 0, 64, 64}, surface);
    REQUIRE(full_frame != nullptr);
    CHECK(full_frame->lifetime == rmlui_bgfx::TargetLifetime::Viewport);
    CHECK(full_frame->full_frame);
    CHECK(full_frame->surface_width == 64);
    CHECK(full_frame->surface_height == 64);
    CHECK(full_frame->first_used_frame == 0);
    CHECK(full_frame->last_used_frame == 0);
    const uint64_t full_frame_generation = full_frame->generation;

    rmlui_bgfx::RenderTargetRecord* full_frame_reused_same_frame =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Primary,
                                                {0, 0, 64, 64}, surface);
    REQUIRE(full_frame_reused_same_frame != nullptr);
    CHECK(full_frame_reused_same_frame->generation == full_frame_generation);
    CHECK(full_frame_reused_same_frame->last_used_frame == 0);

    target_cache.begin_frame();
    REQUIRE(target_cache.postprocess_targets().size() == 2);
    CHECK(std::count_if(target_cache.postprocess_targets().begin(),
                        target_cache.postprocess_targets().end(),
                        [](const rmlui_bgfx::RenderTargetRecord& target) {
                            return target.lifetime == rmlui_bgfx::TargetLifetime::Viewport &&
                                   target.kind == rmlui_bgfx::PostprocessTargetKind::Primary;
                        }) == 1);
    CHECK(std::count_if(target_cache.postprocess_targets().begin(),
                        target_cache.postprocess_targets().end(),
                        [](const rmlui_bgfx::RenderTargetRecord& target) {
                            return target.lifetime == rmlui_bgfx::TargetLifetime::Frame &&
                                   target.kind == rmlui_bgfx::PostprocessTargetKind::Secondary;
                        }) == 1);

    rmlui_bgfx::RenderTargetRecord* full_frame_next =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Primary,
                                                {0, 0, 64, 64}, surface);
    REQUIRE(full_frame_next != nullptr);
    CHECK(full_frame_next->generation == full_frame_generation);
    CHECK(full_frame_next->lifetime == rmlui_bgfx::TargetLifetime::Viewport);
    CHECK(full_frame_next->first_used_frame == 0);
    CHECK(full_frame_next->last_used_frame == 1);

    rmlui_bgfx::RenderTargetRecord* bounded_next =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Secondary,
                                                bounded_bounds, surface);
    REQUIRE(bounded_next != nullptr);
    CHECK(bounded_next->generation == bounded_generation);
    CHECK(bounded_next->lifetime == rmlui_bgfx::TargetLifetime::Frame);

    target_cache.resize(surface);
    rmlui_bgfx::RenderTargetRecord* recreated_full_frame =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Primary,
                                                {0, 0, 64, 64}, surface);
    REQUIRE(recreated_full_frame != nullptr);
    CHECK(recreated_full_frame->generation > full_frame_generation);
}

TEST_CASE("RmlUi target cache defers bounded postprocess target GC past frame boundary")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    rmlui_bgfx::BgfxTargetCache target_cache;
    const rmlui_bgfx::SurfaceMetrics surface{128, 128, 128, 128, 1.0f, 1.0f};

    REQUIRE(target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Primary,
                                                    {0, 0, 128, 128}, surface) != nullptr);
    REQUIRE(target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Secondary,
                                                    {0, 0, 16, 16}, surface) != nullptr);
    REQUIRE(target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Tertiary,
                                                    {10, 12, 32, 24}, surface) != nullptr);
    CHECK(target_cache.postprocess_targets().size() == 3);

    target_cache.begin_frame();
    REQUIRE(target_cache.postprocess_targets().size() == 3);
    CHECK(std::count_if(target_cache.postprocess_targets().begin(),
                        target_cache.postprocess_targets().end(),
                        [](const rmlui_bgfx::RenderTargetRecord& target) {
                            return target.lifetime == rmlui_bgfx::TargetLifetime::Frame;
                        }) == 2);

    for (int i = 0; i < 4; ++i) {
        target_cache.begin_frame();
    }

    REQUIRE(target_cache.postprocess_targets().size() == 1);
    CHECK(target_cache.postprocess_targets().front().lifetime ==
          rmlui_bgfx::TargetLifetime::Viewport);
    CHECK(target_cache.postprocess_targets().front().kind ==
          rmlui_bgfx::PostprocessTargetKind::Primary);
}

TEST_CASE("RmlUi target cache keeps postprocess roles isolated at matching full-frame size")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    rmlui_bgfx::BgfxTargetCache target_cache;
    const rmlui_bgfx::SurfaceMetrics surface{64, 64, 64, 64, 1.0f, 1.0f};

    rmlui_bgfx::RenderTargetRecord* primary =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Primary,
                                                {0, 0, 64, 64}, surface);
    rmlui_bgfx::RenderTargetRecord* secondary =
        target_cache.acquire_postprocess_target(rmlui_bgfx::PostprocessTargetKind::Secondary,
                                                {0, 0, 64, 64}, surface);
    REQUIRE(primary != nullptr);
    REQUIRE(secondary != nullptr);
    CHECK(primary->generation != secondary->generation);
    CHECK(primary->kind == rmlui_bgfx::PostprocessTargetKind::Primary);
    CHECK(secondary->kind == rmlui_bgfx::PostprocessTargetKind::Secondary);
    CHECK(primary->lifetime == rmlui_bgfx::TargetLifetime::Viewport);
    CHECK(secondary->lifetime == rmlui_bgfx::TargetLifetime::Viewport);
    CHECK(target_cache.postprocess_targets().size() == 2);

    target_cache.begin_frame();
    CHECK(target_cache.postprocess_targets().size() == 2);
}

TEST_CASE("RmlUi bgfx routes opted-in transient geometry to the active renderer")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    NullShaderProvider shaders;
    NullTextureLoader textures;
    CapturingDiagnostics diagnostics;

    rmlui_bgfx::RendererConfig host_config;
    host_config.surface = rmlui_bgfx::SurfaceMetrics{64, 64, 64, 64, 1.0f, 1.0f};
    host_config.views = rmlui_bgfx::ViewRange{0, 16};
    host_config.shaders = &shaders;
    host_config.textures = &textures;
    host_config.diagnostics = &diagnostics;
    host_config.route_transient_geometry_to_active_renderer = true;

    rmlui_bgfx::RendererConfig inspected_config = host_config;
    inspected_config.views = rmlui_bgfx::ViewRange{16, 32};
    inspected_config.route_transient_geometry_to_active_renderer = false;

    rmlui_bgfx::RenderInterface host_renderer(host_config);
    rmlui_bgfx::RenderInterface inspected_renderer(inspected_config);

    inspected_renderer.begin_frame();
    const Rml::CompiledGeometryHandle proxy = make_quad(host_renderer);
    REQUIRE(proxy != 0);
    host_renderer.RenderGeometry(proxy, {3.0f, 4.0f}, 0);
    host_renderer.ReleaseGeometry(proxy);
    inspected_renderer.end_frame();

    // The target consumed its first compiled-geometry identity through the host proxy.
    const Rml::CompiledGeometryHandle next_target_geometry = make_quad(inspected_renderer);
    REQUIRE(next_target_geometry == 2);
    inspected_renderer.ReleaseGeometry(next_target_geometry);
}

TEST_CASE("RmlUi bgfx render interface release paths tolerate stale handles")
{
    BgfxNoopScope bgfx;
    REQUIRE(bgfx.initialized());

    NullShaderProvider shaders;
    NullTextureLoader textures;
    CapturingDiagnostics diagnostics;
    CountingMaterialShaderProvider material_shaders;

    rmlui_bgfx::RendererConfig config;
    config.surface = rmlui_bgfx::SurfaceMetrics{64, 64, 64, 64, 1.0f, 1.0f};
    config.views = rmlui_bgfx::ViewRange{0, 32};
    config.shaders = &shaders;
    config.textures = &textures;
    config.diagnostics = &diagnostics;
    config.material_shaders = &material_shaders;

    rmlui_bgfx::RenderInterface renderer(config);

    const Rml::CompiledGeometryHandle geometry = make_quad(renderer);
    REQUIRE(geometry != 0);
    renderer.ReleaseGeometry(geometry);
    renderer.ReleaseGeometry(geometry);
    renderer.RenderGeometry(geometry, {0.0f, 0.0f}, 0);

    const std::array<Rml::byte, 4> pixel{255, 255, 255, 255};
    const Rml::TextureHandle texture =
        renderer.GenerateTexture(Rml::Span<const Rml::byte>(pixel.data(), pixel.size()), {1, 1});
    REQUIRE(texture != 0);
    renderer.ReleaseTexture(texture);
    renderer.ReleaseTexture(texture);

    Rml::Dictionary filter_parameters;
    filter_parameters["sigma"] = Rml::Variant(2.0f);
    const Rml::CompiledFilterHandle filter = renderer.CompileFilter("blur", filter_parameters);
    REQUIRE(filter != 0);
    renderer.ReleaseFilter(filter);
    renderer.ReleaseFilter(filter);

    Rml::Dictionary no_op_filter_parameters;
    no_op_filter_parameters["value"] = Rml::Variant(1.0f);
    const Rml::CompiledFilterHandle no_op_filter =
        renderer.CompileFilter("opacity", no_op_filter_parameters);
    REQUIRE(no_op_filter != 0);
    renderer.ReleaseFilter(no_op_filter);

    Rml::Dictionary shader_parameters;
    shader_parameters["value"] = Rml::Variant(Rml::String("ui/noise_panel"));
    shader_parameters["dimensions"] = Rml::Variant(Rml::Vector2f(48.0f, 32.0f));
    const Rml::CompiledShaderHandle shader = renderer.CompileShader("shader", shader_parameters);
    REQUIRE(shader != 0);
    CHECK(material_shaders.compile_count == 1);
    CHECK(material_shaders.last_value == "ui/noise_panel");

    renderer.ReleaseShader(shader);
    renderer.ReleaseShader(shader);
    renderer.RenderShader(shader, geometry, {0.0f, 0.0f}, 0);

    REQUIRE(material_shaders.released_ids.size() == 1);
    CHECK(material_shaders.released_ids[0] == 1);
}
