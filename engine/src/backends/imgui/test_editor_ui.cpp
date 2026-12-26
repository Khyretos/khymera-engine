// ED4: the editor's look (khy/EditorUi.h) on the ImGui backend: icon fonts, icon names, widgets.
// It lives with the backend because it reads ImGui itself (glyphs, vertices); khy_tests builds it.

#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Gui.h"

#include "ImGuiTypes.h"

#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_null.h>
#include <ImGuizmo.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace ui = khy::ui;
namespace icons = khy::ui::icons;

TEST(EditorUi, Utf8EncodesEveryLength) {
    EXPECT_EQ(std::string(ui::utf8({ ui::IconSet::Tabler, 0x41 }).s), "A");
    EXPECT_EQ(std::string(ui::utf8({ ui::IconSet::Tabler, 0xE9 }).s), "\xC3\xA9");
    EXPECT_EQ(std::string(ui::utf8(icons::tb::Camera).s), "\xEE\xA9\x94"); // U+EA54
    EXPECT_EQ(std::string(ui::utf8(icons::tb::Device3dCamera).s), "\xF0\x90\x88\xAD"); // U+1022D, past the BMP
    EXPECT_EQ(std::string(ui::utf8({ ui::IconSet::Tabler, 0x1F3A8 }).s), "\xF0\x9F\x8E\xA8");
    EXPECT_EQ(std::string(ui::utf8({}).s), "");
}

TEST(EditorUi, StatusAndKindColoursAreDistinct) {
    // One colour, one meaning: every colour token is its own value.
    for (int a = 0; a < int(ui::Colour::Count); ++a)
        for (int b = a + 1; b < int(ui::Colour::Count); ++b)
            EXPECT_NE(ui::colour(ui::Colour(a)), ui::colour(ui::Colour(b))) << a << " and " << b;
}

