// A hot module you can see (the 74b pictures, docs/HOT_RELOAD.md): a small window with the build's words and colour
// and a clock that keeps running across a reload. Built twice: KKE_HOT_BUILD 1 and 2.
#include "kke/Gui.h"
#include "kke/HotModule.h"

#include <nlohmann/json.hpp>

namespace {

class HotBanner : public kke::Module, public kke::HotReloadable {
public:
    const char* name() const override { return "HotBanner"; }
    void update(const kke::UpdateContext& c) override { m_seconds += c.dt; }
    void renderUi() override {
#if KKE_HOT_BUILD == 1
        const char* words = "Build 1: edit hot_banner.cpp and rebuild";
        const kke::gui::Vec4 colour(1.0f, 0.75f, 0.3f, 1.0f);
#else
        const char* words = "Build 2: reloaded while the game ran";
        const kke::gui::Vec4 colour(0.4f, 1.0f, 0.6f, 1.0f);
#endif
        kke::gui::setNextWindowPos(kke::gui::mainViewport()->center(), 0, kke::gui::Vec2(0.5f, 0.5f)); // the middle of the window
        kke::gui::begin("Hot module", nullptr, kke::gui::WindowFlags::AlwaysAutoResize);
        kke::gui::textColored(colour, "%s", words);
        kke::gui::text("Running for %.1f s (kept across reloads)", double(m_seconds));
        kke::gui::end();
    }
    nlohmann::json hotSave() const override { return { { "seconds", m_seconds } }; }
    void hotLoad(const nlohmann::json& state) override { m_seconds = state.value("seconds", 0.0f); }

private:
    float m_seconds = 0.0f;
};

} // namespace

KKE_HOT_MODULE(HotBanner)
