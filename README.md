# rmlui-bgfx

Reusable [RmlUi](https://github.com/mikke89/RmlUi) render interface implementation backed by [bgfx](https://github.com/bkaradzic/bgfx).

The library owns only generic RmlUi/bgfx rendering code. Applications provide platform policy through small interfaces:

- `rmlui_bgfx::ShaderProvider` loads the packaged bgfx programs required by the renderer.
- `rmlui_bgfx::TextureLoader` decodes textures into RGBA8 pixels.
- `rmlui_bgfx::Diagnostics` and `rmlui_bgfx::PerfLogger` receive warnings and optional performance lines.
- `rmlui_bgfx::MaterialShaderProvider` is an optional extension point for application-owned custom decorator shaders.

The renderer core does not depend on SDL, Lua, ImGui, any application asset manager, or an application-specific shader registry.

`rmlui_bgfx::rmlui_bgfx` links only RmlUi's core target (`RmlUi::Core`). Optional RmlUi
components are application policy: applications using the Lua bindings or native debugger must
opt into them explicitly by linking `RmlUi::Lua` or `RmlUi::Debugger`, respectively. The renderer
does not link the umbrella `RmlUi::RmlUi` target because doing so would pull optional components
into applications that do not use them.

## Build and test the renderer

Use a vcpkg checkout at the `builtin-baseline` revision in `vcpkg.json` (CI
checks out this exact revision), and set `VCPKG_ROOT` to that checkout after
bootstrapping it.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
```

Consumers should link against:

```cmake
target_link_libraries(my_app PRIVATE rmlui_bgfx::rmlui_bgfx)
```

## Frame submission results and offscreen publication

After rendering a Context, inspect the renderer's result before admitting its output:

```cpp
renderer.set_output_framebuffer(scratch_framebuffer);
renderer.begin_frame();
context->Render();
renderer.end_frame();
const auto result = renderer.frame_result();
if (result) {
    // Promote the scratch texture for sampling in later bgfx views.
} else {
    // Keep the previous successful texture; report result.code and result.message.
}
```

`FrameResultCode::Success` means the renderer completed CPU-side submission without a
detected rendering failure. `Incomplete` means no segment has completed since the
last reset (or a new segment is underway). `ViewRangeExhausted` identifies a failed
pass reservation; `RenderingFailed` carries the first available rendering diagnostic.
Results are returned by value and remain valid after subsequent frames. They do not
indicate GPU completion, device health, or whether RmlUi itself substituted unsupported
content before invoking renderer callbacks.

`begin_frame()` and `reserve_external_pass(false)` reset the result and scheduler.
`begin_frame_continuation()` and `reserve_external_pass(true)` share the scheduler
and preserve the first reported failure until an independent frame begins. Inspect
the result after the last segment and external reservation when submitting a group.

For transactional offscreen use, allocate a separate scratch framebuffer and retain
the previous successful output texture independently. A valid external framebuffer
already disables the optimized direct-to-backbuffer shortcut. Even so, a failed
submission can have queued writes to its destination (for example, a clear before a
failed final composite); do not render a tentative frame into the retained texture.
With `preserve_backbuffer=true`, the application is responsible for clearing scratch
color in a preceding view when a transparent standalone output is desired.

No extra `bgfx::frame()` or readback is necessary to inspect the result. bgfx executes
queued commands later, so consumers must order sampling after the producer's view
range and retain the submitted framebuffer and textures until their queued uses
have completed. The consumer owns promotion, retirement, and retry policy.

## Shader sources

The reusable renderer's bgfx shader sources live under `shaders/bgfx`. CMake helper functions in `cmake/RmlUiBgfxShaders.cmake` can compile or stage the required programs into an application's runtime shader tree.

RmlUi's `decorator: shader("name")` syntax passes a shader name to the render interface, not runtime shader source. For bgfx, those names must resolve to precompiled programs. Applications can implement `MaterialShaderProvider` directly, or use `rmlui_bgfx::PrecompiledMaterialShaderProvider`:

```cpp
#include <rmlui_bgfx/precompiled_material_shader_provider.hpp>

rmlui_bgfx::PrecompiledMaterialShaderProviderConfig material_config;
material_config.root_directory = "assets/shaders/bgfx/glsl-330";

rmlui_bgfx::PrecompiledMaterialShaderProvider material_shaders(material_config);
material_shaders.register_shader("panel_noise", "material_panel_noise");

rmlui_bgfx::RendererConfig config;
config.material_shaders = &material_shaders;
```

With that configuration, `decorator: shader("panel_noise")` loads `material_panel_noise.vs.bin` and `material_panel_noise.fs.bin` from the configured directory and submits them with the same geometry, transform, scissor, texture, blend, and stencil state used by normal RmlUi decorator rendering.

The provider defines a small standard material ABI for precompiled bgfx decorator shaders:

```glsl
uniform vec4 u_rmluiMaterialParams0;
// x = elapsed time in seconds
// y = decorator paint width in RmlUi logical pixels
// z = decorator paint height in RmlUi logical pixels
// w = DPI/content scale

uniform vec4 u_rmluiMaterialParams1;
// x = mouse x in RmlUi logical coordinates, or -1 when unavailable
// y = mouse y in RmlUi logical coordinates, or -1 when unavailable
// z = 1 when the mouse position is valid, otherwise 0
// w = reserved
```

Mouse input remains application-owned. SDL, Android, Web, or an engine integration can update it without coupling the reusable renderer to any platform layer:

```cpp
material_shaders.set_mouse_position({mouse_x, mouse_y});
material_shaders.clear_mouse_position();
```

## Build the upstream RmlUi samples with bgfx

The `samples/` directory contains an SDL3/bgfx backend overlay for upstream RmlUi samples. This is useful for testing renderer behavior against RmlUi's own sample suite without forking RmlUi or embedding an application-specific runtime.

The sample build needs an upstream RmlUi source checkout. Pass it with `RMLUI_BGFX_RMLUI_SOURCE_DIR` unless your local checkout layout already matches the preset default.

SDL3 is pinned in `vcpkg.json` and uses only its X11 feature on Linux. Audio,
udev, and other optional SDL3 backends are not needed by the sample renderer.
The bgfx dependency itself still uses Wayland EGL on Linux.

```sh
cmake --preset linux-samples \
  -DRMLUI_BGFX_RMLUI_SOURCE_DIR=/path/to/RmlUi
cmake --build --preset samples-all
```

The sample build also includes GPU readbacks for `RendererConfig::preserve_backbuffer`. They clear
the real backbuffer to a sentinel color, render a half-transparent RmlUi document, and verify both
the transparent and opaque regions with the option enabled and disabled on the reference and
optimized render paths. The frame-result readbacks additionally check final-composite and
effect-pass exhaustion, continuation failure retention, and recovery without modifying the
previously successful offscreen texture. On a headless Linux host, run them under Xvfb:

```sh
xvfb-run -a -s "-screen 0 1280x720x24" ctest --preset linux-samples
```

The build creates sample executables under:

```text
build/linux-samples/samples/
```

Examples include:

```text
build/linux-samples/samples/basic/demo/rmlui_bgfx_sample_demo
build/linux-samples/samples/basic/animation/rmlui_bgfx_sample_animation
build/linux-samples/samples/basic/transform/rmlui_bgfx_sample_transform
build/linux-samples/samples/basic/svg/rmlui_bgfx_sample_svg
build/linux-samples/samples/basic/lottie/rmlui_bgfx_sample_lottie
build/linux-samples/samples/invaders/rmlui_bgfx_sample_invaders
build/linux-samples/samples/lua_invaders/rmlui_bgfx_sample_lua_invaders
```

Run samples from the upstream RmlUi source root so their relative asset paths resolve correctly:

```sh
cd /path/to/RmlUi
/path/to/rmlui-bgfx/build/linux-samples/samples/basic/demo/rmlui_bgfx_sample_demo
```

For a quick interactive smoke test, use a timeout. Exit code `124` is expected because the sample remains open until the timeout kills it.

```sh
cd /path/to/RmlUi
timeout 4s /path/to/rmlui-bgfx/build/linux-samples/samples/basic/demo/rmlui_bgfx_sample_demo
```

The `linux-samples` preset builds the sample backend with SDL3 and uses bgfx's OpenGL renderer on Linux. Visual parity should still be checked manually against upstream GL3 samples.
