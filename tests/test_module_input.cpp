// How a module hears the player (Module::deliverInput, which Application's event loop calls for every module): a click and a key
// reach both the raw hook (UiModule used to depend on it alone: 35cc4038 dropped the call and the menus went dead) and onInput.
#include "kke/Module.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include "kke/InputEvent.h"

namespace {

struct Recorder : kke::Module {
    const char* name() const override { return "Recorder"; }
    void onRawEvent(const SDL_Event& e) override { raw.push_back(e.type); }
    void onInput(const kke::InputEvent& e) override { input.push_back(e.type); }
    std::vector<uint32_t> raw;
    std::vector<kke::EventType> input;
};

void deliver(Recorder& r, const SDL_Event& e) {
    kke::InputEvent in;
    const bool mapped = kke::toInputEvent(e, in);
    r.deliverInput(e, mapped ? &in : nullptr);
}

} // namespace

TEST(ModuleInput, ClickAndKeyReachTheRawHookAndOnInput) {
    Recorder r;
    SDL_Event click;
    SDL_zero(click);
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.down = true;
    click.button.x = 10;
    click.button.y = 20;
    deliver(r, click);
    SDL_Event key;
    SDL_zero(key);
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_SPACE;
    key.key.down = true;
    deliver(r, key);
    ASSERT_EQ(r.raw.size(), 2u);
    EXPECT_EQ(r.raw[0], uint32_t(SDL_EVENT_MOUSE_BUTTON_DOWN));
    EXPECT_EQ(r.raw[1], uint32_t(SDL_EVENT_KEY_DOWN));
    ASSERT_EQ(r.input.size(), 2u);
    EXPECT_EQ(r.input[0], kke::EventType::MouseDown);
    EXPECT_EQ(r.input[1], kke::EventType::KeyDown);
}

TEST(ModuleInput, AnEventWithoutAnInputFormStillReachesTheRawHook) {
    Recorder r;
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_WINDOW_EXPOSED;
    deliver(r, e);
    EXPECT_EQ(r.raw.size(), 1u);
    EXPECT_TRUE(r.input.empty());
}
