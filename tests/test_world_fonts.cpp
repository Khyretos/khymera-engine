// World fonts and shaped text (docs/LOCALIZATION.md "Fonts"): the font list a
// language gets, and RmlUi drawing Devanagari, Thai, CJK, Arabic and mixed
// strings through the HarfBuzz engine the game UI uses (khy/UiText.h), plus
// typing with an input method. Run against a real RmlUi with a do-nothing
// renderer; glyphs are counted from the quads the engine builds.

#include "khy/Bidi.h"
#include "khy/RuntimeFolder.h"
#include "backends/rmlui/UiText.h"
#include "khy/WorldFonts.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/TextShapingContext.h>
#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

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

class CapturingSystem final : public Rml::SystemInterface {
public:
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        if (type <= Rml::Log::LT_WARNING) problems.push_back(message);
        return true;
    }
    std::vector<std::string> problems;
};

// The source tree's fonts, or the copy next to the test binary (a packaged build).
std::string fontsDir() {
    const fs::path source = KHY_SOURCE_DIR "/assets/fonts";
    if (fs::exists(source / "NotoSans-Regular.ttf")) return source.string();
    return "assets/fonts";
}

// The CJK collection is fetched at configure time (build-setup/cmake/world_fonts.cmake) into the build's assets.
std::string cjkFontsDir() {
    std::vector<fs::path> dirs = { "assets/fonts" };
    if (const char* base = khy::runtimeBasePath()) dirs.push_back(fs::path(base) / "assets/fonts");
    for (const fs::path& d : dirs)
        if (fs::exists(d / "NotoSansCJK-Regular.ttc")) return d.string();
    return {};
}

TEST(WorldFonts, CjkFaceFollowsTheLanguage) {
    using khy::CjkRegion;
    EXPECT_EQ(khy::cjkRegionFor("ja"), CjkRegion::Japanese);
    EXPECT_EQ(khy::cjkRegionFor("ko"), CjkRegion::Korean);
    EXPECT_EQ(khy::cjkRegionFor("ko-KR"), CjkRegion::Korean);
    EXPECT_EQ(khy::cjkRegionFor("zh"), CjkRegion::SimplifiedChinese);
    EXPECT_EQ(khy::cjkRegionFor("zh-CN"), CjkRegion::SimplifiedChinese);
    EXPECT_EQ(khy::cjkRegionFor("zh-Hans"), CjkRegion::SimplifiedChinese);
    EXPECT_EQ(khy::cjkRegionFor("zh-TW"), CjkRegion::TraditionalChinese);
    EXPECT_EQ(khy::cjkRegionFor("zh-Hant"), CjkRegion::TraditionalChinese);
    EXPECT_EQ(khy::cjkRegionFor("zh-HK"), CjkRegion::HongKong);
    EXPECT_EQ(khy::cjkRegionFor("zh_MO"), CjkRegion::HongKong);
    EXPECT_EQ(khy::cjkRegionFor("en"), CjkRegion::Japanese);
    EXPECT_EQ(khy::cjkRegionFor("nl"), CjkRegion::Japanese);
    EXPECT_EQ(khy::notoCjkFaceIndex(CjkRegion::Japanese), 0);
    EXPECT_EQ(khy::notoCjkFaceIndex(CjkRegion::Korean), 1);
    EXPECT_EQ(khy::notoCjkFaceIndex(CjkRegion::SimplifiedChinese), 2);
    EXPECT_EQ(khy::notoCjkFaceIndex(CjkRegion::TraditionalChinese), 3);
    EXPECT_EQ(khy::notoCjkFaceIndex(CjkRegion::HongKong), 4);
}

