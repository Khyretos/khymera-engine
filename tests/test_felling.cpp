// Tree felling (khy/Felling.h, task 180 step 1): wood classes by volume, the trunk fitted to a model, a notch cut by
// chops, the fall on the wood left, and the same model cut into a stump and a top with the notch taken out.
#include "khy/Felling.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

namespace {

constexpr float kPi = 3.14159265f;

// A closed-sided cylinder (a trunk) as a model mesh: `around` sides, rows every `step` m from `base` up `height` m.
khy::ModelMesh cylinder(const glm::vec3& base, float radius, float height, khy::FoliagePart part, int around = 24, float step = 0.25f) {
    khy::ModelMesh m;
    m.foliage = part;
    const int rows = int(std::ceil(height / step));
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i < around; ++i) {
            const float a = 2.0f * kPi * float(i) / float(around);
            khy::ModelVertex v;
            v.position = base + glm::vec3(radius * std::cos(a), std::min(height, step * float(j)), radius * std::sin(a));
            v.normal = glm::vec3(std::cos(a), 0.0f, std::sin(a));
            v.uv = glm::vec2(float(i) / float(around), float(j) * step);
            m.vertices.push_back(v);
        }
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            m.indices.insert(m.indices.end(), { a, c, b, b, c, d });
        }
    return m;
}

khy::ModelData treeModel() {
    khy::ModelData tree;
    tree.sourcePath = "test/tree";
    tree.materials.resize(2);
    tree.meshes.push_back(cylinder(glm::vec3(0.0f), 0.15f, 6.0f, khy::FoliagePart::Trunk));
    khy::ModelMesh crown = cylinder(glm::vec3(0.0f, 4.0f, 0.0f), 1.2f, 3.0f, khy::FoliagePart::Leaves, 12, 0.5f);
    crown.material = 1;
    tree.meshes.push_back(std::move(crown));
    return tree;
}

} // namespace

TEST(Felling, PiecesAreNamedByTheirVolume) {
    const khy::WoodPieces w = khy::defaultWoodPieces();
    EXPECT_EQ(khy::classifyPiece(w, 0.12f, glm::vec3(0.3f, 4.0f, 0.3f)), "log");
    EXPECT_EQ(khy::classifyPiece(w, 0.06f, glm::vec3(0.4f, 0.6f, 0.4f)), "block") << "heavy but short: not a log";
    EXPECT_EQ(khy::classifyPiece(w, 0.003f, glm::vec3(1.0f, 0.02f, 0.3f)), "plank");
    EXPECT_EQ(khy::classifyPiece(w, 0.003f, glm::vec3(0.15f, 0.12f, 0.15f)), "splinter") << "too small for a block, too thick for a plank";
    EXPECT_EQ(khy::classifyPiece(w, 1e-6f, glm::vec3(0.01f)), "debris");
    // The data file: the engine's own is the defaults; a game's may change any of it.
    std::ifstream in(std::filesystem::path(KHY_SOURCE_DIR) / "assets/materials/wood.pieces.json");
    ASSERT_TRUE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    khy::WoodPieces read;
    std::string why;
    ASSERT_TRUE(khy::woodPiecesFromText(text.str(), read, &why)) << why;
    ASSERT_EQ(read.classes.size(), w.classes.size());
    for (size_t i = 0; i < w.classes.size(); ++i) {
        EXPECT_EQ(read.classes[i].name, w.classes[i].name);
        EXPECT_FLOAT_EQ(read.classes[i].minVolume, w.classes[i].minVolume);
    }
    EXPECT_FLOAT_EQ(read.felling.toughness, w.felling.toughness);
    EXPECT_FLOAT_EQ(read.felling.strength, w.felling.strength);
    ASSERT_TRUE(khy::woodPiecesFromText("felling:\n  toughness: 12000\n", read, &why)) << why;
    EXPECT_FLOAT_EQ(read.felling.toughness, 12000.0f);
    EXPECT_EQ(read.classes.size(), w.classes.size()) << "what it leaves out keeps the defaults";
    EXPECT_FALSE(khy::woodPiecesFromText("{\"classes\": [{\"minVolume\": 1}]}", read, &why)) << "a class needs a name";
}