namespace {

// WCAG contrast between two sRGB colours (0xRRGGBB): 1 (the same) to 21
// (black on white). 4.5 is the mark for body text, 3 for icons and large text.
double luminance(uint32_t hex) {
    auto channel = [](uint32_t v) {
        const double c = double(v & 0xff) / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(hex >> 16) + 0.7152 * channel(hex >> 8) + 0.0722 * channel(hex);
}
double contrast(uint32_t a, uint32_t b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
uint32_t hexOf(const ImVec4& c) {
    auto b = [](float v) { return uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return (b(c.x) << 16) | (b(c.y) << 8) | b(c.z);
}
// `top` at its alpha over `under`, as the screen shows it.
uint32_t over(const ImVec4& top, uint32_t under) {
    auto mix = [&](float t, uint32_t u) { return uint32_t(std::lround((t * top.w + float(u & 0xff) / 255.0f * (1.0f - top.w)) * 255.0f)); };
    return (mix(top.x, under >> 16) << 16) | (mix(top.y, under >> 8) << 8) | mix(top.z, under);
}

} // namespace

TEST(EditorUi, ThemeIdsRoundTripAndUnknownIsTheDefault) {
    for (int k = 0; k < int(ui::Theme::Count); ++k) {
        const ui::Theme t = ui::Theme(k);
        EXPECT_EQ(ui::themeFromId(ui::themeId(t)), t) << ui::themeName(t);
        for (int other = k + 1; other < int(ui::Theme::Count); ++other) EXPECT_STRNE(ui::themeName(t), ui::themeName(ui::Theme(other)));
    }
    EXPECT_STREQ(ui::themeId(ui::Theme::Khymera), "khymera");
    EXPECT_STREQ(ui::themeId(ui::Theme::KreativeKompas), "kk");
    EXPECT_STREQ(ui::themeName(ui::Theme::Classic), "Classic");
    EXPECT_EQ(ui::themeFromId("retro"), ui::Theme::Classic); // its old id
    EXPECT_EQ(ui::themeFromId("no such theme"), ui::Theme::Khymera);
    EXPECT_EQ(ui::themeFromId(""), ui::Theme::Khymera);
}

// The icon theme and the density (docs/editor-ui-guidelines.md rules 9 and 11): ids round-trip, unknown ones
// are the defaults, and Monochrome draws every icon in the text colour whatever tint it was given.
TEST(EditorUi, IconThemeAndDensityIdsAndMonochromeIsTheTextColour) {
    for (int k = 0; k < int(ui::IconTheme::Count); ++k) EXPECT_EQ(ui::iconThemeFromId(ui::iconThemeId(ui::IconTheme(k))), ui::IconTheme(k));
    for (int k = 0; k < int(ui::Density::Count); ++k) EXPECT_EQ(ui::densityFromId(ui::densityId(ui::Density(k))), ui::Density(k));
    EXPECT_EQ(ui::iconThemeFromId("rainbow"), ui::IconTheme::Monochrome); // the default (Kees 2026-11-23)
    EXPECT_EQ(ui::densityFromId(""), ui::Density::Normal);
    EXPECT_STREQ(ui::iconThemeId(ui::IconTheme::Monochrome), "mono");
    const ui::IconTheme was = ui::iconTheme();
    ui::setIconTheme(ui::IconTheme::Monochrome);
    const uint32_t text = ui::colour(ui::Colour::Mist) & 0x00ffffffu;
    for (ui::Colour c : { ui::Colour::Orange, ui::Colour::Cyan, ui::Colour::Bad, ui::Colour::Lime })
        EXPECT_EQ(ui::iconColour(ui::colour(c)) & 0x00ffffffu, text);
    EXPECT_EQ(ui::iconColour(ui::colour(ui::Colour::Cyan, 0.5f)) >> 24, ui::colour(ui::Colour::Cyan, 0.5f) >> 24); // dimmed stays dimmed
    ui::setIconTheme(ui::IconTheme::Colourful);
    EXPECT_EQ(ui::iconColour(ui::colour(ui::Colour::Cyan)), ui::colour(ui::Colour::Cyan));
    ui::setIconTheme(was);
}

// Icon colours from data (prefs.json iconColours): Monochrome's one colour, and a theme colour recoloured in
// Colourful; both keep the icon's opacity, and a colour not named stays the theme's own.
TEST(EditorUi, IconOverridesRecolourMonochromeAndTints) {
    uint32_t c = 0;
    ASSERT_TRUE(ui::parseHexColour("#FF8000", &c));
    EXPECT_EQ(c, ui::rgba(255, 128, 0));
    EXPECT_TRUE(ui::parseHexColour("#10203040", &c));
    EXPECT_EQ(c, ui::rgba(16, 32, 48, 64));
    EXPECT_FALSE(ui::parseHexColour("FF8000", &c));
    EXPECT_FALSE(ui::parseHexColour("#GG8000", &c));
    ui::Colour which{};
    EXPECT_TRUE(ui::colourFromName("Cyan", &which));
    EXPECT_EQ(which, ui::Colour::Cyan);
    EXPECT_STREQ(ui::colourName(ui::Colour::Orange), "Orange");
    EXPECT_FALSE(ui::colourFromName("Chartreuse", &which));

    const ui::IconTheme was = ui::iconTheme();
    const ui::IconOverrides before{ ui::iconOverrides().mono, ui::iconOverrides().tints };
    ui::IconOverrides o;
    o.mono = ui::rgba(200, 180, 255);
    o.tints.emplace_back(ui::Colour::Cyan, ui::rgba(1, 2, 3));
    ui::setIconOverrides(o);
    ui::setIconTheme(ui::IconTheme::Monochrome);
    EXPECT_EQ(ui::iconColour(ui::colour(ui::Colour::Lime)), ui::rgba(200, 180, 255));
    ui::setIconTheme(ui::IconTheme::Colourful);
    EXPECT_EQ(ui::iconColour(ui::colour(ui::Colour::Cyan)), ui::rgba(1, 2, 3));
    EXPECT_EQ(ui::iconColour(ui::colour(ui::Colour::Cyan, 0.5f)) >> 24, ui::colour(ui::Colour::Cyan, 0.5f) >> 24);
    EXPECT_EQ(ui::iconColour(ui::colour(ui::Colour::Lime)), ui::colour(ui::Colour::Lime));
    ui::setIconOverrides(before);
    ui::setIconTheme(was);
}

// Text size (Settings > Text size): kept between 80% and 200%, and a broken number is 100%.
TEST(EditorUi, TextZoomStaysBetween80And200Percent) {
    EXPECT_FLOAT_EQ(ui::clampTextZoom(1.5f), 1.5f);
    EXPECT_FLOAT_EQ(ui::clampTextZoom(0.1f), 0.8f);
    EXPECT_FLOAT_EQ(ui::clampTextZoom(9.0f), 2.0f);
    EXPECT_FLOAT_EQ(ui::clampTextZoom(std::nanf("")), 1.0f);
    const float was = ui::textZoom();
    ui::setTextZoom(5.0f);
    EXPECT_FLOAT_EQ(ui::textZoom(), 2.0f);
    ui::setTextZoom(was);
}

// Every theme keeps the promises the widgets rely on: text reads on every
// background, and each status and kind colour is its own and shows on a panel.
TEST(EditorUi, EveryThemeReadsOnItsBackgrounds) {
    using C = ui::Colour;
    for (int k = 0; k < int(ui::Theme::Count); ++k) {
        const ui::Theme t = ui::Theme(k);
        SCOPED_TRACE(ui::themeName(t));
        auto hex = [&](C c) { return ui::themeHex(t, c); };
        for (C bg : { C::Night, C::Plum, C::Panel }) {
            EXPECT_GE(contrast(hex(C::Mist), hex(bg)), 7.0) << "text on background " << int(bg);
            EXPECT_GE(contrast(hex(C::Muted), hex(bg)), 4.5) << "dimmed text on background " << int(bg);
            EXPECT_GE(contrast(hex(C::Lilac), hex(bg)), 4.5) << "highlight on background " << int(bg);
        }
        EXPECT_GE(contrast(hex(C::Mist), hex(C::Violet)), 4.5) << "text on a fill";
        for (int c = int(C::Neon); c < int(C::Count); ++c) {
            if (C(c) == C::Mist || C(c) == C::Muted) continue;
            EXPECT_GE(contrast(hex(C(c)), hex(C::Plum)), 3.0) << "colour " << c << " on a panel";
        }
        for (int a = 0; a < int(C::Count); ++a)
            for (int b = a + 1; b < int(C::Count); ++b) EXPECT_NE(hex(C(a)), hex(C(b))) << a << " and " << b;
    }
    // The light themes are light and the dark ones dark.
    EXPECT_LT(luminance(ui::themeHex(ui::Theme::Khymera, C::Plum)), 0.05);
    EXPECT_GT(luminance(ui::themeHex(ui::Theme::KhymeraLight, C::Plum)), 0.8);
    EXPECT_LT(luminance(ui::themeHex(ui::Theme::KreativeKompas, C::Plum)), 0.05);
    EXPECT_LT(luminance(ui::themeHex(ui::Theme::StandardDark, C::Plum)), 0.05);
    EXPECT_GT(luminance(ui::themeHex(ui::Theme::KreativeKompasLight, C::Plum)), 0.8);
    EXPECT_GT(luminance(ui::themeHex(ui::Theme::StandardLight, C::Plum)), 0.8);
    // The standard themes have no colour of their own in the panels: grey.
    for (ui::Theme t : { ui::Theme::StandardLight, ui::Theme::StandardDark, ui::Theme::Classic }) {
        const uint32_t p = ui::themeHex(t, C::Plum);
        const int r = int((p >> 16) & 0xff), g = int((p >> 8) & 0xff), b = int(p & 0xff);
        EXPECT_LE(std::max({ r, g, b }) - std::min({ r, g, b }), 4) << ui::themeName(t);
    }
}

// A theme applies while the editor runs, the style's colours read too (what
// ImGui itself draws: buttons, fields, selected rows, tabs), and going back
// to a theme gives exactly the style it had.
TEST(EditorUi, ThemesApplyLiveAndComeBackTheSame) {
    ImGui::CreateContext();
    ui::setTheme(ui::Theme::KreativeKompas);
    ui::setup(1.5f, false);
    const ImGuiStyle first = ImGui::GetStyle();
    EXPECT_GT(first.FrameRounding, 0.0f);
    EXPECT_FLOAT_EQ(first.FrameBorderSize, 1.0f); // R6: buttons and fields carry a thin edge so they read as clickable
    const uint32_t kkText = ui::colour(ui::Colour::Mist);

    for (int k = 0; k < int(ui::Theme::Count); ++k) {
        const ui::Theme t = ui::Theme(k);
        SCOPED_TRACE(ui::themeName(t));
        ui::setTheme(t);
        EXPECT_EQ(ui::theme(), t);
        const ImGuiStyle& s = ImGui::GetStyle();
        const uint32_t text = hexOf(s.Colors[ImGuiCol_Text]), window = hexOf(s.Colors[ImGuiCol_WindowBg]);
        EXPECT_EQ(text, ui::themeHex(t, ui::Colour::Mist));
        EXPECT_EQ(ui::colour(ui::Colour::Mist), ImGui::ColorConvertFloat4ToU32(s.Colors[ImGuiCol_Text])); // tokens follow the theme
        EXPECT_GE(contrast(text, window), 7.0);
        EXPECT_GE(contrast(hexOf(s.Colors[ImGuiCol_TextDisabled]), window), 4.5);
        EXPECT_EQ(s.Colors[ImGuiCol_PopupBg].w, 1.0f) << "menus are solid: nothing shows through them";
        // G519: a floating panel (House kit) at 97% showed the Inspector's text through it (the UI blends in linear light).
        EXPECT_EQ(s.Colors[ImGuiCol_WindowBg].w, 1.0f) << "panels are solid: nothing shows through a floating one";
        // Text on everything ImGui fills behind it (see-through fills are laid over the panel).
        for (ImGuiCol fill : { ImGuiCol_PopupBg, ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_TitleBg, ImGuiCol_TitleBgActive,
                               ImGuiCol_MenuBarBg, ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_Header, ImGuiCol_HeaderHovered,
                               ImGuiCol_HeaderActive, ImGuiCol_Tab, ImGuiCol_TabHovered, ImGuiCol_TabSelected, ImGuiCol_TabDimmed, ImGuiCol_TabDimmedSelected,
                               ImGuiCol_TableHeaderBg, ImGuiCol_TextSelectedBg })
            EXPECT_GE(contrast(text, over(s.Colors[fill], window)), 4.5) << "text on " << ImGui::GetStyleColorName(fill);
        // Kees 2026-12-06: the tab in front is the panel's own colour, so it reads as part of its panel.
        EXPECT_EQ(hexOf(s.Colors[ImGuiCol_TabSelected]), window);
        EXPECT_EQ(hexOf(s.Colors[ImGuiCol_TabDimmedSelected]), window);
        // The marks show on a field, and a field stands out from nothing less than its border or its fill.
        const uint32_t field = hexOf(s.Colors[ImGuiCol_FrameBg]);
        EXPECT_GE(contrast(hexOf(s.Colors[ImGuiCol_CheckMark]), field), 4.5);
        EXPECT_GE(contrast(over(s.Colors[ImGuiCol_SliderGrab], field), field), 3.0);
        // A field shows against the panel: a darker fill is enough on a dark
        // panel; a white field on a light one needs a line around it (seen
        // in the first pictures: the check boxes were gone).
        if (luminance(window) > 0.5) EXPECT_GE(s.FrameBorderSize, 1.0f) << "a field is lost on the light panel";
        else EXPECT_GE(contrast(field, window), 1.09) << "a field is lost on the panel";
        // Sizes follow the content scale in every theme.
        EXPECT_FLOAT_EQ(s.WindowPadding.x, 18.0f); // 12 at the 1.5 content scale
        EXPECT_FLOAT_EQ(s.ScrollbarSize, 12.0f); // 8 at the 1.5 content scale
        EXPECT_FLOAT_EQ(s.ScrollbarPadding, 0.0f); // G912: the grab fills its bar, flush on the panel's edge
    }
    // Classic is square, with a line and a light edge around fields and buttons.
    ui::setTheme(ui::Theme::Classic);
    const ImGuiStyle& retro = ImGui::GetStyle();
    for (float r : { retro.WindowRounding, retro.ChildRounding, retro.FrameRounding, retro.PopupRounding, retro.ScrollbarRounding, retro.GrabRounding,
                     retro.TabRounding })
        EXPECT_FLOAT_EQ(r, 0.0f);
    EXPECT_GE(retro.FrameBorderSize, 1.0f);
    EXPECT_GT(retro.Colors[ImGuiCol_BorderShadow].w, 0.9f);
    EXPECT_GE(contrast(hexOf(retro.Colors[ImGuiCol_BorderShadow]), hexOf(retro.Colors[ImGuiCol_Border])), 3.0);
    EXPECT_NE(ui::colour(ui::Colour::Mist), kkText);

    // Back to the first: the same style, to the bit (nothing of Classic left).
    ui::setTheme(ui::Theme::KreativeKompas);
    const ImGuiStyle& again = ImGui::GetStyle();
    for (int c = 0; c < ImGuiCol_COUNT; ++c) {
        EXPECT_EQ(ImGui::ColorConvertFloat4ToU32(again.Colors[c]), ImGui::ColorConvertFloat4ToU32(first.Colors[c])) << ImGui::GetStyleColorName(c);
    }
    EXPECT_FLOAT_EQ(again.FrameRounding, first.FrameRounding);
    EXPECT_FLOAT_EQ(again.FrameBorderSize, first.FrameBorderSize);
    EXPECT_FLOAT_EQ(again.TabBorderSize, first.TabBorderSize);
    EXPECT_FLOAT_EQ(again.WindowRounding, first.WindowRounding);
    EXPECT_FLOAT_EQ(again.FramePadding.x, first.FramePadding.x);
    EXPECT_EQ(ui::colour(ui::Colour::Mist), kkText);

    // Picked while colours and sizes are pushed (the Settings page's list, mid-frame): the pops put back the new
    // theme's, not the old one's (b56 sweep: the side panels stayed dark after Standard Light).
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(1, 0, 1, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f);
    ui::setTheme(ui::Theme::Classic);
    const ImVec4 retroBg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    const float retroRounding = ImGui::GetStyle().FrameRounding;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    EXPECT_EQ(ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_WindowBg]), ImGui::ColorConvertFloat4ToU32(retroBg));
    EXPECT_FLOAT_EQ(ImGui::GetStyle().FrameRounding, retroRounding);
    ui::setTheme(ui::Theme::KreativeKompas);

    // An sRGB swapchain: the style and the tokens are converted the same way.
    ui::setup(1.0f, true);
    ui::setTheme(ui::Theme::StandardLight);
    EXPECT_EQ(ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_Text]), ui::colour(ui::Colour::Mist));
    EXPECT_LT(ImGui::GetStyle().Colors[ImGuiCol_WindowBg].x, 0.92f); // 0xf3 is 0.95 as sRGB, 0.90 linear
    ui::setup(1.0f, false);
    ui::setTheme(ui::Theme::KreativeKompas);
    ImGui::DestroyContext();
}

