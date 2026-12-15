#pragma once

#include "khy/Cloth.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class RigidWorld;
struct ModelData;

// Sewing patterns: clothes made the way a tailor makes them (docs/CLOTH.md,
// "Making clothes"). A garment is flat panels (a T-shirt's front, back and
// two sleeves) cut to an outline, placed around the body, and seams that
// say which edge is sewn to which. buildGarment() cuts each panel into
// cloth triangles, puts it in place and lists the stitches; sewing and
// draping it on a body makes the garment (the next steps). The ideas follow
// GarmentCode (Korosteleva and Sorkine-Hornung 2023, MIT): panels with
// edges and curvatures, stitches between edges, a placement per panel.
//
//   khy::GarmentPattern p = khy::garmentTemplate("tshirt");
//   p.panels[0].outline[1].x += 0.02f;          // a little wider
//   khy::GarmentBuild g = khy::buildGarment(p);  // mesh + stitches
//
// Units are metres. Panels are drawn as seen from outside the garment.

// One piece of cloth in a pattern: its name and the shape of its cut.
struct PatternPanel {
    std::string name;
    // The cut, counter-clockwise as seen from outside: edge i runs from
    // outline[i] to outline[i + 1] (the last back to the first).
    std::vector<glm::vec2> outline;
    // Per edge (optional, 0 = straight): how far its middle bows out of the
    // panel, as a share of the edge's length; negative bows in (a neckline,
    // an armhole). A quadratic curve through both corners.
    std::vector<float> curve;
    // Where the flat panel starts, before sewing: its x right, y up and
    // outside (+Z) turned by `rotation` (degrees about x, then y, then z)
    // and moved to `position`.
    glm::vec3 position{ 0.0f };
    glm::vec3 rotation{ 0.0f };
    // > 0: the panel is first rolled round a vertical cylinder this wide
    // (m, radius), the way it will lie round a body or an arm, so sewing
    // pulls it a short way instead of across the body.
    float wrap = 0.0f;
};

// Two edges sewn together. Seen from outside, edge A runs one way round
// its panel and edge B the other way round its own, so A's start meets B's
// end (`reversed`, the usual case). false sews start to start.
struct PatternSeam {
    std::string panelA;
    int edgeA = 0;
    std::string panelB;
    int edgeB = 0;
    bool reversed = true;
};

// G715: how a garment is worn among others, kept with its pattern instead of hand-tuned per outfit. Outer layers
// are sewn and settled after inner ones, with more room, and hide what they cover of them (coveredTriangles()).
struct GarmentWear {
    int layer = 1;           // 0 next to the skin (underwear, tights), 1 a shirt or shorts, 2 a jacket or jumper, 3 a coat
    float ease = 0.06f;      // room round the body (m)
    float backDepth = 0.04f; // how far behind the body's back the back panels are laid before sewing (m)
};
// The usual wear of a layer (clamped to 0..3): ease 0.01, 0.06, 0.10, 0.14 m and back depth 0.02, 0.04, 0.07, 0.10 m,
// so each layer has 4 to 5 cm more room than the one under it.
GarmentWear garmentWearForLayer(int layer);
// A sewing pattern: panels, the seams between them and the fabric.
struct GarmentPattern {
    std::string name;
    std::string fabric = "cotton"; // a clothFabric() preset
    std::vector<PatternPanel> panels;
    std::vector<PatternSeam> seams;
    GarmentWear wear;
};
// The order to dress an outfit in: the garments' indices, inner layers first (the order given among one layer).
std::vector<size_t> dressingOrder(const std::vector<GarmentPattern>& outfit);

// A garment built from a pattern: a mesh of all panels and the seams.
struct GarmentBuild {
    // Every panel's triangles in one mesh, at their placement; uvs are the
    // panel's own flat coordinates (m), so a fabric's weave runs straight
    // along each piece as it was cut.
    ClothMesh mesh;
    // Vertex pairs to sew together, in order along each seam.
    std::vector<std::pair<uint32_t, uint32_t>> stitches;
    // Per stitch: which of `seamNames` it belongs to (G716: an open seam is reported by name).
    std::vector<uint16_t> stitchSeam;
    // "panelA:edge - panelB:edge" of every seam that was cut into stitches.
    std::vector<std::string> seamNames;
    // Per vertex: which panel (index into the pattern's panels).
    std::vector<uint16_t> panel;
    // Per panel: its first vertex and how many it has.
    std::vector<std::pair<uint32_t, uint32_t>> panelVertices;
    // What's wrong with the pattern, if anything (an empty outline, a seam
    // naming a missing panel or edge): those panels or seams are left out.
    std::vector<std::string> problems;
};

// Cuts every panel into triangles about `spacing` metres apart (nearly
// equilateral, the same density everywhere, which cloth needs to hang the
// same in every direction). The two edges of a seam get the same number of
// vertices, so they sew vertex to vertex.
GarmentBuild buildGarment(const GarmentPattern& pattern, float spacing = 0.02f);

