# khy/AnimeRenderer.h

Draws a VRM avatar the way anime games do (docs/ANIME.md): VRM's MToon materials (lit colour, shade colour, where and how hard light turns to shade, rim light, matcap, emission), pushed towards the gacha look (Genshin Impact, Blue Protocol):

- `class AnimeRenderer`: While a frame may still draw it, destroy it through renderer().retire().
- `struct Look`: The style on top of the avatar's own materials.
- `void build(const VrmAvatar& avatar)`: Makes the drawing from an avatar.
- `void setLook(const Look& look)`: Sets the look.
- `const Look& look() const`: The look.
- `void tintMaterials(const std::string& name, const glm::vec3& tint)`: A material's lit and shade colours multiplied (a hair or eye colour slider): `name` matches materials whose name contains it ("HAIR").
- `void update(const std::vector<std::vector<ModelVertex>>& posed, const glm::mat4& figure, const glm::mat4& head)`: posed: VrmAvatar::pose's output (model space); figure: model -> world; head: the head bone's model-space transform (for the face's sphere).
- `void setVisible(bool visible)`: hidden: draw and drawShadow do nothing
- `bool visible() const`: drawn when built
- `void draw(const RenderContext& ctx)`: Draws the avatar.
- `void drawShadow(const ShadowRenderContext& ctx)`: Draws the avatar into the shadow map.
