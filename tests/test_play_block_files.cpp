// Blocks from files (docs/PLAY_TO_MAKE.md "Blocks from files", ENG-F51):
// the palette as data, and the sandbox's launcher, trampoline, goal and
// maker, which are only files (games/sandbox/blocks/), run as the Lua their
// recipes compile to over a fake world.

#include "khy/NodeGraph.h"
#include "khy/PlayBlocks.h"
#include "khy/PlayScript.h"
#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"

#include "FakePlayWorld.h"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace khy;

namespace {

std::string readFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

const std::filesystem::path kBlockDir = std::filesystem::path(KHY_SOURCE_DIR) / "games/sandbox/blocks";

// The sandbox's block files, by id.
std::map<std::string, PlayBlock> sandboxBlocks() {
    std::map<std::string, PlayBlock> out;
    for (const auto& entry : std::filesystem::directory_iterator(kBlockDir)) {
        std::vector<PlayBlock> blocks;
        std::string error;
        EXPECT_TRUE(playBlocksFromText(readFile(entry.path()), blocks, &error)) << entry.path() << ": " << error;
        for (const PlayBlock& b : blocks) out[b.id] = b;
    }
    return out;
}

} // namespace

TEST(PlayBlockFiles, ReadsABlockWithItsRecipe) {
    const std::string yaml = "blocks:\n"
                             "  - id: lamp\n"
                             "    label: Lamp\n"
                             "    assets: [SM_Prop_Lamp_01, SM_Prop_Lamp_02]\n"
                             "    fixed: true\n"
                             "    scale: 0.5\n"
                             "    recipe:\n"
                             "      nodes: [{ id: 1, type: \"event:Clicked\", pos: [0, 0] }]\n"
                             "  - id: dog\n"
                             "    label: Dog\n"
                             "    kind: animal\n"
                             "    species: dog\n"
                             "    assets: Dog\n";
    std::vector<PlayBlock> blocks;
    std::string error;
    ASSERT_TRUE(playBlocksFromText(yaml, blocks, &error)) << error;
    ASSERT_EQ(blocks.size(), 2u);
    EXPECT_EQ(blocks[0].id, "lamp");
    EXPECT_EQ(blocks[0].kind, PlayBlockKind::Prop) << "prop is the default";
    EXPECT_EQ(blocks[0].assets, (std::vector<std::string>{ "SM_Prop_Lamp_01", "SM_Prop_Lamp_02" }));
    EXPECT_TRUE(blocks[0].fixed);
    EXPECT_FLOAT_EQ(blocks[0].scale, 0.5f);
    const NodeGraph recipe = playBlockRecipe(blocks[0]);
    ASSERT_EQ(recipe.nodes.size(), 1u);
    EXPECT_EQ(recipe.nodes[0].type, "event:Clicked");
    EXPECT_EQ(recipe.name, "Lamp") << "a recipe without a name takes the block's label";
    EXPECT_EQ(blocks[1].kind, PlayBlockKind::Animal);
    EXPECT_EQ(blocks[1].species, "dog");
    EXPECT_EQ(blocks[1].assets, (std::vector<std::string>{ "Dog" })) << "one asset may be written without a list";

    // Back to JSON and in again: the same blocks.
    std::vector<PlayBlock> again;
    ASSERT_TRUE(playBlocksFromText(playBlocksToJson(blocks), again, &error)) << error;
    EXPECT_EQ(playBlocksToJson(again), playBlocksToJson(blocks));

    // A file may be just one block.
    ASSERT_TRUE(playBlocksFromText(R"({ "id": "cone", "label": "Cone", "assets": ["SM_Prop_Cone_01"] })", again, &error)) << error;
    ASSERT_EQ(again.size(), 1u);
    EXPECT_TRUE(again[0].recipe.empty());
}

