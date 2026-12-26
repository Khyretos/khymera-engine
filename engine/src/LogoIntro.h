#pragma once

#include "khy/Pipeline.h"
#include "khy/Texture.h"
#include "khy/rhi/CommandList.h"

#include "khy/LoadingTips.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <glm/glm.hpp>
#include <memory>

namespace khy {

class Application;

// The engine's startup intro, from the Khymera brand kit's loading screen
// (docs/BRANDING.md): on Black Quimera the stripes slide in, the Khymera logo
// fades in and settles, then "Fuse your ideas" appears under it and "A product
// of" Kreative Kompas's own logo near the bottom. About 4.5 seconds; any key, click or touch skips
// it. Application::run() plays it before any module's init(), so the last
// frame stays on screen while the game loads, with an orange progress bar.
//
// Turn it off per game with Application::setIntroEnabled(false), or for
// one run with KHY_SKIP_INTRO=1 (benchmarks, automated screenshots).
class LogoIntro {
public:
    explicit LogoIntro(Application& app);
    ~LogoIntro();

    LogoIntro(const LogoIntro&) = delete;
    LogoIntro& operator=(const LogoIntro&) = delete;

    static constexpr float kDuration = 4.5f;
    // Everything moves before this (the maker's signature is in by 2.4 s); after it the picture holds still, so the
    // game loads behind it (Application::playIntro).
    static constexpr float kAnimated = 2.4f;

    // Where the logo goes (G423), in screen heights from the top: its centre, the motto's foot under it, and the top of
    // the load screen's step line over the bar. The logo and the motto go up as far as it takes to keep the motto two
    // and a half step lines above the step line; the same with or without the bar, so nothing moves when a load starts.
    struct Layout {
        float logoCentre = 0.0f;
        float mottoFoot = 0.0f;
        float stepTop = 0.0f;
    };
    static Layout layout(float logoWidth, float logoHeight, float textScale);

    // Advances the animation; false once it has finished.
    bool update(float dt);
    void skip() { m_time = kDuration; }
    float time() const { return m_time; }
    // Jump to a point in the animation (screenshots, tests).
    void setTime(float t) { m_time = t; }

    // The load screen (task 217): the finished picture with a progress bar
    // under it, filled to `fraction`; `clock` keeps the light on the bar
    // moving. Below 0: no bar (the intro itself).
    void setLoadBar(float fraction, float clock) { m_bar = fraction; m_barClock = clock; }
    // 0 to 1: how far the whole picture has faded to black (the end after a quick load, Application::holdIntro).
    void setFadeOut(float amount) { m_fadeOut = amount; }
    // 0 to 1, or below 0 for off: draws only a black veil this opaque, the game showing through it (the start cover's
    // last part: the logo has faded to black and the game's first picture comes up out of it).
    void setReveal(float veil) { m_reveal = veil; }
    // The lines with the bar (khy/LoadingTips.h): what the start is doing over the bar's left end, how far over its right
    // end, and a tip at the bottom. Drawn in the next render(); a line is made into a picture again only when its words change.
    // The tips take turns by the wall clock from the first call (the load screen is drawn only when a module says
    // how far it is, so its own clock runs slow).
    void setLoadText(const std::string& step, const std::string& percent, const LoadingTips& tips);

    // Draws the whole screen (backdrop, logo, lines) inside the overlay pass (Renderer::beginOverlayPass first).
    void render(rhi::CommandList& list); // through the RHI (docs/plans/rhi.md R1i)

    // Where the first font starts in a font file's bytes; -1 when they are no font (its tables would be read from before the file).
    static int fontStart(const std::vector<unsigned char>& font);

private:
    // One picture on the screen: a logo or a line of text, with its binding.
    struct Art {
        std::unique_ptr<Texture> texture;
        rhi::BindGroup set{};
        glm::vec2 size{0.0f}; // pixels (the picture as given, without the clear border makeArt adds)
        float border = 0.0f;  // the transparent pixels makeArt put round it, on each side
        float capHeight = 0.0f; // a line of text: its capitals' height in those pixels
    };

    void makeArt(Art& art, const unsigned char* rgba, int width, int height);
    // A picture built into the engine (PNG bytes), drawn as it is; `what` names it in the log.
    void loadPicture(Art& art, const unsigned char* png, std::size_t size, const char* what);
    // A line of text in capitals, letter spaced, rasterized once from a font file with stb_truetype (white; alpha =
    // coverage).
    void makeLine(Art& art, const char* fontPath, const char* text, float pixelHeight, float tracking, bool capitals = true);
    // A line whose words change (the load screen's step and tip): a few pictures taking turns, so the one a frame
    // still in flight reads is never the one remade.
    struct LiveLine {
        static constexpr int kSlots = 4;
        Art slots[kSlots];
        std::string words[kSlots];
        int current = -1;
    };
    void updateLine(LiveLine& line, const std::string& words, float pixelHeight);
    void releaseArt(Art& art);
    // Draws `art` centred on x 0, its middle at screen height `centre` (0 top .. 1 bottom), `height` screen heights tall.
    // `x`: where on the screen across (NDC, 0 the middle); `align` -1 puts the picture's left end there, 1 its right end, 0 its middle.
    void draw(rhi::CommandList& list, const Art& art, float centre, float height, const glm::vec4& tint, float x = 0.0f, float align = 0.0f);

    Application& m_app;
    std::unique_ptr<Pipeline> m_backdrop, m_overlay, m_picture;
    Art m_logo, m_tagline, m_maker;
    float m_time = 0.0f;
    float m_bar = -1.0f, m_barClock = 0.0f;
    float m_fadeOut = 0.0f;
    float m_reveal = -1.0f;
    std::string m_stepWant, m_percentWant, m_tipWant;
    std::optional<std::chrono::steady_clock::time_point> m_textSince;
    LiveLine m_step, m_percent, m_tip;
};

} // namespace khy
