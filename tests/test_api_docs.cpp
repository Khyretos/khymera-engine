// The API as documentation (kke/ApiDocs.h): what the editor's Docs panel and F1 show.
#include "kke/ApiDocs.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#if KKE_ENABLE_LUA
TEST(ApiDocs, AFunctionHasItsSignatureParametersSourcesAndRecipes) {
    const kke::apidocs::Entry* e = kke::apidocs::find("timer.Create");
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->kind, kke::apidocs::Entry::Kind::Function);
    EXPECT_EQ(e->table, "timer");
    EXPECT_NE(e->signature.find("timer.Create("), std::string::npos);
    EXPECT_EQ(e->params.size(), 4u);
    EXPECT_FALSE(e->doc.empty());
    ASSERT_FALSE(e->sources.empty());
    EXPECT_NE(e->sources[0].path.find(".cpp"), std::string::npos);
    EXPECT_GT(e->sources[0].line, 0);
    ASSERT_FALSE(e->examples.empty()) << "a cookbook recipe uses it";
    EXPECT_NE(kke::apidocs::recipeFor(e->examples[0].path), nullptr);
}

TEST(ApiDocs, ATableAHookAndABareWordAreFound) {
    const kke::apidocs::Entry* t = kke::apidocs::find("timer");
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->kind, kke::apidocs::Entry::Kind::Table);
    const kke::apidocs::Entry* h = kke::apidocs::find("Init");
    ASSERT_NE(h, nullptr);
    EXPECT_EQ(h->kind, kke::apidocs::Entry::Kind::Hook);
    const kke::apidocs::Entry* bare = kke::apidocs::find("Create");
    EXPECT_TRUE(bare == nullptr || bare->qualified.size() > 6) << "a word that ends several names is not guessed";
    EXPECT_EQ(kke::apidocs::find("no such thing"), nullptr);
}

TEST(ApiDocs, SearchNeedsEveryWordAndPutsNamesFirst) {
    const auto hits = kke::apidocs::search("timer create");
    ASSERT_FALSE(hits.empty());
    EXPECT_EQ(hits.front()->qualified, "timer.Create");
    EXPECT_TRUE(kke::apidocs::search("zzzqqq nothing").empty());
    EXPECT_LE(kke::apidocs::search("a", 5).size(), 5u);
}

TEST(ApiDocs, EveryRecipeNamesItsFileAndChapter) {
    ASSERT_FALSE(kke::apidocs::recipes().empty());
    for (const auto& r : kke::apidocs::recipes()) {
        EXPECT_FALSE(r.file.empty());
        EXPECT_FALSE(r.title.empty());
        EXPECT_FALSE(r.chapter.empty()) << r.file;
    }
}
#else
TEST(ApiDocs, IsEmptyWithoutLua) { EXPECT_TRUE(kke::apidocs::entries().empty()); }
#endif
