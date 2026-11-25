// kke/JsonForm.h: the Code view's form beside a JSON file (CB TASKS 1.32).
#include "kke/JsonForm.h"

#include <gtest/gtest.h>

namespace jf = kke::jsonform;

namespace {
const jf::Node* member(const jf::Node& obj, const char* key) {
    for (const jf::Node& k : obj.kids)
        if (k.key == key) return &k;
    return nullptr;
}
} // namespace

// A hand-aligned table (Chaos Buddies' crates.json): changing one number changes only that number.
TEST(JsonForm, AChangeKeepsTheFilesOwnLayout) {
    std::string text = "{\n  \"// every_s\": \"seconds between drops\",\n  \"presets\": {\n"
                       "    \"normal\": { \"every_s\": 7,  \"cap\": { \"centre\": 6, \"side\": 2 } }\n  },\n  \"size_m\": 0.7\n}\n";
    jf::Node root;
    ASSERT_TRUE(jf::parse(text, root));
    const jf::Node* normal = member(*member(root, "presets"), "normal");
    ASSERT_NE(normal, nullptr);
    const jf::Node* every = member(*normal, "every_s");
    ASSERT_NE(every, nullptr);
    EXPECT_TRUE(every->integer);
    EXPECT_EQ(every->number, 7.0);
    std::string edited = text;
    jf::replace(edited, *every, jf::numberLiteral(12.0, every->integer));
    std::string expected = text;
    expected.replace(expected.find("7,  "), 1, "12");
    EXPECT_EQ(edited, expected);
    ASSERT_TRUE(jf::parse(edited, root)) << "still JSON";
}

// "// name" explains "name"; "// what" the whole object.
TEST(JsonForm, NotesExplainTheirField) {
    jf::Node root;
    ASSERT_TRUE(jf::parse(R"({"// what":"Match settings.","//  friendly_fire":"Shots hurt your team.","friendly_fire":true})", root));
    EXPECT_EQ(jf::note(root, "friendly_fire"), "Shots hurt your team.");
    EXPECT_EQ(jf::note(root, "what"), "Match settings.");
    EXPECT_EQ(jf::note(root, "nothing"), "");
    EXPECT_TRUE(jf::isNote("// what"));
    EXPECT_FALSE(jf::isNote("what"));
    const jf::Node* ff = member(root, "friendly_fire");
    ASSERT_NE(ff, nullptr);
    EXPECT_EQ(ff->kind, jf::Node::Kind::Bool);
    EXPECT_TRUE(ff->boolean);
}

TEST(JsonForm, NumbersAndStringsAreWrittenBackPlainly) {
    EXPECT_EQ(jf::numberLiteral(2.0, true), "2");
    EXPECT_EQ(jf::numberLiteral(0.7, false), "0.7");
    EXPECT_EQ(jf::numberLiteral(7.0, false), "7.0") << "a decimal field stays decimal";
    EXPECT_EQ(jf::numberLiteral(-1.25, false), "-1.25");
    EXPECT_EQ(jf::stringLiteral("a \"b\"\n"), "\"a \\\"b\\\"\\n\"");
    jf::Node root;
    ASSERT_TRUE(jf::parse(R"(["caf\u00e9", -3e2, null, [1, 2.5]])", root));
    ASSERT_EQ(root.kids.size(), 4u);
    EXPECT_EQ(root.kids[0].text, "caf\xC3\xA9");
    EXPECT_EQ(root.kids[1].number, -300.0);
    EXPECT_FALSE(root.kids[1].integer);
    EXPECT_EQ(root.kids[2].kind, jf::Node::Kind::Null);
    EXPECT_EQ(root.kids[3].kids[1].number, 2.5);
}

TEST(JsonForm, BrokenJsonSaysWhereItBroke) {
    jf::Node root;
    std::string error;
    EXPECT_FALSE(jf::parse("{\n  \"a\": 1,\n  \"b\" 2\n}", root, &error));
    EXPECT_NE(error.find("line 3"), std::string::npos) << error;
    EXPECT_FALSE(jf::parse("{} extra", root, &error));
}
