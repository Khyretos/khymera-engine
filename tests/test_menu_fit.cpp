// The game shell's menu rows fit their text. A long value, such as the
// monitor "Acer Technologies XZ342CU P 1216048B63W01 (DP-1) (3440x1440)",
// wrapped out of its 380dp row and over the VSync row below it (Kees,
// starter_game Settings > Display, 2026-11-07). Now all rows and the menu box
// grow to the widest row, up to a share of the window; past that a value
// wraps inside its row, which grows taller. MenuWidth.grow = false keeps the
// width fixed. Run against the real menu document in a real RmlUi layout.

#include "khy/modules/GameShellModule.h"

#include <RmlUi/Core.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <string>

using khy::GameShellModule;

namespace {

class NullRenderer final : public Rml::RenderInterface {
public:
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 1; }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::CompiledShaderHandle CompileShader(const Rml::String&, const Rml::Dictionary&) override { return 1; }
    void RenderShader(Rml::CompiledShaderHandle, Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseShader(Rml::CompiledShaderHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& dims, const Rml::String&) override { dims = { 1, 1 }; return 1; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};

class QuietSystem final : public Rml::SystemInterface {
public:
    bool LogMessage(Rml::Log::Type, const Rml::String&) override { return true; }
};

const char* kMonitor = "Acer Technologies XZ342CU P 1216048B63W01 (DP-1) (3440x1440)";

// Rows written the way GameShellModule::buildPage writes them.
std::string toggleRow(int id, const std::string& label) {
    const std::string n = std::to_string(id);
    return "<div class=\"item\" id=\"r" + n + "\">" + label + "<span class=\"value\"><span class=\"box\" id=\"v" + n + "\"></span></span></div>";
}
std::string choiceRow(int id, const std::string& label, const std::string& shown) {
    const std::string n = std::to_string(id);
    return "<div class=\"item\" id=\"r" + n + "\">" + label +
           "<span class=\"value\"><span class=\"arrow\" data-dir=\"-1\">&lt; </span><span id=\"v" + n + "\">" + shown +
           "</span><span class=\"arrow\" data-dir=\"1\"> &gt;</span></span></div>";
}
std::string sliderRow(int id, const std::string& label, const std::string& shown) {
    const std::string n = std::to_string(id);
    return "<div class=\"item\" id=\"r" + n + "\">" + label + "<span class=\"value\" id=\"v" + n + "\">" + shown + "</span><div class=\"bar\"><div class=\"fill\"></div></div></div>";
}
std::string buttonRow(int id, const std::string& label) {
    return "<div class=\"item\" id=\"r" + std::to_string(id) + "\">" + label + "</div>";
}
// The Display section of the starter game's settings.
std::string displayRows(const std::string& monitor) {
    return "<div class=\"heading\">DISPLAY</div>" + toggleRow(0, "Full screen") + choiceRow(1, "Monitor", monitor) + toggleRow(2, "VSync") +
           choiceRow(3, "Frame cap", "Off") + sliderRow(4, "Menu and HUD size", "1.00x") + buttonRow(5, "Back") +
           "<div class=\"text\" id=\"r6\"><span>Some longer explanation text under the rows.</span></div>";
}

struct Rect {
    float left, top, right, bottom;
};
Rect rectOf(Rml::Element* e) {
    const Rml::Vector2f p = e->GetAbsoluteOffset(Rml::BoxArea::Border);
    return { p.x, p.y, p.x + e->GetOffsetWidth(), p.y + e->GetOffsetHeight() };
}

class MenuFit : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        Rml::SetRenderInterface(&s_renderer);
        Rml::SetSystemInterface(&s_system);
        ASSERT_TRUE(Rml::Initialise());
        for (const char* face : { "NotoSans-Regular.ttf", "NotoSans-Bold.ttf" }) {
            const std::filesystem::path font = std::filesystem::path(KHY_SOURCE_DIR "/assets/fonts") / face;
            ASSERT_TRUE(Rml::LoadFontFace(std::filesystem::exists(font) ? font.string() : std::string("assets/fonts/") + face));
        }
    }
    static void TearDownTestSuite() { Rml::Shutdown(); }
    void TearDown() override { close(); }
    void close() {
        if (m_context) Rml::RemoveContext("menu_fit_test");
        m_context = nullptr;
        m_doc = nullptr;
    }

