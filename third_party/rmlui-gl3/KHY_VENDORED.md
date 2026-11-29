# RmlUi GL3 renderer in khy

From https://github.com/mikke89/RmlUi, release 6.3: `Backends/RmlUi_Renderer_GL3.h`,
`RmlUi_Renderer_GL3.cpp` and `RmlUi_Include_GL3.h` (glad). MIT (LICENSE.txt).

The game UI's renderer on the GL tier (docs/plans/rhi.md R2; khy/GlFrame.h).
The Vulkan tier keeps khy's own RmlVulkanRenderInterface.

Changed for khy (each change marked `KHY:` in the source):

- One build for desktop GL 3.3 and GLES 3. Upstream picks GLES only by
  platform macros (Emscripten, Android); khy runs GLES on the desktop too
  (KHY_RENDERER=gles), so the choice is made at run time:
  - `RmlGL3::Initialize(message, get_proc, es)` loads the functions through
    the context's own loader (SDL_GL_GetProcAddress, EGL or GLX) instead of
    glad's library loader.
  - On GLES each shader's `#version 330` line becomes `#version 300 es` with
    high precision.
  - Clamp-to-border and the border colour, and `GL_FRAMEBUFFER_SRGB`, are
    left out on GLES.
- `RmlGL3::Shutdown()` does nothing (no library was loaded).

Built as `khy_rmlui_gl3`; the engine uses it in UiModule on the GL tier.