TEST(Felling, TheTrunkIsFittedToTheTreesModel) {
    khy::ModelData tree = treeModel();
    for (khy::ModelMesh& m : tree.meshes)
        for (khy::ModelVertex& v : m.vertices) v.position += glm::vec3(1.0f, 0.0f, 2.0f);
    // The crown leans half a metre towards +x.
    for (khy::ModelVertex& v : tree.meshes[1].vertices) v.position.x += 0.5f;
    const khy::Trunk t = khy::fitTrunk(tree);
    EXPECT_NEAR(t.base.x, 1.0f, 0.01f);
    EXPECT_NEAR(t.base.z, 2.0f, 0.01f);
    EXPECT_NEAR(t.base.y, 0.0f, 1e-4f);
    EXPECT_NEAR(t.radius, 0.15f, 0.005f);
    EXPECT_NEAR(t.height, 7.0f, 1e-3f);
    // Its radius measured up the trunk's own points (a cylinder here, to 6 m and a sample past it), not a cone.
    EXPECT_NEAR(t.radiusAt(3.0f), 0.15f, 0.005f);
    EXPECT_NEAR(t.trunkMass, 600.0f * kPi * 0.15f * 0.15f * 6.25f, 6.0f);
    EXPECT_NEAR(t.crownMass, 0.3f * t.trunkMass, 0.5f);
    EXPECT_GT(t.lean.x, 0.01f) << "towards the crown";
    EXPECT_NEAR(t.lean.y, 0.0f, 0.01f);
    EXPECT_GT(t.centreHeight, 0.25f * t.height);
    EXPECT_LT(t.radiusAt(6.8f), 0.05f) << "above the trunk's points: the cone to the top";
}

TEST(Felling, ChopsCutANotchAndItFallsOnTheWoodLeft) {
    EXPECT_NEAR(khy::TreeFelling::segmentArea(0.2f, 0.0f), 0.0f, 1e-5f);
    EXPECT_GE(khy::TreeFelling::segmentArea(0.2f, 1e-4f), 0.0f) << "never below none";
    EXPECT_NEAR(khy::TreeFelling::segmentArea(0.2f, 0.2f), 0.5f * kPi * 0.04f, 1e-5f);
    EXPECT_NEAR(khy::TreeFelling::segmentArea(0.2f, 0.4f), kPi * 0.04f, 1e-5f);
    const khy::Trunk trunk = khy::fitTrunk(treeModel());
    khy::TreeFelling tree(trunk);
    EXPECT_TRUE(tree.section().holds) << "whole, upright";
    // Too high, too low, and a blade along the trunk: no notch, no wood taken.
    EXPECT_FALSE(tree.chop(glm::vec3(0.0f, 5.0f, 0.15f), glm::vec3(0, 0, -1), 60.0f).cut);
    EXPECT_FALSE(tree.chop(glm::vec3(0.0f, 0.01f, 0.15f), glm::vec3(0, 0, -1), 60.0f).cut);
    // Chops from the +z side at knee height, 60 J each, square across the grain.
    const khy::ChopResult first = tree.chop(glm::vec3(0.0f, 0.5f, 0.15f), glm::vec3(0, 0, -1), 60.0f);
    ASSERT_TRUE(first.cut);
    EXPECT_NEAR(first.removed, 60.0f / 24000.0f, 1e-6f);
    EXPECT_NEAR(khy::TreeFelling::segmentArea(trunk.radiusAt(0.5f), first.depth), first.removed, 1e-5f) << "as deep as takes that much of the circle";
    EXPECT_NEAR(tree.cutHeight(), 0.5f, 1e-5f);
    const khy::ChopResult along = tree.chop(glm::vec3(0.0f, 0.5f, 0.15f), glm::vec3(0, -1, 0), 60.0f);
    EXPECT_NEAR(along.removed, 0.0f, 1e-7f) << "along the grain it only splits";
    EXPECT_FALSE(tree.chop(glm::vec3(0.0f, 1.0f, 0.15f), glm::vec3(0, 0, -1), 60.0f).cut) << "away from the notch";
    float share = first.share;
    int chops = 1;
    bool fell = false;
    while (!fell && chops < 100) {
        const khy::ChopResult r = tree.chop(glm::vec3(0.02f, 0.52f, 0.15f), glm::vec3(0, 0, -1), 60.0f);
        ASSERT_TRUE(r.cut);
        EXPECT_LE(r.share, share + 1e-4f);
        share = r.share;
        fell = r.falls;
        ++chops;
    }
    std::printf("a %.0f cm trunk, %.0f kg, fell after %d chops of 60 J from one side, %.1f%% of it left\n", double(200.0f * trunk.radius),
                double(trunk.mass()), chops, double(100.0f * share));
    ASSERT_TRUE(fell);
    EXPECT_GE(chops, 15);
    EXPECT_LE(chops, 45);
    EXPECT_LT(share, 0.15f) << "it holds until little is left";
    EXPECT_EQ(tree.kerfs().size(), 1u) << "every chop from the same side deepens the one cut";
    EXPECT_FALSE(tree.standing());
    EXPECT_FALSE(tree.chop(glm::vec3(0.0f, 0.5f, 0.15f), glm::vec3(0, 0, -1), 60.0f).cut) << "down is down";
    // It tips towards the notch, on a hinge at the wood left: past the middle, on the notch's side of what is left.
    const khy::FallStart f = tree.fall();
    EXPECT_GT(f.direction.z, 0.99f);
    EXPECT_NEAR(f.pivot.y, 0.5f, 1e-4f);
    EXPECT_LT(f.pivot.z, 0.0f);
    EXPECT_GT(f.pivot.z, -0.16f);
    EXPECT_NEAR(glm::dot(glm::cross(f.axis, glm::vec3(0, 1, 0)), f.direction), 1.0f, 1e-4f) << "a positive turn about the axis tips it that way";
}