    // Loads the shell's own menu document with these rows.
    void load(Rml::Vector2i window, const std::string& rows, float dp = 1.0f) {
        close();
        m_context = Rml::CreateContext("menu_fit_test", window);
        EXPECT_NE(m_context, nullptr);
        m_context->SetDensityIndependentPixelRatio(dp);
        m_doc = m_context->LoadDocumentFromMemory(GameShellModule::menuRml());
        EXPECT_NE(m_doc, nullptr);
        m_doc->Show();
        m_doc->GetElementById("rows")->SetInnerRML(rows);
        if (Rml::Element* e = m_doc->GetElementById("title")) e->SetInnerRML("Settings");
        m_context->Update();
    }
    float fit(GameShellModule::MenuWidth w = {}) {
        const float rowDp = GameShellModule::fitMenuWidth(khy::ui::Document::fromNative(m_doc), w);
        m_context->Update();
        return rowDp;
    }
    // Loads and fits.
    float open(Rml::Vector2i window, const std::string& rows, GameShellModule::MenuWidth w = {}, float dp = 1.0f) {
        load(window, rows, dp);
        return fit(w);
    }
    Rml::Element* el(const std::string& id) { return m_doc->GetElementById(id); }
    Rml::Element* valueOf(const std::string& rowId) {
        Rml::Element* row = el(rowId);
        for (int i = 0; i < row->GetNumChildren(); ++i)
            if (row->GetChild(i)->IsClassSet("value")) return row->GetChild(i);
        return nullptr;
    }

    // Every value lies inside its row, and no row reaches into the next one.
    void expectRowsHoldTheirText(int rows) {
        float lastBottom = -1.0f;
        for (int i = 0; i < rows; ++i) {
            SCOPED_TRACE("row " + std::to_string(i));
            Rml::Element* row = el("r" + std::to_string(i));
            ASSERT_NE(row, nullptr);
            const Rect r = rectOf(row);
            EXPECT_GE(r.top + 0.5f, lastBottom);
            lastBottom = r.bottom;
            if (Rml::Element* v = valueOf("r" + std::to_string(i))) {
                const Rect vr = rectOf(v);
                EXPECT_GE(vr.left + 0.5f, r.left);
                EXPECT_LE(vr.right, r.right + 0.5f);
                EXPECT_GE(vr.top + 0.5f, r.top);
                EXPECT_LE(vr.bottom, r.bottom + 0.5f);
            }
        }
    }

    static inline NullRenderer s_renderer;
    static inline QuietSystem s_system;
    Rml::Context* m_context = nullptr;
    Rml::ElementDocument* m_doc = nullptr;
};

} // namespace

TEST_F(MenuFit, ShortTextKeepsTheDefaultWidth) {
    EXPECT_FLOAT_EQ(open({ 1920, 1080 }, displayRows("DP-1 (1920x1080)")), 380.0f);
    EXPECT_NEAR(el("menu")->GetBox().GetSize().x, 440.0f, 0.5f);
    EXPECT_FALSE(el("menu")->IsClassSet("wrap"));
    expectRowsHoldTheirText(6);
}

TEST_F(MenuFit, ALongValueWidensEveryRowAndTheBox) {
    const float rowDp = open({ 3440, 1440 }, displayRows(kMonitor));
    EXPECT_GT(rowDp, 380.0f);
    EXPECT_FALSE(el("menu")->IsClassSet("wrap"));
    expectRowsHoldTheirText(6);
    // On one line: no taller than the VSync row next to it.
    EXPECT_NEAR(el("r1")->GetOffsetHeight(), el("r2")->GetOffsetHeight(), 2.0f);
    // All rows (and the text under them) the same width, inside the box.
    const float width = el("r1")->GetOffsetWidth();
    for (const char* id : { "r0", "r2", "r3", "r4", "r5" }) EXPECT_NEAR(el(id)->GetOffsetWidth(), width, 0.5f) << id;
    EXPECT_NEAR(el("r6")->GetBox().GetSize().x, rowDp, 0.5f);
    EXPECT_LE(rectOf(el("r1")).right, rectOf(el("menu")).right);
}

