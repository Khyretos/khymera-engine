// The Effects panel and the Sound Graph change their JSON while they draw it (code review R44 and R47).
#include "../engine/src/modules/EditorJsonStep.h"

#include <gtest/gtest.h>

#include <vector>

using nlohmann::json;

TEST(EditorJsonStep, WhatThePanelIsDrawingStaysWhereItWas) {
    json graph = { { "nodes", json::array({ { { "id", "tone" }, { "freq", 440 } }, { { "id", "out" } } }) } };
    std::vector<json> undo;
    json kept;
    const json* picked = &graph["nodes"][0]; // the panel, halfway through this node's settings
    json next = graph;
    next["nodes"][0]["freq"] = 220;
    khy::editor::replaceKeepingOld(graph, next, true, undo, kept);
    ASSERT_EQ(undo.size(), 1u);
    EXPECT_EQ(picked, &undo.back()["nodes"][0]) << "the node it points at was freed";
    EXPECT_EQ((*picked)["freq"], 440);
    EXPECT_EQ(graph["nodes"][0]["freq"], 220);

    // The next bit of the same drag: no undo step, and still nothing freed under the panel.
    picked = &graph["nodes"][0];
    next["nodes"][0]["freq"] = 110;
    khy::editor::replaceKeepingOld(graph, next, false, undo, kept);
    EXPECT_EQ(undo.size(), 1u);
    EXPECT_EQ(picked, &kept["nodes"][0]);
    EXPECT_EQ(graph["nodes"][0]["freq"], 110);
    EXPECT_EQ(undo.back()["nodes"][0]["freq"], 440) << "undo goes back to before the drag";
}
