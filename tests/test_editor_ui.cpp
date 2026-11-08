// ED4: the editor's look (kke/EditorUi.h): icon fonts, icon names, widgets.

#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"

#include <gtest/gtest.h>
#include <imgui.h>

#include <filesystem>
#include <string>

namespace ui = kke::ui;
namespace icons = kke::ui::icons;

TEST(EditorUi, Utf8EncodesEveryLength) {
    EXPECT_EQ(std::string(ui::utf8({ ui::IconSet::Solid, 0x41 }).s), "A");
    EXPECT_EQ(std::string(ui::utf8({ ui::IconSet::Solid, 0xE9 }).s), "\xC3\xA9");
    EXPECT_EQ(std::string(ui::utf8(icons::fa::Camera).s), "\xEF\x80\xB0"); // U+F030
    EXPECT_EQ(std::string(ui::utf8({ ui::IconSet::Solid, 0x1F3A8 }).s), "\xF0\x9F\x8E\xA8");
    EXPECT_EQ(std::string(ui::utf8({}).s), "");
}

TEST(EditorUi, StatusAndKindColoursAreDistinct) {
    // One colour, one meaning: every colour token is its own value.
    for (int a = 0; a < int(ui::Colour::Count); ++a)
        for (int b = a + 1; b < int(ui::Colour::Count); ++b)
            EXPECT_NE(ui::colour(ui::Colour(a)), ui::colour(ui::Colour(b))) << a << " and " << b;
}

// ui::rgba packs as ImGui does (IM_COL32), checked against ImGui's own
// converter rather than the macro, which has C casts in it.
TEST(EditorUi, RgbaPacksAsImGuiDoes) {
    EXPECT_EQ(kke::ui::rgba(255, 0, 0, 255), ImGui::ColorConvertFloat4ToU32(ImVec4(1, 0, 0, 1)));
    EXPECT_EQ(kke::ui::rgba(0, 255, 0, 0), ImGui::ColorConvertFloat4ToU32(ImVec4(0, 1, 0, 0)));
    EXPECT_EQ(kke::ui::rgba(0, 0, 255, 128), ImGui::ColorConvertFloat4ToU32(ImVec4(0, 0, 1, 128.0f / 255.0f)));
    EXPECT_EQ(kke::ui::rgba(20, 20, 30), ImGui::ColorConvertFloat4ToU32(ImVec4(20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1)));
}

TEST(EditorUi, IconNamesMatchTheFonts) {
    // Spot checks against the fonts' own names (tools/editor/gen_icons.py).
    EXPECT_EQ(icons::fa::Camera.code, 0xF030u);
    EXPECT_EQ(icons::fa::Camera.set, ui::IconSet::Solid);
    EXPECT_EQ(icons::far::Sun.set, ui::IconSet::Regular);
    EXPECT_EQ(icons::md::Settings.code, 0xE8B8u);
    EXPECT_EQ(icons::md::Settings.set, ui::IconSet::Material);
    EXPECT_EQ(icons::nf::CodAdd.code, 0xEA60u);
    EXPECT_EQ(icons::nf::CodAdd.set, ui::IconSet::Nerd);
}

// Loads the fonts from the source tree (they are looked up relative to the
// working directory, as next to a game's executable), draws every widget
// once and checks each icon set's glyphs made it into its font.
TEST(EditorUi, FontsHaveTheirIconsAndWidgetsDraw) {
    const std::filesystem::path before = std::filesystem::current_path();
    std::filesystem::current_path(KKE_SOURCE_DIR);
    ImGui::CreateContext();
    ui::setup(1.0f, false);
    std::filesystem::current_path(before);
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    ASSERT_NE(pixels, nullptr);
    EXPECT_LE(w, 4096);
    EXPECT_LE(h, 4096);

    auto has = [](ui::Font f, unsigned code) { return ui::font(f)->FindGlyphNoFallback(ImWchar(code)) != nullptr; };
    EXPECT_TRUE(has(ui::Font::Ui, 'A'));
    EXPECT_TRUE(has(ui::Font::Ui, icons::fa::Camera.code));
    EXPECT_TRUE(has(ui::Font::Regular, icons::far::Sun.code));
    EXPECT_TRUE(has(ui::Font::Material, icons::md::Settings.code));
    EXPECT_TRUE(has(ui::Font::Nerd, icons::nf::CodAdd.code));
    EXPECT_TRUE(has(ui::Font::Code, '{'));
    EXPECT_TRUE(has(ui::Font::Heading, icons::fa::Sun.code));
    // Codicons are in the default font too (window titles and tabs use them),
    // and the text face is Inter by default with Noto Sans filling its gaps.
    EXPECT_TRUE(has(ui::Font::Ui, icons::nf::CodWarning.code));
    EXPECT_TRUE(has(ui::Font::Heading, icons::nf::CodListTree.code));
    EXPECT_EQ(ui::textFace(), ui::TextFace::Inter);
    EXPECT_TRUE(has(ui::Font::Ui, 0x0416)); // Cyrillic Zhe
    // Icons don't replace the text font's letters.
    EXPECT_FLOAT_EQ(ui::font(ui::Font::Material)->FindGlyph('A')->AdvanceX, ui::font(ui::Font::Ui)->FindGlyph('A')->AdvanceX);

    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    for (int frame = 0; frame < 2; ++frame) {
        ImGui::NewFrame();
        ImGui::Begin("Widgets");
        bool on = true;
        EXPECT_FALSE(ui::button(icons::fa::FloppyDisk, "Save", "Saves it."));
        EXPECT_FALSE(ui::iconButton(icons::md::Settings, "settings", "Settings."));
        EXPECT_FALSE(ui::toggle(icons::fa::Eye, "##eye", &on, "Shows it."));
        EXPECT_TRUE(on);
        EXPECT_FALSE(ui::selectable(icons::nf::CodAdd, "Add", false, "Adds one."));
        if (ui::treeNode(icons::far::Sun, "Lights", true, "Every light.")) ImGui::TreePop();
        ui::heading(icons::fa::Sun, "Sun");
        ui::field("intensity", "2.4", "How strong it is.");
        // Coloured icons: a pushed tint for the widgets in between, and menus with icons.
        ui::pushIconTint(ui::colour(ui::Colour::Warn));
        EXPECT_FALSE(ui::iconButton(icons::nf::CodWarning, "warn", "Warnings."));
        ImGui::BeginDisabled();
        EXPECT_FALSE(ui::selectable(icons::nf::CodError, "Error", false, "An error."));
        ImGui::EndDisabled();
        ui::popIconTint();
        ui::explain("Frame time", "How long the frame took, against its budget.", "Ctrl+,");
        ImGui::End();
        ImGui::Render();
        if (frame == 1) {
            EXPECT_GT(ImGui::GetDrawData()->TotalVtxCount, 0); // a new window is hidden on its first frame
        }
    }
    ImGui::DestroyContext();
}
