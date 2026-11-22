// The engine's UI handles (kke/ui/Element.h, task 221) on the RmlUi backend: what every module and the editor's UI tab rely on,
// run against a real RmlUi layout. A new UI backend passes these the same way (docs/BACKENDS.md "Write a UI backend").

#include "kke/ui/Element.h"
#include "backends/rmlui/RmlBackend.h"

#include <RmlUi/Core.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <string>

using kke::ui::Area;
using kke::ui::Document;
using kke::ui::Element;
using kke::ui::ElementEvent;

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

const char* kPage = R"(<rml><head><style>
body { width: 400px; height: 300px; font-family: Noto Sans; font-size: 16px; }
#box { position: absolute; left: 20px; top: 10px; width: 100px; height: 50px; padding: 5px; margin: 3px; border: 2px #fff; }
</style></head><body>
<div id="box" class="card big" data-slot="b3">Hello</div>
<div id="list"><p class="row">one</p><p class="row">two</p></div>
<draw id="wires" style="display: block; width: 50px; height: 20px;"></draw>
</body></rml>)";

class UiElement : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        Rml::SetRenderInterface(&s_renderer);
        Rml::SetSystemInterface(&s_system);
        ASSERT_TRUE(Rml::Initialise());
        kke::ui::rml::registerElements();
        const std::filesystem::path font = std::filesystem::path(KKE_SOURCE_DIR "/assets/fonts") / "NotoSans-Regular.ttf";
        ASSERT_TRUE(Rml::LoadFontFace(std::filesystem::exists(font) ? font.string() : std::string("assets/fonts/NotoSans-Regular.ttf")));
    }
    static void TearDownTestSuite() {
        Rml::Shutdown();
        kke::ui::rml::collectListeners();
    }
    void SetUp() override {
        m_context = Rml::CreateContext("ui_element_test", Rml::Vector2i(800, 600));
        ASSERT_NE(m_context, nullptr);
        m_doc = Document::fromNative(m_context->LoadDocumentFromMemory(kPage, "test.rml"));
        ASSERT_TRUE(m_doc);
        m_doc.show();
        m_context->Update();
    }
    void TearDown() override {
        Rml::RemoveContext("ui_element_test");
        kke::ui::rml::collectListeners();
    }

    static NullRenderer s_renderer;
    static QuietSystem s_system;
    Rml::Context* m_context = nullptr;
    Document m_doc;
};
NullRenderer UiElement::s_renderer;
QuietSystem UiElement::s_system;

} // namespace

TEST_F(UiElement, FindsElementsByIdAndClassAndEmptyWhenMissing) {
    EXPECT_TRUE(m_doc.find("box"));
    EXPECT_FALSE(m_doc.find("nothing"));
    EXPECT_EQ(m_doc.findByClass("row").size(), 2u);
    EXPECT_EQ(m_doc.find("box").tag(), "div");
    EXPECT_EQ(m_doc.find("box").document(), m_doc);
    EXPECT_EQ(m_doc.find("list").childCount(), 2u);
    EXPECT_EQ(m_doc.find("list").child(1).parent(), m_doc.find("list"));
    EXPECT_EQ(m_doc.source(), "test.rml");
}

TEST_F(UiElement, AttributesClassesAndText) {
    Element box = m_doc.find("box");
    EXPECT_EQ(box.attribute("data-slot"), "b3");
    EXPECT_EQ(box.attribute("data-missing", "none"), "none");
    EXPECT_TRUE(box.hasClass("card"));
    box.setClass("card", false);
    EXPECT_FALSE(box.hasClass("card"));
    box.setText("<b>not markup</b>");
    EXPECT_EQ(box.childCount(), 1u) << "setText escapes: no <b> element is made";
    EXPECT_EQ(box.child(0).text(), "<b>not markup</b>");
    EXPECT_EQ(box.text(), "") << "text() is a text node's own text";
    box.setMarkup("<span id='inner'>x</span>");
    EXPECT_TRUE(m_doc.find("inner"));
}

