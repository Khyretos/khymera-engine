// The demo panel's styles, laid out by a real RmlUi context (no window, no font).
// Task 15d: a hidden choice row stayed on screen because `.row.choice { display: flex }`
// came after `.row.hidden { display: none }` with the same specificity, so the crowd
// demo's Plane-only "People" and "Scenario" rows showed in the Town scene.

#include "khy/modules/DemoPanelModule.h"

#include <RmlUi/Core.h>
#include <gtest/gtest.h>

#include <string>

namespace {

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
    bool LogMessage(Rml::Log::Type, const Rml::String&) override { return true; }
};

NullRenderer s_renderer;
QuietSystem s_system;

class DemoPanelLayout : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        Rml::SetRenderInterface(&s_renderer);
        Rml::SetSystemInterface(&s_system);
        ASSERT_TRUE(Rml::Initialise());
    }
    static void TearDownTestSuite() { Rml::Shutdown(); }
    void SetUp() override {
        m_context = Rml::CreateContext("demo_panel_layout_test", { 800, 600 });
        ASSERT_NE(m_context, nullptr);
        m_doc = m_context->LoadDocumentFromMemory(khy::DemoPanelModule::panelRml(), "demo_panel");
        ASSERT_NE(m_doc, nullptr);
        m_doc->Show();
    }
    void TearDown() override { Rml::RemoveContext("demo_panel_layout_test"); }

    // A row as the panel builds one, with these classes; its display after layout.
    Rml::Style::Display displayOf(const std::string& classes) {
        Rml::Element* rows = m_doc->GetElementById("rows");
        EXPECT_NE(rows, nullptr);
        Rml::ElementPtr row = m_doc->CreateElement("div");
        row->SetAttribute("class", classes);
        Rml::Element* added = rows->AppendChild(std::move(row));
        m_context->Update();
        return added->GetComputedValues().display();
    }

    Rml::Context* m_context = nullptr;
    Rml::ElementDocument* m_doc = nullptr;
};

} // namespace

TEST_F(DemoPanelLayout, HiddenRowsOfEveryKindAreGone) {
    for (const char* kind : { "text", "note", "slider", "choice", "toggle", "button" }) {
        const std::string row = std::string("row ") + kind;
        EXPECT_EQ(displayOf(row + " hidden"), Rml::Style::Display::None) << kind;
    }
}

TEST_F(DemoPanelLayout, ShownChoiceRowsStillLayOutAsAFlexRow) {
    EXPECT_EQ(displayOf("row choice"), Rml::Style::Display::Flex);
    EXPECT_EQ(displayOf("row toggle"), Rml::Style::Display::Block);
}

// Task 131c: on a phone held upright the open water panel covered the top
// half of the screen and more. With the "phone" class it stops a bit over
// half way and scrolls.
TEST_F(DemoPanelLayout, OnAPhoneTheOpenPanelLeavesTheLowerHalfFree) {
    Rml::RemoveContext("demo_panel_layout_test");
    m_context = Rml::CreateContext("demo_panel_layout_test", { 450, 1000 });
    ASSERT_NE(m_context, nullptr);
    m_doc = m_context->LoadDocumentFromMemory(khy::DemoPanelModule::panelRml(), "demo_panel");
    ASSERT_NE(m_doc, nullptr);
    m_doc->Show();
    Rml::Element* panel = m_doc->GetElementById("panel");
    Rml::Element* rows = m_doc->GetElementById("rows");
    ASSERT_NE(panel, nullptr);
    ASSERT_NE(rows, nullptr);
    for (int i = 0; i < 80; ++i) {
        Rml::ElementPtr row = m_doc->CreateElement("div");
        row->SetAttribute("class", "row text");
        row->SetProperty("height", "20px");
        rows->AppendChild(std::move(row));
    }
    m_context->Update();
    EXPECT_GT(panel->GetOffsetHeight(), 900.0f); // a desktop panel: up to 94 %
    panel->SetClass("phone", true);
    m_context->Update();
    EXPECT_LE(panel->GetOffsetTop() + panel->GetOffsetHeight(), 600.0f); // 12 dp + 55 % + padding
    EXPECT_GT(panel->GetOffsetHeight(), 400.0f);
}

