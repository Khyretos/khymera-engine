# khy/Smaa.h

Morphological anti-aliasing on top of MSAA (ENG-F05, the SMAA family: Jimenez et al. 2012, after Reshetov's MLAA): one frame, no history, so nothing ghosts. MSAA smooths triangle edges; this also catches what MSAA can't: edges inside a pixel's shading (alpha-tested leaves, thin highlights, a render scale below 1).

- `struct SmaaSettings`: This is the CPU copy and the tests' reference; engine/shaders/smaa_*.comp do the same per pixel (khy::SmaaPass).
- `float smaaLuma(const glm::vec3& light)`: Perceived brightness of scene light (linear, any range): a gentle tone curve, luminance, then a square root for a roughly perceptual scale.
- `glm::vec2 smaaLineArea(int before, int after, float leftEnd, float rightEnd)`: The signed area of the smooth line over one pixel of an edge run: the run is `before` pixels left of this one plus `after` right of it, its ends stand at heights `leftEnd` and `rightEnd` (+0.5: the shape turns towards the far side of the edge, -0.5: towards this side, 0: no turn). Returns (the area on the far side, the area on this side), both >= 0.
- `struct SmaaImage`: An image for the anti-aliasing: its size and a function that gives colours.
- `std::function<glm::vec3(int x, int y)> light`: the scene light at pixel (x, y), y down
- `std::vector<glm::bvec2> smaaEdges(const SmaaImage& image, const SmaaSettings& settings)`: Per pixel: (x = edge with the left neighbour, y = edge with the top neighbour).
- `std::vector<glm::vec4> smaaWeights(int width, int height, const std::vector<glm::bvec2>& edges, const SmaaSettings& settings)`: Per pixel: how much of each neighbour it takes in (x = left, y = top, z = right, w = bottom).
- `std::vector<glm::vec3> smaaBlend(const SmaaImage& image, const std::vector<glm::vec4>& weights)`: The anti-aliased image.
