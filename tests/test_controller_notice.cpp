// The "controller connected" card (khy/ControllerNotice.h, Kees 2026-12-21): what it says about each kind of
// controller, and when a card comes.
#include "khy/ControllerNotice.h"

#include <gtest/gtest.h>

namespace {

using Dev = khy::InputDevices::Device;
using Kind = khy::InputDevices::Kind;

Dev pad(uint32_t ref, int padType, uint16_t vendor, uint16_t product, const char* name) {
    Dev d;
    d.ref = ref;
    d.kind = Kind::Gamepad;
    d.connected = true;
    d.padType = padType;
    d.vendor = vendor;
    d.product = product;
    d.name = name;
    return d;
}

Dev stick(uint32_t ref, const char* typeName, const char* name) {
    Dev d = pad(ref, 0, 0x044f, 0xb696, name);
    d.kind = Kind::Joystick;
    d.typeName = typeName;
    return d;
}

} // namespace

TEST(ControllerNotice, NamesEveryKindOfController) {
    EXPECT_EQ(khy::controllerFamily(pad(1, 6, 0x054c, 0x0ce6, "DualSense")), "playstation");
    EXPECT_EQ(khy::controllerFamily(pad(1, 3, 0x045e, 0x0b12, "Xbox Series")), "xbox");
    EXPECT_EQ(khy::controllerFamily(pad(1, 1, 0x28de, 0x1205, "Steam Deck")), "steamdeck");
    EXPECT_EQ(khy::controllerFamily(pad(1, 1, 0x1234, 0x5678, "Cheap pad")), "pad") << "an unknown pad is no brand";
    EXPECT_EQ(khy::controllerFamily(stick(1, "wheel", "G29")), "wheel");
    EXPECT_EQ(khy::controllerFamily(stick(1, "flight stick", "T.16000M")), "flightstick");
    EXPECT_EQ(khy::controllerFamily(stick(1, "joystick", "Button box")), "joystick");

    const khy::ControllerCard ps = khy::controllerCard(pad(1, 6, 0x054c, 0x0ce6, "DualSense Wireless Controller"), 2);
    EXPECT_EQ(ps.title, "PlayStation controller");
    EXPECT_EQ(ps.name, "DualSense Wireless Controller");
    EXPECT_EQ(ps.id, "Controller 2 \xC2\xB7 054C:0CE6");
    EXPECT_FALSE(ps.icon.empty()) << "a known brand has its picture";
    const khy::ControllerCard wheel = khy::controllerCard(stick(2, "wheel", "G29"), 1);
    EXPECT_EQ(wheel.title, "Racing wheel");
    EXPECT_TRUE(wheel.icon.empty()) << "no picture: the card draws a plain wheel";
    // G1001 r2: Kenney's CC0 pictures; an unknown pad gets the plain pad, never a brand
    EXPECT_EQ(khy::controllerCard(pad(1, 1, 0x1234, 0x5678, "Cheap pad"), 1).icon, "/assets/prompts/kenney/devices/pad.png");
    EXPECT_EQ(ps.icon, "/assets/prompts/kenney/devices/ps5.png");
    EXPECT_EQ(khy::controllerCard(pad(1, 5, 0x054c, 0x09cc, "DualShock 4"), 1).icon, "/assets/prompts/kenney/devices/ps4.png");
    EXPECT_EQ(khy::controllerCard(stick(3, "flight stick", "T.16000M"), 1).icon, "/assets/prompts/kenney/devices/joystick.png");
    const khy::ControllerCard arcade = khy::controllerCard(stick(4, "arcade stick", "Fight stick"), 1);
    EXPECT_EQ(arcade.title, "Arcade stick");
    EXPECT_EQ(arcade.icon, "/assets/prompts/kenney/devices/joystick_arcade.png");
    const khy::ControllerCard puck = khy::controllerCard(pad(4, 12, 0x28de, 0x1304, "Steam Controller"), 1);
    EXPECT_EQ(puck.title, "Steam Controller") << "the 2026 Steam Controller through its Puck";
    EXPECT_EQ(puck.icon, "/assets/prompts/kenney/devices/steam_controller_2026.png");
}

