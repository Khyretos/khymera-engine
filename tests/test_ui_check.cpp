// Task 74: a wrong id in a script and a binding to nothing in a page are found as text, with file and line.
#include "khy/UiCheck.h"

#include <gtest/gtest.h>

using namespace khy::uicheck;

namespace {
const char* kHud = R"(<rml>
<head><link type="text/rcss" href="hud.rcss"/></head>
<body>
  <div id="score">0</div>
  <!-- <div id="old"></div> -->
  <span id="lives">{{lives}}</span>
</body>
</rml>
)";
const char* kScript = R"(local hud = ui.load("hud.rml")
ui.text(hud, "score", "1")
ui.text(hud, "scor", "2")
-- ui.text(hud, "nothing", "commented out")
)";
std::optional<std::string> readHud(const std::string& name) {
    if (name == "hud.rml") return std::string(kHud);
    return std::nullopt;
}
} // namespace

TEST(UiCheck, AWrongIdAndAWrongBindingGiveExactlyTwoProblems) {
    const std::vector<Finding> wrongId = ids("scripts/hud.lua", kScript, readHud);
    const std::vector<Finding> wrongBinding = bindings("scripts/hud.rml", kHud);
    ASSERT_EQ(wrongId.size(), 1u);
    ASSERT_EQ(wrongBinding.size(), 1u);
    EXPECT_EQ(wrongId[0].message(), "scripts/hud.lua:3: ui.text: hud.rml has no element with id 'scor'");
    EXPECT_EQ(wrongBinding[0].file, "scripts/hud.rml");
    EXPECT_EQ(wrongBinding[0].line, 6) << "the line of {{lives}}";
    EXPECT_NE(wrongBinding[0].text.find("'lives'"), std::string::npos);
    EXPECT_EQ(wrongId.size() + wrongBinding.size(), 2u);
}

TEST(UiCheck, AnIdInACommentIsNotAnId) {
    EXPECT_EQ(idsOf(kHud), (std::set<std::string>{ "score", "lives" }));
}

TEST(UiCheck, PublishedNamesAndRowNamesAreNotReported) {
    const std::string page = R"rml(<body data-model="hud">
<div data-if="open && score > 3">
<div data-for="seat, s : seats" data-class-empty="!seat.joined" data-attr-data-seat="s">{{seat.name}} {{s_index}}</div>
<span data-for="seats">{{it.name}} {{it_index}}</span>
<button data-event-click="close(open)">x</button>
</div>
</body>)rml";
    EXPECT_TRUE(bindings("hud.rml", page, { "open", "score", "seats", "close" }).empty());
    const std::vector<Finding> none = bindings("hud.rml", page, {});
    ASSERT_GE(none.size(), 4u) << "the game publishes nothing: data-model, open, score and seats are all reported";
    EXPECT_EQ(none.front().line, 1);
    EXPECT_NE(none.front().text.find("data-model"), std::string::npos);
}

TEST(UiCheck, MembersStringsAndNumbersAreNotNames) {
    const std::string page = "<p>{{ 'text' }} {{ 3.5 }} {{ list.size }}</p>";
    const std::vector<Finding> f = bindings("a.rml", page, { "list" });
    EXPECT_TRUE(f.empty());
}

TEST(UiCheck, APageThatCannotBeReadIsNotJudged) {
    const std::string script = "local other = ui.load(\"missing.rml\")\nui.text(other, \"x\", \"y\")\n";
    EXPECT_TRUE(ids("s.lua", script, readHud).empty());
}

TEST(UiCheck, ACallOnAnUnknownVariableIsLeftToTheRuntime) {
    EXPECT_TRUE(ids("s.lua", "ui.text(doc, \"nope\", \"y\")\n", readHud).empty());
}

TEST(UiCheck, StyleSheetsAreListedAsWritten) {
    EXPECT_EQ(styleSheetsOf(kHud), std::vector<std::string>{ "hud.rcss" });
}