// A panel's edge as points, from its start corner to its end, with the
// curve: `count` + 1 points.
std::vector<glm::vec2> patternEdge(const PatternPanel& panel, int edge, int count);
float patternEdgeLength(const PatternPanel& panel, int edge);
// The panel's area (m^2), curves included (as finely as `spacing`).
float patternArea(const PatternPanel& panel, float spacing = 0.005f);

// Sewing: the build's panels as one cloth in `world` (with the body's
// colliders already in it: khy/BodyProxies.h capsules, a body mesh), its
// stitches drawn shut over `seconds`, weightless (as a tailor's dummy
// holds the pieces), then welded (weldGarment()) and `settle` seconds more
// with gravity on. Returns where every vertex ended up (both of a stitch's
// at the same place once settled). The cloth is removed from the world after.
struct SewOptions {
    float seconds = 0.6f;
    float settle = 0.3f;
    // Shoulders first, down to the hem (twice as long in all); false sews
    // every seam at once.
    bool topDown = true;
    Fabric fabric = clothFabric("cotton");
    // G716: a stitch still further apart than this (m) once the sewing is drawn shut means an open seam. When
    // `problems` is set, every such seam is added to it by name (openStitches()); a bad garment never ships silently.
    float maxOpenGap = 0.02f;
    std::vector<std::string>* problems = nullptr;
    // G717: shoulders first can trap a sleeve under a thin arm (the UBC woman: one stitch left 107 mm apart; every seam
    // at once closed it to 7.5 mm). When a top-down sewing leaves a stitch wider than maxOpenGap, sewGarment() sews it
    // again with every seam at once and keeps whichever closed tighter. False: top-down only, as before.
    bool retryAllAtOnce = true;
    // Set (when given) to whether the kept sewing was the all-at-once one.
    bool* sewnAllAtOnce = nullptr;
    // G714: a garment nothing holds up (shorts, a skirt: no shoulders to hang on, and not skinned yet) falls during the
    // settle. When its top band (the vertices within holdTopBand m of its highest point, the waistband) drops more
    // than 2 cm in the settle, the settle is done again with that band pinned where it was sewn (at the hips), as a
    // waistband holds. False: it may fall, as before.
    bool holdIfFalls = true;
    float holdTopBand = 0.03f;
    // Set (when given) to whether the top band was held.
    bool* heldTop = nullptr;
};
// Sews the garment in the physics world; returns the positions of its points.
std::vector<glm::vec3> sewGarment(RigidWorld& world, const GarmentBuild& build, const SewOptions& options = {});
// The seams of `build` with a stitch further apart than `maxGap` (m) at `positions` (sewGarment's answer before the
// weld, where both ends of a stitch should meet): "seam a:1 - b:3 is open: 3 of 19 stitches wider than 20 mm, widest 107 mm".
std::vector<std::string> openStitches(const GarmentBuild& build, const std::vector<glm::vec3>& positions, float maxGap = 0.02f);
// The vertices of `positions` within `band` m of the highest one (a garment's waistband or collar).
std::vector<uint32_t> garmentTopBand(const std::vector<glm::vec3>& positions, float band);
// The widest gap between a stitch's two ends at `positions` (m; 0 with no stitches).
float widestStitch(const GarmentBuild& build, const std::vector<glm::vec3>& positions);
// The same a step at a time, to watch it happen (the cloth demo's tailor):
//   sewing.begin(world, build);
//   every fixed step: sewing.update(world, dt) (false once it's sewn), world.step(dt)
//   positions: world.clothPositions(sewing.cloth(), ...); sewing.end(world) removes it.
class GarmentSewing {
public:
    void begin(RigidWorld& world, const GarmentBuild& build, const SewOptions& options = {});
    bool update(RigidWorld& world, float dt);
    void end(RigidWorld& world);
    bool active() const { return m_active; }
    uint32_t cloth() const { return m_cloth; }
    float progress() const; // 0 .. 1
    const ClothDesc& desc() const { return m_desc; }

private:
    SewOptions m_options;
    ClothDesc m_desc;
    uint32_t m_cloth = 0;
    bool m_active = false;
    float m_time = 0.0f, m_length = 0.0f;
    int m_steps = 0;
    std::vector<float> m_start, m_share;
};
// The sewn garment as one mesh: every stitched pair (and the corners where
// seams meet) one vertex, at their middle; `positions` are where they are
// (sewGarment's answer, or the build's own). remap (optional): each build
// vertex's vertex in the result. Its rest pose is the sewn shape, ready to
// add as cloth with ClothProtection::Full, or to skin to the body.
ClothMesh weldGarment(const GarmentBuild& build, const std::vector<glm::vec3>& positions, std::vector<uint32_t>* remap = nullptr);