// ui::rgba packs as ImGui does (IM_COL32), checked against ImGui's own
// converter rather than the macro, which has C casts in it.
TEST(EditorUi, RgbaPacksAsImGuiDoes) {
    EXPECT_EQ(khy::ui::rgba(255, 0, 0, 255), ImGui::ColorConvertFloat4ToU32(ImVec4(1, 0, 0, 1)));
    EXPECT_EQ(khy::ui::rgba(0, 255, 0, 0), ImGui::ColorConvertFloat4ToU32(ImVec4(0, 1, 0, 0)));
    EXPECT_EQ(khy::ui::rgba(0, 0, 255, 128), ImGui::ColorConvertFloat4ToU32(ImVec4(0, 0, 1, 128.0f / 255.0f)));
    EXPECT_EQ(khy::ui::rgba(20, 20, 30), ImGui::ColorConvertFloat4ToU32(ImVec4(20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1)));
}

TEST(EditorUi, IconNamesMatchTheFonts) {
    // Spot checks against the fonts' own names (tools/editor/gen_icons.py).
    EXPECT_EQ(icons::tb::Camera.code, 0xEA54u);
    EXPECT_EQ(icons::tb::Camera.set, ui::IconSet::Tabler);
    EXPECT_EQ(icons::tbf::PlayerPlay.code, 0xF691u);
    EXPECT_EQ(icons::tbf::PlayerPlay.set, ui::IconSet::TablerFilled);
    // filled(): the outline icon's solid twin, or itself when it has none.
    EXPECT_EQ(ui::filled(icons::tb::PlayerPlay).code, icons::tbf::PlayerPlay.code);
    EXPECT_EQ(ui::filled(icons::tb::PlayerPlay).set, ui::IconSet::TablerFilled);
    EXPECT_EQ(ui::filled(icons::tb::Pin).code, icons::tbf::Pin.code);
    EXPECT_EQ(ui::filled(icons::tb::ArrowLeft).code, icons::tb::ArrowLeft.code);
    EXPECT_EQ(ui::filled(icons::nf::SetiLua).code, icons::nf::SetiLua.code);
    EXPECT_EQ(icons::md::Settings.code, 0xE8B8u);
    EXPECT_EQ(icons::md::Settings.set, ui::IconSet::Material);
    EXPECT_EQ(icons::nf::SetiLua.set, ui::IconSet::Nerd);
}

