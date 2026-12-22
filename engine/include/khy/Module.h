#pragma once

// khy::Module: the base of every engine and game system. The Application calls init, update, render and the event and input
// hooks on each module in the order they were added.

#include "khy/InputEvent.h"
#include "khy/LoadingTips.h"
#include "khy/rhi/CommandList.h"
#include "khy/rhi/GraphicsPipeline.h"

#include <glm/glm.hpp>
#include <typeindex>
#include <vector>

namespace khy {

class Application;
namespace editor {
// One row of the editor's Inspector (khy/EditorProps.h); a module adds its own with Module::editorProps.
struct Prop;
}

// Per-frame CPU-side timing handed to Module::update(). Use this for
// anything that's fine drifting with frame rate: camera easing, UI
// animation, polling a socket for new packets.
struct UpdateContext {
    float dt;         // seconds since last frame (variable)
    float totalTime;  // seconds since Application started
    // How far this frame is between the last fixed tick and the next one
    // (0..1). Physics moves in fixed ticks; a screen faster than the tick
    // rate shows things at the same place for two frames, then a jump (a
    // double image on a moving object). Draw them between their last two
    // ticks by this much: RigidWorld::characterDrawPosition.
    float alpha = 1.0f;
};

// Fixed-rate timing handed to Module::fixedUpdate(). Runs at a constant
// tick rate (60 Hz by default) regardless of render frame rate — use this
// for anything that needs to be deterministic or tick-addressable:
// physics integration, animation state machines, and anything a
// NetworkModule might need to reconcile against a specific simulation
// step. tickIndex is the same number on every peer running the same
// inputs from the same seed, which is what makes "replicate a seed and a
// trigger tick instead of the resulting geometry" (see DestructionModule)
// actually work.
//
// Everything a tick may depend on comes in here (docs/DETERMINISM.md): the
// step, the tick number, simulated time and this tick's seed. Read no clock
// and take no randomness from anywhere else, and the same inputs replay the
// same run.
struct FixedUpdateContext {
    float fixedDt;      // constant, e.g. 1/60
    uint64_t tickIndex; // monotonically increasing simulation tick
    // Simulated seconds up to the end of this tick: the sum of every tick's
    // step (time scale included). Use it, not a clock, for "how long ago".
    double simTime = 0.0;
    // This tick's random seed, from the session seed and tickIndex alone:
    // khy::Rng rng(ctx.tickSeed) gives the same numbers on a replay, however
    // many other systems drew numbers before. Two systems that both need one
    // should make their own: khy::deriveSeed(ctx.tickSeed, "sparks").
    uint64_t tickSeed = 0;
    // The frame's real time in seconds since start, as the frame loop got it.
    // Recorded and played back by replays and the test harness, so it repeats
    // there, but differs between two live runs. For display only.
    double wallTime = 0.0;
};

// Per-frame GPU-side context handed to Module::render()/Module::onCompute().
// Everything a module needs to draw is here — it should never need to reach
// back into Application/Renderer internals to get a camera matrix.
// Split screen / picture-in-picture: at most this many views per frame
// (Application::views()).
constexpr uint32_t kMaxViews = 4;

// What a module gets when it draws: the command buffer and the frame.
// What a module records GPU compute work with, in Module::onCompute (between frames' render passes). A game hands it on to
// the engine objects that record compute (khy::HairRenderer::compute); it never uses the handle itself.
struct ComputeContext {
    rhi::CommandList* list = nullptr; // never null in onCompute()
};

// What a module's render() gets: the frame's command buffer and its sizes.
struct RenderContext {
    // The same pass through the RHI (docs/plans/rhi.md): draw with this and the
    // module draws on every backend. Never null in render() and renderTranslucent().
    rhi::CommandList* list = nullptr;
    glm::mat4 view;
    glm::mat4 proj;      // already has the Vulkan Y-flip applied
    glm::vec3 cameraPos;
    float aspectRatio;
    rhi::RenderPassRef pass{}; // the pass being drawn in (Application::scenePass() or an offscreen one)
    // Set 0, binding 0 in every lit pipeline — see khy::LightingBuffer.
    // Threaded through here rather than requiring every module to
    // separately cache an Application* just to reach
    // app.lightingBuffer(), matching how view/proj/cameraPos already
    // flow through this same struct instead of a lookup.
    rhi::BindGroup lightingGroup{};
    // Set 1, binding 0 — the shadow map sampler (see khy::ShadowMap).
    // Every pipeline sharing cube.frag needs a compatible set 1 bound
    // at draw time, whether or not that specific module's own geometry
    // casts a shadow itself, because the fragment shader unconditionally
    // declares that binding. Same "thread it through the context, don't
    // make every module look it up" reasoning as lightingDescriptorSet
    // above.
    rhi::BindGroup shadowMapGroup{};
    // Set 2, binding 0 — the material's own albedo texture (see
    // khy::Texture, khy::Application's own default white texture, and
    // this struct's own comment above on lightingDescriptorSet for the
    // "thread it through the context" reasoning, which applies
    // identically here). Defaults to Application's own white texture's
    // descriptor set; a module with a real texture of its own (see
    // CubeModule) binds that instead, ignoring this field entirely.
    rhi::BindGroup defaultMaterialGroup{};
    // Which of Renderer::kMaxFramesInFlight slots this frame uses — see
    // Renderer::currentFrameIndex() for when per-frame copies are needed.
    uint32_t frameIndex = 0;
    // Split screen: render() runs once per view, each with its own
    // camera, into its own part of the image (viewport and scissor
    // already set). A module that writes per-frame GPU data in render()
    // which depends on the camera (culled instance lists, camera-facing
    // quads) keeps one copy per view, indexed by viewIndex, or the
    // last view's data would be what every view draws.
    uint32_t viewIndex = 0;
    uint32_t viewCount = 1;
    // In renderTranslucent(): this frame's scene drawn so far is readable
    // (khy::LightingBuffer binding 6), so see-through surfaces refract it
    // (DynamicMeshRenderer::drawTranslucent; ENG-F02 part 4).
    bool refraction = false;
    // With refraction and `reflections = khy / classic`: set 3 of the
    // refracting pass, the frame's ray scene (Application::refractionRayLayout()).
    rhi::BindGroup refractionRays{};

