#include "RmlUi_Backend.h"
#include "RmlUi_Backend_SDL_BGFX_Test.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>

#include <array>
#include <cstdio>
#include <string_view>

namespace {

using rmlui_bgfx::FrameResultCode;
constexpr uint16_t size = 64;
constexpr bgfx::ViewId first_view = 1;
constexpr bgfx::ViewId last_view = 32;
using Pixels = std::array<uint8_t, size * size * 4>;

struct Surface {
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle framebuffer = BGFX_INVALID_HANDLE;

    Surface()
    {
        texture = bgfx::createTexture2D(size, size, false, 1, bgfx::TextureFormat::RGBA8,
                                        BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP |
                                            BGFX_SAMPLER_V_CLAMP);
        if (bgfx::isValid(texture))
            framebuffer = bgfx::createFrameBuffer(1, &texture, false);
    }
    ~Surface()
    {
        if (bgfx::isValid(framebuffer))
            bgfx::destroy(framebuffer);
        if (bgfx::isValid(texture))
            bgfx::destroy(texture);
    }
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;
};

bool readback(bgfx::TextureHandle source, Pixels& pixels)
{
    const auto copy = bgfx::createTexture2D(
        size, size, false, 1, bgfx::TextureFormat::RGBA8,
        BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK | BGFX_SAMPLER_U_CLAMP |
            BGFX_SAMPLER_V_CLAMP);
    if (!bgfx::isValid(copy))
        return false;
    bgfx::TextureRegion destination;
    destination.init(copy, 0, 0, size, size);
    bgfx::TextureRegion origin;
    origin.init(source, 0, 0, size, size);
    bgfx::blit(254, destination, origin);
    const uint32_t ready = bgfx::read(destination, pixels.data());
    uint32_t frame = bgfx::frame();
    while (frame < ready)
        frame = bgfx::frame();
    bgfx::destroy(copy);
    return true;
}

bool center_is(const Pixels& pixels, uint8_t red, uint8_t green)
{
    const auto offset = (size / 2 * size + size / 2) * 4;
    return pixels[offset] == red && pixels[offset + 1] == green &&
           pixels[offset + 2] == 0 && pixels[offset + 3] == 255;
}

bool render(Rml::Context& context, rmlui_bgfx::RenderInterface& renderer,
            bgfx::FrameBufferHandle target, unsigned remaining, FrameResultCode expected)
{
    renderer.set_output_framebuffer(target);
    context.Update();
    bgfx::setViewFrameBuffer(0, target);
    bgfx::setViewRect(0, 0, 0, size, size);
    bgfx::setViewClear(0, BGFX_CLEAR_COLOR, 0);
    bgfx::touch(0);
    if (remaining < last_view - first_view + 1) {
        for (unsigned index = 0; index < last_view - first_view + 1 - remaining; ++index) {
            if (!renderer.reserve_external_pass(index != 0))
                return false;
        }
        renderer.begin_frame_continuation();
    } else {
        renderer.begin_frame();
    }
    context.Render();
    renderer.end_frame();
    const auto result = renderer.frame_result();
    bgfx::frame();
    if (result.code != expected) {
        std::fprintf(stderr, "Expected frame code %d, got %d: %s\n", int(expected),
                     int(result.code), result.message.c_str());
        return false;
    }
    return result || !result.message.empty();
}

bool witness(rmlui_bgfx::RenderPath path)
{
    Surface retained;
    Surface scratch;
    if (!bgfx::isValid(retained.framebuffer) || !bgfx::isValid(scratch.framebuffer))
        return false;
    auto renderer = BackendTest::CreateOffscreenRenderer(
        {size, size, size, size, 1.0f, 1.0f}, {first_view, last_view}, path,
        retained.framebuffer);
    if (!renderer || !*renderer)
        return false;
    if (!Rml::Initialise())
        return false;
    Rml::Context* context = Rml::CreateContext("offscreen-result", {size, size}, renderer.get());
    if (!context) {
        Rml::Shutdown();
        return false;
    }
    const auto run = [&] {
        auto* document = context->LoadDocumentFromMemory(R"RML(
<rml><head><style>
body { margin: 0; width: 64px; height: 64px; }
#panel { position: absolute; left: 0; top: 0; width: 64px; height: 64px;
         background-color: #ff0000; }
</style></head><body><div id="panel"></div></body></rml>
)RML");
        if (!document)
            return false;
        auto* panel = document->GetElementById("panel");
        if (!panel)
            return false;
        document->Show();
        constexpr unsigned capacity = last_view - first_view + 1;
        Pixels first{}, after_failure{}, recovered{};
        if (!render(*context, *renderer, retained.framebuffer, capacity, FrameResultCode::Success) ||
            !readback(retained.texture, first) || !center_is(first, 255, 0)) {
            std::fprintf(stderr, "Initial retained image was not opaque red\n");
            return false;
        }

        // The root fits in a single view, but final composition into scratch does not.
        if (!render(*context, *renderer, scratch.framebuffer, 1,
                    FrameResultCode::ViewRangeExhausted))
            return false;

        // Exercise real RmlUi effect callbacks, not just artificial external reservations.
        if (!panel->SetProperty("filter", "blur(4px)"))
            return false;
        if (!render(*context, *renderer, scratch.framebuffer, 2,
                    FrameResultCode::ViewRangeExhausted))
            return false;
        if (!readback(retained.texture, after_failure) || first != after_failure) {
            std::fprintf(stderr, "Failed scratch submission altered the retained image\n");
            return false;
        }

        panel->RemoveProperty("filter");
        if (!panel->SetProperty("background-color", "#00ff00"))
            return false;

        // A later segment can render successfully after a non-scheduler failure,
        // but the submission group must still report its first error.
        context->Update();
        renderer->begin_frame();
        renderer->PopLayer();
        renderer->end_frame();
        const auto failed_segment = renderer->frame_result();
        if (failed_segment.code != FrameResultCode::RenderingFailed ||
            failed_segment.message.empty())
            return false;
        renderer->begin_frame_continuation();
        context->Render();
        renderer->end_frame();
        const auto continued = renderer->frame_result();
        bgfx::frame();
        if (continued.code != failed_segment.code || continued.message != failed_segment.message)
            return false;

        if (!render(*context, *renderer, scratch.framebuffer, capacity, FrameResultCode::Success) ||
            !readback(scratch.texture, recovered) || !center_is(recovered, 0, 255)) {
            std::fprintf(stderr, "Independent recovery did not produce opaque green\n");
            return false;
        }
        return readback(retained.texture, after_failure) && first == after_failure;
    };
    const bool success = run();
    // RmlUi retains per-interface render resources until global shutdown.
    Rml::Shutdown();
    return success;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    const std::string_view path = argv[1];
    if (path != "reference" && path != "optimized")
        return 2;
    if (!Backend::Initialize("Frame result readback", size, size, false))
        return 1;
    if (!bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8,
                              BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK)) {
        std::fprintf(stderr, "GPU does not support asynchronous texture readback\n");
        Backend::Shutdown();
        return 77;
    }
    Rml::SetSystemInterface(Backend::GetSystemInterface());
    Rml::SetRenderInterface(Backend::GetRenderInterface());
    const bool success = witness(path == "reference" ? rmlui_bgfx::RenderPath::Reference
                                                     : rmlui_bgfx::RenderPath::Optimized);
    Backend::Shutdown();
    return success ? 0 : 1;
}
