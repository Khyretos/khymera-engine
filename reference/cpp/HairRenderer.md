# khy/HairRenderer.h

Draws a head of hair on the GPU (docs/HAIR.md): each frame only the simulated guide strands are uploaded (RigidWorld::hairPositions, a few kilobytes); a compute pass (engine/shaders/hair_points.comp) builds every drawn hair's points around them once, and the vertex shaders (hair.vert, hair_shadow.vert) make each a camera-facing ribbon. hair.frag shades it as a round fibre with two highlights. It casts shadows too.

- `class HairRenderer`: The GL tier has no compute shaders and no storage buffers (G820): there draw() builds the same hairs on the CPU (HairStrands::ribbons) from the guides update() was given, and draws them as a lit mesh (DynamicMeshRenderer), lit as a ribbon rather than a round fibre; no hair shadows there.
- `void build(const HairDesc& desc)`: Makes the hair from its description.
- `void update(const std::vector<glm::vec3>& guides, const glm::mat4& head)`: Updates the guide strands and the head's place.
- `void compute(rhi::CommandList& list)`: Builds the hairs' points for this frame (before any render pass: Module::onCompute). Nothing is drawn until it has run once.
- `void compute(const ComputeContext& ctx)`: The same, for a game's Module::onCompute.
- `void setDetail(float detail)`: At most this share of the hairs drawn (0.05 .. 1, default 1), each wider so the hair stays as full: for slower GPUs and phones. Far away heads draw fewer by themselves (level of detail).
- `float detail() const`: (see setDetail)
- `void setVolume(float volume)`: 0..1 (HairStyle::volume, set with RigidWorld::setHairVolume): the drawn hairs rise off the scalp and fan out from their guides towards the tips, up to twice as wide, so the hair looks fuller (the guides are pushed apart too). HairStrands::setVolume.
- `float volume() const`: (see setVolume)
- `void draw(const RenderContext& ctx)`: Draws the hairs compute() built (nothing before it has run); fewer far away (level of detail).
- `void drawShadow(const ShadowRenderContext& ctx, const glm::vec3& towardsLight)`: Draws them into a shadow map: per sun cascade only when worth it (shadowWorthDrawing), with shadowLod.
- `static bool shadowWorthDrawing(const glm::mat4& lightViewProj, uint32_t tileResolution, const glm::vec3& centre, float radius)`: PF6: whether hair inside this sphere is worth drawing into a sun shadow tile (lightViewProj, an orthographic cascade of tileResolution texels): false when the light can't see it, or when it spans fewer than kMinShadowTexels texels there (the head's own mesh already casts that blob). drawShadow uses it per cascade, so far cascades usually skip hair.
- `struct ShadowLodInput`: PF6 hair shadow LOD: what drawShadow draws into one sun cascade. Strand ribbons narrower than a shadow texel only cast where they happen to cover a texel's centre, so k of them, w texels wide, darken k * w of the texels they cross on average: every k-th strand drawn k times wider darkens the same share (coverage kept). Where the hairs overlap more than ShadowLodTarget's density, more of them add nothing to a depth-only map: every k-th strand is dropped (TressFX's shadow LOD share, chosen per cascade). Along a strand, segments shorter than a texel are joined (every n-th point; coils and plaits keep their width).
- `struct ShadowLod`: shadowLod's answer for one cascade.
- `static ShadowLod shadowLod(const ShadowLodInput& in, int detail)`: Graphics setting hairShadowDetail (Application::hairShadowDetail): 0 Full (every strand and point, as before PF6), 1 Balanced, 2 Fast (half the density, segments two texels long; the default).
- `uint64_t shadowStrandsDrawn() const`: Strands drawShadow() put into shadow tiles since the last reset (tests, the PF6 sheet).
- `uint32_t shadowTilesDrawn() const`: Shadow tiles drawShadow() drew and skipped since the last reset (tests, the PF6 sheet).
- `uint32_t shadowTilesSkipped() const`: (see shadowTilesDrawn)
- `void setDrawLod(const HairDrawLod& lod)`: G895: the level-of-detail chain past the strands (khy/HairCards.h): cards, then a solid shell, as the hair gets small on screen. On by default; HairDrawLod::enabled false (or KHY_HAIR_CARDS=0) draws strands at every size (as before). Changing enabled or the card width bakes the cards again. Until called, the renderer follows the app's Application::hairDrawLod (the editor's "Far away (all hair)"); once called, this head keeps its own.
- `void useAppDrawLod()`: Follow the app's Application::hairDrawLod again (undoes setDrawLod).
- `const HairDrawLod& drawLod() const`: The chain's settings now.
- `const HairLodMix& lodMix() const`: What the last draw() drew of each level (strands' width share, cards, shell).
- `void setCardBake(const HairCardBake& bake)`: The cards' bake (texture size, variants): bakes them again.
- `const HairCardBake& cardBake() const`: The cards' bake settings.
- `const HairCardTextures& cards() const`: The last bake (tests, the editor's numbers): sizes, covered texels, the card width.
- `float screenHeight() const`: The hair's height on screen (px) at the last draw(): what the chain goes by.
- `size_t hairs() const`: every hair the description makes
- `size_t drawnHairs() const`: Hairs the last draw() drew: fewer than hairs() when the head is small on screen (level of detail, docs/HAIR.md).
- `const HairStrands& strands() const`: the hairs' CPU side
- `static void glRibbonLook(std::vector<Vertex>& vertices, const glm::vec3& camera)`: The GL tier (G820): HairStrands::ribbons() vertices (normal = the hair's direction, uv = side -1..1, root 0..tip 1) made ready for the lit mesh shader, which wants a surface normal and reads uv as glow: the normal turns across the ribbon as a round fibre's would (hair.frag), faces `camera`, the roots darker as hair.frag's occlusion makes them (colours are sRGB), the uv cleared.