// Loads the fonts from the source tree (they are looked up relative to the
// working directory, as next to a game's executable), draws every widget
// once and checks each icon set's glyphs made it into its font.
TEST(EditorUi, FontsHaveTheirIconsAndWidgetsDraw) {
    const std::filesystem::path before = std::filesystem::current_path();
    std::filesystem::current_path(KHY_SOURCE_DIR);
    ImGui::CreateContext();
    // ImGui's renderer without a screen: it takes the font texture as the
    // real ones do (since 1.92 glyphs are loaded when first asked for, and
    // the atlas texture grows with them).
    ImGui_ImplNullRender_Init();
    ui::setup(1.0f, false);
    std::filesystem::current_path(before);
    ImGuiIO& io = ImGui::GetIO();

    // Each font at the size it was loaded for.
    auto glyph = [](ui::Font f, unsigned code) {
        ImFont* font = khy::gui::imFont(ui::font(f));
        return font->GetFontBaked(font->LegacySize)->FindGlyphNoFallback(ImWchar(code));
    };
    auto has = [&](ui::Font f, unsigned code) { return glyph(f, code) != nullptr; };
    EXPECT_TRUE(has(ui::Font::Ui, 'A'));
    EXPECT_TRUE(has(ui::Font::Ui, icons::tb::Camera.code));
    EXPECT_TRUE(has(ui::Font::Filled, icons::tbf::PlayerPlay.code));
    EXPECT_TRUE(has(ui::Font::Ui, icons::tb::Device3dCamera.code)); // past U+FFFF: IMGUI_USE_WCHAR32
    EXPECT_TRUE(has(ui::Font::Material, icons::md::Settings.code));
    EXPECT_TRUE(has(ui::Font::Nerd, icons::nf::SetiLua.code));
    EXPECT_TRUE(has(ui::Font::Code, '{'));
    EXPECT_TRUE(has(ui::Font::Heading, icons::tb::Sun.code));
    // Tabler's outline icons are in the default and heading fonts (window titles and tabs use them),
    // and the text face is Inter by default with Noto Sans filling its gaps.
    EXPECT_TRUE(has(ui::Font::Ui, icons::tb::AlertTriangle.code));
    EXPECT_TRUE(has(ui::Font::Heading, icons::tb::ListTree.code));
    EXPECT_EQ(ui::textFace(), ui::TextFace::Inter);
    EXPECT_TRUE(has(ui::Font::Ui, 0x0416)); // Cyrillic Zhe
    // Icons don't replace the text font's letters.
    ASSERT_TRUE(has(ui::Font::Material, 'A'));
    EXPECT_FLOAT_EQ(glyph(ui::Font::Material, 'A')->AdvanceX, glyph(ui::Font::Ui, 'A')->AdvanceX);
    // A font gives its own ranges only: the frame-rate number's face is
    // loaded for ASCII, so its Cyrillic stays out (ui::setup's exclude ranges).
    EXPECT_TRUE(has(ui::Font::Big, '5'));
    EXPECT_FALSE(has(ui::Font::Big, 0x0416));
    // An icon keeps its fixed advance, wider than the glyph: it comes from the
    // icon font's source, not from a text face that happens to have the code.
    EXPECT_GE(glyph(ui::Font::Ui, icons::tb::Camera.code)->AdvanceX, std::round(khy::gui::fontLoadedSize(ui::font(ui::Font::Ui)) * 1.25f));

    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    for (int frame = 0; frame < 2; ++frame) {
        ImGui::NewFrame();
        ImGui::Begin("Widgets");
        bool on = true;
        EXPECT_FALSE(ui::button(icons::tb::DeviceFloppy, "Save", "Saves it."));
        EXPECT_FALSE(ui::iconButton(icons::md::Settings, "settings", "Settings."));
        EXPECT_FALSE(ui::toggle(icons::tb::Eye, "##eye", &on, "Shows it."));
        EXPECT_TRUE(on);
        EXPECT_FALSE(ui::selectable(icons::tb::Plus, "Add", false, "Adds one."));
        if (ui::treeNode(icons::tb::Sun, "Lights", true, "Every light.")) ImGui::TreePop();
        ui::heading(icons::tb::Sun, "Sun");
        ui::field("intensity", "2.4", "How strong it is.");
        // Coloured icons: a pushed tint for the widgets in between, and menus with icons.
        ui::pushIconTint(ui::colour(ui::Colour::Warn));
        EXPECT_FALSE(ui::iconButton(icons::tb::AlertTriangle, "warn", "Warnings."));
        ImGui::BeginDisabled();
        EXPECT_FALSE(ui::selectable(icons::tb::CircleX, "Error", false, "An error."));
        ImGui::EndDisabled();
        ui::popIconTint();
        ui::explain("Frame time", "How long the frame took, against its budget.", "Ctrl+,");
        if (frame == 1) {
            // ui::line: whole numbers name a pixel. An upright or level line covers whole
            // pixels (extra thickness shared over both sides); a slanted one runs through
            // pixel centres. ImGui 1.93's own AddLine would put all three half a pixel off.
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->PushClipRectFullScreen();
            auto box = [&](const ImVec2& p, const ImVec2& q, float thickness) {
                const int from = dl->VtxBuffer.Size;
                ui::line(khy::gui::DrawList(dl), glm::vec2(p.x, p.y), glm::vec2(q.x, q.y), 0xffffffffu, thickness);
                ImVec4 r(1e9f, 1e9f, -1e9f, -1e9f); // min x, min y, max x, max y
                for (int i = from; i < dl->VtxBuffer.Size; ++i) {
                    const ImVec2 v = dl->VtxBuffer[i].pos;
                    r = ImVec4(std::min(r.x, v.x), std::min(r.y, v.y), std::max(r.z, v.x), std::max(r.w, v.y));
                }
                EXPECT_GT(dl->VtxBuffer.Size, from);
                return r;
            };
            const ImVec4 up = box(ImVec2(100, 50), ImVec2(100, 90), 1.0f);
            EXPECT_FLOAT_EQ(up.x, 100.0f);
            EXPECT_FLOAT_EQ(up.z, 101.0f);
            EXPECT_FLOAT_EQ(up.y, 50.0f);
            EXPECT_FLOAT_EQ(up.w, 90.0f);
            const ImVec4 level = box(ImVec2(300, 200), ImVec2(120, 200), 2.0f); // right to left works too
            EXPECT_FLOAT_EQ(level.y, 199.0f);
            EXPECT_FLOAT_EQ(level.w, 201.0f);
            EXPECT_FLOAT_EQ(level.x, 120.0f);
            EXPECT_FLOAT_EQ(level.z, 300.0f);
            const ImVec4 slant = box(ImVec2(10, 10), ImVec2(30, 20), 1.0f);
            EXPECT_NEAR((slant.x + slant.z) * 0.5f, 20.5f, 0.01f);
            EXPECT_NEAR((slant.y + slant.w) * 0.5f, 15.5f, 0.01f);
            dl->PopClipRect();
        }
        ImGui::End();
        ImGui::Render();
        ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
        if (frame == 1) {
            EXPECT_GT(ImGui::GetDrawData()->TotalVtxCount, 0); // a new window is hidden on its first frame
        }
    }
    // Everything drawn above fits one modest atlas texture.
    ASSERT_NE(io.Fonts->TexData, nullptr);
    EXPECT_LE(io.Fonts->TexData->Width, 4096);
    EXPECT_LE(io.Fonts->TexData->Height, 4096);
    ImGui_ImplNullRender_Shutdown();
    ImGui::DestroyContext();
}

