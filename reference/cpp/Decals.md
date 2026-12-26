# khy/Decals.h

Decals (ENG-F12): scorch marks, splats, cracks, bullet holes, paint and puddles laid onto whatever is there. A decal is a box projected onto the surfaces inside it. Most engines draw decals as boxes into a G-buffer (deferred), or as extra geometry clipped to the meshes they land on. Ours are applied inside the shading of every lit surface: each pixel looks up the decals its cell of the view lists (the same cells as the many lights, ENG-F08) and mixes them into its colour and roughness before it is lit. So a decal is lit, shadowed and reflected like the surface under it, sits right on curved and moving surfaces, keeps MSAA's edges and costs nothing where there are none. Up to kMax at once; the oldest goes when full.

- `struct Decal`: auto id = app.decals().place({ .texture = "scorch", .position = hit.point, .normal = hit.normal, .size = 2.0f }, app.time()); app.decals().remove(id);
- `struct GpuDecal`: A decal as the lit shaders read it (engine/shaders/lighting_ubo.glsl's DecalData, std430).
- `glm::mat4 decalWorldToLocal(const Decal& d)`: The box of a decal: world to -1..1 on each axis, x and y across its face, z along its normal.
- `float decalWeight(const glm::vec3& local, float normalDot)`: How much of a decal shows on a surface at `local` (decalWorldToLocal) facing `normalDot` (the surface normal against the decal's): none outside the box, fading out toward the ends of its depth and on surfaces turned away from it (no stretched smears down walls).
- `float decalFade(const Decal& d, float age)`: Its opacity `age` seconds after it was placed: 1 through its life, then down to 0 over `fade`.
- `const std::vector<std::string>& decalBuiltIns()`: The textures made in code, so decals work with no assets: scorch, splat, crack, hole, puddle, footprint. RGBA8 sRGB, `size` x `size`, alpha the coverage; empty for an unknown name.
- `std::vector<uint8_t> decalTexture(const std::string& name, int size)`: (see decalBuiltIns)
- `class DecalSet`: Every decal placed and not yet gone: khy::Application keeps one (decals()).
- `DecalId place(const Decal& d, float now, uint16_t layer)`: `layer` is the texture's layer in the decal textures (khy::Application finds it).
- `bool remove(DecalId id)`: false when it is not there (gone already)
- `void clear()`: every decal gone
- `void update(float now)`: Drops the ones that have faded out by `now`.
- `size_t count() const`: decals placed and not gone
- `void build(float now, std::vector<GpuDecal>& out, std::vector<glm::vec4>& spheres) const`: The GPU records and, for the cells, each one's bounding sphere (xyz centre, w radius).