TEST(Felling, TheSameModelIsCutIntoAStumpAndATopWithTheNotchOut) {
    const khy::ModelData model = treeModel();
    const khy::WoodPieces pieces = khy::defaultWoodPieces();
    khy::TreeFelling tree(khy::fitTrunk(model, pieces.felling), pieces.felling);
    for (int i = 0; i < 6; ++i) ASSERT_TRUE(tree.chop(glm::vec3(0.0f, 0.5f, 0.15f), glm::vec3(0, 0, -1), 60.0f).cut);
    for (int i = 0; i < 4; ++i) ASSERT_TRUE(tree.chop(glm::vec3(0.15f, 0.5f, 0.0f), glm::vec3(-1, 0, 0), 60.0f).cut);
    ASSERT_TRUE(tree.standing());
    ASSERT_EQ(tree.kerfs().size(), 2u);
    const khy::FellingCut cut = khy::cutTree(model, tree, pieces);
    const float y = tree.cutHeight(), r = tree.trunk().radiusAt(y);
    size_t before = model.triangleCount();
    EXPECT_GE(cut.stump.triangleCount() + cut.top.triangleCount(), before);
    // The stump: nothing above the notch's floor; the top: nothing below it, nothing inside either wedge.
    for (const khy::ModelMesh& m : cut.stump.meshes)
        for (const khy::ModelVertex& v : m.vertices) ASSERT_LE(v.position.y, y + 1e-4f);
    for (const khy::ModelMesh& m : cut.top.meshes)
        for (const khy::ModelVertex& v : m.vertices) {
            ASSERT_GE(v.position.y, y - 1e-4f);
            for (const khy::Kerf& k : tree.kerfs())
                ASSERT_LE(glm::dot(glm::vec2(v.position.x, v.position.z), k.side) - (v.position.y - y), r - k.depth + 1e-3f);
        }
    // Each closed with fresh wood, a material of its own after the tree's.
    ASSERT_EQ(cut.stump.materials.size(), model.materials.size() + 1);
    ASSERT_EQ(cut.top.materials.size(), model.materials.size() + 1);
    const khy::ModelMesh& stumpFace = cut.stump.meshes.back();
    EXPECT_EQ(stumpFace.material, uint32_t(model.materials.size()));
    for (const khy::ModelVertex& v : stumpFace.vertices) EXPECT_GT(v.normal.y, 0.99f);
    const khy::ModelMesh& topFaces = cut.top.meshes.back();
    EXPECT_EQ(topFaces.material, uint32_t(model.materials.size()));
    size_t down = 0, sloped = 0;
    for (const khy::ModelVertex& v : topFaces.vertices) {
        if (v.normal.y < -0.99f) ++down;
        else if (v.normal.y < -0.6f && v.normal.y > -0.8f) ++sloped; // the wedges' faces, 45 degrees
    }
    EXPECT_GT(down, 3u);
    EXPECT_GT(sloped, 6u) << "both cuts' sloped faces";
    // Every face of fresh wood faces out of its piece (counter-clockwise seen from outside).
    for (const khy::ModelMesh* m : { &stumpFace, &topFaces })
        for (size_t t = 0; t + 2 < m->indices.size(); t += 3) {
            const glm::vec3 a = m->vertices[m->indices[t]].position, b = m->vertices[m->indices[t + 1]].position, c = m->vertices[m->indices[t + 2]].position;
            const glm::vec3 n = glm::cross(b - a, c - a);
            if (glm::length(n) < 1e-9f) continue;
            EXPECT_GT(glm::dot(n, m->vertices[m->indices[t]].normal), 0.0f);
        }
    EXPECT_TRUE(cut.top.splitPart);
    EXPECT_LE(cut.top.boundsMax.y, 7.0f + 1e-4f);
    EXPECT_GE(cut.top.boundsMin.y, y - 1e-4f);
    // The pieces by volume: a stump half a metre high is a block, the 6.5 m above it a log.
    EXPECT_EQ(cut.stumpClass, "block");
    EXPECT_EQ(cut.topClass, "log");
    EXPECT_NEAR(cut.topVolume, kPi * r * r * (6.25f - y), 0.02f);
    EXPECT_NEAR(cut.stumpVolume, kPi * 0.15f * 0.15f * y, 0.002f);
}

