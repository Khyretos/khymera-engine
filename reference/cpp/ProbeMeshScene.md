# khy/ProbeMeshScene.h

The level's own meshes for the light probe bake (ENG-F15): every triangle of the models placed, each with the colour of its surface (the material's base colour times its texture where the triangle sits, in linear light). Rays bounce off what players see, in their colours: a red carpet bleeds red. Skinned meshes (characters) are left out: they move, and their light would bake where they stood.

- `class ProbeMeshScene`: Instanced: each model's triangles are kept once, in its own space, with its own BVH, and a BVH over the placed copies' boxes leads a ray to them, so 18,000 scattered trees and flowers cost their 100 or so models' triangles, not 100 million (the biomes, ENG-F87). reuse() takes another scene's models, so gathering again after things moved builds only the copies' BVH.
- `void add(const ModelData& model, const glm::mat4& world)`: A copy of `model` placed at `world` (its BVH made once per model; a model with no triangles is left out).
- `void reuse(const ProbeMeshScene& other)`: The models (BVHs and colours) of `other` are used again for the same ModelData.
- `void build()`: The BVH over the copies' boxes; call after the last add, before trace.
- `size_t triangles() const`: Triangles the rays can meet (every copy's), and those stored (each model's once).
- `size_t storedTriangles() const`: (see triangles)
- `size_t instances() const`: copies added
- `ProbeHit trace(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const`: The nearest triangle along the ray: its distance, normal and albedo. Const: any number of threads.