TEST(WorldFonts, EveryShippedScriptIsInTheRepoAndListedInOrder) {
    const std::vector<khy::WorldFont> fonts = khy::worldFonts("en", fontsDir(), /*systemFonts=*/false);
    const std::vector<std::string>& scripts = khy::shippedScripts();
    ASSERT_GE(fonts.size(), scripts.size());
    for (size_t i = 0; i < scripts.size(); ++i) {
        EXPECT_EQ(fonts[i].script, scripts[i]);
        EXPECT_TRUE(fs::exists(fonts[i].path)) << fonts[i].path;
        EXPECT_FALSE(fonts[i].system);
    }
    EXPECT_NE(std::find(scripts.begin(), scripts.end(), "Thai"), scripts.end());
    EXPECT_NE(std::find(scripts.begin(), scripts.end(), "Devanagari"), scripts.end());
}

TEST(WorldFonts, TheShippedCjkCollectionIsPickedForTheLanguage) {
    const std::string dir = cjkFontsDir();
    if (dir.empty()) GTEST_SKIP() << "NotoSansCJK-Regular.ttc not fetched (KHY_FETCH_CJK_FONT off or offline)";
    for (const auto& [lang, face] : std::vector<std::pair<std::string, int>>{ { "ja", 0 }, { "ko", 1 }, { "zh-CN", 2 }, { "zh-TW", 3 }, { "zh-HK", 4 } }) {
        const std::vector<khy::WorldFont> fonts = khy::worldFonts(lang, dir, false);
        ASSERT_FALSE(fonts.empty());
        EXPECT_EQ(fonts.back().script, "CJK");
        EXPECT_EQ(fonts.back().faceIndex, face) << lang;
        EXPECT_FALSE(fonts.back().system);
    }
}

TEST(WorldFonts, MissingFolderGivesNothingWithoutSystemFonts) {
    EXPECT_TRUE(khy::worldFonts("ja", "/nonexistent/fonts", false).empty());
}

class ShapedText : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_engine = khy::ui::makeShapingFontEngine();
        Rml::SetFontEngineInterface(s_engine.get());
        Rml::SetTextInputHandler(&s_composition);
        Rml::SetRenderInterface(&s_renderer);
        Rml::SetSystemInterface(&s_system);
        ASSERT_TRUE(Rml::Initialise());
        ASSERT_TRUE(Rml::LoadFontFace(fontsDir() + "/NotoSans-Regular.ttf"));
        ASSERT_TRUE(Rml::LoadFontFace(fontsDir() + "/NotoColorEmoji.ttf", true));
        ASSERT_TRUE(Rml::LoadFontFace(fontsDir() + "/NotoSansArabic-Regular.ttf", true));
        std::set<std::string> loaded;
        EXPECT_GE(khy::ui::loadWorldFonts("ja", loaded, fontsDir()), static_cast<int>(khy::shippedScripts().size()));
        const std::string cjk = cjkFontsDir();
        s_haveCjk = !cjk.empty() && khy::ui::loadWorldFonts("ja", loaded, cjk) > 0;
        // Loading the same faces again adds nothing.
        EXPECT_EQ(khy::ui::loadWorldFonts("ja", loaded, fontsDir()), 0);
        s_face = s_engine->GetFontFaceHandle("noto sans", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, kSize);
        ASSERT_NE(s_face, 0u);
        s_effects = s_engine->PrepareFontEffects(s_face, {});
        // Font textures belong to the render manager that drew them first: it must outlive the fonts.
        s_render = std::make_unique<Rml::RenderManager>(&s_renderer);
    }
    static void TearDownTestSuite() {
        Rml::Shutdown();
        s_render.reset();
        s_engine.reset();
    }

    struct Glyphs {
        int width = 0;
        std::vector<float> lefts; // each quad's left edge, in the order the engine built them
    };
    static Glyphs shape(const std::string& text) {
        width(text); // measuring first adds the glyphs to the font texture, as RmlUi layout does
        Rml::TexturedMeshList meshes;
        const Rml::String language = "en";
        const Rml::TextShapingContext ctx{ language, Rml::Style::Direction::Auto, Rml::Style::FontKerning::Auto, 0.f };
        Glyphs g;
        g.width = s_engine->GenerateString(*s_render, s_face, s_effects, text, { 0, 0 }, Rml::ColourbPremultiplied(255, 255, 255, 255), 1.f, ctx, meshes);
        for (const Rml::TexturedMesh& m : meshes)
            for (size_t v = 0; v + 3 < m.mesh.vertices.size(); v += 4)
                g.lefts.push_back(std::min({ m.mesh.vertices[v].position.x, m.mesh.vertices[v + 1].position.x, m.mesh.vertices[v + 2].position.x,
                                             m.mesh.vertices[v + 3].position.x }));
        // Meshes are grouped per texture (font); order them along the line.
        std::sort(g.lefts.begin(), g.lefts.end());
        return g;
    }
    static int width(const std::string& text) {
        const Rml::String language = "en";
        return s_engine->GetStringWidth(s_face, text, Rml::TextShapingContext{ language, Rml::Style::Direction::Auto, Rml::Style::FontKerning::Auto, 0.f });
    }

    static constexpr int kSize = 32;
    static inline NullRenderer s_renderer;
    static inline std::unique_ptr<Rml::RenderManager> s_render;
    static inline CapturingSystem s_system;
    static inline std::unique_ptr<Rml::FontEngineInterface> s_engine;
    static inline khy::ui::TextComposition s_composition;
    static inline Rml::FontFaceHandle s_face = 0;
    static inline Rml::FontEffectsHandle s_effects = 0;
    static inline bool s_haveCjk = false;
};

