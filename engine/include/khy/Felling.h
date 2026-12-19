#pragma once
// Credit: original (written here for task 180). The hinge holds while the bending stress it can take, strength * I / c
// (I the second moment of area of the wood left, c its reach from the bending axis), meets the tree's weight times its
// lean: plain beam bending, as in Gere and Timoshenko 1997, "Mechanics of Materials". The notch and hinge follow how
// trees are felled by hand; no code or numbers were taken from anywhere. Cutting the model: see Felling.cpp.
// Tree felling (task 180, step 1): an axe's hits cut a notch into a tree's trunk where they land; once the wood left
// (the hinge) can't hold the tree's weight, the tree tips over on it, and it is the same model that falls: its own
// triangles cut at the notch into a stump that stays and a top that falls. Each piece is named by its volume from a
// data file (assets/materials/wood.pieces.json: log, block, plank, splinter, debris; Kees 2026-11-15: "the same model
// stays ... each is just a determined amount of volume"). Plan: research/souls-dungeon-tools.md, section 4.
//
//   const khy::Trunk trunk = khy::fitTrunk(model, pieces.felling);  // once, from the tree's model (model space, up +Y)
//   khy::TreeFelling tree(trunk, pieces.felling);
//   khy::ChopResult r = tree.chop(hitPoint, bladeDirection, 60.0f);  // a 60 J swing
//   const khy::FellingCut cut = khy::cutTree(model, tree, pieces);   // the stump and the top, notch and all
//   if (r.falls) { const khy::FallStart f = tree.fall(); ... }       // a hinge at f.pivot about f.axis
//
// khy/FellingWorld.h puts this into a physics world and the model module; Lua: felling.* (docs/api/lua/felling.yaml).
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// How wood cuts and holds (wood.pieces.json "felling").
struct FellingWood {
    float toughness = 24000.0f; // J to cut away 1 m^2 of the trunk's cross-section across the grain (a 60 J chop: 25 cm^2)
    float strength = 4.0e7f;    // Pa: what its fibres hold in bending before they tear (green wood, about 40 MPa)
    float density = 600.0f;     // kg/m^3
    float crownShare = 0.3f;    // the crown's (branches and leaves) mass as a share of the trunk's
    float branchSnap = 4.0f;    // m/s a branch's speed must drop by in one step (the crown landing) for it to snap off
    float debrisFade = 6.0f;    // s a piece of the last class (debris) lies before it fades away
    float hingeSnap = 40.0f;    // degrees the top tips over on its hinge before the hinge tears and it falls free
};
// A class of piece (a log, a block...): the least a piece must be to be one. A piece's sides are its box's, any order.
struct PieceClass {
    std::string name;
    float minVolume = 0.0f;   // m^3
    float minLength = 0.0f;   // m: its longest side at least this
    float minSide = 0.0f;     // m: its thinnest side at least this
    float maxThinness = 0.0f; // its thinnest side over its longest at most this (a plank is flat); 0: any shape
};
// wood.pieces.json: how wood fells, and its classes of piece, biggest first.
struct WoodPieces {
    FellingWood felling;
    std::vector<PieceClass> classes; // the first a piece fits names it; one that fits none is the last's
};
// The defaults (research/souls-dungeon-tools.md section 4): log (0.05 m^3 and 1 m long), block (0.008 m^3, no side under
// 8 cm), plank (0.002 m^3, its thinnest side a quarter of its longest at most), splinter (0.0001 m^3), debris.
WoodPieces defaultWoodPieces();
// Reads wood.pieces.json's text (JSON or YAML: {"felling": {...}, "classes": [{"name", "minVolume", ...}]}); what it
// leaves out keeps the defaults. False, with the reason in `error`, for text that isn't one.
bool woodPiecesFromText(const std::string& text, WoodPieces& out, std::string* error = nullptr);
// The class of a piece of `volume` m^3 whose box is `size` (in any order): the first that fits, else the last.
std::string classifyPiece(const WoodPieces& pieces, float volume, glm::vec3 size);

