// The API as documentation (khy/ApiDocs.h): what the editor's Docs panel and F1 show.
#include "TestEnv.h"
#include "khy/ApiDocs.h"
#include "khy/DesignDocs.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#if KHY_ENABLE_LUA
TEST(ApiDocs, AFunctionHasItsSignatureParametersSourcesAndRecipes) {
    const khy::apidocs::Entry* e = khy::apidocs::find("timer.Create");
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->kind, khy::apidocs::Entry::Kind::Function);
    EXPECT_EQ(e->table, "timer");
    EXPECT_NE(e->signature.find("timer.Create("), std::string::npos);
    EXPECT_EQ(e->params.size(), 4u);
    EXPECT_FALSE(e->doc.empty());
    ASSERT_FALSE(e->sources.empty());
    EXPECT_NE(e->sources[0].path.find(".cpp"), std::string::npos);
    EXPECT_GT(e->sources[0].line, 0);
    ASSERT_FALSE(e->examples.empty()) << "a cookbook recipe uses it";
    EXPECT_NE(khy::apidocs::recipeFor(e->examples[0].path), nullptr);
}

TEST(ApiDocs, ATableAHookAndABareWordAreFound) {
    const khy::apidocs::Entry* t = khy::apidocs::find("timer");
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->kind, khy::apidocs::Entry::Kind::Table);
    const khy::apidocs::Entry* h = khy::apidocs::find("Init");
    ASSERT_NE(h, nullptr);
    EXPECT_EQ(h->kind, khy::apidocs::Entry::Kind::Hook);
    const khy::apidocs::Entry* bare = khy::apidocs::find("Create");
    EXPECT_TRUE(bare == nullptr || bare->qualified.size() > 6) << "a word that ends several names is not guessed";
    EXPECT_EQ(khy::apidocs::find("no such thing"), nullptr);
}

TEST(ApiDocs, SearchNeedsEveryWordAndPutsNamesFirst) {
    const auto hits = khy::apidocs::search("timer create");
    ASSERT_FALSE(hits.empty());
    EXPECT_EQ(hits.front()->qualified, "timer.Create");
    EXPECT_TRUE(khy::apidocs::search("zzzqqq nothing").empty());
    EXPECT_LE(khy::apidocs::search("a", 5).size(), 5u);
}

TEST(ApiDocs, EveryRecipeNamesItsFileAndChapter) {
    ASSERT_FALSE(khy::apidocs::recipes().empty());
    for (const auto& r : khy::apidocs::recipes()) {
        EXPECT_FALSE(r.file.empty());
        EXPECT_FALSE(r.title.empty());
        EXPECT_FALSE(r.chapter.empty()) << r.file;
    }
}
#else
TEST(ApiDocs, IsEmptyWithoutLua) { EXPECT_TRUE(khy::apidocs::entries().empty()); }
#endif

// A game's own design pages (G454): the Docs panel's Game tab and the assistant's design tool list them the same way.
TEST(DesignDocs, APictureLineGivesItsFileAndWhatItShows) {
    khy::designdocs::Picture p;
    ASSERT_TRUE(khy::designdocs::pictureLine("![the shop](pics/shop.png)", p));
    EXPECT_EQ(p.alt, "the shop");
    EXPECT_EQ(p.ref, "pics/shop.png");
    ASSERT_TRUE(khy::designdocs::pictureLine("  ![](<my map.png> \"Level 1\")  ", p));
    EXPECT_EQ(p.ref, "my map.png");
    ASSERT_TRUE(khy::designdocs::pictureLine("![map](map.png \"Level 1\")", p));
    EXPECT_EQ(p.ref, "map.png");
    ASSERT_TRUE(khy::designdocs::pictureLine("<img alt=\"loop\" src=\"loop.png\" width=\"300\">", p));
    EXPECT_EQ(p.ref, "loop.png");
    EXPECT_EQ(p.alt, "loop");
    EXPECT_FALSE(khy::designdocs::pictureLine("See ![a](a.png) in the text.", p)); // inside a sentence: text
    EXPECT_FALSE(khy::designdocs::pictureLine("[a link](page.md)", p));
    EXPECT_FALSE(khy::designdocs::pictureLine("", p));
}