// Task 137f: the Unity close-ups backed off 2.8 times too far because the
// panel's share of the view read 100%. The panel gets its side and width in
// draw(); the context lays it out later, and read in between its box was still
// the one from loading (18 px wide at the left edge), so a right-hand panel
// "started" at the left edge. The share must be the real one straight away:
// the 330 dp panel at 1280x720 (0.8 px per dp there) takes under a quarter.
TEST_F(DemoPanelLayout, ThePanelsShareOfTheViewIsItsRealWidth) {
    Rml::RemoveContext("demo_panel_layout_test");
    m_context = Rml::CreateContext("demo_panel_layout_test", { 1280, 720 });
    ASSERT_NE(m_context, nullptr);
    m_context->SetDensityIndependentPixelRatio(720.0f / 900.0f);
    m_doc = m_context->LoadDocumentFromMemory(khy::DemoPanelModule::panelRml(), "demo_panel");
    ASSERT_NE(m_doc, nullptr);
    m_doc->Show();
    m_context->Update(); // laid out as loaded: no side, no width yet
    Rml::Element* panel = m_doc->GetElementById("panel");
    ASSERT_NE(panel, nullptr);
    panel->SetProperty("width", "330dp");
    panel->SetProperty("right", "12dp");
    using Side = khy::DemoPanelModule::Side;
    // No context update in between, as in the demo's frame.
    const float right = khy::DemoPanelModule::screenShareOf(khy::ui::Element::fromNative(panel), 1280, Side::Right);
    // 330 dp + 20 dp padding + 2 dp border + 12 dp gap, 0.8 px each, of 1280 px.
    EXPECT_NEAR(right, 364.0f * 0.8f / 1280.0f, 0.01f) << "left edge at " << panel->GetAbsoluteLeft() << " px, " << panel->GetOffsetWidth() << " px wide";
    EXPECT_GT(right, 0.15f);
    EXPECT_LT(right, 0.35f);
    m_context->Update();
    EXPECT_FLOAT_EQ(khy::DemoPanelModule::screenShareOf(khy::ui::Element::fromNative(panel), 1280, Side::Right), right); // the same once the context lays it out
    panel->RemoveProperty("right");
    panel->SetProperty("left", "12dp");
    EXPECT_NEAR(khy::DemoPanelModule::screenShareOf(khy::ui::Element::fromNative(panel), 1280, Side::Left), right, 0.01f);
    EXPECT_EQ(khy::DemoPanelModule::screenShareOf(nullptr, 1280, Side::Left), 0.0f);
    EXPECT_EQ(khy::DemoPanelModule::screenShareOf(khy::ui::Element::fromNative(panel), 0, Side::Left), 0.0f);
}

namespace {
// IsLayoutDirty is protected on Rml::Element: read through a member pointer taken inside a subclass.
struct LayoutPeek : Rml::Element {
    static bool dirty(Rml::Element* e) { return (e->*(&LayoutPeek::IsLayoutDirty))(); }
};
bool dirty(Rml::Element* e) { return LayoutPeek::dirty(e); }
} // namespace

// PF6c: RmlUi 6.3 lays a whole document out again when any text in it changes, and the panel is long (crowd demo:
// 568 elements). The live readouts are drawn by their own small document over their rows, so a number changing
// leaves the panel's layout alone; the panel's hidden copy of the text still holds the row's height.
TEST_F(DemoPanelLayout, LiveTextInItsOwnDocumentLeavesThePanelsLayoutAlone) {
    Rml::ElementDocument* live = m_context->LoadDocumentFromMemory(khy::DemoPanelModule::liveRml(), "demo_panel_live");
    ASSERT_NE(live, nullptr);
    live->Show();
    Rml::Element* rows = m_doc->GetElementById("rows");
    Rml::Element* clip = live->GetElementById("clip");
    ASSERT_NE(rows, nullptr);
    ASSERT_NE(clip, nullptr);
    rows->SetInnerRML("<div class=\"row text\" id=\"r0\"><span id=\"v0\" class=\"ghost\">12.3 ms a frame</span></div>");
    clip->SetInnerRML("<div class=\"live\" id=\"t0\">12.3 ms a frame</div>");
    m_context->Update();
    Rml::Element* ghost = m_doc->GetElementById("v0");
    Rml::Element* text = live->GetElementById("t0");
    ASSERT_NE(ghost, nullptr);
    ASSERT_NE(text, nullptr);
    EXPECT_EQ(ghost->GetComputedValues().display(), Rml::Style::Display::Block);
    EXPECT_EQ(ghost->GetComputedValues().visibility(), Rml::Style::Visibility::Hidden) << "the copy holds the height, the live document draws";
    EXPECT_FALSE(dirty(m_doc));
    text->SetInnerRML("12.4 ms a frame");
    EXPECT_TRUE(dirty(live));
    EXPECT_FALSE(dirty(m_doc)) << "a new number lays out only the live document";
    m_context->Update();
    EXPECT_FALSE(dirty(live));
}
