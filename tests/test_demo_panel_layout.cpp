// The demo panel's styles, laid out by a real RmlUi context (no window, no font).
// Task 15d: a hidden choice row stayed on screen because `.row.choice { display: flex }`
// came after `.row.hidden { display: none }` with the same specificity, so the crowd
// demo's Plane-only "People" and "Scenario" rows showed in the Town scene.

#include "kke/modules/DemoPanelModule.h"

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
        m_doc = m_context->LoadDocumentFromMemory(kke::DemoPanelModule::panelRml(), "demo_panel");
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