// Step 2: what becomes of the top once it is down.
namespace {

// The top of treeModel() once a notch half a metre up felled it.
khy::ModelData felledTop(const khy::ModelData& model, const khy::WoodPieces& pieces, khy::TreeFelling& tree) {
    for (int i = 0; i < 6; ++i) tree.chop(glm::vec3(0.0f, 0.5f, 0.15f), glm::vec3(0, 0, -1), 60.0f);
    return khy::cutTree(model, tree, pieces).top;
}

size_t triangles(const khy::ModelData& m) { return m.triangleCount(); }

} // namespace

TEST(Felling, TheCrownComesApartIntoBranchesAndTheTrunkStaysALog) {
    const khy::ModelData model = treeModel();
    const khy::WoodPieces pieces = khy::defaultWoodPieces();
    khy::TreeFelling tree(khy::fitTrunk(model, pieces.felling), pieces.felling);
    const khy::ModelData top = felledTop(model, pieces, tree);
    const khy::BranchSplit split = khy::splitBranches(top, tree.trunk(), pieces);
    // The crown (y 4..7, radius 1.2) in 1.5 m bands, four ways round: several branches, all of it the crown's.
    EXPECT_GE(split.branches.size(), 4u);
    EXPECT_LE(split.branches.size(), 12u);
    ASSERT_EQ(split.centres.size(), split.branches.size());
    ASSERT_EQ(split.classes.size(), split.branches.size());
    size_t all = triangles(split.log);
    for (const khy::ModelData& b : split.branches) {
        all += triangles(b);
        EXPECT_EQ(b.materials.size(), top.materials.size()) << "a branch keeps the top's materials";
        for (const khy::ModelMesh& m : b.meshes) {
            EXPECT_EQ(m.foliage, khy::FoliagePart::Leaves);
            for (const khy::ModelVertex& v : m.vertices) EXPECT_GT(glm::length(glm::vec2(v.position.x, v.position.z)), 1.0f);
        }
    }
    EXPECT_EQ(all, triangles(top)) << "every triangle goes somewhere, once";
    bool freshWood = false;
    for (const khy::ModelMesh& m : split.log.meshes) {
        EXPECT_NE(m.foliage, khy::FoliagePart::Leaves) << "leaves left on the log";
        freshWood = freshWood || m.name == "cut";
    }
    EXPECT_TRUE(freshWood) << "the log keeps its face of fresh wood";
    // Joined back, the log and its branches are the top again.
    khy::ModelData joined = split.log;
    for (const khy::ModelData& b : split.branches) joined = khy::joinPieces(joined, b);
    EXPECT_EQ(triangles(joined), triangles(top));
    // A tree with no part marked as its trunk: what lies within twice its radius of the middle is the log.
    khy::ModelData plain = model;
    for (khy::ModelMesh& m : plain.meshes) m.foliage = khy::FoliagePart::Unknown;
    khy::TreeFelling plainTree(khy::fitTrunk(plain, pieces.felling), pieces.felling);
    const khy::BranchSplit p2 = khy::splitBranches(felledTop(plain, pieces, plainTree), plainTree.trunk(), pieces);
    EXPECT_FALSE(p2.branches.empty());
    for (const khy::ModelMesh& m : p2.log.meshes)
        for (const khy::ModelVertex& v : m.vertices)
            if (m.name != "cut") { EXPECT_LT(glm::length(glm::vec2(v.position.x, v.position.z)), 0.5f); }
}

