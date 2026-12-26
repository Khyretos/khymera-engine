# khy/FluidSurface.h

Draws a particle liquid as one smooth surface instead of a pile of balls: screen-space fluid rendering (van der Laan, Green & Sainz, "Screen Space Fluid Rendering with Curvature Flow", 2009 — the approach behind NVIDIA Flex's liquids and many game fluids).

- `class FluidSurfaceRenderer`: Cost: one small offscreen pass (two for clear water) + 2 blur dispatches per iteration at screen resolution (render at half resolution is the obvious knob for min-spec — see docs/OPTIMIZATION.md backlog). Targets are recreated when the window size changes.
- `struct Particle`: Uploaded as it is, one instance a particle (engine/shaders/fluid_particle.vert reads this layout).
- `enum class Filter : uint8_t`: How the depth is smoothed (engine/shaders/fluid_blur.comp). Bilateral:   neighbours count less the more their depth differs; a bump as high as depthFalloff survives (lumpy, gel-like). NarrowRange: Truong & Yuksel 2018: neighbours within depthFalloff count fully, ones behind it are dropped, ones in front clamped. Flat water comes out flat, edges stay sharp.
- `struct Settings`: How the surface is made and how it looks.
- `Settings& settings()`: The settings, to change.
- `void prepass(const PrepassContext& ctx, const std::vector<Particle>& particles, size_t depthCount = SIZE_MAX)`: Call from Module::prepass(), then draw() from Module::render(). Only the first `depthCount` particles are drawn into the depth and colour target; the rest only add to how much water a pixel looks through (clear water). A caller that knows which particles are buried inside the water, where no ray from outside can reach them, puts them last and passes how many come before them: the same picture for less drawing (PF2). Default: every particle.
- `void draw(const RenderContext& ctx)`: Opaque liquid (lava, molten metal): lays the prepass's surface over the frame (one view only; clear water draws in drawWater instead).
- `void drawWater(const RenderContext& ctx)`: Clear water: call from Module::renderTranslucent() (after every opaque thing, so what's behind it can show through).
- `struct Seen`: What the editor shows of the last prepass (developer builds, task 158, khy/EditorWatch.h): how many particles, the box round them, the editor's frame tick. The settings above are what it edits.
- `const Seen& seen() const`: How much was drawn.