TEST_F(MenuFit, TheFocusedRowStillFits) {
    open({ 3440, 1440 }, displayRows(kMonitor));
    el("r1")->SetClass("focused", true); // 32dp left padding instead of 20dp
    m_context->Update();
    expectRowsHoldTheirText(6);
    EXPECT_NEAR(el("r1")->GetOffsetHeight(), el("r2")->GetOffsetHeight(), 2.0f);
}

TEST_F(MenuFit, AChoiceIsSizedForItsWidestOption) {
    // Showing a short option, with the long one a press away: the menu doesn't jump when cycling.
    const std::string rows = displayRows("DP-2 (1920x1080)");
    EXPECT_FLOAT_EQ(open({ 3440, 1440 }, rows), 380.0f);
    const float longShown = open({ 3440, 1440 }, displayRows(kMonitor));
    load({ 3440, 1440 }, rows);
    el("v1")->SetAttribute("data-options", std::string("DP-2 (1920x1080)\n") + kMonitor);
    EXPECT_NEAR(fit(), longShown, 1.0f);
    expectRowsHoldTheirText(6);
}

TEST_F(MenuFit, ANarrowWindowCapsTheBoxAndTheValueWrapsInsideItsRow) {
    // 640 wide: the box may be 86% of it, which the monitor name doesn't fit in.
    const float rowDp = open({ 640, 900 }, displayRows(kMonitor));
    EXPECT_NEAR(rowDp, 640.0f * 0.86f - 60.0f, 0.5f);
    EXPECT_TRUE(el("menu")->IsClassSet("wrap"));
    EXPECT_GT(el("r1")->GetOffsetHeight(), el("r2")->GetOffsetHeight() + 10.0f); // taller, on two lines
    expectRowsHoldTheirText(6);
}

TEST_F(MenuFit, AFixedWidthWrapsInsideTheRowInsteadOfOverTheNext) {
    // The screenshot's case: 380dp kept on purpose. The row now grows taller around the value.
    GameShellModule::MenuWidth fixed;
    fixed.grow = false;
    EXPECT_FLOAT_EQ(open({ 3440, 1440 }, displayRows(kMonitor), fixed), 380.0f);
    EXPECT_TRUE(el("menu")->IsClassSet("wrap"));
    EXPECT_GT(el("r1")->GetOffsetHeight(), el("r2")->GetOffsetHeight() + 10.0f);
    expectRowsHoldTheirText(6);
}

TEST_F(MenuFit, TheWidthInDpDoesNotDependOnTheMenuSize) {
    // Menu and HUD size 2.00x on a window twice as wide: the same layout, twice the pixels
    // (within a few percent: glyphs hinted at twice the size aren't exactly twice as wide).
    const float at1 = open({ 3440, 1440 }, displayRows(kMonitor));
    const float at2 = open({ 6880, 2880 }, displayRows(kMonitor), {}, 2.0f);
    EXPECT_NEAR(at1, at2, at1 * 0.03f);
    expectRowsHoldTheirText(6);
}

// G408: the frame-rate readout has the top left corner; the menu box starts under it only when it would be covered.
TEST_F(MenuFit, TheMenuStartsUnderTheFrameRateReadoutOnlyWhenItIsCovered) {
    load({ 720, 1600 }, displayRows("Screen 1"));
    const float rest = rectOf(el("menu")).top;
    const float bottomRest = rectOf(el("menu")).bottom;
    auto doc = khy::ui::Document::fromNative(m_doc);
    EXPECT_EQ(GameShellModule::placeMenuBelow(doc, static_cast<int>(rest) - 4), -1) << "already clear: left where it is";
    EXPECT_EQ(GameShellModule::placeMenuBelow(doc, 0), -1);
    m_context->Update();
    EXPECT_FLOAT_EQ(rectOf(el("menu")).top, rest);
    const int below = static_cast<int>(rest) + 90;
    EXPECT_EQ(GameShellModule::placeMenuBelow(doc, below), below);
    m_context->Update();
    EXPECT_NEAR(rectOf(el("menu")).top, static_cast<float>(below), 1.0f);
    EXPECT_LE(rectOf(el("menu")).bottom, 1600.0f * 0.85f) << "it still ends on the screen";
    GameShellModule::placeMenuAtRest(doc);
    m_context->Update();
    EXPECT_FLOAT_EQ(rectOf(el("menu")).top, rest);
    EXPECT_NEAR(rectOf(el("menu")).bottom, bottomRest, 1.0f);
}