// A picture in a panel (gui::image, DrawList::addImage): the draw command carries the texture and the vertices the
// part of it asked for; texture 0 only takes the space. Without a running tool UI gui::texture has nothing to make one.
TEST(EditorUi, ImagesDrawTheTexturePartAsked) {
    ImGui::CreateContext();
    ImGui_ImplNullRender_Init();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(400, 300);
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(10, 10));
    ImGui::SetNextWindowSize(ImVec2(200, 200));
    ImGui::Begin("Pictures");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto countWith = [&](khy::gui::TextureId id) {
        int n = 0;
        for (const ImDrawCmd& c : dl->CmdBuffer)
            // TexRef, not GetTexID(): the font atlas's commands assert there until a backend uploads it (Debug builds).
            if (c.ElemCount > 0 && c.TexRef._TexData == nullptr && c.TexRef._TexID == ImTextureID(id)) ++n;
        return n;
    };

    const ImVec2 before = ImGui::GetCursorScreenPos();
    const int vertsBefore = dl->VtxBuffer.Size;
    khy::gui::image(0, glm::vec2(32.0f, 16.0f));
    EXPECT_EQ(dl->VtxBuffer.Size, vertsBefore); // nothing drawn
    EXPECT_FLOAT_EQ(ImGui::GetItemRectSize().x, 32.0f);
    EXPECT_FLOAT_EQ(ImGui::GetItemRectSize().y, 16.0f);
    EXPECT_GT(ImGui::GetCursorScreenPos().y, before.y);

    constexpr khy::gui::TextureId kAtlas = 0x1234;
    const int first = dl->VtxBuffer.Size;
    khy::gui::image(kAtlas, glm::vec2(20.0f, 20.0f), glm::vec2(0.25f, 0.5f), glm::vec2(0.5f, 0.75f), 0x80FFFFFFu);
    EXPECT_EQ(countWith(kAtlas), 1);
    ASSERT_EQ(dl->VtxBuffer.Size - first, 4);
    float u0 = 1, v0 = 1, u1 = 0, v1 = 0;
    for (int i = first; i < dl->VtxBuffer.Size; ++i) {
        const ImDrawVert& v = dl->VtxBuffer[i];
        u0 = std::min(u0, v.uv.x); v0 = std::min(v0, v.uv.y); u1 = std::max(u1, v.uv.x); v1 = std::max(v1, v.uv.y);
        EXPECT_EQ(v.col >> 24, 0x80u); // the tint
    }
    EXPECT_FLOAT_EQ(u0, 0.25f);
    EXPECT_FLOAT_EQ(v0, 0.5f);
    EXPECT_FLOAT_EQ(u1, 0.5f);
    EXPECT_FLOAT_EQ(v1, 0.75f);

    // Placed freely: another command of the same texture's.
    khy::gui::windowDrawList().addImage(kAtlas, glm::vec2(50, 50), glm::vec2(90, 90), glm::vec2(0.0f), glm::vec2(1.0f));
    EXPECT_GE(countWith(kAtlas), 1);
    EXPECT_EQ(dl->VtxBuffer.Size - first, 8);

    ImGui::End();
    ImGui::Render();
    ImGui_ImplNullRender_Shutdown();
    ImGui::DestroyContext();
}