    // Sets 0, 1 and 2 as the RHI's bind groups (docs/plans/rhi.md R1i): a module
    // that draws through `list` binds these and names no Vulkan type.
    rhi::BindGroup lighting() const { return lightingGroup; }
    rhi::BindGroup shadowMap() const { return shadowMapGroup; } // set 1: the shadow map
    rhi::BindGroup defaultMaterialTexture() const { return defaultMaterialGroup; } // set 2: the plain white texture
};

// Passed to Module::renderShadow() — a real, separate, depth-only pass
// (see khy::ShadowMap) that runs once per frame before the main
// RenderContext-based pass above. Deliberately its own small struct
// rather than reusing RenderContext: a shadow pass has no color
// attachment, no camera view/proj (it uses the light's own
// view-projection instead), and no lighting descriptor set to bind —
// reusing RenderContext here would mean most of its fields are
// meaningless in this context, which is worse than a second, honestly
// minimal struct.
struct ShadowRenderContext {
    rhi::CommandList* list = nullptr; // what to draw with (RenderContext::list)
    rhi::RenderPassRef pass{};        // the shadow map's pass (Application::shadowPass())
    glm::mat4 lightViewProj;
    uint32_t frameIndex = 0; // same as RenderContext::frameIndex
    // The shadow pass is drawn once per view and per cascade (4 cascades
    // per view, nearest first), each into its own tile of the map:
    // tile = viewIndex * ShadowMap::kCascades + cascade. Per-frame work
    // belongs with tile 0, and anything written for the GPU per call needs
    // its own buffer per tile (ShadowMap::kCascades per view, then the point-light faces).
    uint32_t viewIndex = 0;
    uint32_t cascade = 0; // which of the view's ShadowMap::kCascades slices, 0 = nearest the camera
    uint32_t tile = 0;    // viewIndex * ShadowMap::kCascades + cascade: 0 is the first call of the frame
    // Point-light shadows: the light being drawn (its index in Lighting::lights), or -1 for the key
    // light's cascades. Its six faces come after every view's cascades: tile = kMaxViews *
    // ShadowMap::kCascades + slot * ShadowMap::kPointFaces + face (slot: Lighting::pointShadowSlots),
    // with viewIndex and cascade 0.
    int pointLight = -1;
};

// Handed to Module::prepass(): every drawn frame, after the shadow pass
// and before the main render pass — for modules that render into their
// own offscreen targets (screen-space effects like smooth liquid
// surfaces) and consume the result in render().
struct PrepassContext {
    rhi::CommandList* list = nullptr; // outside any pass: a module opens its own
    glm::mat4 view;
    glm::mat4 proj;       // Vulkan Y-flip applied
    glm::vec3 cameraPos;
    struct { uint32_t width = 0, height = 0; } extent; // main framebuffer size in pixels
    rhi::BindGroup lightingGroup{};
    uint32_t frameIndex = 0;
    // True while a full-screen opaque UI hides the 3D view
    // (Application::setSceneCovered): skip work that only feeds render().
    // Offscreen work the UI itself needs (thumbnails) still runs.
    bool sceneCovered = false;
};

// A dependency one module declares on another, by concrete type. Declaring
// a dependency changes two things: (1) init() order — dependencies are
// always init()'d before the modules that depend on them; (2) whether
// Application::run() refuses to start. required=true means "don't run
// without this"; required=false just documents an ordering preference —
// the module is expected to check Application::getModule<T>() itself at
// runtime and behave correctly if it comes back null.
//
// This is for *hard*, named dependencies ("physics must init before
// gameplay reads its results"). For *soft*, optional cross-talk between
// modules that may or may not both be present — the networking/destruction
// case — use a capability interface (khy/Capabilities.h) and
// Application::findCapability<T>() instead. Don't declare a
// ModuleDependency just so you can call findCapability() later; only
// declare one if init order or presence genuinely matters.
struct ModuleDependency {
    std::type_index type;
    bool required = true;
    const char* reason = "";
};

// The plug-in boundary for everything that isn't core frame plumbing:
// gameplay, a grid, particles, a destruction sim, a networking client...
// Each is a Module. Application owns a list of them and drives their
// lifecycle. See docs/HISTORY.md's "Adding a module" and "Cross-module
// communication" sections for worked examples.
//
// A module that doesn't render anything (e.g. a NetworkModule that just
// ships/receives packets) simply doesn't override render()/compute() —
// the defaults are no-ops, so partial implementations are the norm, not
// something you need to work around.
class Module {
public:
    virtual ~Module() = default;

