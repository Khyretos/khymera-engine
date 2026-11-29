// Things the player can use and which one has the focus (khy/Interactables.h, task 208).
#include "khy/Interactables.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>

namespace {

khy::Interactable thing(const glm::vec3& at, const std::vector<std::string>& labels, glm::vec3 half = glm::vec3(0.2f)) {
    khy::Interactable t;
    t.owner = "test";
    t.world = glm::translate(glm::mat4(1.0f), at);
    t.half = half;
    for (const std::string& l : labels) {
        khy::InteractAction a;
        a.id = l;
        a.label = l;
        t.actions.push_back(a);
    }
    return t;
}

khy::Interactables::Player at(const glm::vec3& feet, const glm::vec3& facing = { 0, 0, -1 }) {
    khy::Interactables::Player p;
    p.feet = feet;
    p.facing = facing;
    return p;
}

TEST(Interactables, NearestInFrontWins) {
    khy::Interactables list;
    const int ahead = list.add(thing({ 0, 0.2f, -1.2f }, { "Pick up" }));
    const int behind = list.add(thing({ 0, 0.2f, 1.0f }, { "Pick up" }));
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 })), ahead);  // the nearer one is behind you
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 }, { 0, 0, 1 })), behind);
    EXPECT_EQ(list.updateFocus(at({ 10, 0, 0 })), 0);     // nothing in reach
    EXPECT_EQ(list.updateFocus(at({ 0, 4.0f, -1.2f })), 0); // far above it
}

TEST(Interactables, ReachIsToTheBoxNotItsMiddle) {
    khy::Interactables list;
    // A car 4 m long: its side is in reach though its middle is 2.3 m away.
    khy::Interactable car = thing({ 2.3f, 0.5f, 0 }, { "Drive" }, { 1.0f, 0.5f, 2.0f });
    car.reach = 1.5f;
    const int id = list.add(car);
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 }, { 1, 0, 0 })), id);
}

TEST(Interactables, DisabledHasNoFocusAndPriorityWins) {
    khy::Interactables list;
    const int crate = list.add(thing({ 0, 0.2f, -0.8f }, { "Pick up" }));
    khy::Interactable button = thing({ 0, 0.2f, -1.6f }, { "Start" });
    button.priority = 1;
    const int b = list.add(button);
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 })), b);
    list.find(b)->enabled = false;
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 })), crate);
    list.find(crate)->actions[0].enabled = false; // no action left to do
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 })), 0);
}

TEST(Interactables, FocusDoesNotFlickerBetweenTwo) {
    khy::Interactables list;
    const int a = list.add(thing({ -0.3f, 0.2f, -1.0f }, { "A" }));
    const int b = list.add(thing({ 0.3f, 0.2f, -1.0f }, { "B" }));
    EXPECT_EQ(list.updateFocus(at({ -0.05f, 0, 0 })), a);
    EXPECT_EQ(list.updateFocus(at({ 0.05f, 0, 0 })), a);  // b is a little nearer now: a keeps it
    EXPECT_EQ(list.updateFocus(at({ 0.6f, 0, 0 })), b);   // clearly nearer: it moves
}

TEST(Interactables, ListScrollsOverEnabledActionsAndWraps) {
    khy::Interactables list;
    khy::Interactable chair = thing({ 0, 0.4f, -1.0f }, { "Sit", "Pick up", "Kick" });
    chair.actions[1].enabled = false;
    list.add(chair);
    list.updateFocus(at({ 0, 0, 0 }));
    ASSERT_NE(list.chosen(), nullptr);
    EXPECT_EQ(list.chosen()->id, "Sit");
    list.scroll(1);
    EXPECT_EQ(list.chosen()->id, "Kick"); // the disabled one is skipped
    list.scroll(1);
    EXPECT_EQ(list.chosen()->id, "Sit");  // wraps
    list.scroll(-1);
    EXPECT_EQ(list.chosen()->id, "Kick");
}

TEST(Interactables, OffersKeepTheirIdAndAgeOut) {
    khy::Interactables list;
    khy::Interactable item = thing({ 0, 0.2f, -1.0f }, { "Pick up" });
    const int id = list.offer("item", item);
    EXPECT_EQ(list.updateFocus(at({ 0, 0, 0 })), id);
    list.age();
    EXPECT_EQ(list.offer("item", item), id); // offered again: the same thing
    list.age(); // kept one frame without a new offer (whichever module runs first) ...
    EXPECT_EQ(list.offers().size(), 1u);
    list.age(); // ... then it goes
    EXPECT_EQ(list.offers().size(), 0u);
    EXPECT_EQ(list.focus(), 0);
}

TEST(Interactables, ActionsFromTags) {
    const auto a = khy::actionsForTags({ "pickup", "sittable", "garbage", "breakable" });
    ASSERT_EQ(a.size(), 2u); // Sit first, one Pick up, no verb for breakable
    EXPECT_EQ(a[0].id, "sit");
    EXPECT_EQ(a[1].id, "pickup");
    EXPECT_EQ(khy::actionText(a[0], "chair"), "Sit on the chair");
    EXPECT_EQ(khy::actionText(a[1], "chair"), "Pick up the chair");
    khy::InteractAction light{ "light", "Light the brazier", "interact", true };
    EXPECT_EQ(khy::actionText(light, "brazier"), "Light the brazier");
}

TEST(Interactables, OutlineHullGoesRoundTheBox) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0, 0, 5), glm::vec3(0), glm::vec3(0, 1, 0));
    glm::mat4 proj = glm::perspective(glm::radians(45.0f), 1.0f, 0.1f, 100.0f);
    proj[1][1] *= -1.0f;
    const auto hull = khy::outlineHull(proj * view, { 1000, 1000 }, glm::mat4(1.0f), glm::vec3(0), glm::vec3(0.5f));
    // Seen straight on, a cube's outline is its nearer face's square, ...
    ASSERT_EQ(hull.size(), 4u);
    for (const glm::vec2& p : hull) {
        EXPECT_NEAR(std::abs(p.x - 500.0f), std::abs(p.y - 500.0f), 0.5f);
        EXPECT_GT(std::abs(p.x - 500.0f), 50.0f);
    }
    // ... nothing when the box is behind the camera.
    EXPECT_TRUE(khy::outlineHull(proj * view, { 1000, 1000 }, glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 10)), glm::vec3(0), glm::vec3(0.5f)).empty());
}

} // namespace
