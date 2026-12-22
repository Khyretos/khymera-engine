#include "LogoIntro.h"
#include "khy/Application.h"
#include "khy/Branding.h"
#include "khy/Log.h"
#include "khy/rhi/Device.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>
// The implementation is in engine/third_party_impl/stb_image.cpp.
#include <stb_image.h>

namespace khy {

// assets/branding/generated/splash-logo.png, embedded by engine/CMakeLists.txt.
extern const unsigned char kSplashLogoPng[];
extern const std::size_t kSplashLogoPngSize;
extern const unsigned char kKompasSignaturePng[];
extern const std::size_t kKompasSignaturePngSize;

namespace {

struct BackdropPush {
    glm::vec4 params; // x time, y aspect, z stripes in (or fade / bar alpha), w unused
    glm::vec4 mode;   // x: 0 backdrop, 1 fade from black, 2 load bar (y: filled to)
};

struct ArtPush {
    glm::vec4 rect; // NDC x0, y0, x1, y1
    glm::vec4 tint; // sRGB colour and alpha
};

float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
float progress(float t, float start, float length) { return clamp01((t - start) / length); }
float easeOutCubic(float x) { return 1.0f - std::pow(1.0f - x, 3.0f); }

bool readFile(const char* path, std::vector<unsigned char>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}

// The loading screen's layout, in screen heights (the kit's 1920x1080 picture): the logo's art, without the clear
// margin tools/branding/make_icons.py puts round it, is 0.511 wide and centred at 0.46 from the top. The lines keep
// the brand manual's clear space (twice the "GAME ENGINE" bar's height) below it.
constexpr float kLogoWidth = 0.511f;
constexpr float kLogoCentre = 0.46f;
constexpr float kArtWidthPx = 1024.0f, kMarginPx = 32.0f;
constexpr float kClearSpace = 74.0f / 552.0f; // of the logo's width
constexpr float kTaglineCap = 0.030f; // capital height
constexpr float kSignature = 0.0895f; // the maker's signature picture's height (0.085 for the art, plus its 4 px clear border)
// The brand's heading face (docs/BRANDING.md), next to every program (engine/CMakeLists.txt).
constexpr const char* kHeadingFont = "assets/fonts/SairaCondensed-BlackItalic.ttf";
// The load screen's step and tip (every program copies Noto Sans next to it).
constexpr const char* kTextFont = "assets/fonts/NotoSans-Regular.ttf";
constexpr float kStepCap = 0.011f; // the step's and the percentage's capital height, just over the bar (between it and the motto)
constexpr float kStepRow = 0.823f; // the step line's centre, just over the bar (logo_backdrop.frag: 0.8417)
constexpr float kTipCap = 0.013f;  // the tip's, at the bottom under the maker's signature

} // namespace

LogoIntro::LogoIntro(Application& app) : m_app(app) {
    // Drawn in the overlay pass, at the screen's own size: in the scene pass it was drawn at the render scale and
    // stretched up after, a soft logo whenever the scale is under 1 (Kees 2026-12-06 n89: "the Kreative Kompas text
    // is blurry"). Callers open that pass (Renderer::beginOverlayPass) before render().
    const rhi::RenderPassRef pass = app.overlayPass();
    const uint32_t stages = rhi::kVertex | rhi::kFragment;

    PipelineConfig backdrop;
    backdrop.useVertexInput = false;
    backdrop.cullMode = rhi::CullMode::None;
    backdrop.depthTestEnable = false;
    backdrop.depthWriteEnable = false;
    backdrop.pushConstantRange = { stages, 0, sizeof(BackdropPush) };
    // A UNORM target (a 10-bit swapchain) gets sRGB-encoded colour from the shaders: the logo exactly as the kit has it.
    backdrop.fragmentConstants = { app.renderer().outputEncodesSrgb() ? 0u : 1u };
    m_backdrop = std::make_unique<Pipeline>(app.gpu(), pass, "shaders/logo_backdrop.vert.spv", "shaders/logo_backdrop.frag.spv", backdrop);
    PipelineConfig overlay = backdrop;
    overlay.blendEnable = true;
    m_overlay = std::make_unique<Pipeline>(app.gpu(), pass, "shaders/logo_backdrop.vert.spv", "shaders/logo_backdrop.frag.spv", overlay);

    PipelineConfig picture = backdrop;
    picture.blendEnable = true;
    picture.premultipliedAlpha = true;
    picture.pushConstantRange = { stages, 0, sizeof(ArtPush) };
    picture.bindGroupLayouts = { &app.materialTextureLayout() };
    m_picture = std::make_unique<Pipeline>(app.gpu(), pass, "shaders/splash_art.vert.spv", "shaders/splash_art.frag.spv", picture);

    loadPicture(m_logo, kSplashLogoPng, kSplashLogoPngSize, "logo");
    makeLine(m_tagline, kHeadingFont, branding::kTagline, 110.0f, 0.08f);
    loadPicture(m_maker, kKompasSignaturePng, kKompasSignaturePngSize, "maker's signature");
}

LogoIntro::~LogoIntro() {
    // This can run while an exception unwinds (the window could not present): on a lost device
    // releasing may throw too, and a throw from a destructor there ends the program in a crash.
    try {
        for (Art* art : { &m_logo, &m_tagline, &m_maker })
            if (art->set) m_app.gpu().releaseBindGroup(art->set);
        for (LiveLine* line : { &m_step, &m_percent, &m_tip })
            for (Art& art : line->slots)
                if (art.set) m_app.gpu().releaseBindGroup(art.set);
    } catch (const std::exception& e) {
        log::get("Intro")->warn("could not release the logo's picture: {}", e.what());
    } catch (...) {
        log::get("Intro")->warn("could not release the logo's picture");
    }
}

void LogoIntro::makeArt(Art& art, const unsigned char* rgba, int width, int height) {
    // A clear border round the picture, and its colours premultiplied by alpha. Kreative Kompas's signature is cut tight
    // to its artwork: the texture wraps (Texture: REPEAT), so the filter at its bottom edge took the orange ring at the
    // top, under the violet one, and at its left the logo's right edge, a mark before "A product of" (Kees 2026-12-01).
    // Straight alpha also averaged the clear pixels' colour into the edges in the filter and the mips; premultiplied
    // averages only what is there (splash_art.frag takes it so).
    constexpr int kBorder = 16; // still a pixel at the mip the signature is drawn from (about a sixteenth)
    const int w = width + 2 * kBorder, h = height + 2 * kBorder;
    std::vector<unsigned char> padded(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const unsigned char* from = rgba + (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
            unsigned char* to = padded.data() + (static_cast<size_t>(y + kBorder) * static_cast<size_t>(w) + static_cast<size_t>(x + kBorder)) * 4;
            for (int c = 0; c < 3; ++c) to[c] = static_cast<unsigned char>((from[c] * from[3] + 127) / 255);
            to[3] = from[3];
        }
    art.size = { static_cast<float>(width), static_cast<float>(height) };
    art.border = static_cast<float>(kBorder);
    art.texture = std::make_unique<Texture>(m_app.gpu(), padded.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
    art.set = m_app.gpu().createBindGroup(m_app.materialTextureLayout());
    const rhi::BindingWrite write{ .binding = 0, .texture = art.texture->ref() };
    m_app.gpu().writeBindGroup(art.set, m_app.materialTextureLayout(), { &write, 1 });
}

void LogoIntro::loadPicture(Art& art, const unsigned char* png, std::size_t size, const char* what) {
    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(png, static_cast<int>(size), &width, &height, &channels, 4);
    if (!pixels) {
        log::get("Intro")->error("the {} built into the engine does not decode: {}", what, stbi_failure_reason());
        return;
    }
    makeArt(art, pixels, width, height);
    stbi_image_free(pixels);
}

int LogoIntro::fontStart(const std::vector<unsigned char>& font) { return font.size() < 12 ? -1 : stbtt_GetFontOffsetForIndex(font.data(), 0); }

void LogoIntro::makeLine(Art& art, const char* fontPath, const char* text, float pixelHeight, float tracking, bool capitals) {
    std::vector<unsigned char> font;
    if (!readFile(fontPath, font)) {
        log::get("Intro")->warn("'{}' not found next to the executable; the intro plays without its lines", fontPath);
        return;
    }
    stbtt_fontinfo info;
    const int start = fontStart(font);
    if (start < 0 || !stbtt_InitFont(&info, font.data(), start)) {
        log::get("Intro")->warn("'{}' is not a usable TrueType font; the intro plays without its lines", fontPath);
        return;
    }
    std::string caps = text;
    if (capitals)
        for (char& c : caps)
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    const float scale = stbtt_ScaleForPixelHeight(&info, pixelHeight);
    float advanceSum = 0.0f;
    for (const char* c = caps.c_str(); *c; ++c) {
        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, *c, &advance, &lsb);
        advanceSum += static_cast<float>(advance) * scale + tracking * pixelHeight;
        if (c[1]) advanceSum += static_cast<float>(stbtt_GetCodepointKernAdvance(&info, c[0], c[1])) * scale;
    }
    const int pad = static_cast<int>(pixelHeight * 0.2f); // room for italic letters leaning past their advance
    const int width = static_cast<int>(std::ceil(advanceSum - tracking * pixelHeight)) + 2 * pad;
    const int height = static_cast<int>(std::ceil(pixelHeight * (capitals ? 1.0f : 1.3f))) + 2 * pad; // room under the line for g, p, y
    std::vector<uint8_t> rgba(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
    for (size_t i = 0; i < rgba.size(); i += 4) rgba[i] = rgba[i + 1] = rgba[i + 2] = 255;

    // Capitals only: centre the cap height in the line box.
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBox(&info, 'H', &x0, &y0, &x1, &y1);
    art.capHeight = static_cast<float>(y1) * scale;
    const float baseline = (static_cast<float>(height) + art.capHeight) * 0.5f - (capitals ? 0.0f : pixelHeight * 0.1f);
    float x = static_cast<float>(pad);
    for (const char* c = caps.c_str(); *c; ++c) {
        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, *c, &advance, &lsb);
        int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
        stbtt_GetCodepointBitmapBox(&info, *c, scale, scale, &bx0, &by0, &bx1, &by1);
        const int gw = bx1 - bx0, gh = by1 - by0;
        if (gw > 0 && gh > 0) {
            std::vector<unsigned char> glyph(static_cast<size_t>(gw) * static_cast<size_t>(gh));
            stbtt_MakeCodepointBitmap(&info, glyph.data(), gw, gh, gw, scale, scale, *c);
            const int ox = static_cast<int>(std::lround(x)) + bx0, oy = static_cast<int>(std::lround(baseline)) + by0;
            for (int gy = 0; gy < gh; ++gy)
                for (int gx = 0; gx < gw; ++gx) {
                    const int px = ox + gx, py = oy + gy;
                    if (px < 0 || py < 0 || px >= width || py >= height) continue;
                    uint8_t& a = rgba[(static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)) * 4 + 3];
                    a = std::max(a, glyph[static_cast<size_t>(gy) * static_cast<size_t>(gw) + static_cast<size_t>(gx)]);
                }
        }
        x += static_cast<float>(advance) * scale + tracking * pixelHeight;
        if (c[1]) x += static_cast<float>(stbtt_GetCodepointKernAdvance(&info, c[0], c[1])) * scale;
    }
    makeArt(art, rgba.data(), width, height);
}

void LogoIntro::setLoadText(const std::string& step, const std::string& percent, const LoadingTips& tips) {
    const auto now = std::chrono::steady_clock::now(); // determinism: ok (the loading screen)
    if (!m_textSince) m_textSince = now;
    m_stepWant = step;
    m_percentWant = percent;
    m_tipWant = tips.at(std::chrono::duration<float>(now - *m_textSince).count());
}

void LogoIntro::releaseArt(Art& art) {
    if (art.set) m_app.gpu().releaseBindGroup(art.set);
    art = Art{};
}

void LogoIntro::updateLine(LiveLine& line, const std::string& words, float pixelHeight) {
    if (line.current >= 0 && line.words[line.current] == words) return;
    // The next slot: last used kSlots - 1 frames ago at the least (one new picture a drawn frame), past the frames in flight.
    const int next = (line.current + 1) % LiveLine::kSlots;
    releaseArt(line.slots[next]);
    line.words[next] = words;
    if (!words.empty()) makeLine(line.slots[next], kTextFont, words.c_str(), pixelHeight, 0.0f, false);
    line.current = next;
}

bool LogoIntro::update(float dt) {
    m_time = std::min(m_time + std::max(dt, 0.0f), kDuration);
    return m_time < kDuration;
}

LogoIntro::Layout LogoIntro::layout(float logoWidth, float logoHeight, float textScale) {
    const auto footAt = [&](float centre) { return centre + logoHeight * 0.5f + logoWidth * kClearSpace + kTaglineCap * textScale; };
    Layout l;
    l.stepTop = kStepRow - 0.5f * kStepCap * textScale;
    const float lift = std::max(0.0f, footAt(kLogoCentre) + 2.5f * kStepCap * textScale - l.stepTop);
    l.logoCentre = kLogoCentre - lift;
    l.mottoFoot = footAt(l.logoCentre);
    return l;
}

void LogoIntro::draw(rhi::CommandList& list, const Art& art, float centre, float height, const glm::vec4& tint, float x, float align) {
    if (!art.texture || tint.a <= 0.0f) return;
    const float aspect = m_app.renderer().aspectRatio();
    // The picture fills `height`; its clear border (makeArt) lies outside that.
    const float halfH = height * (art.size.y + 2.0f * art.border) / std::max(art.size.y, 1.0f);
    const float halfW = height * (art.size.x + 2.0f * art.border) / std::max(art.size.y, 1.0f) / std::max(aspect, 1e-3f); // NDC: 2 units = one screen height
    const float mid = centre * 2.0f - 1.0f;
    const float content = height * art.size.x / std::max(art.size.y, 1.0f) / std::max(aspect, 1e-3f); // half the picture's width, without the border
    const float cx = x - align * content;
    const ArtPush push{ { cx - halfW, mid - halfH, cx + halfW, mid + halfH }, tint };
    list.bindPipeline(*m_picture);
    list.bindGroups(*m_picture, 0, std::span<const rhi::BindGroup>(&art.set, 1));
    list.pushConstants(*m_picture, rhi::kVertex | rhi::kFragment, 0, sizeof(push), &push);
    list.draw(6, 1, 0, 0);
}

void LogoIntro::render(rhi::CommandList& list) {
    const float t = m_time;
    const float aspect = m_app.renderer().aspectRatio();
    const uint32_t stages = rhi::kVertex | rhi::kFragment;
    if (m_reveal >= 0.0f) { // only the black veil over the game (setReveal)
        if (m_reveal > 0.0f) {
            BackdropPush f{ { t, aspect, std::min(m_reveal, 1.0f), 0.0f }, { 1.0f, 0.0f, 0.0f, 0.0f } };
            list.bindPipeline(*m_overlay);
            list.pushConstants(*m_overlay, stages, 0, sizeof(f), &f);
            list.draw(3, 1, 0, 0);
        }
        return;
    }

    BackdropPush bg{ { t, aspect, easeOutCubic(progress(t, 0.1f, 1.1f)), 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
    list.bindPipeline(*m_backdrop);
    list.pushConstants(*m_backdrop, stages, 0, sizeof(bg), &bg);
    list.draw(3, 1, 0, 0);

    // The logo, never stretched or recoloured: it fades in and grows the last few percent, evenly. On a narrow screen
    // (a phone held upright) it takes four fifths of the width.
    const float logoWidth = std::min(kLogoWidth, 0.8f * aspect);
    const float logoHeight = m_logo.size.x > 0.0f ? logoWidth * (m_logo.size.y - 2.0f * kMarginPx) / kArtWidthPx : 0.0f;
    const float settle = 0.94f + 0.06f * easeOutCubic(progress(t, 0.35f, 1.4f));
    const float textScale = std::min(1.0f, aspect / 0.9f);
    const float logoCentre = layout(logoWidth, logoHeight, textScale).logoCentre; // (at 16:9 the motto touched the step line)
    if (m_logo.texture) {
        const float drawn = logoHeight * m_logo.size.y / (m_logo.size.y - 2.0f * kMarginPx); // with the clear margin
        draw(list, m_logo, logoCentre, drawn * settle, { 1.0f, 1.0f, 1.0f, easeOutCubic(progress(t, 0.35f, 0.8f)) });
    }

    // The motto under the logo, then who makes it near the bottom.
    const float below = logoCentre + logoHeight * 0.5f + logoWidth * kClearSpace;
    const float a = easeOutCubic(progress(t, 1.3f, 0.7f));
    // The whole picture's height that gives the capitals theirs.
    auto lineHeight = [textScale](const Art& art, float cap) { return art.capHeight > 0.0f ? cap * textScale * art.size.y / art.capHeight : 0.0f; };
    draw(list, m_tagline, below + kTaglineCap * textScale * 0.5f + 0.008f * (1.0f - a), lineHeight(m_tagline, kTaglineCap), { 1.0f, 1.0f, 1.0f, a });
    // Kreative Kompas's signature, in its own colours (never tinted).
    draw(list, m_maker, 0.905f, kSignature * textScale, { 1.0f, 1.0f, 1.0f, easeOutCubic(progress(t, 1.7f, 0.7f)) });

    // The load screen's lines: what it is doing over the bar's left end and how far over its right end (the bar is
    // at 0.8417, logo_backdrop.frag, min(0.2778, 0.42 aspect) screen heights to each side), and the tip at the bottom.
    if (m_bar >= 0.0f) {
        updateLine(m_step, m_stepWant, 40.0f);
        updateLine(m_percent, m_percentWant, 40.0f);
        updateLine(m_tip, m_tipWant, 40.0f);
        const float barEnd = std::min(0.2778f, 0.42f * aspect) * 2.0f / std::max(aspect, 1e-3f); // NDC
        const glm::vec4 white{ 1.0f, 1.0f, 1.0f, 0.9f }, grey{ 0.62f, 0.62f, 0.66f, 1.0f };
        if (m_step.current >= 0) draw(list, m_step.slots[m_step.current], kStepRow, lineHeight(m_step.slots[m_step.current], kStepCap), white, -barEnd, -1.0f);
        if (m_percent.current >= 0)
            draw(list, m_percent.slots[m_percent.current], kStepRow, lineHeight(m_percent.slots[m_percent.current], kStepCap), white, barEnd, 1.0f);
        if (m_tip.current >= 0) draw(list, m_tip.slots[m_tip.current], 0.968f, lineHeight(m_tip.slots[m_tip.current], kTipCap), grey);
    }
    // The load screen's bar.
    if (m_bar >= 0.0f) {
        BackdropPush b{ { m_barClock, aspect, 1.0f, 0.0f }, { 2.0f, std::clamp(m_bar, 0.0f, 1.0f), 0.0f, 0.0f } };
        list.bindPipeline(*m_overlay);
        list.pushConstants(*m_overlay, stages, 0, sizeof(b), &b);
        list.draw(3, 1, 0, 0);
    }

    // Fade in from black (and out to it after a quick load: setFadeOut).
    const float fade = std::max(1.0f - easeOutCubic(progress(t, 0.0f, 0.5f)), std::clamp(m_fadeOut, 0.0f, 1.0f));
    if (fade > 0.0f) {
        BackdropPush f{ { t, aspect, fade, 0.0f }, { 1.0f, 0.0f, 0.0f, 0.0f } };
        list.bindPipeline(*m_overlay);
        list.pushConstants(*m_overlay, stages, 0, sizeof(f), &f);
        list.draw(3, 1, 0, 0);
    }
}

} // namespace khy
