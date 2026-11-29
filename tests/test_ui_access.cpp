// The UI tree screen readers get (khy/UiAccess.h): roles, names, values and
// focus from a real RmlUi document, what changes between two trees, and
// what is said on focus without a screen reader. The bridge to AT-SPI / UIA
// (khy/AccessKitBridge.h) is checked on a desktop with a screen reader
// (docs/ACCESSIBILITY.md "Screen reader").

#include "khy/AccessKitBridge.h"
#include "khy/Localization.h"
#include "backends/rmlui/RmlAccess.h"

#include <RmlUi/Core.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

using khy::ui::AccessNode;
using khy::ui::AccessRole;
using khy::ui::AccessTree;

class NullRenderer final : public Rml::RenderInterface {
public:
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 1; }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& dims, const Rml::String&) override {
        dims = { 1, 1 };
        return 1;
    }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};

class QuietSystem final : public Rml::SystemInterface {
public:
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        if (type <= Rml::Log::LT_WARNING) problems.push_back(message);
        return true;
    }
    std::vector<std::string> problems;
};

const char* kSettings = R"(<rml><head><title>Settings</title><style>
    body { font-family: Noto Sans; width: 800px; height: 600px; }
    button, .choice { display: block; width: 200px; height: 30px; }
    input { display: inline-block; width: 200px; height: 20px; }
    .row { display: block; height: 30px; }
    .gone { display: none; }
</style></head><body>
    <h1>Settings</h1>
    <p>Change how the game looks and sounds.</p>
    <div class="row"><span>Music volume</span><input type="range" id="music" min="0" max="100" step="5" value="80"/></div>
    <div class="row"><input type="checkbox" id="subs" checked=""/><label for="subs">Subtitles</label></div>
    <div class="row"><input type="text" id="name" placeholder="Your name" value="Ken"/></div>
    <div class="row"><input type="password" id="pass" aria-label="Password" value="secret"/></div>
    <div class="choice" data-event-click="go">Continue <b>story</b></div>
    <button id="back" aria-label="Back to the menu">&lt;</button>
    <button id="off" disabled="">Online</button>
    <div aria-hidden="true">decoration text</div>
    <div class="gone"><button>Hidden</button></div>
    <img src="x.png" alt="Map of the island"/>
</body></rml>)";

class UiAccess : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        Rml::SetRenderInterface(&s_renderer);
        Rml::SetSystemInterface(&s_system);
        ASSERT_TRUE(Rml::Initialise());
        const std::filesystem::path font = KHY_SOURCE_DIR "/assets/fonts/NotoSans-Regular.ttf";
        ASSERT_TRUE(Rml::LoadFontFace(std::filesystem::exists(font) ? font.string() : "assets/fonts/NotoSans-Regular.ttf"));
    }
    static void TearDownTestSuite() { Rml::Shutdown(); }

    void SetUp() override {
        m_context = Rml::CreateContext("access_test", { 800, 600 });
        ASSERT_NE(m_context, nullptr);
        m_doc = m_context->LoadDocumentFromMemory(kSettings);
        ASSERT_NE(m_doc, nullptr);
        m_doc->Show();
        m_context->Update();
    }
    void TearDown() override { Rml::RemoveContext("access_test"); }

    const AccessNode* named(const AccessTree& t, const std::string& name) {
        for (const AccessNode& n : t.nodes)
            if (n.name == name) return &n;
        return nullptr;
    }

    static inline NullRenderer s_renderer;
    static inline QuietSystem s_system;
    Rml::Context* m_context = nullptr;
    Rml::ElementDocument* m_doc = nullptr;
};