TEST_F(UiElement, PropertiesSayWhenTheLibraryRefusesOne) {
    Element box = m_doc.find("box");
    EXPECT_TRUE(box.setProperty("width", "120px"));
    EXPECT_FALSE(box.setProperty("width", "very wide"));
    EXPECT_FALSE(box.setProperty("no-such-property", "1"));
    EXPECT_EQ(box.localProperty("width"), "120px");
    box.removeProperty("width");
    EXPECT_EQ(box.localProperty("width"), "100px") << "back to the style sheet's rule";
    EXPECT_EQ(box.localProperty("color"), "") << "inherited only";
    EXPECT_TRUE(kke::ui::isProperty("height", "40%"));
    EXPECT_FALSE(kke::ui::isProperty("height", "tall"));
}

TEST_F(UiElement, BoxFollowsTheCssBoxModel) {
    const Element box = m_doc.find("box");
    const kke::ui::Box content = box.box(Area::Content), border = box.box(Area::Border), margin = box.box(Area::Margin);
    EXPECT_FLOAT_EQ(content.width, 100.0f);
    EXPECT_FLOAT_EQ(border.width, 100.0f + 2.0f * 5.0f + 2.0f * 2.0f);
    EXPECT_FLOAT_EQ(margin.width, border.width + 2.0f * 3.0f);
    EXPECT_FLOAT_EQ(border.x, 20.0f + 3.0f);
    EXPECT_FLOAT_EQ(box.edges(Area::Padding).left, 5.0f);
    EXPECT_EQ(box.offsetParent(), m_doc.root());
}

TEST_F(UiElement, AddAndRemoveChildren) {
    const Element list = m_doc.find("list");
    Element added = list.add("p");
    added.setId("three");
    EXPECT_EQ(list.childCount(), 3u);
    EXPECT_EQ(m_doc.find("three"), added);
    list.remove(added);
    EXPECT_EQ(list.childCount(), 2u);
    EXPECT_FALSE(m_doc.find("three"));
}

TEST_F(UiElement, ListenHearsUntilUnlistened) {
    const Element box = m_doc.find("box");
    int heard = 0;
    std::string slot;
    const int id = box.listen("click", [&](const ElementEvent& e) {
        ++heard;
        slot = e.attr("data-slot");
    });
    box.click();
    EXPECT_EQ(heard, 1);
    EXPECT_EQ(slot, "b3");
    Element::unlisten(id);
    box.click();
    EXPECT_EQ(heard, 1);
}

TEST_F(UiElement, AListenerGoesWithItsElement) {
    const Element list = m_doc.find("list");
    Element row = list.child(0);
    int heard = 0;
    row.listen("click", [&](const ElementEvent&) { ++heard; });
    list.remove(row);
    m_context->Update();
    kke::ui::rml::collectListeners(); // frees it: nothing left to call, nothing leaked (ASan builds check)
    for (size_t i = 0; i < list.childCount(); ++i) list.child(i).click();
    EXPECT_EQ(heard, 0);
}

TEST_F(UiElement, DrawElementsCallTheirMeshEachFrame) {
    const Element wires = m_doc.find("wires");
    ASSERT_TRUE(wires);
    int drawn = 0;
    EXPECT_TRUE(wires.onDraw([&](kke::ui::Mesh& mesh) {
        ++drawn;
        mesh.quad({ 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 }, { 1, 1, 1, 1 });
    }));
    EXPECT_FALSE(m_doc.find("box").onDraw([](kke::ui::Mesh&) {})) << "only a <draw> element draws a mesh";
    m_context->Update();
    m_context->Render();
    EXPECT_EQ(drawn, 1);
}

TEST_F(UiElement, ADocumentIsItsOwnTopElement) {
    const Element root = m_doc;
    EXPECT_EQ(root, m_doc.root());
    EXPECT_TRUE(m_doc == root);
    EXPECT_TRUE(m_doc.visible());
    m_doc.hide();
    EXPECT_FALSE(m_doc.visible());
    EXPECT_GT(m_doc.viewSize().x, 0.0f);
}
