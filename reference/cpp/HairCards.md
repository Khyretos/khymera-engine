# khy/HairCards.h

The groom a bake reads (khy/HairStrands.h); only taken by reference here, so Application.h stays light.

- `struct HairDrawLod`: G895: hair's levels of detail past the strands, the chain shipped games use: every strand close up, hair cards further away (one textured ribbon along each simulated guide, so the cards still move with the hair), and far off a solid shell (the same cards drawn from the bake's coarsest levels, wider, with no gaps between strands). The cards' texture is baked from the groom itself (bakeHairCards), so a card looks like the hairs it stands for. HairRenderer draws the chain (HairRenderer::setDrawLod); docs/HAIR.md "Far away: cards and a shell".
- `struct HairLodMix`: How much of each level is drawn at one size.
- `HairLodMix hairLodMix(const HairDrawLod& lod, float pixels)`: The mix at `pixels`, the hair's height on screen. Strands only when lod is off.
- `struct HairCardBake`: What the bake makes of a groom: per card a texture `width` texels across the card by `height` from root to tip, for `variants` guides side by side (each card uses one of them).
- `struct HairCardTextures`: The baked cards (bakeHairCards). Both images are RGBA8, `variants` tiles side by side (width x variants by height), with every mip level after the full one, each half as wide and tall (`levels` of them in all).
- `float hairGuideSpacing(const std::vector<glm::vec3>& restGuides, int strandVertices)`: The guides' mean spacing on the scalp (m): each root's distance to its nearest neighbour, averaged. restGuides as hairRestPose gives them, strandVertices points each (HairStrands::strandVertices).
- `HairCardTextures bakeHairCards(HairStrands& strands, const std::vector<glm::vec3>& restGuides, const glm::mat4& head, const HairCardBake& bake, float cardWidth)`: Bakes a groom into card textures on the CPU, once when the style is built: for each variant one guide's drawn hairs (HairStrands::ribbons' centre lines at the rest pose `head`) are laid flat into a card along that guide, across = the guide's way x out of the head (as hair_card.vert turns the cards). cardWidth: m across a card.
- `size_t hairCardGuide(size_t variant, size_t variants, size_t guides)`: The guide a card variant was baked from: guides spread over the head, variant by variant.