TEST(Felling, ALyingLogIsBuckedByChopsAcrossIt) {
    const khy::ModelData model = treeModel();
    const khy::WoodPieces pieces = khy::defaultWoodPieces();
    khy::TreeFelling tree(khy::fitTrunk(model, pieces.felling), pieces.felling);
    const khy::ModelData top = felledTop(model, pieces, tree);
    const khy::Trunk& trunk = tree.trunk();
    const float from = tree.cutHeight(), to = trunk.height;
    // Chops across the grain at 3 m: 60 J takes 25 cm^2 of the 707 cm^2 there; through on the 29th.
    khy::LogKerf kerf;
    int chops = 0;
    khy::ChopResult r;
    do {
        r = khy::chopLog(kerf, trunk, from, to, glm::vec3(0.15f, 3.0f, 0.0f), glm::vec3(-1, 0, 0), 60.0f, pieces.felling);
        ASSERT_TRUE(r.cut);
        ++chops;
    } while (!r.bucked && chops < 100);
    EXPECT_TRUE(r.bucked);
    EXPECT_EQ(chops, 29);
    EXPECT_NEAR(kerf.at, 3.0f, 1e-4f);
    // Along the grain it only splits; off the log or past its ends nothing.
    khy::LogKerf other;
    EXPECT_FALSE(khy::chopLog(other, trunk, from, to, glm::vec3(0.15f, 3.0f, 0.0f), glm::vec3(0, -1, 0), 60.0f, pieces.felling).cut);
    EXPECT_FALSE(khy::chopLog(other, trunk, from, to, glm::vec3(1.0f, 3.0f, 0.0f), glm::vec3(-1, 0, 0), 60.0f, pieces.felling).cut);
    EXPECT_FALSE(khy::chopLog(other, trunk, from, to, glm::vec3(0.15f, 0.2f, 0.0f), glm::vec3(-1, 0, 0), 60.0f, pieces.felling).cut);
    // A chop a metre along starts its cut there.
    khy::chopLog(other, trunk, from, to, glm::vec3(0.15f, 3.0f, 0.0f), glm::vec3(-1, 0, 0), 60.0f, pieces.felling);
    khy::chopLog(other, trunk, from, to, glm::vec3(0.15f, 4.0f, 0.0f), glm::vec3(-1, 0, 0), 60.0f, pieces.felling);
    EXPECT_NEAR(other.at, 4.0f, 1e-4f);
    EXPECT_NEAR(other.area, 60.0f / pieces.felling.toughness, 1e-6f);
    // Through: the same triangles below and above 3 m, each closed with fresh wood (the top's own material for it).
    const khy::BuckCut c = khy::buckLog(top, trunk, from, to, 3.0f, pieces);
    ASSERT_TRUE(c.ok);
    for (const khy::ModelMesh& m : c.lower.meshes)
        for (const khy::ModelVertex& v : m.vertices) ASSERT_LE(v.position.y, 3.0f + 1e-4f);
    for (const khy::ModelMesh& m : c.upper.meshes)
        for (const khy::ModelVertex& v : m.vertices) ASSERT_GE(v.position.y, 3.0f - 1e-4f);
    EXPECT_EQ(c.lower.materials.size(), top.materials.size()) << "no second fresh-wood material";
    EXPECT_EQ(c.lower.meshes.back().name, "cut");
    for (const khy::ModelVertex& v : c.lower.meshes.back().vertices) EXPECT_GT(v.normal.y, 0.99f);
    for (const khy::ModelVertex& v : c.upper.meshes.back().vertices) EXPECT_LT(v.normal.y, -0.99f);
    EXPECT_NEAR(c.lowerVolume, kPi * 0.15f * 0.15f * (3.0f - from), 0.01f);
    EXPECT_EQ(c.lowerClass, "log");
    EXPECT_GT(c.upperVolume, 0.0f);
    // Too near an end: no buck.
    EXPECT_FALSE(khy::buckLog(top, trunk, from, to, from + 0.02f, pieces).ok);
}

