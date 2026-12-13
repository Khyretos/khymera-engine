// khy::InputDevices::rescanPads (G680): a pad SDL lists whose "added" event never reached the game is opened by the next poll.
#include "khy/InputDevices.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

TEST(InputDevicesRescan, APadWhoseAddedEventWasMissedIsOpenedByPoll) {
    khy::InputDevices d;
    d.init();
    khy::InputDevices::finishEarly();
    d.poll(); // the pads that were there at start
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = 6;
    desc.nbuttons = 15;
    desc.name = "pad with a missed event";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    ASSERT_NE(id, 0u) << SDL_GetError();
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_EVENT_JOYSTICK_ADDED, SDL_EVENT_JOYSTICK_ADDED); // the event never reaches InputDevices::handleEvent
    SDL_FlushEvents(SDL_EVENT_GAMEPAD_ADDED, SDL_EVENT_GAMEPAD_ADDED);
    auto connected = [&] {
        for (const khy::InputDevices::Device& dev : d.devices())
            if (dev.connected && dev.sdlId == id) return true;
        return false;
    };
    EXPECT_FALSE(connected());
    SDL_Delay(1100); // the rescan runs once a second
    d.poll();
    EXPECT_TRUE(connected()) << "listed by SDL, opened by the rescan";
    SDL_DetachVirtualJoystick(id);
    d.shutdown();
}