// A tree's trunk, fitted to its model (model space, up +Y): its radius measured every `step` up the trunk's own points
// (a cone from the ground to the model's top where it has none), and the crown's weight on it.
struct Trunk {
    glm::vec3 base{ 0.0f };     // the middle of the trunk at the ground
    float height = 0.0f;        // the base to the model's top (m)
    float radius = 0.0f;        // at the ground (m)
    std::vector<float> profile; // the radius at (i + 0.5) x step up (m); 0 where the trunk has no points there
    float step = 0.25f;
    float trunkMass = 0.0f;     // kg: its wood
    float crownMass = 0.0f;     // kg: FellingWood::crownShare of it, where the crown is
    float centreHeight = 0.0f;  // the whole tree's centre of mass above the base (m)
    glm::vec2 lean{ 0.0f };     // and how far it is to the side of the trunk's middle (x, z): the way the tree leans
    float radiusAt(float h) const;                   // the trunk's radius h m above the base
    float volumeBetween(float from, float to) const; // m^3 of its wood between two heights above the base
    float mass() const { return trunkMass + crownMass; } // the whole tree's
};
// Fits the trunk to a tree: its trunk parts (ModelMesh::foliage Trunk), or every mesh when none is marked so.
Trunk fitTrunk(const ModelData& model, const FellingWood& wood = {});
// The same from bare points (model space): the trunk's, and all of the tree's (where the crown is).
Trunk fitTrunk(const std::vector<glm::vec3>& trunkPoints, const std::vector<glm::vec3>& allPoints, const FellingWood& wood = {});

// One side's cut into the trunk: wood is gone where a point of the cross-section, from the trunk's middle, lies more
// than radius - depth along `side` (the side the axe came from; x, z).
struct Kerf {
    glm::vec2 side{ 0.0f, 1.0f };
    float depth = 0.0f; // m, from the bark in
};
// What a chop did.
struct ChopResult {
    bool cut = false;      // it cut the notch (false: too high, too low, away from the notch, or the tree is down)
    float removed = 0.0f;  // m^2 of the cross-section it took
    float depth = 0.0f;    // m: its side's cut now
    float share = 1.0f;    // of the cross-section left
    bool falls = false;    // this chop was the one it falls on
    bool bucked = false;   // this chop cut a lying log through (step 2: bucking)
};
// The cross-section left at the notch, and what holds against what.
struct TreeSection {
    float area = 0.0f, full = 0.0f;      // m^2 left, and the whole trunk's there
    glm::vec2 centre{ 0.0f };            // the middle of what is left (x, z from the trunk's middle)
    glm::vec2 fallSide{ 0.0f, 1.0f };    // the way it would tip: from that middle towards the tree's weight
    float lever = 0.0f;                  // m: how far the weight is to that side of the middle
    float weightMoment = 0.0f;           // N m the weight turns it with
    float holdMoment = 0.0f;             // N m the fibres left hold (strength x their section modulus)
    float frontEdge = 0.0f;              // m from the middle to the edge of what is left, on the fall side (the hinge)
    bool holds = true;
};
// Where and how the top starts to fall: a hinge at `pivot` (model space), turning about `axis` (a positive turn tips it
// towards `direction`).
struct FallStart {
    glm::vec3 pivot{ 0.0f };
    glm::vec3 axis{ 1.0f, 0.0f, 0.0f };
    glm::vec3 direction{ 0.0f, 0.0f, 1.0f };
    float cutHeight = 0.0f; // above the base (m)
};

// A standing tree being cut: one notch, at the height of the first chop.
class TreeFelling {
public:
    explicit TreeFelling(const Trunk& trunk, const FellingWood& wood = {});
    // A hit at `point` (model space) by a blade travelling along `blade` with `energy` J. Only the share of the swing
    // across the grain cuts (a blade along the trunk only splits it); a chop more than the notch's reach above or
    // below the notch (the larger of 12 cm and the trunk's radius) doesn't cut it. Too low (under 2 cm) or high (over
    // 60% of the tree) doesn't either.
    ChopResult chop(const glm::vec3& point, const glm::vec3& blade, float energy);
    bool standing() const { return !m_fallen; }  // false once it has fallen
    bool notched() const { return m_notched; }   // true once a chop has cut it
    int chops() const { return m_chops; }        // chops that cut
    float cutHeight() const { return m_cut; }    // the notch's height above the base (m)
    const std::vector<Kerf>& kerfs() const { return m_kerfs; } // the notch's cuts, one a side
    // The cross-section left at the notch, sampled on a grid `samples` cells across.
    TreeSection section(int samples = 48) const;
    // Where it tips over: the hinge on the edge of the wood left, on the side it falls to.
    FallStart fall() const;
    const Trunk& trunk() const { return m_trunk; }   // what it was fitted to
    const FellingWood& wood() const { return m_wood; } // and its wood
    // The area of a circle of radius r beyond a chord `depth` in from its edge (m^2).
    static float segmentArea(float r, float depth);

private:
    Trunk m_trunk;
    FellingWood m_wood;
    std::vector<Kerf> m_kerfs;
    float m_cut = 0.0f;
    int m_chops = 0;
    bool m_notched = false, m_fallen = false;
};

