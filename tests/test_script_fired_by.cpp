// The events graph's data (task 158 filler, docs/EDITOR.md "The events graph"): hook.Run counts who ran each
// event, the engine (C++, no script running) as "".
#include "kke/ScriptVM.h"

#include <gtest/gtest.h>

using namespace kke;

TEST(ScriptVM, ListingSaysWhoRanEachEvent) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(
      hook.Add("Think", "relay", function() hook.Run("Door") end)
      hook.Add("Door", "listener", function() end)
    )", "relay.lua"));
    for (int i = 0; i < 3; ++i) vm.callHookWith("Think", [](lua_State*) { return 0; });
    const ScriptVM::Listing l = vm.listing();
    ASSERT_TRUE(l.firedBy.count("Think"));
    EXPECT_EQ(l.firedBy.at("Think").at(""), 3u) << "the engine ran Think";
    ASSERT_TRUE(l.firedBy.count("Door"));
    EXPECT_EQ(l.firedBy.at("Door").at("relay.lua"), 3u) << "relay.lua's Think ran Door";
    EXPECT_EQ(l.fired.at("Door"), 3u);
}
