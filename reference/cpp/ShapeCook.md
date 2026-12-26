# khy/ShapeCook.h

ShapeCook: a model's collision made from its own mesh in one step, with nobody typing a box (G816, SHAPE-2 of the Kontact report; research/contact-theory.md). A crane, a tipper or a digger gets parts that follow its real faces, the same on every device.

- `struct Options`: What cook() is asked for.
- `struct Part`: One collision part.
- `[[nodiscard]] bool box() const`: True when it is a box (else a convex wrap).
- `struct Result`: What cook() made, and how well.
- `[[nodiscard]] Result cook(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const std::vector<std::string>& triangleNames, const Options& options = {})`: Cooks a triangle mesh (three indices a triangle); triangleNames (one per triangle, or empty) names what each came from.
- `[[nodiscard]] Result cookModel(const khy::ModelData& model, const Options& options = {})`: cook() over a loaded model's meshes (skinned ones in their bind pose), in its own space, each triangle named by its mesh.
- `[[nodiscard]] bool attachmentName(const std::string& name)`: True for a name that says attachment: stair, ladder, rail, step, gate, door (any case, anywhere in the name).
- `[[nodiscard]] float outsideBy(const glm::vec3& p, const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const khy::SolidGrid& inside, float floorY = -1e30f)`: How far the real faces (points, indices) are from `p` where `p` is outside them, 0 inside: `inside` is the model's SolidGrid. floorY: the floor a piece built with closeBottom stands on (its lowest point); a point on it under the solid is 0, not the distance to the nearest wall. (Measures a part's surface; exposed for the tests.)