TEST_F(UiAccess, TheWindowHoldsTheDocumentAndItsControlsWithRolesAndNames) {
    const AccessTree t = khy::ui::accessTree(*m_context, "My Game");
    ASSERT_GE(t.nodes.size(), 3u);
    EXPECT_EQ(t.nodes[0].id, khy::ui::kRootId);
    EXPECT_EQ(t.nodes[0].role, AccessRole::Window);
    EXPECT_EQ(t.nodes[0].name, "My Game");
    ASSERT_EQ(t.nodes[0].children.size(), 1u);
    const AccessNode* doc = t.find(t.nodes[0].children[0]);
    ASSERT_NE(doc, nullptr);
    EXPECT_EQ(doc->role, AccessRole::Document);
    EXPECT_EQ(doc->name, "Settings");

    const AccessNode* h = named(t, "Settings");
    ASSERT_NE(h, nullptr);
    // The document and the heading share the name; find the heading by role.
    bool heading = false;
    for (const AccessNode& n : t.nodes) heading |= n.role == AccessRole::Heading && n.name == "Settings" && n.level == 1;
    EXPECT_TRUE(heading);

    const AccessNode* text = named(t, "Change how the game looks and sounds.");
    ASSERT_NE(text, nullptr);
    EXPECT_EQ(text->role, AccessRole::Label);

    const AccessNode* music = named(t, "Music volume");
    ASSERT_NE(music, nullptr) << "a slider is named by the text before it";
    // "Music volume" is also a text node; the slider is the one with a number.
    for (const AccessNode& n : t.nodes)
        if (n.role == AccessRole::Slider) music = &n;
    EXPECT_EQ(music->name, "Music volume");
    EXPECT_TRUE(music->hasNumber);
    EXPECT_DOUBLE_EQ(music->number, 80);
    EXPECT_DOUBLE_EQ(music->minimum, 0);
    EXPECT_DOUBLE_EQ(music->maximum, 100);
    EXPECT_DOUBLE_EQ(music->step, 5);
    EXPECT_TRUE(music->focusable);

    const AccessNode* subs = nullptr;
    for (const AccessNode& n : t.nodes)
        if (n.role == AccessRole::CheckBox) subs = &n;
    ASSERT_NE(subs, nullptr);
    EXPECT_EQ(subs->name, "Subtitles") << "named by its <label for>";
    EXPECT_EQ(subs->checked, 1);

    const AccessNode* name = nullptr;
    const AccessNode* pass = nullptr;
    for (const AccessNode& n : t.nodes) {
        if (n.role == AccessRole::TextInput) name = &n;
        if (n.role == AccessRole::PasswordInput) pass = &n;
    }
    ASSERT_NE(name, nullptr);
    EXPECT_EQ(name->name, "Your name");
    EXPECT_EQ(name->value, "Ken");
    ASSERT_NE(pass, nullptr);
    EXPECT_EQ(pass->name, "Password");
    EXPECT_TRUE(pass->value.empty()) << "a password never reaches the screen reader";

    const AccessNode* go = named(t, "Continue story");
    ASSERT_NE(go, nullptr) << "a clickable div is a button, named by all its text";
    EXPECT_EQ(go->role, AccessRole::Button);
    const AccessNode* back = named(t, "Back to the menu");
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->role, AccessRole::Button);
    const AccessNode* off = named(t, "Online");
    ASSERT_NE(off, nullptr);
    EXPECT_TRUE(off->disabled);
    EXPECT_FALSE(off->focusable);
    const AccessNode* map = named(t, "Map of the island");
    ASSERT_NE(map, nullptr);
    EXPECT_EQ(map->role, AccessRole::Image);

    EXPECT_EQ(named(t, "decoration text"), nullptr) << "aria-hidden";
    EXPECT_EQ(named(t, "Hidden"), nullptr) << "display: none";
    // Every child id is a node of the tree.
    for (const AccessNode& n : t.nodes)
        for (uint64_t c : n.children) EXPECT_NE(t.find(c), nullptr);
    // Bounds are where the element is.
    EXPECT_GT(go->width, 100.f);
    EXPECT_GT(go->height, 10.f);
    EXPECT_TRUE(s_system.problems.empty()) << s_system.problems.front();
}

TEST_F(UiAccess, FocusIsTheFocusedControlAndAChangeSendsOnlyWhatChanged) {
    const AccessTree before = khy::ui::accessTree(*m_context, "My Game");
    EXPECT_EQ(before.focus, khy::ui::kRootId);
    Rml::Element* subs = m_doc->GetElementById("subs");
    ASSERT_TRUE(subs->Focus());
    m_context->Update();
    AccessTree focused = khy::ui::accessTree(*m_context, "My Game");
    const AccessNode* f = focused.find(focused.focus);
    ASSERT_NE(f, nullptr);
    EXPECT_EQ(f->role, AccessRole::CheckBox);
    EXPECT_EQ(khy::ui::elementFor(*m_context, focused.focus), subs);
    EXPECT_TRUE(khy::ui::changedNodes(before, focused).empty()) << "focus alone changes no node";

    subs->Click(); // untick
    m_context->Update();
    const AccessTree after = khy::ui::accessTree(*m_context, "My Game");
    const std::vector<const AccessNode*> changed = khy::ui::changedNodes(focused, after);
    ASSERT_EQ(changed.size(), 1u);
    EXPECT_EQ(changed[0]->role, AccessRole::CheckBox);
    EXPECT_EQ(changed[0]->checked, 0);

    // A removed button: its parent's children change.
    Rml::Element* back = m_doc->GetElementById("back");
    const uint64_t backId = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(back));
    back->GetParentNode()->RemoveChild(back);
    m_context->Update();
    const AccessTree removed = khy::ui::accessTree(*m_context, "My Game");
    EXPECT_EQ(removed.find(backId), nullptr);
    EXPECT_EQ(khy::ui::elementFor(*m_context, backId), nullptr) << "an id of an element that is gone finds nothing";
    bool parentChanged = false;
    for (const AccessNode* n : khy::ui::changedNodes(after, removed)) parentChanged |= n->role == AccessRole::Document;
    EXPECT_TRUE(parentChanged);
}

