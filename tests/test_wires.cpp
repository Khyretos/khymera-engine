// Scene wires (khy/Wires.h): an output reaches an input along a wire, after its delay, once or always; unknown
// inputs fall through to the owner; the set saves and loads; it reads back as Lua.
#include "TestEnv.h"
#include "khy/Wires.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

khy::Wire wire(const char* from, const char* output, const char* to, const char* input, float delay = 0.0f) {
    khy::Wire w;
    w.from = from;
    w.output = output;
    w.to = to;
    w.input = input;
    w.delay = delay;
    return w;
}

} // namespace

TEST(Wires, AnOutputReachesTheInputItIsWiredTo) {
    khy::WireBus bus;
    khy::WireSet set;
    set.wires.push_back(wire("pad", "onEnter", "door", "open"));
    bus.setWires(set);
    std::vector<std::string> got;
    khy::WireThing door;
    door.name = "door";
    bus.addThing(door, { { "open", [&](const std::string& a) { got.push_back("open:" + a); } } });
    EXPECT_EQ(bus.fire("pad", "onEnter", "player"), 1);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0], "open:player");
    EXPECT_EQ(bus.fire("pad", "onLeave"), 0) << "no wire from that output";
    EXPECT_EQ(bus.sent(0), 1u);
    ASSERT_NE(bus.thing("door"), nullptr);
    EXPECT_EQ(bus.thing("door")->inputs.size(), 1u) << "the handlers name its inputs";
}

TEST(Wires, ADelayWaitsAndOnceWorksOnce) {
    khy::WireBus bus;
    khy::WireSet set;
    set.wires.push_back(wire("pad", "onEnter", "door", "open", 0.5f));
    set.wires.back().once = true;
    set.wires.back().arg = "slow";
    bus.setWires(set);
    std::vector<std::string> got;
    khy::WireThing door;
    door.name = "door";
    bus.addThing(door, { { "open", [&](const std::string& a) { got.push_back(a); } } });
    bus.fire("pad", "onEnter");
    EXPECT_TRUE(got.empty());
    EXPECT_EQ(bus.pending(), 1u);
    bus.update(0.3f);
    EXPECT_TRUE(got.empty());
    bus.update(0.3f);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0], "slow") << "the wire's own argument when the output gives none";
    EXPECT_EQ(bus.fire("pad", "onEnter"), 0) << "once is once";
    EXPECT_GT(bus.lastSent(0), 0.5);
}

TEST(Wires, AnInputNoThingHasGoesToTheOwner) {
    khy::WireBus bus;
    khy::WireSet set;
    set.wires.push_back(wire("button", "onPress", "lamp", "toggle"));
    bus.setWires(set);
    std::string seen;
    bus.unhandled = [&](const std::string& to, const std::string& input, const std::string&, const std::string& from, const std::string& output) {
        seen = from + "." + output + "->" + to + "." + input;
        return true;
    };
    bus.fire("button", "onPress");
    EXPECT_EQ(seen, "button.onPress->lamp.toggle");
    EXPECT_FALSE(khy::WireBus().send("nothing", "x"));
}

TEST(Wires, ThingsGoWithTheirScript) {
    khy::WireBus bus;
    khy::WireThing a, b;
    a.name = "a";
    a.source = "level.lua";
    b.name = "b";
    bus.addThing(a);
    bus.addThing(b);
    bus.removeFrom("level.lua");
    EXPECT_EQ(bus.thing("a"), nullptr);
    EXPECT_NE(bus.thing("b"), nullptr);
}

TEST(Wires, SavedLoadedAndReadBackAsLua) {
    khy::WireSet set;
    set.wires.push_back(wire("pad", "onEnter", "door", "open", 1.5f));
    set.wires.back().once = true;
    set.wires.push_back(wire("pad", "onLeave", "door", "close"));
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_wires_test";
    std::filesystem::create_directories(dir);
    const std::string file = (dir / "wires.json").string();
    std::string why;
    ASSERT_TRUE(set.save(file, &why)) << why;
    khy::WireSet back;
    ASSERT_TRUE(back.load(file, &why)) << why;
    ASSERT_EQ(back.wires.size(), 2u);
    EXPECT_FLOAT_EQ(back.wires[0].delay, 1.5f);
    EXPECT_TRUE(back.wires[0].once);
    EXPECT_EQ(back.wires[1].input, "close");
    const std::string lua = back.toLua();
    EXPECT_NE(lua.find("wire.on(\"pad\", \"onEnter\""), std::string::npos) << lua;
    EXPECT_NE(lua.find("timer.Simple(1.5"), std::string::npos) << lua;
    EXPECT_NE(lua.find("wire.send(\"door\", \"close\", arg)"), std::string::npos) << lua;
    std::filesystem::remove_all(dir);
    khy::WireSet none;
    EXPECT_TRUE(none.load((dir / "missing.json").string())) << "a missing file is no wires";
    EXPECT_FALSE(none.fromJson("[1]"));
    EXPECT_TRUE(none.fromJson(R"({"wires":[{"from":"a"}]})"));
    EXPECT_TRUE(none.empty()) << "half a wire is dropped";
}

TEST(Wires, OwnedWiresWorkLikeTheScenesAndGoWithTheirOwner) {
    khy::WireBus bus;
    int opened = 0;
    khy::WireThing door;
    door.name = "door";
    bus.addThing(door, { { "open", [&](const std::string&) { ++opened; } } });
    bus.addOwned("copy#1", { wire("copy#1", "onUse", "door", "open"), wire("copy#1", "onUse", "door", "open", 0.5f) });
    EXPECT_EQ(bus.fire("copy#1", "onUse"), 2);
    EXPECT_EQ(opened, 1) << "the delayed one waits";
    bus.update(0.6f);
    EXPECT_EQ(opened, 2);
    bus.removeOwned("copy#1");
    EXPECT_EQ(bus.fire("copy#1", "onUse"), 0);
    EXPECT_EQ(bus.ownedCount(), 0u);
}
