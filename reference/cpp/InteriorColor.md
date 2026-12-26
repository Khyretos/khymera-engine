# khy/InteriorColor.h

Credit: idea only (a product feature, no code taken): the "inner material" of RayFire's fracture tools.

- `struct InteriorFill`: No shader change: crack faces sample the texture at `uv`, a texel in the middle of a uniform patch of the dominant colour (so mipmaps don't bleed neighbouring swatches in), and their vertex colour is `tint`, which turns that texel into `color` exactly.
- `glm::vec3 deeperTone(const glm::vec3& srgb)`: The deeper tone of an sRGB colour (darker, a touch more saturated).
- `InteriorFill interiorFillFromPixels(const uint8_t* rgba, int width, int height, const std::vector<glm::vec2>& uvs, const std::vector<float>& weights = {})`: From RGBA8 pixels (row 0 = v 0, Vulkan/stb convention). `uvs`: where the object samples the texture (e.g. its triangles' UV centroids), `weights`: how much each counts (e.g. triangle area); empty weights = equal. No uvs = the whole texture counts.
- `InteriorFill interiorFillFromTexture(const std::string& path, const std::vector<glm::vec2>& uvs, const std::vector<float>& weights = {})`: Same, from an image file. Decoded images are cached (shrunk to at most 256 px) so breaking a second prop with the same atlas costs only the sampling. Invalid result if the file can't be read.