TEST_F(ShapedText, DevanagariLettersJoinIntoConjuncts) {
    // क्षत्रिय: क + ् + ष is one conjunct glyph (क्ष), ि is drawn before the letter it follows.
    const std::string word = "क्षत्रिय";
    const Glyphs g = shape(word);
    EXPECT_GT(g.width, 0);
    EXPECT_LT(g.lefts.size(), 8u) << "8 letters drawn one by one: the text was not shaped";
    EXPECT_GE(g.lefts.size(), 3u);
    // Shaped, the word is narrower than its letters side by side.
    int separate = 0;
    for (const char* letter : { "क", "्", "ष", "त", "्", "र", "ि", "य" }) separate += width(letter);
    EXPECT_LT(width(word), separate);
}

TEST_F(ShapedText, ThaiMarksSitOnTheirLetterAndTakeNoSpace) {
    // ที่: consonant + vowel above + tone mark above -> as wide as the consonant alone.
    EXPECT_EQ(width("ที่"), width("ท"));
    EXPECT_EQ(shape("ที่").lefts.size(), 3u);
}

TEST_F(ShapedText, CjkUsesTheCollectionNotBoxes) {
    if (!s_haveCjk) GTEST_SKIP() << "no CJK font";
    // Ideographs are a full em wide; the box Noto Sans draws for a missing letter is narrower.
    const int w = width("日本語"); // 日本語
    EXPECT_GE(w, 3 * kSize * 9 / 10);
    EXPECT_LE(w, 3 * kSize * 11 / 10);
    EXPECT_EQ(shape("日本語").lefts.size(), 3u);
}

TEST_F(ShapedText, MixedScriptsRunLeftToRightWithoutOverlap) {
    const std::string latin = "Hi ", deva = "नमस्ते", thai = " สวัสดี";
    const int whole = width(latin + deva + thai);
    const int parts = width(latin) + width(deva) + width(thai);
    EXPECT_NEAR(whole, parts, 3);
    const Glyphs g = shape(latin + deva + thai);
    EXPECT_GT(g.lefts.size(), 6u);
    // The Latin comes first: its glyphs are the leftmost.
    const Glyphs h = shape(latin);
    ASSERT_FALSE(h.lefts.empty());
    EXPECT_FLOAT_EQ(g.lefts.front(), h.lefts.front());
    EXPECT_GT(g.lefts.back(), static_cast<float>(width(latin + deva)));
}