    // Short identifier, shown in engine logs and the module-list UI.
    virtual const char* name() const = 0;

    // Modules this one needs to exist (or would like to exist) before it.
    // Application resolves init() order from this graph and throws if a
    // required dependency is missing or a cycle exists. Default: no
    // dependencies — most modules, especially standalone ones like a
    // NetworkModule that only cares about capabilities, don't need this.
    virtual std::vector<ModuleDependency> dependencies() const { return {}; }

    // Called once, after the Renderer (and therefore the Vulkan device and
    // render pass) exists — this is where you create pipelines, buffers,
    // and any other GPU resources this module owns. Called in dependency
    // order (dependencies first).
    // The GL tier (KHY_RENDERER=gl, Application::glTier()): a module that
    // runs there says so; the others are left out of the game, with a line in
    // the log, because they make Vulkan objects or record Vulkan commands.
    virtual bool drawsOnGlTier() const { return false; }
    // What a game goes without when this module is left out on the GL tier, said in the log's
    // "GL tier: left out" line beside its name (task 205; "" says only that it needs Vulkan).
    virtual const char* glTierLoss() const { return ""; }
    // Called once at start, in Application's init order: work that needs other modules goes in afterInit.
    virtual void init(Application& /*app*/) {}
    // Called once when an error in this module switched it off for the rest of the run: nothing else of it is called any
    // more, shutdown() neither. What would be lost with it is kept here, and what it holds on to is let go. Default: nothing.
    virtual void switchedOff() {}
    // Called once after every module's init(), in the same order: work that
    // needs all the other modules ready. ScriptModule runs the game's scripts
    // here, so every Lua function a module adds in its init() (player.*,
    // view.*, order.*) is there when a script's first line runs.
    virtual void afterInit(Application& /*app*/) {}
    // The load screen's tips this module brings (khy/LoadingTips.h): true when it filled `out`. Asked before any
    // init(), so it reads what it needs itself (ScriptModule: the game's game.json "loading").
    virtual bool loadingTips(LoadingTips& /*out*/) const { return false; }
    // The editor's Inspector rows for this module when it is picked in the Modules list, after its Name, Starts and
    // Needs (G876: the shared player's tuning in sections Player, Walk, First person and Low spaces). Each row's set
    // is how a change reaches the module; the Inspector gives it undo. Default: none.
    virtual void editorProps(std::vector<editor::Prop>& /*out*/) {}