// The tree cut at its notch, the same model's own triangles: `stump` below the notch's floor, `top` above it with the
// notch's wedges cut out, each closed with a face of fresh wood (a material added at the end of its materials). Model
// space, as the tree's. The volumes are the trunk's wood (the crown's is not counted); the classes from `pieces`.
struct FellingCut {
    ModelData stump, top;
    float stumpVolume = 0.0f, topVolume = 0.0f; // m^3
    glm::vec3 stumpSize{ 0.0f }, topSize{ 0.0f }; // the trunk piece's box (m)
    std::string stumpClass, topClass;
};
// Cuts `tree` (model space) where `felling` notched it: the stump, the top and their pieces' classes.
FellingCut cutTree(const ModelData& tree, const TreeFelling& felling, const WoodPieces& pieces);

// Step 2 (task 180): what becomes of the top once it is down. Model space as the tree's: the trunk up +Y from its base,
// so a piece lying in the world is its body's transform of these points.

// The top's crown taken apart into branches, the same model's own triangles: its trunk's (parts marked
// FoliagePart::Trunk; with none so marked, triangles within twice the trunk's radius of its middle) and the fresh wood
// stay in `log`; the rest go by `band` m of height and `sectors` ways round the trunk, each group a branch (with its
// leaves). A branch's wood is taken as 1.5% of its box (twigs and leaves are mostly air); its class from `pieces`.
struct BranchSplit {
    ModelData log;
    std::vector<ModelData> branches;
    std::vector<glm::vec3> centres;    // each branch's middle (model space)
    std::vector<float> volumes;        // m^3 of wood
    std::vector<std::string> classes;  // from `pieces`
};
// Takes the top's crown apart (as above), `band` m by `sectors` ways.
BranchSplit splitBranches(const ModelData& top, const Trunk& trunk, const WoodPieces& pieces, float band = 1.5f, int sectors = 4);

// A model of `a`'s meshes and `b`'s (the same materials: two parts of one model, as a log and the branches that
// stayed on it).
ModelData joinPieces(const ModelData& a, const ModelData& b);

// A log (the trunk from `from` to `to` m above its base) bucked across `at` m up: the same triangles below and above,
// each closed with a face of fresh wood on the trunk's circle there. Not `ok` when `at` is not inside the log (5 cm in
// from each end at least).
struct BuckCut {
    bool ok = false;
    ModelData lower, upper;
    float lowerVolume = 0.0f, upperVolume = 0.0f; // m^3 of wood
    std::string lowerClass, upperClass;
};
// Bucks the log `from`..`to` across `at` (as above).
BuckCut buckLog(const ModelData& log, const Trunk& trunk, float from, float to, float at, const WoodPieces& pieces);

// A cut across a lying log, chop by chop: where it is (m above the trunk's base) and the cross-section it took.
struct LogKerf {
    float at = -1.0f;  // -1: none yet
    float area = 0.0f; // m^2
};
// A chop at `local` (model space) by a blade along `blade` with `energy` J on a log from `from` to `to`: the share of the
// swing across the grain (across +Y) cuts energy x share / toughness of its cross-section. A chop farther along the log
// than the kerf's reach (the larger of 12 cm and the radius there) starts a new kerf there. Off the log (past its ends,
// or farther from its middle than its radius and 15 cm): no cut. Returns what it did (`bucked` once the kerf is through).
ChopResult chopLog(LogKerf& kerf, const Trunk& trunk, float from, float to, const glm::vec3& local, const glm::vec3& blade, float energy,
                   const FellingWood& wood);

} // namespace khy