TEST(PlayBlockFiles, RefusesWhatCannotBeABlock) {
    PlayBlock x;
    x.id = "x";
    x.label = "X";
    x.assets = { "a" };
    const std::vector<PlayBlock> before{ x };
    const std::vector<std::pair<std::string, std::string>> bad = {
        { R"({ "label": "Lamp", "assets": ["a"] })", "id" },
        { R"({ "id": "lamp", "assets": ["a"] })", "label" },
        { R"({ "id": "lamp", "label": "Lamp", "assets": [] })", "assets" },
        { R"({ "id": "lamp", "label": "Lamp", "kind": "vehicle", "assets": ["a"] })", "vehicle" },
        { R"({ "id": "lamp", "label": "Lamp", "assets": ["a"], "scale": 0 })", "scale" },
        { R"({ "id": "lamp", "label": "Lamp", "assets": ["a"], "recipe": { "nodes": [{ "id": 0, "type": "x" }] } })", "recipe" },
        { R"({ "blocks": [ { "id": "a", "label": "A", "assets": ["a"] }, { "id": "a", "label": "B", "assets": ["b"] } ] })", "two blocks" },
        { "{ not json", "" },
    };
    for (const auto& [text, why] : bad) {
        std::vector<PlayBlock> out = before;
        std::string error;
        EXPECT_FALSE(playBlocksFromText(text, out, &error)) << text;
        EXPECT_NE(error.find(why), std::string::npos) << text << " -> " << error;
        EXPECT_EQ(out.size(), 1u) << "a refused file changes nothing";
    }
}

TEST(PlayBlockFiles, AFileReplacesABlockOfTheSameName) {
    std::vector<PlayBlock> palette = defaultPlayBlocks();
    const size_t n = palette.size();
    std::vector<PlayBlock> mine;
    std::string error;
    ASSERT_TRUE(playBlocksFromText(R"({ "blocks": [ { "id": "ball", "label": "Beach ball", "assets": ["SM_Beach_Ball"] },
                                                   { "id": "lamp", "label": "Lamp", "assets": ["SM_Lamp"] } ] })",
                                   mine, &error))
        << error;
    mergePlayBlocks(palette, mine);
    ASSERT_EQ(palette.size(), n + 1);
    const auto ball = std::find_if(palette.begin(), palette.end(), [](const PlayBlock& b) { return b.id == "ball"; });
    ASSERT_NE(ball, palette.end());
    EXPECT_EQ(ball->label, "Beach ball");
    EXPECT_EQ(palette.back().id, "lamp");
    // A block without its own recipe keeps the engine's (the bat's).
    PlayBlock bat;
    bat.id = "bat";
    EXPECT_FALSE(playBlockRecipe(bat).empty());
}

TEST(PlayBlockFiles, TheSandboxsBlocksAreFiles) {
    const std::map<std::string, PlayBlock> blocks = sandboxBlocks();
    for (const char* id : { "launcher", "trampoline", "goal", "maker" }) {
        ASSERT_TRUE(blocks.count(id)) << id;
        EXPECT_TRUE(blocks.at(id).fixed) << id << " stands where it is put";
        EXPECT_FALSE(blocks.at(id).recipe.empty()) << id;
    }
}

#if KHY_ENABLE_LUA

namespace {

struct BlockRun {
    ScriptVM vm;
    FakePlayWorld world;
    CompiledGraph compiled;
    bool ran = false;
    explicit BlockRun(const PlayBlock& b) {
        bindPlayBlocks(vm, world);
        CompileOptions o;
        o.source = "graph:recipe:" + b.id;
        o.block = b.id;
        compiled = compileGraph(playBlockRecipe(b), NodeLibrary::fromApi(vm.apiFunctions(), vm.apiEvents()), o);
        ran = vm.reloadString(compiled.lua, o.source);
    }
    std::string why() const { return (vm.errors().empty() ? std::string() : vm.errors().back().message) + "\n" + compiled.lua; }
    void touch(uint32_t thing, uint32_t other) {
        firePlayTouched(vm, { thing, other, world.blockOf(other), world.position(thing), world.blockOf(thing) });
    }
};

} // namespace

TEST(PlayBlockFilesLua, TheTrampolineThrowsUpWhatLandsOnIt) {
    BlockRun r(sandboxBlocks().at("trampoline"));
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    const uint32_t pad = r.world.add("trampoline"), ball = r.world.add("ball", glm::vec3(0, 0.3f, 0)), crate = r.world.add("crate");
    r.touch(pad, ball);
    ASSERT_EQ(r.world.pushes.size(), 1u);
    EXPECT_EQ(r.world.pushes[0].first, ball);
    EXPECT_EQ(r.world.pushes[0].second, glm::vec3(0.0f, 9.0f, 0.0f));
    EXPECT_EQ(r.world.sounds, (std::vector<std::string>{ "rubber" }));
    r.touch(crate, ball); // a crate isn't a trampoline: nothing
    EXPECT_EQ(r.world.pushes.size(), 1u);
    EXPECT_TRUE(r.vm.errors().empty()) << r.why();
}