TEST_F(ShapedText, ArabicArrivesInDisplayOrderAndIsNotReversedAgain) {
    // khy::bidi already joined the letters and put them in visual order; the engine must keep that order.
    const std::string shown = khy::bidi::display("مرحبا"); // مرحبا
    const Glyphs g = shape(shown);
    ASSERT_EQ(g.lefts.size(), 5u);
    EXPECT_GT(g.width, 0);
    // The first character of the display string is drawn leftmost.
    const std::string first = shown.substr(0, shown.find_first_of("\xD8\xD9\xDA\xDB\xEF", 1));
    const Glyphs alone = shape(first);
    ASSERT_EQ(alone.lefts.size(), 1u);
    EXPECT_FLOAT_EQ(g.lefts.front(), alone.lefts.front());
}

TEST_F(ShapedText, ArabicLettersThatMeetOnlyInDisplayOrderAreNotJoinedAgain) {
    // بالعالم: alef then lam, logically; reversed for display they read lam, alef, which a font
    // would turn into the lam-alef ligature if it shaped the display string again.
    const std::string shown = khy::bidi::display("\u0645\u0631\u062D\u0628\u0627 \u0628\u0627\u0644\u0639\u0627\u0644\u0645\u060C \u0627\u0644\u0644\u063A\u0629");
    // Each letter drawn as it stands (some fonts draw a letter's dots as a glyph of their own).
    size_t alone = 0;
    for (char32_t c : khy::bidi::decode(shown)) {
        std::string one;
        if (c < 0x80) one = std::string(1, char(c));
        else if (c < 0x800) one = { char(0xC0 | (c >> 6)), char(0x80 | (c & 0x3F)) };
        else one = { char(0xE0 | (c >> 12)), char(0x80 | ((c >> 6) & 0x3F)), char(0x80 | (c & 0x3F)) };
        alone += shape(one).lefts.size();
    }
    EXPECT_EQ(shape(shown).lefts.size(), alone);
}

TEST_F(ShapedText, EmojiSideBySideKeepTheirOwnWidth) {
    EXPECT_EQ(width("\U0001F600\U0001F3BE"), width("\U0001F600") + width("\U0001F3BE"));
    EXPECT_EQ(shape("\U0001F600\U0001F3BE").lefts.size(), 2u);
}

TEST_F(ShapedText, ComposedTextShowsInTheFieldAndTheChosenTextReplacesIt) {
    Rml::Context* context = Rml::CreateContext("ime_test", { 800, 600 });
    ASSERT_NE(context, nullptr);
    Rml::ElementDocument* doc = context->LoadDocumentFromMemory(
        R"(<rml><head><style>body{font-family:Noto Sans;} input{width:300px;height:40px;}</style></head>
           <body><input type="text" id="name" value="Ken "/></body></rml>)");
    ASSERT_NE(doc, nullptr);
    doc->Show();
    auto* field = dynamic_cast<Rml::ElementFormControlInput*>(doc->GetElementById("name"));
    ASSERT_NE(field, nullptr);
    field->Focus();
    context->ProcessKeyDown(Rml::Input::KI_END, 0);
    context->Update();
    ASSERT_NE(s_composition.active(), nullptr) << "focusing a text field did not reach the IME handler";

    // Typing "nihon": the IME shows kana while composing.
    s_composition.edit("に", 1, 0);
    EXPECT_TRUE(s_composition.composing());
    EXPECT_EQ(field->GetValue(), "Ken に");
    s_composition.edit("にほん", 3, 0);
    EXPECT_EQ(field->GetValue(), "Ken にほん");
    // Converting: the IME selects the whole run and shows the kanji.
    s_composition.edit("日本", 0, 2);
    EXPECT_EQ(field->GetValue(), "Ken 日本");
    // Enter: SDL ends the composition with an empty edit and sends the chosen text as text input.
    s_composition.edit("", 0, 0);
    EXPECT_FALSE(s_composition.composing());
    EXPECT_EQ(field->GetValue(), "Ken ");
    context->ProcessTextInput("日本");
    EXPECT_EQ(field->GetValue(), "Ken 日本");
    // Typing goes on after it.
    context->ProcessTextInput("!");
    EXPECT_EQ(field->GetValue(), "Ken 日本!");

    // A composition cancelled (Escape) leaves the field as it was.
    s_composition.edit("か", 1, 0);
    EXPECT_EQ(field->GetValue(), "Ken 日本!か");
    s_composition.edit("", 0, 0);
    EXPECT_EQ(field->GetValue(), "Ken 日本!");

    field->Blur();
    context->Update();
    EXPECT_EQ(s_composition.active(), nullptr);
    s_composition.edit("x", 1, 0); // nothing focused: ignored
    EXPECT_EQ(field->GetValue(), "Ken 日本!");
    Rml::RemoveContext("ime_test");
    EXPECT_TRUE(s_system.problems.empty()) << s_system.problems.front();
}

} // namespace

