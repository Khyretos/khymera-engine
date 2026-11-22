#pragma once

#include "kke/ModelAsset.h"
#include "kke/Vrm.h"

#include <glm/glm.hpp>

namespace kke {

// The cel-shaded look for a slider-made person (docs/CHARACTER_CREATOR_PLAN.md,
// section 3): the same body, bones, clothes and hair that
// CharacterCreatorModule::bakeSkinned() gives a game, described as a VRM
// avatar with toon materials, so kke::AnimeRenderer draws it the way it
// draws a VRoid avatar (hard two-tone light, outlines, the face lit as one
// shape, rim light). Sliders keep working: the bake is reshaped and this is
// run again, or the avatar's vertices are replaced.
//
// What it does to the model:
// - the skin mesh ("body") is split in two by bone: the triangles whose
//   three corners are carried by head, jaw or face bones become a face
//   mesh (so the renderer bends its normals into one smooth shape and
//   thins its outline), the rest stays the body;
// - every mesh gets a material of its own, named so the renderer knows its
//   part: eyes (and irises) "EYE", brows, lashes, teeth and tongue
//   "FACE_PART" (no outline), hair "HAIR" (angel ring), the face
//   "FACE_SKIN";
// - every material becomes an MToon material: the lit colour is the
//   material's colour, the shade colour a warmer, darker tone of it,
//   scanned skin maps are left off when `flatSkin` (painted skin).
//
// Pure CPU, unit-tested in tests/test_stylized_human.cpp.
struct ToonStyle {
    bool flatSkin = true;         // skin as a flat painted colour, no scanned albedo/normal/roughness maps
    float shadeToony = 0.95f;     // how hard the shade line is (1 = a hard line)
    float shadeShift = 0.0f;      // where light turns to shade, -1..1
    float shadeWarmth = 0.35f;    // 0 = shade is the lit colour darkened, 1 = a strongly warm, saturated shade
    float outlineCm = 0.10f;      // the outline's width in centimetres, 0 = none
    bool shadedOutline = true;    // the outline is a deep tone of the surface's shade, not black
    float rimStrength = 0.5f;     // 0 = no rim light colour
};

// The shade colour for a lit colour, both sRGB 0..1.
glm::vec3 toonShadeColour(const glm::vec3& lit, float warmth);

// Whether a MakeHuman bone name belongs to the face (head, jaw, eyes,
// mouth ring, cheeks, brows, tongue), not the neck or body.
bool isFaceBone(const std::string& boneName);

// A toon avatar from a baked, skinned person. A model without a skeleton
// is toon-shaded whole (nothing is split). Never throws.
VrmAvatar toonAvatar(const ModelData& person, const ToonStyle& style = {});

} // namespace kke
