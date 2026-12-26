# khy/VrmClothes.h

The wardrobe on a VRoid avatar (docs/ANIME.md "Clothes"): the garments of khy::garments() cut from the avatar's own skin, the same cuts the realistic body wears (garmentPiecesOn()), drawn in the toon shader like the rest of the avatar. A skirt, a dress's or a coat's tails are a flared skirt built round the hips (skinned to the hips and thighs, so it follows the legs; the realistic body simulates them as cloth). VRoid's sample avatars wear a top, shoes and, the male, trousers of their own; those are hidden by the garments that take their place, and back when nothing does.

- `struct VrmStock`: VrmStock remembers the avatar as it was loaded, so dressVrm() can be called again with another outfit. One per avatar; start it empty.
- `size_t dressVrm(VrmAvatar& avatar, VrmStock& stock, const std::vector<HumanLook::Worn>& clothes)`: Puts `clothes` on the avatar (replacing whatever dressVrm put on before). The caller rebuilds the avatar's renderer afterwards (AnimeRenderer::build). Returns the number of garment meshes added.