// Caveat (KD's handwriting font) swaps in other shapes of a letter by what is round it (contextual alternates), so
// drawing a line can meet glyphs that measuring never added to the font texture. They must still be drawn (KD
// 2026-12-06: "Good l  k!"), each once, and the lines already in the element's mesh list must stay as they were
// (one list holds all of an element's lines; ENGINE review of 63de0efe5).
TEST_F(ShapedText, GlyphsFirstMetWhileDrawingAreDrawnOnceEach) {
    const fs::path caveat = fs::path(KHY_SOURCE_DIR) / "games/kreative_destruction/ui/fonts/Caveat-Regular.ttf";
    if (!fs::exists(caveat)) GTEST_SKIP() << "no Caveat font";
    ASSERT_TRUE(Rml::LoadFontFace(caveat.string()));
    // A size nothing has drawn at: its texture starts empty, and this string is never measured first.
    const Rml::FontFaceHandle face = s_engine->GetFontFaceHandle("caveat", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, 37);
    ASSERT_NE(face, 0u);
    const Rml::FontEffectsHandle effects = s_engine->PrepareFontEffects(face, {});
    const Rml::String language = "en";
    const Rml::TextShapingContext ctx{ language, Rml::Style::Direction::Auto, Rml::Style::FontKerning::Auto, 0.f };
    auto quads = [](const Rml::TexturedMeshList& meshes) {
        size_t n = 0;
        for (const Rml::TexturedMesh& m : meshes) {
            EXPECT_EQ(m.mesh.vertices.size() % 4, 0u);
            EXPECT_EQ(m.mesh.indices.size(), m.mesh.vertices.size() / 4 * 6);
            n += m.mesh.vertices.size() / 4;
        }
        return n;
    };
    const std::string line = "Good luck!"; // one quad per character (the space's is empty): 10
    Rml::TexturedMeshList meshes;
    s_engine->GenerateString(*s_render, face, effects, line, { 0, 0 }, Rml::ColourbPremultiplied(255, 255, 255, 255), 1.f, ctx, meshes);
    EXPECT_EQ(quads(meshes), 10u) << "a glyph first met while drawing was left out, or drawn twice";
    // The second line of the same element: the first line's quads stay, the second adds its own 10.
    s_engine->GenerateString(*s_render, face, effects, line, { 0, 40 }, Rml::ColourbPremultiplied(255, 255, 255, 255), 1.f, ctx, meshes);
    EXPECT_EQ(quads(meshes), 20u);
    // A third line with letters this size has not drawn yet (it redraws itself): the first two lines' 20 stay, it adds its 8.
    s_engine->GenerateString(*s_render, face, effects, "New guy.", { 0, 80 }, Rml::ColourbPremultiplied(255, 255, 255, 255), 1.f, ctx, meshes);
    EXPECT_EQ(quads(meshes), 28u);
}