// A body's measurements, the way a tailor takes them, in the dressing pose
// (dressingPose(): arms out straight to the sides). Heights are y, +Z is
// the front, the body's left is +X.
struct BodyMeasures {
    float height = 1.75f;
    float neckY = 1.54f;          // the base of the neck
    glm::vec3 shoulder{ 0.18f, 1.40f, 0.0f }; // the left shoulder joint
    float armRadius = 0.055f;     // the upper arm's
    float armLength = 0.6f;       // shoulder joint to wrist
    float chestHalfWidth = 0.17f; // at the armpits
    float chestFront = 0.11f, chestBack = -0.11f; // z of the front and back of the torso
    float hipY = 0.95f;           // the hip joints
};
// The T-pose a body is dressed in: each upper arm turned to point straight
// out to its side, the rest as it is. Bone locals for computeSkinMatrices().
// Bones by canonical name (MakeHuman's upperarm01.L / wrist.L and UAL/UBC's
// upperarm_l / hand_l alike); "its side" from the way the body faces
// (modelForward: UAL/UBC face -Z). A skeleton without them is returned at rest.
std::vector<glm::mat4> dressingPose(const ModelData& model);
// Measures a skinned body (`skin`: computeSkinMatrices() of dressingPose()),
// in the body's own frame (it faces +Z, its left is +X) whichever way the
// model faces. MakeHuman or UAL/UBC bone names (canonical upperarm_l, hand_l,
// neck_01, thigh_l/r); a body it can't read gives the defaults.
BodyMeasures measureBody(const ModelData& model, const std::vector<glm::mat4>& skin);

// Wearing it: the garment's vertices skinned to the bones of the skin
// nearest each (in the dressing pose `dressingSkin`), so it goes where the
// body goes, free to hang and swing `looseness` m (plus how far off the
// skin it already is) round where the bones put it. Fills d.skin and
// d.bindPose (the bones' world matrices in the dressing pose); every
// frame, setClothJoints() with the bones' world matrices now.
void skinGarment(ClothDesc& d, const ModelData& model, const std::vector<glm::mat4>& dressingLocals, float looseness = 0.03f);

// Ready-made patterns to start from: "tshirt", "skirt", "tube" (a plain
// tube: a sleeve, a scarf), cut to `body` (the defaults: an adult about
// 1.75 m tall), placed round it in the dressing pose. Unknown names give
// an empty pattern.
// What a non-tailor changes on a template (m): `ease` is room round the
// body (0 skin tight), `sleeve` how far past the shoulder joint the sleeve
// reaches (0.24 short, 0.5 to the wrist on most bodies), `length` how far
// past the hips the hem comes (negative: cropped). And the neckline's dip.
struct GarmentStyle {
    float ease = 0.06f;
    float sleeve = 0.24f;
    float length = 0.06f;
    float neckline = 0.35f; // the front neckline's dip, as a share of its width
    // G715: which layer it is worn as and how far behind the back its back panel is laid (GarmentWear); kept in
    // the pattern's `wear` with the ease.
    int layer = 1;
    float backDepth = 0.04f;
};
// A style worn as `layer` (0..3), with that layer's ease and back depth (garmentWearForLayer); the rest as default.
GarmentStyle garmentStyleForLayer(int layer);
// A ready pattern for a garment, fitted to a body and style.
GarmentPattern garmentTemplate(const std::string& name, const BodyMeasures& body = {}, const GarmentStyle& style = {});
// The names of the ready patterns.
std::vector<std::string> garmentTemplateNames();

// G729: what an outer garment hides of the layer under it (the body, or a garment worn under it), so the under
// layer's triangles there are left out of its drawing and can't poke through when both move. A triangle is hidden
// when a ray from each of its corners and its middle, out along the triangle's front (counter-clockwise winding faces
// out, as a body's and a garment's do), meets the outer garment within `reach` m. Both meshes in the same place and
// pose (the dressing pose, as sewn). One flag per under-layer triangle (1 = hidden).
std::vector<uint8_t> coveredTriangles(const std::vector<glm::vec3>& underPositions, const std::vector<uint32_t>& underIndices,
                                      const std::vector<glm::vec3>& outerPositions, const std::vector<uint32_t>& outerIndices, float reach = 0.05f);
// `indices` without the triangles flagged in `hidden` (coveredTriangles()'s answer).
std::vector<uint32_t> withoutTriangles(const std::vector<uint32_t>& indices, const std::vector<uint8_t>& hidden);

// To and from JSON (the editor's files, a mod's garments).
std::string garmentPatternToJson(const GarmentPattern& pattern);
// false (and `error` says why) for text that isn't a pattern.
bool garmentPatternFromJson(const std::string& json, GarmentPattern& out, std::string* error = nullptr);

} // namespace khy
