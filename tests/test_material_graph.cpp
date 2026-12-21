// Material graphs (task 220b, khy/MaterialGraph.h): nodes, the checker, baking, tiling and the files written.
#include "TestEnv.h"
#include "khy/MaterialGraph.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace khy;

namespace {

// Bricks into a colour ramp, bevel as height, made of brick: what the cookbook recipe makes.
NodeGraph brickWall() {
    NodeGraph g;
    std::string error;
    const bool ok = matgraph::fromParts("brick_wall",
                                        { { "bricks", "bricks", { { "rows", "8" }, { "columns", "4" } } },
                                          { "tone", "ramp", { { "low", "0.3 0.1 0.08" }, { "high", "0.7 0.3 0.2" } } },
                                          { "mortar", "color", { { "value", "0.75 0.72 0.68" } } },
                                          { "wall", "mix", {} },
                                          { "out", "output", { { "roughness", "0.85" }, { "physical", "brick" } } } },
                                        { "bricks.cell -> tone.t", "mortar.color -> wall.a", "tone.color -> wall.b", "bricks.mask -> wall.t",
                                          "wall.color -> out.color", "bricks.bevel -> out.height" },
                                        g, &error);
    EXPECT_TRUE(ok) << error;
    return g;
}

int countErrors(const std::vector<GraphIssue>& issues) {
    int n = 0;
    for (const GraphIssue& i : issues) n += i.error ? 1 : 0;
    return n;
}

} // namespace

TEST(MaterialGraph, TheLibraryHasTheOutputAndThePatterns) {
    const NodeLibrary& lib = matgraph::library();
    for (const char* t : { "mat:output", "mat:noise", "mat:cells", "mat:bricks", "mat:checker", "mat:ramp", "mat:mix", "mat:math", "mat:remap" })
        EXPECT_NE(lib.find(t), nullptr) << t;
    EXPECT_EQ(lib.find("call:print"), nullptr); // a material graph has no Lua nodes
}

TEST(MaterialGraph, ANewGraphBakesWithoutProblems) {
    const NodeGraph g = matgraph::newGraph("stone");
    EXPECT_EQ(countErrors(matgraph::check(g)), 0);
    std::string error;
    const matgraph::Maps m = matgraph::bake(g, 32, &error);
    ASSERT_EQ(m.size, 32) << error;
    EXPECT_EQ(m.albedo.size(), size_t(32 * 32 * 4));
    EXPECT_EQ(m.normal.size(), size_t(32 * 32 * 4));
}

TEST(MaterialGraph, TheCheckerFindsWhatIsWrong) {
    NodeGraph none;
    none.add("mat:noise", glm::vec2(0.0f));
    auto issues = matgraph::check(none);
    ASSERT_FALSE(issues.empty());
    EXPECT_EQ(issues.front().code, "M001"); // no output

    NodeGraph two = matgraph::newGraph("x");
    two.add("mat:output", glm::vec2(0.0f));
    issues = matgraph::check(two);
    EXPECT_TRUE(std::any_of(issues.begin(), issues.end(), [](const GraphIssue& i) { return i.code == "M003"; }));

    NodeGraph typed = matgraph::newGraph("x");
    for (GraphNode& n : typed.nodes)
        if (n.type == "mat:output") n.values["roughness"] = "very";
    issues = matgraph::check(typed);
    EXPECT_TRUE(std::any_of(issues.begin(), issues.end(), [](const GraphIssue& i) { return i.code == "M006" && i.pin == "roughness"; }));

    NodeGraph op = matgraph::newGraph("x");
    const int m = op.add("mat:math", glm::vec2(0.0f));
    op.find(m)->values["op"] = "sideways";
    issues = matgraph::check(op);
    // The maths node isn't wired in: its op is still checked only when it is used, and the node is a hint.
    EXPECT_TRUE(std::any_of(issues.begin(), issues.end(), [](const GraphIssue& i) { return i.code == "M008" && !i.error; }));
    for (GraphNode& n : op.nodes)
        if (n.type == "mat:output") op.connect(matgraph::library(), { m, "value", n.id, "metallic" });
    issues = matgraph::check(op);
    EXPECT_TRUE(std::any_of(issues.begin(), issues.end(), [](const GraphIssue& i) { return i.code == "M007"; }));
    EXPECT_EQ(matgraph::bake(op, 16).size, 0); // an error: nothing baked
}

TEST(MaterialGraph, PartsAndWiresMakeAGraph) {
    const NodeGraph g = brickWall();
    EXPECT_EQ(g.nodes.size(), 5u);
    EXPECT_EQ(g.links.size(), 6u);
    EXPECT_EQ(countErrors(matgraph::check(g)), 0);
    // The output is the rightmost.
    float right = -1e9f, outX = 0.0f;
    for (const GraphNode& n : g.nodes) {
        right = std::max(right, n.pos.x);
        if (n.type == "mat:output") outX = n.pos.x;
    }
    EXPECT_EQ(outX, right);

    NodeGraph bad;
    std::string error;
    EXPECT_FALSE(matgraph::fromParts("x", { { "a", "sparkles", {} } }, {}, bad, &error));
    EXPECT_NE(error.find("sparkles"), std::string::npos);
    EXPECT_FALSE(matgraph::fromParts("x", { { "a", "noise", { { "colour", "1" } } } }, {}, bad, &error));
    EXPECT_FALSE(matgraph::fromParts("x", { { "a", "noise", {} }, { "o", "output", {} } }, { "a.value o.color" }, bad, &error));
}