// G297: a greyed button's right-click menu still opens. ImGui does not hover a disabled item, so its menu never
// opened: the assistant's microphone pick could not be reached until a speech server was set up.
TEST(EditorUi, AGreyedButtonsRightClickMenuStillOpens) {
    ImGui::CreateContext();
    ImGui_ImplNullRender_Init();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(400, 300);
    io.DeltaTime = 1.0f / 60.0f;
    ImVec2 middle(0, 0);
    bool greyedOpen = false, liveOpen = false;
    // One frame: a greyed button and a live one, each with a right-click menu. The mouse moves between frames.
    const auto frame = [&](bool greyed) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(10, 10));
        ImGui::SetNextWindowSize(ImVec2(300, 200));
        ImGui::Begin("Buttons");
        khy::gui::beginDisabled(greyed);
        (void)khy::gui::button("mic");
        khy::gui::endDisabled();
        middle = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f,
                        (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f);
        const bool open = khy::gui::beginPopupContextItem("micMenu");
        if (open) khy::gui::endPopup();
        (greyed ? greyedOpen : liveOpen) = open;
        ImGui::End();
        ImGui::Render();
    };
    for (const bool greyed : { true, false }) {
        frame(greyed); // where the button is
        io.AddMousePosEvent(middle.x, middle.y);
        frame(greyed);
        io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
        frame(greyed);
        io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
        frame(greyed); // released: opens
        frame(greyed); // drawn
        EXPECT_TRUE(greyed ? greyedOpen : liveOpen) << (greyed ? "greyed" : "live");
        io.AddMousePosEvent(390, 290); // away, and a left click outside closes it
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        frame(greyed);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        frame(greyed);
        frame(greyed);
        EXPECT_FALSE(greyed ? greyedOpen : liveOpen) << "closed again";
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui::DestroyContext();
}

