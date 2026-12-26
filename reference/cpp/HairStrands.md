# khy/HairStrands.h

The drawn hairs: hairsPerGuide around every guide, each following its guide, leaning towards a neighbouring one and offset from it, so they fill the gaps between guides. khy::HairRenderer draws them on the GPU (only the guides are uploaded); ribbons() builds the same hairs on the CPU as camera-facing ribbons (Vertex: position, colour, normal = the hair's direction, uv = (side -1..1, root 0..tip 1)) for tests, export or a renderer of your own.

- `class HairStrands`: The drawn hairs: hairsPerGuide around every guide, each following its guide, leaning towards a neighbouring one and offset from it, so they fill the gaps between guides. khy::HairRenderer draws them on the GPU (only the guides are uploaded); ribbons() builds the same hairs on the CPU as camera-facing ribbons (Vertex: position, colour, normal = the hair's direction, uv = (side -1..1, root 0..tip 1)) for tests, export or a renderer of your own.
- `struct Hair`: One drawn hair.
- `void build(const HairDesc& desc)`: Builds the drawn hairs around the guides.
- `void ribbons(const std::vector<glm::vec3>& guides, const glm::mat4& head, const glm::vec3& camera, float pixel, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices)`: guides: RigidWorld::hairPositions. head: the head's world matrix now. pixel: the size of a pixel one metre from the camera (2 tan(fov/2) / height).
- `void frames(const std::vector<glm::vec3>& guides, const glm::mat4& head, std::vector<glm::vec4>& out) const`: What the coils need of the guides now, one per guide vertex: xyz = a direction across the strand, carried along it from the root (the coils turn about it), w = how stretched the strand is there (1 = its rest length). HairRenderer uploads it after the points.
- `static glm::vec3 coilOffset(const HairStyle& style, const Hair& hair, float s, const glm::vec3& t, const glm::vec4& frame, glm::vec3* change = nullptr)`: A coil around a hair's centre line at s (0 root .. 1 tip), or its place in a plait: the offset from the line and how the offset changes along s. t = the line's direction, frame = frames() at that point of its guide.
- `static glm::vec3 plaitOffset(int strands, float width, float turns, float phase, const glm::vec2& rope, float s, glm::vec3* change = nullptr)`: A plait's offset across its line (x, y: along the frame's normal and binormal; z = 0) and its change along s: engine/shaders/hair_common.glsl's plaitOffset. strands 1..3, width = HairStyle::plaitRadius.
- `glm::vec4 headSphere(const glm::mat4& head) const`: The head as a sphere now (xyz = centre, w = radius; 0 = none): drawn hairs are kept out of it (HairDesc::headCenter, headRadius). Where two guides a hair blends between go round the head on either side, the blend would cut through it.
- `static glm::vec3 keepOffHead(const glm::vec3& p, const glm::vec4& sphere, float lift, float length, float s)`: Where a drawn hair's point at s (0 root .. 1 tip) may be at the nearest: the head sphere's radius plus `lift`, reached a little way past the root (engine/shaders/hair_common.glsl's keepOffHead mirrors it).
- `static float coilUnwind(float stretch, float pulled, float hold)`: Unwinding of a coil pulled `pulled` x its rest length (1 / (1 - shrinkage) = straight), never below `hold` (HairStyle::coilHold).
- `void setVolume(float volume)`: 0..1 (HairStyle::volume; HairRenderer::setVolume): the drawn hairs rise further off the scalp (up to 3 cm more, a fifth of the hair's length at most) and fan out from their guides towards the tips.
- `float volume() const`: (see setVolume)
- `float drawnClump() const`: What the drawn hairs use now: the clump (below zero, tips fan out) and the lift off the scalp (m), from the style and the volume.
- `float drawnLift() const`: (see drawnClump)
- `float guideLength(size_t guide) const`: A guide's length at rest (m).
- `size_t hairs() const`: drawn hairs build() made
- `size_t guides() const`: guide strands
- `const std::vector<Hair>& list() const`: the drawn hairs
- `int pointsPerHair() const`: the follicle to the tip
- `int strandVertices() const`: per guide in RigidWorld::hairPositions
- `const HairStyle& style() const`: the description's style
