# khy/ProbeTransfer.h

Instant bounce (ENG-F01, docs/RENDERING_PRINCIPLES.md "Instant bounce"): light probes relit in full every frame from what their rays saw once, instead of tracing the rays again.

- `struct ProbeTransferSettings`: What it can't see: geometry that moves after the build (a door, a knocked-down wall). The engine builds it again once the level has held still (Application), and the live probes stay the mode for levels that change all the time.
- `class ProbeTransfer`: Instant bounce: light probes that react at once when a light changes.
- `static ProbeTransfer build(const LightProbeGrid& grid, const ProbeScene& scene, const ProbeBakeSettings& settings, const ProbeTransferSettings& transfer = {})`: Builds it for a grid, by tracing the probes' rays.
- `void begin(const LightProbeGrid& grid, const ProbeScene& scene, const ProbeBakeSettings& settings, const ProbeTransferSettings& transfer = {})`: The same split over frames (the engine's way: the rays read the physics world, so they run on the main thread): begin(), then buildMore() until it returns true. Until then empty().
- `bool buildMore(const LightProbeGrid& grid, const ProbeScene& scene, size_t probes)`: traces up to `probes` more probes; true once built
- `[[nodiscard]] bool building() const`: begun and not finished
- `float buildProgress() const`: 0..1 through the build (1 when not building).
- `bool empty() const`: True when it has nothing.
- `bool matches(const LightProbeGrid& grid) const`: Whether it was built for this grid's layout (the same box and probes).
- `uint64_t geometry() const`: ProbeScene::geometry it was built in.
- `void update(LightProbeGrid& grid, const ProbeScene& scene)`: Relights every probe of `grid` (which must match()) with the scene's lights and sky as they are now; the bounce light on the patches comes from `grid` as it is (the last update), so each update adds a bounce. Shadow rays go through scene.trace only for lights that moved.
- `size_t patches() const`: Numbers for probes.info() and the docs.
- `size_t links() const`: probe-to-patch links
- `size_t bytes() const`: what it holds in memory
- `size_t lastShadowRays() const`: shadow rays the last update traced
- `bool sunCatchingUp() const`: Whether the sun's shadows are still being tested again after it turned (a slice a frame).
