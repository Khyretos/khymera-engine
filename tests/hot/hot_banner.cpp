// A hot module you can see (the 74b pictures, docs/HOT_RELOAD.md): a small window with the build's words and colour
// and a clock that keeps running across a reload. Built twice: KHY_HOT_BUILD 1 and 2.
#include "khy/Gui.h"
#include "khy/HotModule.h"

#include <nlohmann/json.hpp>

namespace {

class HotBanner : public khy::Module, public khy::HotReloadable {
public:
    const char* name() const override { return "HotBanner"; }
    void update(const khy::UpdateContext& c) override { m_seconds += c.dt; }
    void renderUi() override {
#if KHY_HOT_BUILD == 1
        const char* words = "Build 1: edit hot_banner.cpp and rebuild";
        const khy::gui::Vec4 colour(1.0f, 0.75f, 0.3f, 1.0f);
#else
        const char* words = "Build 2: reloaded while the game ran";
        const khy::gui::Vec4 colour(0.4f, 1.0f, 0.6f, 1.0f);
#endif
        khy::gui::setNextWindowPos(khy::gui::mainViewport()->center(), 0, khy::gui::Vec2(0.5f, 0.5f)); // the middle of the window
        khy::gui::begin("Hot module", nullptr, khy::gui::WindowFlags::AlwaysAutoResize);
        khy::gui::textColored(colour, "%s", words);
        khy::gui::text("Running for %.1f s (kept across reloads)", double(m_seconds));
        khy::gui::end();
    }
    nlohmann::json hotSave() const override { return { { "seconds", m_seconds } }; }
    void hotLoad(const nlohmann::json& state) override { m_seconds = state.value("seconds", 0.0f); }

private:
    float m_seconds = 0.0f;
};

} // namespace

KHY_HOT_MODULE(HotBanner)