// Close-out (85% rule): wood.pieces.json's edges. Numbers out of range are kept in range, text that is no object or has
// an empty class list is refused (and leaves what it was read into as it was), and a piece is classed by its box in any
// order, the last class taking what fits none.
TEST(Felling, WoodPiecesKeepTheirNumbersInRangeAndRefuseBadText) {
    khy::WoodPieces read;
    std::string why;
    ASSERT_TRUE(khy::woodPiecesFromText("{\"felling\": {\"toughness\": 0, \"strength\": -5, \"density\": 0, \"crownShare\": -1, "
                                        "\"hingeSnap\": 200, \"branchSnap\": 0, \"debrisFade\": 9999}}",
                                        read, &why))
        << why;
    EXPECT_FLOAT_EQ(read.felling.toughness, 1.0f);
    EXPECT_FLOAT_EQ(read.felling.strength, 1.0f);
    EXPECT_FLOAT_EQ(read.felling.density, 1.0f);
    EXPECT_FLOAT_EQ(read.felling.crownShare, 0.0f);
    EXPECT_FLOAT_EQ(read.felling.hingeSnap, 89.0f);
    EXPECT_FLOAT_EQ(read.felling.branchSnap, 0.1f);
    EXPECT_FLOAT_EQ(read.felling.debrisFade, 600.0f);
    EXPECT_EQ(read.classes.size(), khy::defaultWoodPieces().classes.size()) << "no classes given: the defaults";

    const float before = read.felling.toughness;
    EXPECT_FALSE(khy::woodPiecesFromText("[1, 2]", read, &why));
    EXPECT_NE(why.find("not an object"), std::string::npos) << why;
    EXPECT_FALSE(khy::woodPiecesFromText("{\"classes\": []}", read, &why));
    EXPECT_NE(why.find("not a list of classes"), std::string::npos) << why;
    EXPECT_FALSE(khy::woodPiecesFromText("{\"classes\": \"log\"}", read, nullptr)) << "no error text asked for: still refused";
    EXPECT_FLOAT_EQ(read.felling.toughness, before) << "a refused text changes nothing";

    khy::WoodPieces none;
    none.classes.clear();
    EXPECT_EQ(khy::classifyPiece(none, 1.0f, glm::vec3(1.0f)), "debris") << "no classes at all";

    khy::WoodPieces mine;
    ASSERT_TRUE(khy::woodPiecesFromText("{\"classes\": [{\"name\": \"plank\", \"minVolume\": 0.001, \"maxThinness\": 0.25}, "
                                        "{\"name\": \"chunk\", \"minVolume\": 0.001, \"minSide\": -3}, {\"name\": \"bits\"}]}",
                                        mine, &why))
        << why;
    ASSERT_EQ(mine.classes.size(), 3u);
    EXPECT_FLOAT_EQ(mine.classes[1].minSide, 0.0f) << "a negative least side is none";
    // 1 m x 0.2 m x 0.02 m: thin, a plank, whichever way round its box is given (and signs don't matter).
    EXPECT_EQ(khy::classifyPiece(mine, 0.004f, glm::vec3(0.02f, -1.0f, 0.2f)), "plank");
    // A cube of the same volume is too thick for a plank: the next class.
    EXPECT_EQ(khy::classifyPiece(mine, 0.004f, glm::vec3(0.16f)), "chunk");
    // Too small for both: the last class.
    EXPECT_EQ(khy::classifyPiece(mine, 0.0001f, glm::vec3(0.05f)), "bits");
    // A flat box with no length can't be measured for thinness: not a plank.
    EXPECT_EQ(khy::classifyPiece(mine, 0.004f, glm::vec3(0.0f)), "chunk");
}