    // Every frame, right after that frame's events and before anything
    // else, paused or not (input: InputModule polls devices and evaluates
    // bindings here, so menus keep working while the game is paused).
    virtual void frameStart(const UpdateContext& /*ctx*/) {}
    // Every frame after rendering (InputModule clears per-frame deltas).
    virtual void frameEnd() {}

    // Called at a fixed tick rate (see FixedUpdateContext) — deterministic
    // simulation goes here, not in update().
    virtual void fixedUpdate(const FixedUpdateContext& /*ctx*/) {}

    // A hash of this module's simulation state after a tick, or 0 to take no
    // part. Replays record it every Replay::kStateCheckTicks ticks and check
    // it on playback, so a run that drifts names the tick and the module
    // (docs/DETERMINISM.md "Session tapes"). Hash what the simulation keeps
    // (positions, velocities, health), bit for bit (khy::hash64), in a fixed
    // order; nothing that only rendering uses.
    virtual uint64_t stateHash() const { return 0; }

    // Called once per frame, before any rendering, at the variable render
    // frame rate. CPU-side work that's fine drifting with frame rate.
    virtual void update(const UpdateContext& /*ctx*/) {}

    // Called once per frame, before the render pass begins. This is the
    // only place it's legal to record compute dispatches or the barriers
    // that follow them (e.g. ParticleModule's simulation step): GPUs don't
    // allow compute work inside a graphics render pass. Record through
    // ctx.list (khy/rhi/CommandList.h), or hand ctx to the engine object
    // that records it (khy::HairRenderer::compute).
    virtual void onCompute(const ComputeContext& /*ctx*/) {}

    // Called every drawn frame, paused or not, after compute() and before
    // the shadow pass, outside any render pass: GPU work whose result each
    // frame slot needs even while the game is paused (ModelModule's GPU
    // skinning writes the vertices every draw pass of this slot reads).
    virtual void computeEveryFrame(const ComputeContext& /*ctx*/) {}

    // What the player did, in the engine's own terms (khy/InputEvent.h): key, mouse, pad, touch, quit. Called for every event,
    // before update()/fixedUpdate() of that frame, module by module in init order (UiModule hands them to the UI library).
    virtual void onInput(const InputEvent& /*event*/) {}
    // True for a module of the editor's own (not the game's): it still hears keys, mouse, pads and touches while the editor
    // edits and the game hears none of them (Application::setGameInputBlocked, G142). The game's modules leave it false.
    virtual bool hearsInputWhileEditing() const { return false; }