TEST_F(UiAccess, AHiddenDocumentIsNotInTheTree) {
    m_doc->Hide();
    m_context->Update();
    const AccessTree t = khy::ui::accessTree(*m_context, "My Game");
    EXPECT_EQ(t.nodes.size(), 1u);
    EXPECT_TRUE(t.nodes[0].children.empty());
}

// Right-to-left text is drawn in display order (reversed, Arabic joined);
// the tree hands a screen reader the logical order, as it is read.
TEST_F(UiAccess, RightToLeftTextReachesTheTreeInLogicalOrder) {
    const std::string hebrew = "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D \xD7\xA2\xD7\x95\xD7\x9C\xD7\x9D"; // "shalom olam"
    const std::string arabic = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7";                            // "marhaba"
    const std::string shownHebrew = khy::Localization::get().display(hebrew);
    const std::string shownArabic = khy::Localization::get().display(arabic);
    ASSERT_NE(shownHebrew, hebrew); // reversed for the screen
    ASSERT_NE(shownArabic, arabic); // joined forms, reversed
    Rml::ElementDocument* doc = m_context->LoadDocumentFromMemory("<rml><head><title>RTL</title></head><body><p>" + shownHebrew +
                                                                  "</p><button>" + shownArabic + "</button></body></rml>");
    ASSERT_NE(doc, nullptr);
    doc->Show();
    m_context->Update();
    const AccessTree t = khy::ui::accessTree(*m_context, "My Game");
    EXPECT_NE(named(t, hebrew), nullptr);
    EXPECT_NE(named(t, arabic), nullptr);
    EXPECT_EQ(named(t, shownHebrew), nullptr);
    EXPECT_EQ(khy::Localization::get().logical("plain text"), "plain text");
    doc->Close();
}

TEST(UiAccessSpeech, WhatIsSaidOnFocus) {
    AccessNode b;
    b.role = AccessRole::Button;
    b.name = "Start game";
    EXPECT_EQ(khy::ui::spoken(b), "Start game, button");
    AccessNode s;
    s.role = AccessRole::Slider;
    s.name = "Music volume";
    s.hasNumber = true;
    s.number = 80;
    s.maximum = 100;
    EXPECT_EQ(khy::ui::spoken(s), "Music volume, slider, 80");
    AccessNode c;
    c.role = AccessRole::CheckBox;
    c.name = "Subtitles";
    c.checked = 0;
    EXPECT_EQ(khy::ui::spoken(c), "Subtitles, check box, not checked");
    AccessNode t;
    t.role = AccessRole::TextInput;
    t.name = "Name";
    t.value = "Ken";
    t.disabled = true;
    EXPECT_EQ(khy::ui::spoken(t), "Name, text field, Ken, unavailable");
    AccessNode p;
    p.role = AccessRole::ProgressIndicator;
    p.name = "Loading";
    p.hasNumber = true;
    p.number = 0.25;
    p.maximum = 1;
    EXPECT_EQ(khy::ui::spoken(p), "Loading, progress, 25%");
    AccessNode h;
    h.role = AccessRole::Heading;
    h.level = 2;
    h.name = "Audio";
    EXPECT_EQ(khy::ui::spoken(h), "Audio, heading 2");
}

TEST(UiAccessBridge, WithoutAccessKitEverythingIsANoOp) {
    khy::ui::AccessKitBridge bridge;
    if (khy::ui::AccessKitBridge::available()) GTEST_SKIP() << "built with AccessKit: checked on a desktop";
    EXPECT_FALSE(bridge.start(nullptr));
    EXPECT_FALSE(bridge.active());
    bridge.publish(AccessTree{});
    bridge.announce("hello", false);
    EXPECT_TRUE(bridge.takeActions().empty());
}

} // namespace
