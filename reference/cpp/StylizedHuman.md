# khy/StylizedHuman.h

The cel-shaded look for a slider-made person (docs/CHARACTER_CREATOR_PLAN.md, section 3): the same body, bones, clothes and hair that CharacterCreatorModule::bakeSkinned() gives a game, described as a VRM avatar with toon materials, so khy::AnimeRenderer draws it the way it draws a VRoid avatar (hard two-tone light, outlines, the face lit as one shape, rim light). Sliders keep working: the bake is reshaped and this is run again, or the avatar's vertices are replaced.

- `struct ToonStyle`: Pure CPU, unit-tested in tests/test_stylized_human.cpp.
- `glm::vec3 toonShadeColour(const glm::vec3& lit, float warmth)`: The shade colour for a lit colour, both sRGB 0..1.
- `bool isFaceBone(const std::string& boneName)`: Whether a MakeHuman bone name belongs to the face (head, jaw, eyes, mouth ring, cheeks, brows, tongue), not the neck or body.
- `VrmAvatar toonAvatar(const ModelData& person, const ToonStyle& style = {})`: A toon avatar from a baked, skinned person. A model without a skeleton is toon-shaded whole (nothing is split). Never throws.
