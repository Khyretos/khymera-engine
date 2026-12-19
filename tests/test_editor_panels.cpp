// Game panels (G497, khy/EditorPanels.h): a project's own editor panels from its C++ and Lua, and the opt-in editor panels
// game.json lists.
#include "TestEnv.h"
#include "khy/EditorPanels.h"
#include "khy/GameManifest.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

namespace {

class NamedPanel : public khy::EditorPanel {
public:
    NamedPanel(std::string id, std::string title) : m_id(std::move(id)), m_title(std::move(title)) {}
    std::string id() const override { return m_id; }
    std::string title() const override { return m_title; }
    void draw(khy::Application&) override {}

private:
    std::string m_id, m_title;
};

} // namespace

TEST(EditorPanels, AGamesPanelRegistersReplacesAndGoes) {
    ASSERT_TRUE(khy::registerEditorPanel(std::make_unique<NamedPanel>("test.arts", "Weapon arts")));
    ASSERT_TRUE(khy::registerEditorPanel(std::make_unique<NamedPanel>("test.arts", "Weapon arts 2"))); // a hot module's new code
    EXPECT_FALSE(khy::registerEditorPanel(std::make_unique<NamedPanel>("", "No id")));
    EXPECT_FALSE(khy::registerEditorPanel(nullptr));
    int found = 0;
    for (khy::EditorPanel* p : khy::editorPanels())
        if (p->id() == "test.arts") {
            ++found;
            EXPECT_EQ(p->title(), "Weapon arts 2");
        }
    EXPECT_EQ(found, 1);
    EXPECT_TRUE(khy::unregisterEditorPanel("test.arts"));
    EXPECT_FALSE(khy::unregisterEditorPanel("test.arts"));
    for (khy::EditorPanel* p : khy::editorPanels()) EXPECT_NE(p->id(), "test.arts");
}

TEST(EditorPanels, AScriptPanelIsDeclaredOnceByItsIdAndShowsItsSettings) {
    khy::ScriptPanels panels;
    khy::ScriptPanel p;
    p.id = "arts";
    p.settings = "arts";
    EXPECT_TRUE(panels.declare(p));
    ASSERT_NE(panels.find("arts"), nullptr);
    EXPECT_EQ(panels.find("arts")->title, "arts"); // no title: its id
    p.title = "Weapon arts";
    p.buttons = { "Reset poses" };
    EXPECT_TRUE(panels.declare(p)); // a script reloaded: the same panel, not a second
    EXPECT_EQ(panels.list.size(), 1u);
    EXPECT_EQ(panels.find("arts")->title, "Weapon arts");
    EXPECT_FALSE(panels.declare(khy::ScriptPanel{}));
    EXPECT_TRUE(panels.remove("arts"));
    EXPECT_FALSE(panels.remove("arts"));
    EXPECT_TRUE(panels.list.empty());

    EXPECT_TRUE(khy::tuneKeyInPanel("arts", "arts"));
    EXPECT_TRUE(khy::tuneKeyInPanel("arts.grip.left", "arts"));
    EXPECT_FALSE(khy::tuneKeyInPanel("artsy", "arts"));
    EXPECT_FALSE(khy::tuneKeyInPanel("jump", "arts"));
    EXPECT_FALSE(khy::tuneKeyInPanel("arts.speed", ""));
}

TEST(EditorPanels, AnOptInPanelShowsOnlyWhereGameJsonListsIt) {
    ASSERT_FALSE(khy::optInEditorPanels().empty());
    const std::string weapon = khy::optInEditorPanels().front().name;
    EXPECT_EQ(weapon, "weaponStyles");
    const std::filesystem::path dir = khy_test::ownTemp("khy_editor_panels_test");
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    {
        std::ofstream out(dir / "game.json");
        out << R"({"id": "test.panels", "title": "Panels", "editorPanels": ["weaponStyles", 3]})";
    }
    const khy::GameManifest listed = khy::loadGameManifest(dir.string());
    EXPECT_TRUE(khy::editorPanelListed(listed, weapon));
    EXPECT_EQ(listed.editorPanels.size(), 1u); // the number is left out
    {
        std::ofstream out(dir / "game.json");
        out << R"({"id": "test.panels", "title": "Panels"})";
    }
    EXPECT_FALSE(khy::editorPanelListed(khy::loadGameManifest(dir.string()), weapon));
    std::filesystem::remove_all(dir);
}