TEST(DesignDocs, PicturesAreReadBesideTheirPageAndWebOnesAreLeft) {
    namespace fs = std::filesystem;
    EXPECT_EQ(khy::designdocs::resolve(fs::path("/g/docs/design.md"), "pics/a.png"), fs::path("/g/docs/pics/a.png"));
    EXPECT_EQ(khy::designdocs::resolve(fs::path("/g/docs/design.md"), "../art/a.png"), fs::path("/g/art/a.png"));
    EXPECT_TRUE(khy::designdocs::resolve(fs::path("/g/docs/design.md"), "https://example.com/a.png").empty());
}

// G617: Docs > Game showed "[docs/SPEC.md](docs/SPEC.md)" as it is written; a link is its text, with where it goes.
TEST(DesignDocs, ALinkIsItsTextWithWhereItGoes) {
    using khy::designdocs::spans;
    const auto s = spans("Read [the spec](docs/SPEC.md \"Spec\") and <https://example.com/a> or [x](<my page.md>).");
    ASSERT_EQ(s.size(), 7u);
    EXPECT_EQ(s[0].text, "Read ");
    EXPECT_TRUE(s[0].target.empty());
    EXPECT_EQ(s[1].text, "the spec");
    EXPECT_EQ(s[1].target, "docs/SPEC.md");
    EXPECT_EQ(s[3].text, "https://example.com/a");
    EXPECT_EQ(s[3].target, "https://example.com/a");
    EXPECT_EQ(s[5].text, "x");
    EXPECT_EQ(s[5].target, "my page.md");
    EXPECT_EQ(s[6].text, ".");
    EXPECT_EQ(khy::designdocs::unlinked("See [docs/SPEC.md](docs/SPEC.md)."), "See docs/SPEC.md.");
    EXPECT_EQ(khy::designdocs::unlinked("a [b] (c) [d](e"), "a [b] (c) [d](e"); // not links: kept as written
    EXPECT_EQ(khy::designdocs::unlinked("[](empty.md)"), "empty.md");          // no text: the target shows
    EXPECT_EQ(khy::designdocs::unlinked("x ![the map](map.png) y"), "x the map y");
}

TEST(DesignDocs, APageLinkIsReadBesideThePageAndWebLinksAreLeft) {
    namespace fs = std::filesystem;
    using khy::designdocs::linkFile;
    EXPECT_EQ(linkFile(fs::path("/g/README.md"), "docs/SPEC.md"), fs::path("/g/docs/SPEC.md"));
    EXPECT_EQ(linkFile(fs::path("/g/docs/a.md"), "../IDEA.md#the-loop"), fs::path("/g/IDEA.md"));
    EXPECT_TRUE(linkFile(fs::path("/g/docs/a.md"), "#the-loop").empty());
    EXPECT_TRUE(linkFile(fs::path("/g/docs/a.md"), "https://example.com/a.md").empty());
    EXPECT_TRUE(khy::designdocs::webTarget("mailto:someone@example.com"));
    EXPECT_FALSE(khy::designdocs::webTarget("docs/SPEC.md"));
}

TEST(DesignDocs, PagesAreTheNotesThenTheDocsFolderWithTheirTitles) {
    namespace fs = std::filesystem;
    const fs::path root = khy_test::tempRoot() / "khy-designdocs-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "docs" / "systems");
    std::ofstream(root / "README.md") << "# My game\n";
    std::ofstream(root / "TASKS.md") << "no heading here\n";
    std::ofstream(root / "docs" / "design.md") << "intro\n# The plan\n## Tools\n";
    std::ofstream(root / "docs" / "systems" / "magnet.md") << "# Magnet\n";
    std::ofstream(root / "docs" / "shop.png") << "png";
    std::ofstream(root / "game.json") << "{}";
    const std::vector<fs::path> pages = khy::designdocs::pages(root);
    ASSERT_EQ(pages.size(), 4u);
    EXPECT_EQ(pages[0].filename(), "README.md");
    EXPECT_EQ(pages[1].filename(), "TASKS.md");
    EXPECT_EQ(pages[2].filename(), "design.md");
    EXPECT_EQ(pages[3].filename(), "magnet.md");
    EXPECT_EQ(khy::designdocs::title(pages[0]), "My game");
    EXPECT_EQ(khy::designdocs::title(pages[1]), "TASKS");
    EXPECT_EQ(khy::designdocs::title(pages[2]), "The plan");
    fs::remove_all(root, ec);
}
