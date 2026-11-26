// The AI tools' back end (kke/AiTools.h): code highlights, control pulses and suggested edits.
#include "kke/AiTools.h"

#include <gtest/gtest.h>

using namespace kke::aitools;

TEST(AiTools, SliceLines) {
    const std::string t = "a\nbb\nccc\n";
    size_t a = 0, b = 0;
    ASSERT_TRUE(sliceLines(t, 2, 3, &a, &b));
    EXPECT_EQ(t.substr(a, b - a), "bb\nccc\n");
    ASSERT_TRUE(sliceLines(t, 4, 3, &a, &b)); // an insert after the last line
    EXPECT_EQ(a, t.size());
    EXPECT_EQ(b, a);
    EXPECT_FALSE(sliceLines(t, 5, 5, &a, &b));
    EXPECT_FALSE(sliceLines(t, 2, 4, &a, &b));
    ASSERT_TRUE(sliceLines("x", 1, 1, &a, &b)); // no final newline
    EXPECT_EQ(b, 1u);
}

TEST(AiTools, SuggestionAppliesAndGoesStale) {
    const std::string text = "one\ntwo\nthree\n";
    std::string err;
    const int id = suggest("f.lua", 2, 2, "TWO", "shout", &text, &err);
    ASSERT_GT(id, 0) << err;
    EXPECT_EQ(findSuggestion(id)->oldText, "two\n");
    EXPECT_EQ(findSuggestion(id)->newText, "TWO\n"); // keeps the line ending
    std::string out;
    ASSERT_TRUE(applySuggestion(id, text, &out, &err)) << err;
    EXPECT_EQ(out, "one\nTWO\nthree\n");
    EXPECT_FALSE(applySuggestion(id, "one\nchanged\nthree\n", &out, &err)); // the old lines moved
    EXPECT_NE(err.find("changed"), std::string::npos);
    markSuggestion(id, Suggestion::State::Accepted);
    EXPECT_FALSE(applySuggestion(id, text, &out, &err));
    for (const Suggestion& s : suggestions(true)) EXPECT_NE(s.id, id);
    EXPECT_EQ(suggest("f.lua", 9, 9, "x", "", &text, &err), 0);
}

TEST(AiTools, InsertAndDiffRows) {
    const std::string text = "a\nb\n";
    std::string err, out;
    const int id = suggest("f.lua", 2, 1, "new\n", "add", &text, &err);
    ASSERT_GT(id, 0) << err;
    ASSERT_TRUE(applySuggestion(id, text, &out, &err));
    EXPECT_EQ(out, "a\nnew\nb\n");
    const auto rows = diffRows("a\nb\nc\n", "a\nB\nc\n");
    ASSERT_EQ(rows.size(), 4u);
    EXPECT_EQ(rows[0].mark, ' ');
    EXPECT_EQ(rows[1].mark, '-');
    EXPECT_EQ(rows[2].mark, '+');
    EXPECT_EQ(rows[3].mark, ' ');
}

TEST(AiTools, HighlightsAndPulsesExpire) {
    clearHighlights();
    highlightCode("a.lua", 3, 1, 5, 0, "look", 0);
    highlightCode("b.lua", 1, 1, 1, 4, "", 0.05);
    EXPECT_EQ(highlights("a.lua").size(), 1u);
    EXPECT_EQ(highlights().size(), 2u);
    clearHighlights("a.lua");
    EXPECT_EQ(highlights("a.lua").size(), 0u);
    pulse(7, "Play", "press", 99.0);
    const auto p = pulses();
    ASSERT_FALSE(p.empty());
    EXPECT_LE(p.back().until - now(), 3.01); // clamped to 3 s
}

// Task 236 mouse run: a mark the assistant made stays (it pulses while new) until the person clicks it, which clears only that one.
TEST(AiTools, AHighlightStaysUntilClickedAway) {
    clearHighlights();
    const int a = highlightCode("scripts/player_jump.lua", 5, 1, 6, 0, "this is the jump");
    const int b = highlightCode("scripts/player_jump.lua", 2, 1, 2, 0, "the height");
    auto marks = highlights("scripts/player_jump.lua");
    ASSERT_EQ(marks.size(), 2u);
    EXPECT_GT(marks[0].made, 0.0);
    EXPECT_LT(now() - marks[0].made, kPulseSeconds); // new: it pulses
    EXPECT_EQ(marks[0].until, 0.0);                  // and does not fade by itself
    clearHighlight(a);
    marks = highlights("scripts/player_jump.lua");
    ASSERT_EQ(marks.size(), 1u);
    EXPECT_EQ(marks[0].id, b);
    clearHighlights();
}
