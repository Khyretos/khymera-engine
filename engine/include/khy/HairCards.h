#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// The groom a bake reads (khy/HairStrands.h); only taken by reference here, so Application.h stays light.
class HairStrands;

// G895: hair's levels of detail past the strands, the chain shipped games use: every strand close up, hair cards
// further away (one textured ribbon along each simulated guide, so the cards still move with the hair), and far off
// a solid shell (the same cards drawn from the bake's coarsest levels, wider, with no gaps between strands). The
// cards' texture is baked from the groom itself (bakeHairCards), so a card looks like the hairs it stands for.
// HairRenderer draws the chain (HairRenderer::setDrawLod); docs/HAIR.md "Far away: cards and a shell".
struct HairDrawLod {
    // false: strands at every size (as before G895).
    bool enabled = true;
    // Px: once the hair is shorter than this on screen, cards come in and the strands go.
    float cardsBelow = 120.0f;
    // Px: once shorter than this, the cards turn into the solid shell.
    float shellBelow = 24.0f;
    // The share of each of those heights over which two levels cross-fade (0.3: from 120 px the cards come in, by
    // 102 px they are all there and the strands start to thin, by 84 px the strands are gone). No pop and no dither:
    // the cards' coverage grows, then the strands get thinner.
    float fade = 0.3f;
    // A card's width as a share of the guides' spacing on the scalp (2: each card overlaps the ones beside it).
    float cardWidth = 2.0f;
    // The coverage (0..1) a card's texel needs to be drawn: lower is fuller, higher shows more gaps.
    float cardCut = 0.45f;
};

// How much of each level is drawn at one size.
struct HairLodMix {
    float strands = 1.0f; // the strands' width share (0: not drawn)
    float cards = 0.0f;   // the cards: 0 not drawn .. 1 all of their coverage
    float shell = 0.0f;   // 0 the cards as baked .. 1 the solid shell
};

// The mix at `pixels`, the hair's height on screen. Strands only when lod is off.
HairLodMix hairLodMix(const HairDrawLod& lod, float pixels);

// What the bake makes of a groom: per card a texture `width` texels across the card by `height` from root to tip,
// for `variants` guides side by side (each card uses one of them).
struct HairCardBake {
    int width = 32;
    int height = 128;
    int variants = 4;
};

// The baked cards (bakeHairCards). Both images are RGBA8, `variants` tiles side by side (width x variants by height),
// with every mip level after the full one, each half as wide and tall (`levels` of them in all).
struct HairCardTextures {
    int width = 0, height = 0, variants = 0, levels = 0;
    // m across a card (HairDrawLod::cardWidth x the guides' spacing).
    float cardWidth = 0.0f;
    // r = coverage, g = depth off the card (128 = on it, 0 and 255 = half the card's width under or over it),
    // b = strand id (which hair is in front there), a = root (0) to tip (255).
    std::vector<uint8_t> surface;
    // r, g = the hairs' way across and along the card (128 = 0; uncovered texels point along it), b = 0,
    // a = 255 where covered.
    std::vector<uint8_t> flow;
    // Texels of the full level with any coverage (tests).
    size_t covered = 0;
};

// The guides' mean spacing on the scalp (m): each root's distance to its nearest neighbour, averaged. restGuides as
// hairRestPose gives them, strandVertices points each (HairStrands::strandVertices).
float hairGuideSpacing(const std::vector<glm::vec3>& restGuides, int strandVertices);

// Bakes a groom into card textures on the CPU, once when the style is built: for each variant one guide's drawn
// hairs (HairStrands::ribbons' centre lines at the rest pose `head`) are laid flat into a card along that guide,
// across = the guide's way x out of the head (as hair_card.vert turns the cards). cardWidth: m across a card.
HairCardTextures bakeHairCards(HairStrands& strands, const std::vector<glm::vec3>& restGuides, const glm::mat4& head, const HairCardBake& bake,
                               float cardWidth);

// The guide a card variant was baked from: guides spread over the head, variant by variant.
size_t hairCardGuide(size_t variant, size_t variants, size_t guides);

} // namespace khy