// G601: an X/Y/Z field draws its faint axis letter on its right only where that clears the (centred) number; a narrow
// "-0.295 m" field drew the X over the m. The letter is the only thing drawn in its faint axis colour.
TEST(EditorUi, TheAxisLetterStaysOffTheNumber) {
    const std::filesystem::path before = std::filesystem::current_path();
    std::filesystem::current_path(KHY_SOURCE_DIR);
    ImGui::CreateContext();
    ImGui_ImplNullRender_Init();
    ui::setup(1.0f, false);
    std::filesystem::current_path(before);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1200, 400);
    io.DeltaTime = 1.0f / 60.0f;
    const ImU32 faintX = (ui::rgba(226, 74, 66, 255) & 0x00FFFFFFu) | 0xA0000000u;
    auto lettersAt = [&](float width, float* v, const char* format = "%.3f m") {
        int count = 0;
        for (int frame = 0; frame < 2; ++frame) {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(1200, 400));
            ImGui::Begin("Fields");
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const int from = dl->VtxBuffer.Size;
            ImGui::SetNextItemWidth(width);
            khy::gui::dragFloat3("##at", v, 0.01f, 0.0f, 0.0f, format);
            count = 0;
            for (int i = from; i < dl->VtxBuffer.Size; ++i) count += dl->VtxBuffer[i].col == faintX ? 1 : 0;
            ImGui::End();
            ImGui::Render();
        }
        return count;
    };
    float at[3] = { -0.295f, 0.545f, -0.950f };
    EXPECT_EQ(lettersAt(240.0f, at), 0) << "80 px a number: '-0.295 m' fills it, no X over the m";
    EXPECT_GT(lettersAt(600.0f, at), 0) << "a wide field keeps its letter";
    float size[3] = { 2.0f, 2.0f, 2.0f };
    EXPECT_GT(lettersAt(232.0f, size, "%.2f"), 0) << "a 72 px '2.00' field (the Level panel's Size) keeps its X";
    EXPECT_EQ(lettersAt(90.0f, size, "%.2f"), 0) << "30 px: no room";
    ImGui_ImplNullRender_Shutdown();
    ImGui::DestroyContext();
}