TEST(PlayBlockFilesLua, ABallInTheGoalScores) {
    BlockRun r(sandboxBlocks().at("goal"));
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    const uint32_t goal = r.world.add("goal"), ball = r.world.add("ball"), person = r.world.add("person");
    r.touch(goal, person);
    EXPECT_EQ(r.world.points, 0.0) << "a person walking into it is no goal";
    r.touch(goal, ball);
    r.touch(goal, ball);
    EXPECT_EQ(r.world.points, 2.0);
    EXPECT_EQ(r.world.said, (std::vector<std::string>{ "Goal! Score 1", "Goal! Score 2" }));
    EXPECT_TRUE(r.vm.errors().empty()) << r.why();
}

TEST(PlayBlockFilesLua, TheLauncherShootsABallTheWayItFaces) {
    BlockRun r(sandboxBlocks().at("launcher"));
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    const uint32_t launcher = r.world.add("launcher", glm::vec3(2, 0, 3));
    r.world.things[launcher].facing = glm::vec3(1, 0, 0);
    firePlayClicked(r.vm, launcher, glm::vec3(2, 0.5f, 3), "launcher");
    ASSERT_TRUE(r.vm.errors().empty()) << r.why();
    ASSERT_EQ(r.world.all("ball").size(), 1u);
    const uint32_t ball = r.world.all("ball")[0];
    EXPECT_EQ(r.world.position(ball), glm::vec3(3, 1, 3)) << "a metre in front of it, a metre up";
    ASSERT_EQ(r.world.pushes.size(), 1u);
    EXPECT_EQ(r.world.pushes[0].first, ball);
    EXPECT_EQ(r.world.pushes[0].second, glm::vec3(12, 5, 0)) << "off the way it faces, and up";
    r.vm.updateTimers(r.vm.now() + 9.0);
    EXPECT_FALSE(r.world.exists(ball)) << "the ball goes again after 8 seconds";
}

TEST(PlayBlockFilesLua, EachMakerBringsOutItsOwnBalls) {
    BlockRun r(sandboxBlocks().at("maker"));
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    const uint32_t a = r.world.add("maker", glm::vec3(0, 0, 0));
    const uint32_t b = r.world.add("maker", glm::vec3(5, 0, 0));
    (void)a;
    (void)b;
    double t = r.vm.now();
    r.vm.updateTimers(t += 3.1);
    ASSERT_TRUE(r.vm.errors().empty()) << r.why();
    std::vector<glm::vec3> at;
    for (uint32_t ball : r.world.all("ball")) at.push_back(r.world.position(ball));
    ASSERT_EQ(at.size(), 2u) << "one each, every 3 seconds";
    EXPECT_EQ(at[0], glm::vec3(0, 1.2f, 0));
    EXPECT_EQ(at[1], glm::vec3(5, 1.2f, 0));
    for (int i = 0; i < 6; ++i) r.vm.updateTimers(t += 3.0);
    EXPECT_LE(r.world.all("ball").size(), 8u) << "each goes after 10 seconds, so they never pile up";
    EXPECT_GE(r.world.all("ball").size(), 6u);
}

TEST(PlayBlockFilesLua, FacingAndAllInLua) {
    ScriptVM vm;
    FakePlayWorld world;
    bindPlayBlocks(vm, world);
    world.add("crate");
    world.add("ball");
    world.add("crate");
    world.things[3].facing = glm::vec3(0, 0, -1);
    ASSERT_TRUE(vm.reloadString("play.say(#play.all('crate')) play.say(play.all('crate')[2]) play.say(#play.all('cow'))\n"
                                "play.say(play.facing(3).z) play.say(tostring(play.facing(99)))",
                                "test"))
        << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    EXPECT_EQ(world.said, (std::vector<std::string>{ "2", "3", "0", "-1.0", "nil" }));
}

#endif