    // The editor's Play (Play, F5, F2) gave the game the whole window: a mouse-look game takes the mouse here, so the
    // camera follows it without a click first. Not called while a menu is up.
    virtual void playStarted() {}

    // Whether Application calls this module's renderUi(). Lets a game
    // hide engine debug panels it doesn't want on screen (the sandbox
    // keeps Physics/Camera/Stats behind one toggle) without every module
    // growing its own "show panel" flag.
    void setUiVisible(bool visible) { m_uiVisible = visible; }
    bool uiVisible() const { return m_uiVisible; } // as setUiVisible left it

    // Called every drawn frame (paused or not) between the shadow pass and
    // the main render pass, outside any render pass: record your own
    // offscreen passes/compute here. Default no-op.
    virtual void prepass(const PrepassContext& /*ctx*/) {}

    // Called once per frame, with the render pass already active. Bind a
    // pipeline, push constants, and issue draw calls here.
    virtual void render(const RenderContext& /*ctx*/) {}

    // Called once per view after every module's render(): see-through
    // surfaces (glass, water, jelly; DynamicMeshRenderer::drawTranslucent)
    // go here so every opaque thing behind them is already drawn, whichever
    // module drew it. Default no-op.
    virtual void renderTranslucent(const RenderContext& /*ctx*/) {}

    // Called once per frame after every render(), at the window's full
    // resolution, over the finished 3D image: HUDs and menus go here so
    // they stay sharp when the render scale (resource governor) draws
    // the 3D part smaller. Same pipelines work: the pass is compatible
    // with render()'s. Depth starts cleared.
    virtual void renderOverlay(const RenderContext& /*ctx*/) {}
    // True for a module whose renderOverlay must draw after every other module's (the game's UI): a 2D layer or a HUD of another module that
    // happens to come later in the module list must not cover it. Default false.
    virtual bool overlayLast() const { return false; }
    // The GL tier only: over the tone-mapped 8-bit picture, before the
    // window's UI (renderOverlay there draws with the UI's own GL renderers).
    // What draws in renderOverlay with the RHI on Vulkan draws here on GL.
    virtual void renderOverDisplay(const RenderContext& /*ctx*/) {}

    // Called before render() every frame (once per view in split screen): a real, separate,
    // depth-only pass (see ShadowRenderContext's own comment, and
    // khy::ShadowMap). Default no-op: most modules don't cast shadows
    // and shouldn't need to think about this at all. Override only for
    // geometry that should actually appear in the shadow map — see
    // CubeModule for the first real example. Binding/drawing here
    // should mirror render()'s own geometry as closely as makes sense,
    // but through a much simpler pipeline (see shadow.vert/frag): no
    // lighting, no textures, no descriptor sets at all, just position
    // transformed into light space.
    virtual void renderShadow(const ShadowRenderContext& /*ctx*/) {}

    // Called once per frame, before the render pass begins, to build any
    // ImGui:: panels this module wants on screen (stats, debug toggles...).
    virtual void renderUi() {}
    // True when renderUi() is the players' UI rather than developer panels
    // (UiModule: RmlUi's menus and HUDs are laid out there). Shipping
    // builds (KHY_SHIPPING) call renderUi() only on these.
    virtual bool playerUi() const { return false; }
    // Like renderUi(), but also while the module's panel is hidden
    // (setUiVisible(false)): for things a developer asked to see over the
    // picture with the panels away (screenshots). Dev builds only.
    virtual void renderUiOverlay() {}

    // Called once, before the Renderer (and Vulkan device) is torn down.
    // Destroy GPU resources here rather than relying on your destructor
    // running at the right time relative to device teardown. Called in
    // reverse dependency order (dependents shut down before what they
    // depend on).
    virtual void shutdown() {}
private:
    bool m_uiVisible = true;
};

} // namespace khy