// G985: a 90 degree turn on the screen ring with 15 degree snapping, in a view looking 1.4 degrees off straight down (the
// Flat top view), the way the editor's Scene view drags it (squareScreenTurn after each step, G901-a). The phone thread on
// 20392d736 got yaw 89.9657: the snap counts from the angle ImGuizmo reads at the click, and that angle (the click's
// direction against itself, through acos) came out a few hundredths of a degree instead of 0.
TEST(EditorUi, AScreenRingTurnSnappedTo15DegreesLandsOn90Exactly) {
    ImGui::CreateContext();
    ImGui_ImplNullRender_Init();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    const float tilt = glm::radians(1.4f);
    const glm::mat4 view = glm::lookAt(glm::vec3(12.0f * std::sin(tilt), 12.0f * std::cos(tilt), 0.0f), glm::vec3(0.0f), glm::vec3(0, 0, -1));
    const glm::mat4 proj = glm::perspective(glm::radians(60.0f), 800.0f / 600.0f, 0.1f, 100.0f);
    const glm::vec4 clip = proj * view * glm::vec4(0, 0, 0, 1);
    const glm::vec2 centre((clip.x / clip.w * 0.5f + 0.5f) * 800.0f, (0.5f - clip.y / clip.w * 0.5f) * 600.0f);
    const float ring = 0.06f * 600.0f; // the screen ring alone (no axis rings to grow it): ImGuizmo's screenRotateSize x height
    glm::mat4 m(1.0f);
    const float snap[3] = { 15.0f, 15.0f, 15.0f };
    bool used = false;
    auto frame = [&](float degrees, bool down) {
        const float a = glm::radians(degrees);
        io.AddMousePosEvent(centre.x + ring * std::cos(a), centre.y - ring * std::sin(a));
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetRect(0.0f, 0.0f, 800.0f, 600.0f);
        const glm::mat4 before = m;
        if (ImGuizmo::Manipulate(&view[0][0], &proj[0][0], ImGuizmo::ROTATE_SCREEN, ImGuizmo::WORLD, &m[0][0], nullptr, snap) && ImGuizmo::IsUsing())
            m = khy::editor::squareScreenTurn(before, m, 2.5f);
        used = used || ImGuizmo::IsUsing();
        ImGui::Render();
        ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
    };
    // Clicked at 19 places on the ring (the screen ring only: from above, the y ring lies on it), each dragged a quarter
    // of the way round. Before the fix, starts at 26.8, 56.4, 63.8 and 67.5 degrees gave 89.9802, 90.0280, 89.9721 and
    // 89.9802.
    float worst = 0.0f;
    for (int startStep = 0; 12.0f + float(startStep) * 3.7f < 80.0f; ++startStep) {
        const float start = 12.0f + float(startStep) * 3.7f;
        m = glm::mat4(1.0f);
        used = false;
        frame(start, false);
        frame(start, false);
        frame(start, true); // the click on the ring
        for (int i = 1; i <= 30; ++i) frame(start + 3.0f * float(i), true);
        frame(start + 90.0f, false);
        frame(start + 90.0f, false);
        EXPECT_TRUE(used) << "the drag from " << start << " degrees took the screen ring";
        const float yaw = glm::degrees(std::atan2(-m[0][2], m[0][0]));
        EXPECT_NEAR(std::abs(yaw), 90.0f, 1e-3f) << "the snap lands on 90, clicked at " << start << " degrees";
        EXPECT_NEAR(m[1][1], 1.0f, 1e-5f) << "turned about up only (G901-a)";
        worst = std::max(worst, std::abs(std::abs(yaw) - 90.0f));
    }
    std::printf("screen ring, 15 degree snap, a quarter turn from 19 places: furthest from 90 by %.5f degrees\n", double(worst));
    ImGui_ImplNullRender_Shutdown();
    ImGui::DestroyContext();
}

// Review R26: an error thrown halfway through a panel closes that panel's windows, and what comes after it is drawn as usual.
TEST(EditorUi, AnErrorInAPanelLeavesTheOthersDrawing) {
    ImGui::CreateContext();
    ImGui_ImplNullRender_Init();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    const auto bad = [] {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.5f);
        ImGui::Begin("Bad");
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.0f, 0.0f, 1.0f));
        ImGui::BeginDisabled(true);
        ImGui::BeginChild("list");
        ImGui::PushID(3);
        if (ImGui::BeginTable("rows", 2)) {
            ImGui::TableNextColumn();
            throw std::runtime_error("yaw is text");
        }
    };
    for (int i = 0; i < 3; ++i) {
        ImGui::NewFrame();
        const float alpha = ImGui::GetStyle().Alpha;
        EXPECT_EQ(khy::gui::guarded(bad), "yaw is text");
        EXPECT_EQ(ImGui::GetStyle().Alpha, alpha);
        EXPECT_EQ(khy::gui::guarded([] { std::rethrow_exception(std::make_exception_ptr(3)); }), "an error without a text");
        bool drawn = false;
        EXPECT_EQ(khy::gui::guarded([&] {
            ImGui::Begin("Good");
            ImGui::Button("still here");
            drawn = ImGui::GetCurrentContext()->DisabledStackSize == 0 && ImGui::GetCurrentWindow()->SkipItems == false;
            ImGui::End();
        }), "");
        EXPECT_TRUE(drawn);
        ImGui::Render();
        ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
    }
    EXPECT_TRUE(io.ConfigErrorRecoveryEnableDebugLog);
    ImGui_ImplNullRender_Shutdown();
    ImGui::DestroyContext();
}