TEST(ControllerNotice, TellsTwinsApart) {
    Dev a = stick(7, "flight stick", "T.16000M");
    a.duplicateIndex = 1;
    a.duplicateCount = 4;
    EXPECT_EQ(khy::controllerCard(a, 3).id, "Controller 3 \xC2\xB7 044F:B696 \xC2\xB7 #2 of 4");
}

TEST(ControllerNotice, ACardWhenOneComesAndGoesNotAtStart) {
    khy::ControllerNotice n;
    std::vector<Dev> devs = { pad(1, 3, 0x045e, 0x0b12, "Xbox") };
    n.update(devs, 0.0);
    EXPECT_EQ(n.current(0.0), nullptr) << "what is in at the start gets no card";

    devs.push_back(stick(2, "wheel", "G29"));
    n.update(devs, 1.0);
    float shown = -1.0f;
    const khy::ControllerCard* c = n.current(1.0, &shown);
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->title, "Racing wheel");
    EXPECT_TRUE(c->connected);
    EXPECT_EQ(c->id, "Controller 2 \xC2\xB7 044F:B696");
    EXPECT_FLOAT_EQ(shown, 0.0f) << "it slides in";
    n.current(2.0, &shown);
    EXPECT_FLOAT_EQ(shown, 1.0f);
    EXPECT_EQ(n.current(1.0 + double(n.options.seconds) + 0.01), nullptr) << "and goes after its time";

    devs[0].connected = false;
    n.update(devs, 10.0);
    c = n.current(10.0);
    ASSERT_NE(c, nullptr);
    EXPECT_FALSE(c->connected);
    EXPECT_EQ(c->title, "Xbox controller disconnected");
    EXPECT_EQ(c->icon, khy::defaultControllerIcon("gone"));
}

TEST(ControllerNotice, QueuesSeveralAndIgnoresTestPadsAndKeyboards) {
    khy::ControllerNotice n;
    n.update({}, 0.0);
    std::vector<Dev> devs = { pad(1, 6, 0x054c, 0x0ce6, "DualSense"), pad(2, 3, 0x045e, 0x0b12, "Xbox") };
    Dev virt = pad(3, 1, 0, 0, "Virtual");
    virt.isVirtual = true;
    devs.push_back(virt);
    Dev kb;
    kb.ref = 4;
    kb.kind = Kind::Keyboard;
    kb.connected = true;
    devs.push_back(kb);
    n.update(devs, 1.0);
    ASSERT_NE(n.current(1.0), nullptr);
    EXPECT_EQ(n.current(1.0)->family, "playstation");
    EXPECT_EQ(n.waiting(), 1u) << "the Xbox pad waits its turn; the test pad and the keyboard get none";
    ASSERT_NE(n.current(1.0 + double(n.options.seconds) + 0.01), nullptr);
    EXPECT_EQ(n.current(1.0 + double(n.options.seconds) + 0.01)->family, "xbox");
}

TEST(ControllerNotice, OffShowsNothingAndOwnPicturesWin) {
    khy::ControllerNotice n;
    n.options.enabled = false;
    n.update({}, 0.0);
    n.update({ pad(1, 6, 0x054c, 0x0ce6, "DualSense") }, 1.0);
    EXPECT_EQ(n.current(1.0), nullptr);

    khy::ControllerNotice own;
    own.icons["wheel"] = "my_game/wheel.png";
    own.update({}, 0.0);
    own.update({ stick(2, "wheel", "G29") }, 1.0);
    ASSERT_NE(own.current(1.0), nullptr);
    EXPECT_EQ(own.current(1.0)->icon, "my_game/wheel.png");
}

TEST(ControllerNotice, AtStartCardsForWhatIsIn) {
    khy::ControllerNotice n;
    n.options.atStart = true;
    n.update({ stick(2, "flight stick", "T.16000M") }, 0.0);
    ASSERT_NE(n.current(0.0), nullptr);
    EXPECT_EQ(n.current(0.0)->title, "Flight stick");
}