TEST(MaterialGraph, BricksHaveMortarAndColour) {
    const NodeGraph g = brickWall();
    // Row 0 starts at v = 0: the joint along the bottom edge is mortar, the middle of the first brick is brick.
    const matgraph::Sample joint = matgraph::sample(g, 0.1f, 0.001f);
    const matgraph::Sample brick = matgraph::sample(g, 0.125f, 1.0f / 16.0f);
    EXPECT_NEAR(joint.color.r, 0.75f, 1e-3f);
    EXPECT_NEAR(brick.roughness, 0.85f, 1e-5f);
    EXPECT_GT(brick.height, joint.height); // the bevel rises to the face
    EXPECT_LT(brick.color.r, 0.71f);
}

TEST(MaterialGraph, EveryMapTiles) {
    // Noise and cells at scales that aren't whole numbers still tile: the left column continues the right, the top the
    // bottom, about as smoothly as two neighbours inside the image.
    NodeGraph g;
    std::string error;
    ASSERT_TRUE(matgraph::fromParts("t",
                                    { { "n", "noise", { { "scale", "5.3" }, { "octaves", "5" } } },
                                      { "c", "cells", { { "scale", "6.6" } } },
                                      { "mix", "math", { { "op", "add" } } },
                                      { "g", "grey", {} },
                                      { "out", "output", {} } },
                                    { "n.value -> mix.a", "c.distance -> mix.b", "mix.value -> g.value", "g.color -> out.color", "n.value -> out.height" },
                                    g, &error))
        << error;
    const int n = 64;
    const matgraph::Maps m = matgraph::bake(g, n);
    ASSERT_EQ(m.size, n);
    auto at = [&](int x, int y) { return float(m.albedo[(size_t(y) * n + size_t(x)) * 4]); };
    double across = 0.0, inside = 0.0, down = 0.0;
    for (int y = 0; y < n; ++y) {
        across += double(std::abs(at(n - 1, y) - at(0, y)));
        inside += double(std::abs(at(n / 2, y) - at(n / 2 + 1, y)));
    }
    for (int x = 0; x < n; ++x) down += double(std::abs(at(x, n - 1) - at(x, 0)));
    EXPECT_LT(across, inside * 2.0 + 64.0);
    EXPECT_LT(down, inside * 2.0 + 64.0);
}

TEST(MaterialGraph, HeightMakesNormalsThatLeanDownhill) {
    // Height rising to the right (a ramp in u): the normals lean left (-x), up stays +z.
    NodeGraph g;
    std::string error;
    ASSERT_TRUE(matgraph::fromParts("ramp", { { "uv", "uv", {} }, { "out", "output", { { "bump", "10" } } } }, { "uv.u -> out.height" }, g, &error)) << error;
    const matgraph::Maps m = matgraph::bake(g, 32);
    ASSERT_EQ(m.size, 32);
    const uint8_t* mid = &m.normal[(size_t(16) * 32 + 16) * 4];
    EXPECT_LT(int(mid[0]), 100); // x < 0
    EXPECT_NEAR(int(mid[1]), 128, 2);
    EXPECT_GT(int(mid[2]), 128);
}

TEST(MaterialGraph, TheSameGraphBakesTheSameMaps) {
    const NodeGraph g = matgraph::newGraph("same");
    EXPECT_EQ(matgraph::bake(g, 24).albedo, matgraph::bake(g, 24).albedo);
    NodeGraph other = g;
    for (GraphNode& n : other.nodes)
        if (n.type == "mat:noise") n.values["seed"] = "2";
    EXPECT_NE(matgraph::bake(g, 24).albedo, matgraph::bake(other, 24).albedo);
}

TEST(MaterialGraph, JsonKeepsTheKindAndReadsBack) {
    const NodeGraph g = brickWall();
    const std::string json = matgraph::toJson(g);
    EXPECT_TRUE(matgraph::isMaterialGraph(json));
    EXPECT_FALSE(matgraph::isMaterialGraph(g.toJson()));
    const NodeGraph back = NodeGraph::fromJson(json, "brick_wall.matgraph.json");
    EXPECT_EQ(back.toJson(), g.toJson());
}

TEST(MaterialGraph, WriteMapsWritesPngsTheMtlAndAPreview) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_matgraph_test";
    std::filesystem::remove_all(dir);
    const matgraph::Maps m = matgraph::bake(brickWall(), 32);
    EXPECT_EQ(m.physical, "brick");
    matgraph::Files files;
    std::string error;
    ASSERT_TRUE(matgraph::writeMaps(m, dir, "brick_wall", &files, &error)) << error;
    for (const auto& f : { files.albedo, files.normal, files.roughness, files.metallic, files.emission, files.mtl, files.preview })
        EXPECT_TRUE(std::filesystem::is_regular_file(f)) << f;
    std::ifstream in(files.mtl);
    std::stringstream text;
    text << in.rdbuf();
    for (const char* key : { "newmtl brick_wall", "map_Kd albedo.png", "norm normal.png", "map_Pr roughness.png", "map_Pm metallic.png" })
        EXPECT_NE(text.str().find(key), std::string::npos) << key;
    EXPECT_EQ(text.str().find("map_Ke"), std::string::npos); // it doesn't glow
    in.close(); // Windows can't remove a file that is open
    std::filesystem::remove_all(dir);
}
