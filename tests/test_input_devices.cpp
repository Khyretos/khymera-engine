#include "khy/InputDevices.h"

#include <gtest/gtest.h>
#include <SDL3/SDL.h>

using Identity = khy::InputDevices::Identity;

TEST(InputDevices, IdenticalSticksGetDistinctStableKeysByPort) {
    // HOSAS: same vendor/product/name, no serial; told apart by USB port.
    std::vector<Identity> ids = {
        { "VKB Gladiator NXT", "", "pci0000:00/0000:00:14.0/usb1/1-4/1-4:1.0", "/dev/input/event19", 0x231d, 0x0200 },
        { "Xbox Controller", "3033:abcd", "", "/dev/input/event5", 0x045e, 0x0b12 },
        { "VKB Gladiator NXT", "", "pci0000:00/0000:00:14.0/usb1/1-2/1-2:1.0", "/dev/input/event21", 0x231d, 0x0200 },
    };
    auto k = khy::InputDevices::keyDevices(ids);
    EXPECT_NE(k[0].stableKey, k[2].stableKey);
    EXPECT_NE(k[0].ref, k[2].ref);
    EXPECT_EQ(k[0].duplicateCount, 2);
    EXPECT_EQ(k[2].duplicateCount, 2);
    // Numbered by port: 1-2 is #1, 1-4 is #2, whatever order SDL listed them in.
    EXPECT_EQ(k[2].duplicateIndex, 0);
    EXPECT_EQ(k[0].duplicateIndex, 1);
    EXPECT_EQ(k[1].duplicateCount, 1);
    EXPECT_NE(k[1].stableKey.find("sn:3033:abcd"), std::string::npos);

    // Same devices, enumerated in another order after a reboot (eventN changed): same keys.
    std::vector<Identity> again = { ids[2], ids[1], ids[0] };
    again[0].path = "/dev/input/event3";
    again[2].path = "/dev/input/event4";
    auto k2 = khy::InputDevices::keyDevices(again);
    EXPECT_EQ(k2[0].stableKey, k[2].stableKey);
    EXPECT_EQ(k2[2].stableKey, k[0].stableKey);
    EXPECT_EQ(k2[0].duplicateIndex, 0);
}

TEST(InputDevices, TwinsWithNothingToTellThemApartStillGetUniqueKeys) {
    std::vector<Identity> ids = { { "Stick", "", "", "", 1, 2 }, { "Stick", "", "", "", 1, 2 } };
    auto k = khy::InputDevices::keyDevices(ids);
    EXPECT_NE(k[0].stableKey, k[1].stableKey);
    EXPECT_NE(k[0].ref, k[1].ref);
    EXPECT_NE(k[0].ref, 0u);
}

TEST(InputDevices, SerialOfZerosIsIgnored) {
    std::vector<Identity> ids = { { "Pad", "000000", "port-a", "", 1, 2 } };
    auto k = khy::InputDevices::keyDevices(ids);
    EXPECT_EQ(k[0].stableKey.find("sn:"), std::string::npos);
    EXPECT_NE(k[0].stableKey.find("port:port-a"), std::string::npos);
}

// The early start (OPTIMIZATION.md #50): SDL's pad subsystems come up on a
// worker, init() uses them, shutdown() closes them, and a later InputDevices
// starts them again by itself.
TEST(InputDevices, EarlyStartIsUsedOnceAndShutsDownCleanly) {
    khy::InputDevices::startEarly();
    khy::InputDevices::finishEarly();
    EXPECT_NE(SDL_WasInit(SDL_INIT_JOYSTICK), 0u);
    {
        khy::InputDevices d;
        d.init();
        EXPECT_NE(SDL_WasInit(SDL_INIT_GAMEPAD), 0u);
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = 6;
        desc.nbuttons = 15;
        desc.name = "early start test pad";
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
        ASSERT_NE(id, 0u) << SDL_GetError();
        int n = 0;
        SDL_JoystickID* ids = SDL_GetJoysticks(&n);
        bool found = false;
        for (int i = 0; i < n; ++i) found |= ids[i] == id;
        SDL_free(ids);
        EXPECT_TRUE(found);
        SDL_DetachVirtualJoystick(id);
        d.shutdown();
    }
    EXPECT_EQ(SDL_WasInit(SDL_INIT_JOYSTICK), 0u);
    khy::InputDevices again;
    again.init();
    EXPECT_NE(SDL_WasInit(SDL_INIT_JOYSTICK), 0u);
    again.shutdown();
    EXPECT_EQ(SDL_WasInit(SDL_INIT_JOYSTICK), 0u);
}

// init() doesn't wait for the early start: the pads join on the first poll()
// after it is done, and a shutdown before then still quits SDL's subsystems.
TEST(InputDevices, EarlyStartDoesNotHoldUpInit) {
    khy::InputDevices::startEarly();
    {
        khy::InputDevices d;
        d.init();
        khy::InputDevices::finishEarly(); // as a virtual pad's owner must
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = 6;
        desc.nbuttons = 15;
        desc.name = "late early pad";
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
        ASSERT_NE(id, 0u) << SDL_GetError();
        d.poll();
        bool found = false;
        for (const khy::InputDevices::Device& dev : d.devices()) found |= dev.connected && dev.sdlId == id;
        EXPECT_TRUE(found);
        SDL_DetachVirtualJoystick(id);
        d.shutdown();
    }
    EXPECT_EQ(SDL_WasInit(SDL_INIT_JOYSTICK), 0u);
    khy::InputDevices::startEarly();
    {
        khy::InputDevices d;
        d.init();
        d.shutdown(); // maybe still starting: waits, then quits
    }
    EXPECT_FALSE(khy::InputDevices::earlyPending());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_JOYSTICK), 0u);
}
