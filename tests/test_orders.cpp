#include "khy/OrderMenus.h"
#include "khy/Orders.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace {

float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

bool segmentsCross(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d) {
    auto orient = [](const glm::vec3& p, const glm::vec3& q, const glm::vec3& r) {
        return (q.x - p.x) * (r.z - p.z) - (q.z - p.z) * (r.x - p.x);
    };
    const float o1 = orient(a, b, c), o2 = orient(a, b, d), o3 = orient(c, d, a), o4 = orient(c, d, b);
    return o1 * o2 < 0.0f && o3 * o4 < 0.0f;
}

} // namespace

TEST(Orders, NamesRoundTripAndSynonyms) {
    for (khy::OrderKind k : { khy::OrderKind::Move, khy::OrderKind::Follow, khy::OrderKind::Stay, khy::OrderKind::Attack,
                              khy::OrderKind::FocusFire, khy::OrderKind::Fetch, khy::OrderKind::Drop, khy::OrderKind::Sit,
                              khy::OrderKind::Pet, khy::OrderKind::Regroup, khy::OrderKind::Free }) {
        EXPECT_EQ(khy::orderFromName(khy::orderName(k)), k) << khy::orderName(k);
        EXPECT_STRNE(khy::orderLabel(k), "");
    }
    EXPECT_EQ(khy::orderFromName("come"), khy::OrderKind::Follow);
    EXPECT_EQ(khy::orderFromName("hold"), khy::OrderKind::Stay);
    EXPECT_EQ(khy::orderFromName("banana"), khy::OrderKind::None);
    EXPECT_STREQ(khy::orderName(khy::OrderKind::None), "");
}

TEST(Orders, AGamesOwnOrdersGoByTheirName) {
    EXPECT_TRUE(khy::validOrderName("defend"));
    EXPECT_TRUE(khy::validOrderName("get_crates-2.b"));
    EXPECT_FALSE(khy::validOrderName(""));
    EXPECT_FALSE(khy::validOrderName("get crates"));
    EXPECT_FALSE(khy::validOrderName("2go"));
    EXPECT_FALSE(khy::validOrderName(std::string(65, 'a')));

    khy::OrderBoard board;
    std::vector<std::string> heard;
    board.listen({ [&](uint32_t u, const khy::UnitOrder& o) { heard.push_back(std::to_string(u) + " " + khy::orderNameOf(o)); },
                   [&](uint32_t u, const khy::UnitOrder& o, bool ok) { heard.push_back(std::to_string(u) + " " + khy::orderNameOf(o) + (ok ? " done" : " failed")); } });
    khy::Order o;
    o.kind = khy::OrderKind::Custom;
    o.units = { 4 };
    std::string why;
    EXPECT_EQ(board.issue(o, &why), 0u); // no name
    EXPECT_FALSE(why.empty());
    o.name = "defend";
    EXPECT_NE(board.issue(o), 0u); // no target or place needed
    ASSERT_NE(board.current(4), nullptr);
    EXPECT_EQ(board.currentKind(4), khy::OrderKind::Custom);
    EXPECT_EQ(khy::orderNameOf(*board.current(4)), "defend");
    o.name = "get_crates";
    o.queue = true;
    EXPECT_NE(board.issue(o), 0u);
    board.complete(4, true);
    EXPECT_EQ(khy::orderNameOf(*board.current(4)), "get_crates");
    const std::vector<std::string> want{ "4 defend", "4 defend done", "4 get_crates" };
    EXPECT_EQ(heard, want);
    // A built-in order's name stays its kind's, even with a name set by mistake.
    khy::Order sit;
    sit.kind = khy::OrderKind::Sit;
    sit.units = { 5 };
    sit.name = "lie";
    board.issue(sit);
    EXPECT_EQ(khy::orderNameOf(*board.current(5)), "sit");
}

TEST(OrderMenus, OrdersMenusAndTheirOwnWords) {
    const nlohmann::json doc = nlohmann::json::parse(R"({
        "// what": "a note",
        "orders": {
            "follow": { "word": "FOLLOW", "status": "follow you", "icon": "&#xEC87;", "picture": "POLYGON_Icons/SM_Icon_RunningMan_01" },
            "radar": { "word": "RADAR", "soon": true, "colour": "the game's own field" }
        },
        "menus": {
            "buddy": [ "follow", "radar", "dance" ],
            "drone": [ { "order": "follow", "word": "COME TO ME", "status": "come to you" } ]
        }
    })");
    khy::OrderMenus m;
    std::string why;
    ASSERT_TRUE(m.load(doc, &why)) << why;
    ASSERT_NE(m.info("follow"), nullptr);
    EXPECT_EQ(m.info("follow")->word, "FOLLOW");
    EXPECT_TRUE(m.info("radar")->soon);
    EXPECT_EQ(m.info("dance"), nullptr); // only in a menu
    const std::vector<khy::OrderInfo>* buddy = m.menu("buddy");
    ASSERT_NE(buddy, nullptr);
    ASSERT_EQ(buddy->size(), 3u);
    EXPECT_EQ((*buddy)[0].picture, "POLYGON_Icons/SM_Icon_RunningMan_01");
    EXPECT_EQ((*buddy)[2].order, "dance");
    EXPECT_EQ((*buddy)[2].word, "");
    const std::vector<khy::OrderInfo>* drone = m.menu("drone");
    ASSERT_NE(drone, nullptr);
    EXPECT_EQ((*drone)[0].word, "COME TO ME");
    EXPECT_EQ((*drone)[0].icon, "&#xEC87;"); // the rest from "orders"
    EXPECT_EQ(m.status("follow", "drone"), "come to you");
    EXPECT_EQ(m.status("follow", "buddy"), "follow you");
    EXPECT_EQ(m.status("follow"), "follow you");
    EXPECT_EQ(m.status("dance", "buddy"), "");
    EXPECT_EQ(m.menu("nope"), nullptr);
    EXPECT_EQ(m.menuNames(), (std::vector<std::string>{ "buddy", "drone" }));

    // A wrong file leaves what was read.
    for (const char* bad : { R"([1])", R"({"orders": {"get crates": {}}})", R"({"orders": {"a": {"word": 3}}})",
                             R"({"menus": {"buddy": [ {"word": "X"} ]}})", R"({"menus": {"buddy": "follow"}})", R"({"orders": {"a": {"soon": "yes"}}})" }) {
        EXPECT_FALSE(m.load(nlohmann::json::parse(bad), &why)) << bad;
        EXPECT_FALSE(why.empty()) << bad;
        EXPECT_NE(m.info("follow"), nullptr) << bad;
    }
    m.clear();
    EXPECT_EQ(m.info("follow"), nullptr);
}

TEST(Orders, YawMatchesCameraRig) {
    const glm::vec3 f0 = khy::yawForward(0.0f), f90 = khy::yawForward(90.0f);
    EXPECT_NEAR(f0.z, -1.0f, 1e-5f);
    EXPECT_NEAR(f90.x, 1.0f, 1e-5f);
    for (float yaw : { -170.0f, -45.0f, 0.0f, 30.0f, 120.0f })
        EXPECT_NEAR(khy::yawOf(khy::yawForward(yaw)), yaw, 1e-3f);
}

TEST(Orders, FormationsHaveTheRightCountAndSpacing) {
    for (khy::Formation f : { khy::Formation::Line, khy::Formation::Wedge, khy::Formation::Column, khy::Formation::Circle }) {
        for (int n : { 1, 2, 3, 5, 8 }) {
            const auto slots = khy::formationSlots(f, n, glm::vec3(10.0f, 2.0f, -4.0f), 35.0f, 1.5f);
            ASSERT_EQ(int(slots.size()), n) << khy::formationName(f);
            for (size_t i = 0; i < slots.size(); ++i) {
                EXPECT_FLOAT_EQ(slots[i].y, 2.0f);
                for (size_t j = i + 1; j < slots.size(); ++j)
                    EXPECT_GT(flatDistance(slots[i], slots[j]), 1.0f) << khy::formationName(f) << " n=" << n << " " << i << "," << j;
            }
        }
    }
    EXPECT_EQ(khy::formationFromName("file"), khy::Formation::Column);
    EXPECT_EQ(khy::formationFromName("???", khy::Formation::Line), khy::Formation::Line);
}

TEST(Orders, LineIsSideBySideAndWedgePointsForward) {
    // Facing -Z: a line runs along X, centre first.
    const auto line = khy::formationSlots(khy::Formation::Line, 3, glm::vec3(0.0f), 0.0f, 2.0f);
    EXPECT_NEAR(line[0].x, 0.0f, 1e-5f);
    EXPECT_NEAR(line[1].x, 2.0f, 1e-5f); // right first
    EXPECT_NEAR(line[2].x, -2.0f, 1e-5f);
    for (const auto& p : line) EXPECT_NEAR(p.z, 0.0f, 1e-5f);
    // The wedge's point is the order's point; the rest are behind it (+Z).
    const auto wedge = khy::formationSlots(khy::Formation::Wedge, 5, glm::vec3(0.0f), 0.0f, 2.0f);
    EXPECT_NEAR(glm::length(wedge[0]), 0.0f, 1e-5f);
    for (size_t i = 1; i < wedge.size(); ++i) EXPECT_GT(wedge[i].z, 0.5f);
}

TEST(Orders, SlotAssignmentIsOptimalAndPathsDontCross) {
    // Units in a row on the left, slots in a row on the right, reversed:
    // the greedy "nearest first" would cross; the optimum never does.
    std::vector<glm::vec3> units, slots;
    for (int i = 0; i < 6; ++i) {
        units.push_back(glm::vec3(0.0f, 0.0f, float(i) * 2.0f));
        slots.push_back(glm::vec3(10.0f, 0.0f, float(5 - i) * 2.0f + 1.0f));
    }
    const auto pick = khy::assignSlots(units, slots);
    ASSERT_EQ(pick.size(), units.size());
    std::set<int> used(pick.begin(), pick.end());
    EXPECT_EQ(used.size(), units.size());
    for (size_t i = 0; i < units.size(); ++i)
        for (size_t j = i + 1; j < units.size(); ++j)
            EXPECT_FALSE(segmentsCross(units[i], slots[size_t(pick[i])], units[j], slots[size_t(pick[j])])) << i << "," << j;
    // Every other permutation of a small case costs at least as much.
    std::vector<glm::vec3> u{ { 0, 0, 0 }, { 1, 0, 3 }, { 4, 0, 1 }, { -2, 0, 2 } };
    std::vector<glm::vec3> s{ { 3, 0, 3 }, { -1, 0, -1 }, { 0, 0, 4 }, { 2, 0, 0 } };
    const auto best = khy::assignSlots(u, s);
    auto total = [&](const std::vector<int>& p) {
        float t = 0.0f;
        for (size_t i = 0; i < p.size(); ++i) t += glm::length(u[i] - s[size_t(p[i])]);
        return t;
    };
    std::vector<int> perm{ 0, 1, 2, 3 };
    do EXPECT_LE(total(best), total(perm) + 1e-4f);
    while (std::next_permutation(perm.begin(), perm.end()));
    EXPECT_TRUE(khy::assignSlots({}, {}).empty());
}

TEST(Orders, FollowerKeepsItsSideAndStaysOutOfTheWay) {
    khy::FollowSettings s;
    const glm::vec3 leader(0.0f), run(0.0f, 0.0f, -5.0f); // running toward -Z
    // A follower on the left stays on the left, one on the right on the right.
    const glm::vec3 left = khy::followSlot(leader, run, 0.0f, glm::vec3(-1.0f, 0.0f, 0.5f), s);
    const glm::vec3 right = khy::followSlot(leader, run, 0.0f, glm::vec3(1.0f, 0.0f, 0.5f), s);
    EXPECT_LT(left.x, -1.0f);
    EXPECT_GT(right.x, 1.0f);
    EXPECT_FALSE(khy::inLeadersWay(leader, run, left, s));
    EXPECT_FALSE(khy::inLeadersWay(leader, run, right, s));
    // Running puts it further aside than standing.
    const glm::vec3 still = khy::followSlot(leader, glm::vec3(0.0f), 0.0f, glm::vec3(1.0f, 0.0f, 0.5f), s);
    EXPECT_GT(right.x, still.x);
    // Right in front of a running leader is in the way; behind is not.
    EXPECT_TRUE(khy::inLeadersWay(leader, run, glm::vec3(0.2f, 0.0f, -3.0f), s));
    EXPECT_FALSE(khy::inLeadersWay(leader, run, glm::vec3(0.0f, 0.0f, 2.0f), s));
    EXPECT_FALSE(khy::inLeadersWay(leader, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), s));
}

TEST(Orders, SelectionAndGroups) {
    khy::Selection sel;
    sel.select(3);
    sel.add(5);
    sel.add(5);
    sel.toggle(7);
    EXPECT_EQ(sel.ids(), (std::vector<uint32_t>{ 3, 5, 7 }));
    sel.toggle(5);
    EXPECT_EQ(sel.ids(), (std::vector<uint32_t>{ 3, 7 }));
    sel.storeGroup(2);
    sel.select(9);
    EXPECT_TRUE(sel.recallGroup(2));
    EXPECT_EQ(sel.ids(), (std::vector<uint32_t>{ 3, 7 }));
    EXPECT_FALSE(sel.recallGroup(4));
    EXPECT_FALSE(sel.recallGroup(12));
    sel.remove(7);
    EXPECT_EQ(sel.group(2), (std::vector<uint32_t>{ 3 }));
    sel.select(0);
    EXPECT_TRUE(sel.empty());
}

TEST(Orders, ScreenPicking) {
    std::vector<khy::ScreenUnit> units{ { 1, { 10, 10 } }, { 2, { 50, 50 } }, { 3, { 90, 20 } }, { 4, { 30, 30 }, false } };
    EXPECT_EQ(khy::unitsInRect(units, { 60, 60 }, { 0, 0 }), (std::vector<uint32_t>{ 1, 2 }));
    EXPECT_EQ(khy::unitNear(units, { 52, 47 }, 10.0f), 2u);
    EXPECT_EQ(khy::unitNear(units, { 30, 30 }, 5.0f), 0u); // off screen
}

TEST(Orders, ContextOrders) {
    const std::vector<uint32_t> squad{ 1, 2 };
    khy::UnitAbilities soldier, dog;
    dog.attack = false;
    dog.fetch = true;
    khy::PointerTarget enemy{ khy::Relation::Hostile, 40, { 1, 0, 2 } };
    EXPECT_EQ(khy::contextOrder(squad, enemy, soldier).kind, khy::OrderKind::Attack);
    EXPECT_EQ(khy::contextOrder(squad, enemy, soldier, { true, false }).kind, khy::OrderKind::FocusFire);
    EXPECT_EQ(khy::contextOrder(squad, enemy, soldier).target, 40u);
    EXPECT_EQ(khy::contextOrder({ 9 }, enemy, dog).kind, khy::OrderKind::Move);
    khy::PointerTarget ball{ khy::Relation::Item, 50, { 3, 0, 3 } };
    EXPECT_EQ(khy::contextOrder({ 9 }, ball, dog).kind, khy::OrderKind::Fetch);
    EXPECT_EQ(khy::contextOrder(squad, ball, soldier).kind, khy::OrderKind::Move);
    khy::PointerTarget me{ khy::Relation::Self, 100, {} };
    const khy::Order come = khy::contextOrder({ 9 }, me, dog, {}, 100);
    EXPECT_EQ(come.kind, khy::OrderKind::Follow);
    EXPECT_EQ(come.target, 100u);
    khy::PointerTarget ground{ khy::Relation::Ground, 0, { 5, 0, 5 } };
    EXPECT_EQ(khy::contextOrder(squad, ground, soldier).kind, khy::OrderKind::Move);
    EXPECT_EQ(khy::contextOrder(squad, ground, soldier, { true, true }).kind, khy::OrderKind::Stay);
    EXPECT_TRUE(khy::contextOrder(squad, ground, soldier, { false, true }).queue);
    // Pointing at one of the selected units themselves: go there, not "follow yourself".
    khy::PointerTarget own{ khy::Relation::Own, 2, { 7, 0, 7 } };
    EXPECT_EQ(khy::contextOrder(squad, own, soldier).kind, khy::OrderKind::Move);
    EXPECT_EQ(khy::contextOrder({}, ground, soldier).kind, khy::OrderKind::None);
}

TEST(Orders, RadialMenuPicksClockwiseWithHysteresis) {
    khy::RadialMenu wheel(4); // up, right, down, left
    EXPECT_EQ(wheel.updateStick({ 0.0f, -1.0f }), 0);
    EXPECT_EQ(wheel.updateStick({ 1.0f, 0.0f }), 1);
    EXPECT_EQ(wheel.updateStick({ 0.0f, 1.0f }), 2);
    EXPECT_EQ(wheel.updateStick({ -1.0f, 0.0f }), 3);
    // Back to the middle keeps the pick (flick and release).
    EXPECT_EQ(wheel.updateStick({ 0.05f, 0.0f }), 3);
    // Just past the border between left (3) and up (0): still left.
    const float a = glm::radians(-45.0f + 3.0f); // 3 degrees into "up"
    EXPECT_EQ(wheel.updateStick({ std::sin(a), -std::cos(a) }), 3);
    const float b = glm::radians(-45.0f + 12.0f);
    EXPECT_EQ(wheel.updateStick({ std::sin(b), -std::cos(b) }), 0);
    // A pointer brought back to the middle cancels.
    EXPECT_EQ(wheel.updatePointer({ 100.0f, 0.0f }), 1);
    EXPECT_EQ(wheel.updatePointer({ 3.0f, 2.0f }), -1);
    const glm::vec2 d = wheel.direction(1);
    EXPECT_NEAR(d.x, 1.0f, 1e-5f);
    EXPECT_NEAR(d.y, 0.0f, 1e-5f);
}

TEST(Orders, BoardSplitsASquadMoveIntoSlots) {
    std::map<uint32_t, glm::vec3> pos{ { 1, { 0, 0, 0 } }, { 2, { 2, 0, 0 } }, { 3, { 4, 0, 0 } } };
    khy::OrderBoard board([&](uint32_t u) { return pos.count(u) ? pos[u] : glm::vec3(NAN); });
    std::vector<std::pair<uint32_t, khy::OrderKind>> heard;
    board.listen({ [&](uint32_t u, const khy::UnitOrder& o) { heard.emplace_back(u, o.kind); }, {} });
    khy::Order move;
    move.kind = khy::OrderKind::Move;
    move.units = { 1, 2, 3 };
    move.point = { 2, 0, -20 };
    move.hasPoint = true;
    move.formation = khy::Formation::Line;
    move.spacing = 2.0f;
    const uint64_t id = board.issue(move);
    ASSERT_NE(id, 0u);
    EXPECT_EQ(heard.size(), 3u);
    std::set<float> xs;
    for (uint32_t u : { 1u, 2u, 3u }) {
        const khy::UnitOrder* o = board.current(u);
        ASSERT_NE(o, nullptr);
        EXPECT_EQ(o->id, id);
        EXPECT_TRUE(o->hasPoint);
        EXPECT_NEAR(o->point.z, -20.0f, 1e-4f);
        EXPECT_EQ(o->squad.size(), 3u);
        xs.insert(std::round(o->point.x));
    }
    EXPECT_EQ(xs.size(), 3u);
    // Heading straight to -Z in a line: nobody swaps sides.
    EXPECT_LT(board.current(1)->point.x, board.current(2)->point.x);
    EXPECT_LT(board.current(2)->point.x, board.current(3)->point.x);
}

TEST(Orders, BoardRejectsIncompleteOrders) {
    khy::OrderBoard board;
    std::string why;
    khy::Order o;
    EXPECT_EQ(board.issue(o, &why), 0u);
    o.kind = khy::OrderKind::Attack;
    o.units = { 1 };
    EXPECT_EQ(board.issue(o, &why), 0u);
    EXPECT_NE(why.find("target"), std::string::npos);
    o.kind = khy::OrderKind::Move;
    EXPECT_EQ(board.issue(o, &why), 0u);
    o.hasPoint = true;
    o.point = glm::vec3(NAN);
    EXPECT_EQ(board.issue(o, &why), 0u);
    // A unit can't be ordered to attack itself.
    o = {};
    o.kind = khy::OrderKind::Attack;
    o.units = { 4 };
    o.target = 4;
    EXPECT_EQ(board.issue(o, &why), 0u);
    o.kind = khy::OrderKind::Regroup;
    o.target = 0;
    EXPECT_EQ(board.issue(o, &why), 0u); // no place and no issuer
}

TEST(Orders, BoardQueuesCompletesAndCancels) {
    khy::OrderBoard board;
    std::vector<std::string> log;
    board.listen({ [&](uint32_t u, const khy::UnitOrder& o) { log.push_back(std::to_string(u) + " " + khy::orderName(o.kind)); },
                   [&](uint32_t u, const khy::UnitOrder& o, bool ok) {
                       log.push_back(std::to_string(u) + " " + khy::orderName(o.kind) + (ok ? " done" : " failed"));
                   } });
    khy::Order sit;
    sit.kind = khy::OrderKind::Sit;
    sit.units = { 7 };
    board.issue(sit);
    khy::Order fetch;
    fetch.kind = khy::OrderKind::Fetch;
    fetch.units = { 7 };
    fetch.target = 30;
    fetch.queue = true;
    board.issue(fetch);
    EXPECT_EQ(board.currentKind(7), khy::OrderKind::Sit);
    EXPECT_EQ(board.queued(7), 1u);
    board.markRunning(7);
    EXPECT_EQ(board.current(7)->status, khy::UnitOrder::Status::Running);
    board.complete(7);
    EXPECT_EQ(board.currentKind(7), khy::OrderKind::Fetch);
    // The ball went away: the fetch fails, and the dog is free.
    board.targetGone(30);
    EXPECT_EQ(board.currentKind(7), khy::OrderKind::None);
    EXPECT_EQ(log, (std::vector<std::string>{ "7 sit", "7 sit done", "7 fetch", "7 fetch failed" }));
    // A new order replaces the old one silently.
    log.clear();
    board.issue(sit);
    fetch.queue = false;
    board.issue(fetch);
    EXPECT_EQ(log, (std::vector<std::string>{ "7 sit", "7 fetch" }));
    board.cancel(7);
    EXPECT_EQ(board.currentKind(7), khy::OrderKind::None);
    board.forget(7);
    EXPECT_TRUE(board.units().empty());
}

TEST(Orders, FocusFireEndsWhenTheTargetFalls) {
    khy::OrderBoard board;
    int done = 0;
    board.listen({ {}, [&](uint32_t, const khy::UnitOrder& o, bool ok) { done += (o.kind == khy::OrderKind::FocusFire && ok); } });
    khy::Order f;
    f.kind = khy::OrderKind::FocusFire;
    f.units = { 1, 2, 3 };
    f.target = 99;
    board.issue(f);
    EXPECT_EQ(board.current(2)->squad.size(), 3u);
    board.targetGone(99);
    EXPECT_EQ(done, 3);
}

TEST(Orders, StayHoldsWhereEachUnitStands) {
    std::map<uint32_t, glm::vec3> pos{ { 1, { 3, 0, 4 } }, { 2, { -6, 0, 1 } } };
    khy::OrderBoard board([&](uint32_t u) { return pos[u]; });
    khy::Order stay;
    stay.kind = khy::OrderKind::Stay;
    stay.units = { 1, 2 };
    board.issue(stay);
    EXPECT_EQ(board.current(1)->point, pos[1]);
    EXPECT_EQ(board.current(2)->point, pos[2]);
    // Regroup on the issuer: a ring around them.
    pos[50] = glm::vec3(10, 0, 10);
    khy::Order regroup;
    regroup.kind = khy::OrderKind::Regroup;
    regroup.units = { 1, 2 };
    regroup.issuer = 50;
    ASSERT_NE(board.issue(regroup), 0u);
    for (uint32_t u : { 1u, 2u }) EXPECT_LT(flatDistance(board.current(u)->point, pos[50]), 3.0f);
}

TEST(Orders, ListenersMayGiveOrders) {
    // A brain that gets an order and at once gives another must not break the board.
    khy::OrderBoard board;
    board.listen({ [&](uint32_t u, const khy::UnitOrder& o) {
                      if (o.kind == khy::OrderKind::Drop) {
                          khy::Order sit;
                          sit.kind = khy::OrderKind::Sit;
                          sit.units = { u };
                          board.issue(sit);
                      }
                  },
                   {} });
    khy::Order drop;
    drop.kind = khy::OrderKind::Drop;
    drop.units = { 3 };
    board.issue(drop);
    EXPECT_EQ(board.currentKind(3), khy::OrderKind::Sit);
}

TEST(Orders, IntentReadsLookingApproachingAndIdle) {
    khy::IntentReader reader;
    std::vector<khy::IntentCandidate> things{ { 5, { 0, 0, -10 }, khy::Relation::Item }, { 6, { 3, 0, 0 }, khy::Relation::Own } };
    khy::IntentSample p;
    p.view = glm::normalize(glm::vec3(0.0f, -1.2f, -10.0f));
    // Standing, looking at the ball: after the dwell, LookingAt it.
    khy::Intent i;
    for (int f = 0; f < 60; ++f) i = reader.update(p, things, 1.0f / 60.0f);
    EXPECT_EQ(i.kind, khy::Intent::Kind::LookingAt);
    EXPECT_EQ(i.thing, 5u);
    // Walking toward the dog: Approaching it.
    p.view = glm::vec3(1.0f, 0.0f, 0.0f) * -1.0f; // looking away
    p.velocity = glm::vec3(1.5f, 0.0f, 0.0f);
    i = reader.update(p, things, 1.0f / 60.0f);
    EXPECT_EQ(i.kind, khy::Intent::Kind::Approaching);
    EXPECT_EQ(i.thing, 6u);
    // Running away from everything.
    p.velocity = glm::vec3(-6.0f, 0.0f, 0.0f);
    i = reader.update(p, things, 1.0f / 60.0f);
    EXPECT_EQ(i.kind, khy::Intent::Kind::Running);
    EXPECT_NEAR(i.heading.x, -9.0f, 1e-4f);
    // A short stop keeps "running"; a long one is Idle.
    p.velocity = glm::vec3(0.0f);
    i = reader.update(p, things, 0.5f);
    EXPECT_EQ(i.kind, khy::Intent::Kind::Running);
    i = reader.update(p, things, 1.5f);
    EXPECT_EQ(i.kind, khy::Intent::Kind::Idle);
    EXPECT_STREQ(khy::intentName(i.kind), "idle");
}

// ---------------------------------------------------------------- orders carried out by the AI core

#include "khy/OrderBridge.h"

namespace {

// Runs the AI (it moves its agents itself here) until `done` or a limit.
template <typename Done> int run(khy::ai::AiWorld& w, khy::AiOrderBridge& bridge, Done done, int frames = 900, float fps = 30.0f) {
    for (int i = 0; i < frames; ++i) {
        w.update(1.0f / fps);
        bridge.handle(w.takeEvents());
        if (done()) return i;
    }
    return -1;
}

} // namespace

TEST(OrderBridge, FetchGoesThereBringsItBackAndIsDone) {
    khy::ai::AiWorld w(3);
    khy::ai::Species ball;
    ball.id = "ball";
    ball.radius = 0.1f;
    ball.scent = 0.0f;
    w.defineSpecies(ball);
    ASSERT_TRUE(w.addAgent(2, "dog", { 0, 0, 0 }));
    ASSERT_TRUE(w.addActor(1, "farmer", { 0, 0, 2 }));
    ASSERT_TRUE(w.addActor(10, "ball", { 9, 0, -6 }));
    khy::OrderBoard board([&](uint32_t u) { return w.agent(u) ? w.agent(u)->position : glm::vec3(NAN); });
    khy::AiOrderBridge bridge(board, w);
    std::vector<std::string> log;
    bridge.pickUp = [&](uint32_t unit, uint32_t thing) {
        log.push_back("pick " + std::to_string(thing));
        EXPECT_LT(glm::length(w.agent(unit)->position - w.agent(thing)->position), 1.2f);
        return true;
    };
    bridge.deliver = [&](uint32_t unit, uint32_t thing, uint32_t to) {
        log.push_back("deliver " + std::to_string(thing) + " to " + std::to_string(to));
        EXPECT_LT(glm::length(w.agent(unit)->position - w.agent(to)->position), 2.0f);
    };
    bool ok = false;
    board.listen({ {}, [&](uint32_t, const khy::UnitOrder& o, bool good) { ok = o.kind == khy::OrderKind::Fetch && good; } });
    khy::Order fetch;
    fetch.kind = khy::OrderKind::Fetch;
    fetch.units = { 2 };
    fetch.target = 10;
    fetch.issuer = 1;
    ASSERT_NE(board.issue(fetch), 0u);
    EXPECT_EQ(w.agent(2)->order.kind, khy::ai::Order::Kind::Interact);
    ASSERT_GE(run(w, bridge, [&] { return ok; }), 0) << w.describe(2);
    EXPECT_EQ(log, (std::vector<std::string>{ "pick 10", "deliver 10 to 1" }));
    EXPECT_EQ(board.currentKind(2), khy::OrderKind::None);
    EXPECT_EQ(bridge.carrying(2), 0u);
}

TEST(OrderBridge, SquadMoveEndsInFormationAndOrdersMapOntoTheCore) {
    khy::ai::AiWorld w(5);
    for (uint32_t u = 1; u <= 4; ++u) ASSERT_TRUE(w.addAgent(u, "farmer", { float(u) * 1.5f, 0, 0 }));
    ASSERT_TRUE(w.addAgent(9, "farmer", { 30, 0, 30 }));
    for (uint32_t u = 1; u <= 4; ++u) w.setTeam(u, 1);
    w.setTeam(9, 2);
    khy::OrderBoard board([&](uint32_t u) { return w.agent(u)->position; });
    khy::AiOrderBridge bridge(board, w);
    int done = 0;
    board.listen({ {}, [&](uint32_t, const khy::UnitOrder& o, bool good) { done += o.kind == khy::OrderKind::Move && good; } });
    khy::Order move;
    move.kind = khy::OrderKind::Move;
    move.units = { 1, 2, 3, 4 };
    move.point = { 4, 0, -10 };
    move.hasPoint = true;
    move.formation = khy::Formation::Line;
    move.spacing = 2.0f;
    board.issue(move);
    ASSERT_GE(run(w, bridge, [&] { return done == 4; }), 0);
    for (uint32_t a = 1; a <= 4; ++a)
        for (uint32_t b = a + 1; b <= 4; ++b) EXPECT_GT(glm::length(w.agent(a)->position - w.agent(b)->position), 1.0f);
    // Then they hold there, as the core does after MoveTo.
    EXPECT_EQ(w.agent(1)->order.kind, khy::ai::Order::Kind::Hold);
    // Focus fire: everyone on one target.
    khy::Order focus;
    focus.kind = khy::OrderKind::FocusFire;
    focus.units = { 1, 2, 3, 4 };
    focus.target = 9;
    board.issue(focus);
    for (uint32_t u = 1; u <= 4; ++u) {
        EXPECT_EQ(w.agent(u)->order.kind, khy::ai::Order::Kind::Attack);
        EXPECT_EQ(w.agent(u)->order.target, 9u);
    }
    // Sit and stay are holds; at ease clears the order; drop is done at once.
    khy::Order sit;
    sit.kind = khy::OrderKind::Sit;
    sit.units = { 1 };
    board.issue(sit);
    EXPECT_EQ(w.agent(1)->order.kind, khy::ai::Order::Kind::Hold);
    khy::Order easy;
    easy.kind = khy::OrderKind::Free;
    easy.units = { 1 };
    board.issue(easy);
    EXPECT_EQ(w.agent(1)->order.kind, khy::ai::Order::Kind::None);
    int drops = 0;
    bridge.drop = [&](uint32_t) { ++drops; };
    khy::Order drop;
    drop.kind = khy::OrderKind::Drop;
    drop.units = { 2 };
    board.issue(drop);
    EXPECT_EQ(drops, 1);
    EXPECT_EQ(board.currentKind(2), khy::OrderKind::None);
    // A unit the AI doesn't know is left alone.
    khy::Order other = sit;
    other.units = { 77 };
    EXPECT_NE(board.issue(other), 0u);
    EXPECT_EQ(board.currentKind(77), khy::OrderKind::Sit);
}

TEST(OrderBridge, PetWaitsForTheGameToEndThePat) {
    khy::ai::AiWorld w(8);
    ASSERT_TRUE(w.addAgent(2, "dog", { 6, 0, 0 }));
    ASSERT_TRUE(w.addActor(1, "farmer", { 0, 0, 0 }));
    khy::OrderBoard board([&](uint32_t u) { return w.agent(u)->position; });
    khy::AiOrderBridge bridge(board, w);
    bool patting = false;
    bridge.petStart = [&](uint32_t unit, uint32_t by) {
        patting = true;
        EXPECT_EQ(unit, 2u);
        EXPECT_EQ(by, 1u);
    };
    khy::Order pet;
    pet.kind = khy::OrderKind::Pet;
    pet.units = { 2 };
    pet.target = 1;
    pet.issuer = 1;
    board.issue(pet);
    ASSERT_GE(run(w, bridge, [&] { return patting; }), 0) << w.describe(2);
    EXPECT_EQ(board.currentKind(2), khy::OrderKind::Pet); // until the game says the pat is over
    EXPECT_LT(glm::length(w.agent(2)->position - w.agent(1)->position), 1.6f);
    board.complete(2, true);
    EXPECT_EQ(board.currentKind(2), khy::OrderKind::None);
}

// Taking cover: a spot right in front of a crate is reached quickly (at a
// run) and held, not circled because the crate pushes the soldier away.
TEST(OrderBridge, StayAtASpotInFrontOfAnObstacleRunsThereAndSettles) {
    khy::ai::AiWorld w(4);
    ASSERT_TRUE(w.addAgent(1, "farmer", { 0, 0, 12 }));
    w.addObstacle({ { 0, 0, 0 }, 0.8f });
    khy::OrderBoard board([&](uint32_t u) { return w.agent(u)->position; });
    khy::AiOrderBridge bridge(board, w);
    khy::Order cover;
    cover.kind = khy::OrderKind::Stay;
    cover.units = { 1 };
    cover.point = { 0, 0, 1.5f };
    cover.hasPoint = true;
    board.issue(cover);
    EXPECT_TRUE(w.agent(1)->order.run);
    const khy::ai::Species* s = w.species("farmer");
    ASSERT_NE(s, nullptr);
    // At a run, with time to speed up and slow down: well under the walk.
    const float walkTime = 10.5f / s->walkSpeed;
    const int frames = run(w, bridge, [&] { return flatDistance(w.agent(1)->position, cover.point) < 0.6f; });
    ASSERT_GE(frames, 0) << w.describe(1);
    EXPECT_LT(float(frames) / 30.0f, walkTime * 0.8f);
    // And it stays there.
    run(w, bridge, [] { return false; }, 90);
    EXPECT_LT(flatDistance(w.agent(1)->position, cover.point), 0.6f);
    EXPECT_GT(flatDistance(w.agent(1)->position, { 0, 0, 0 }), 0.8f);
}

// Platoon on soucouyant: a soldier sent to the near end of a barrier's
// cover face while still running on from the last order turned onto it so
// slowly that he ran across the barrier's line, to the enemy's side, and
// stuck there at its end.
TEST(OrderBridge, StayAtTheEndOfABarrierFaceArrivesOnThatSide) {
    khy::ai::AiWorld w(4);
    // Platoon's soldier: quick on its feet.
    const khy::ai::Species* farmer = w.species("farmer");
    ASSERT_NE(farmer, nullptr);
    khy::ai::Species soldier = *farmer;
    soldier.id = "soldier";
    soldier.walkSpeed = 2.0f;
    soldier.runSpeed = 5.0f;
    soldier.acceleration = 14.0f;
    soldier.radius = 0.35f;
    w.defineSpecies(soldier);
    ASSERT_TRUE(w.addAgent(1, "soldier", { -3.9f, 0, 3.6f }));
    w.agent(1)->velocity = { 0.3f, 0, -4.2f }; // still running from the last order
    // A barrier along x, as khy games build one: a chain of small circles.
    for (int i = 0; i <= 6; ++i) w.addObstacle({ { -1.2f + 0.4f * float(i), 0, 0 }, 0.4f });
    khy::OrderBoard board([&](uint32_t u) { return w.agent(u)->position; });
    khy::AiOrderBridge bridge(board, w);
    khy::Order cover;
    cover.kind = khy::OrderKind::Stay;
    cover.units = { 1 };
    cover.point = { -1.1f, 0, 1.1f };
    cover.hasPoint = true;
    board.issue(cover);
    // At the 140 fps soucouyant ran it at (seconds of it, not frames).
    const int frames = run(w, bridge, [&] { return flatDistance(w.agent(1)->position, cover.point) < 0.6f; }, 140 * 6, 140.0f);
    ASSERT_GE(frames, 0) << w.describe(1);
    run(w, bridge, [] { return false; }, 140 * 3, 140.0f);
    EXPECT_LT(flatDistance(w.agent(1)->position, cover.point), 0.6f) << w.describe(1);
    EXPECT_GT(w.agent(1)->position.z, 0.4f); // on the cover side
}

#if KHY_ENABLE_LUA
#include "khy/NodeGraph.h"
#include "khy/OrderScript.h"
#include "khy/ScriptVM.h"

#include <lua.h>

namespace {

struct FakeHost : khy::IOrderHost {
    uint32_t me = 100;
    std::vector<uint32_t> sel{ 1, 2 };
    uint32_t player() const override { return me; }
    std::vector<uint32_t> selected() const override { return sel; }
};

} // namespace

TEST(OrderScript, EveryOrderFunctionIsDocumentedAndIsANode) {
    khy::ScriptVM vm;
    khy::OrderBoard board;
    FakeHost host;
    khy::OrderScript script(vm, board, host);
    lua_State* L = vm.state();
    lua_getglobal(L, "order");
    ASSERT_TRUE(lua_istable(L, -1));
    int count = 0;
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
        ++count;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    EXPECT_EQ(size_t(count), khy::orderApiFunctions().size());
    const khy::NodeLibrary lib = khy::NodeLibrary::fromApi(vm.apiFunctions(), vm.apiEvents());
    for (const char* type : { "call:order.move", "call:order.sit", "call:order.focus", "event:Ordered", "event:OrderDone" })
        EXPECT_NE(lib.find(type), nullptr) << type;
    EXPECT_EQ(lib.find("call:order.selected"), nullptr); // lists are Lua only
}

TEST(OrderScript, LuaOrdersReachTheBoardAndEventsFireLater) {
    khy::ScriptVM vm;
    std::map<uint32_t, glm::vec3> pos{ { 1, { 0, 0, 0 } }, { 2, { 1, 0, 0 } }, { 3, { 2, 0, 0 } }, { 100, { 0, 0, 5 } } };
    khy::OrderBoard board([&](uint32_t u) { return pos[u]; });
    FakeHost host;
    khy::OrderScript script(vm, board, host);
    ASSERT_TRUE(vm.runString(R"(
        heard = {}
        hook.Add("Ordered", "t", function(e) heard[#heard + 1] = e.unit .. " " .. e.order .. " by " .. tostring(e.by) end)
        hook.Add("OrderDone", "t", function(e) heard[#heard + 1] = e.unit .. " " .. e.order .. (e.ok and " ok" or " failed") end)
        assert(order.move({1, 2, 3}, Vec(0, 0, -10), "line"))
        assert(order.current(2) == "move")
        assert(order.player() == 100)
    )", "test")) << vm.errors().back().message;
    ASSERT_NE(board.current(3), nullptr);
    EXPECT_NEAR(board.current(3)->point.z, -10.0f, 0.5f); // the line faces the way they came
    EXPECT_EQ(script.pending(), 3u);
    script.fireEvents();
    EXPECT_EQ(script.pending(), 0u);
    ASSERT_TRUE(vm.runString(R"(
        assert(#heard == 3, #heard)
        assert(heard[1] == "1 move by 100", heard[1])
        -- No units given: the selection (1 and 2).
        assert(order.sit())
        assert(order.current(1) == "sit" and order.current(2) == "sit" and order.current(3) == "move")
        assert(order.fetch(3, 55))
        assert(order.target(3) == 55)
        assert(order.done(3, false))
        assert(order.current(3) == nil)
        assert(order.follow(3))
        assert(order.target(3) == 100)
    )", "test")) << vm.errors().back().message;
    script.fireEvents();
    ASSERT_TRUE(vm.runString(R"(
        local found = false
        for _, h in ipairs(heard) do if h == "3 fetch failed" then found = true end end
        assert(found)
    )", "test")) << vm.errors().back().message;
    // Mistakes are Lua errors, not crashes.
    EXPECT_FALSE(vm.runString("order.move(1)", "bad1"));
    EXPECT_FALSE(vm.runString("order.attack(1)", "bad2"));
    EXPECT_FALSE(vm.runString("order.sit('dog')", "bad3"));
    EXPECT_FALSE(vm.runString("order.move(1, Vec(0/0, 0, 0))", "bad4"));
}

TEST(OrderScript, AThingsGraphAnswersItsOwnOrders) {
    // A dog's graph: "when given an order -> order done", so a scripted
    // unit finishes whatever it is told, and only its own orders.
    khy::ScriptVM vm;
    khy::OrderBoard board;
    FakeHost host;
    khy::OrderScript script(vm, board, host);
    const khy::NodeLibrary lib = khy::NodeLibrary::fromApi(vm.apiFunctions(), vm.apiEvents());
    khy::NodeGraph g;
    const int when = g.add("event:Ordered", { 0, 0 });
    const int done = g.add("call:order.done", { 300, 0 });
    ASSERT_TRUE(g.connect(lib, { when, ">", done, ">" }));
    khy::CompileOptions opt;
    opt.source = "graph:dog";
    opt.owner = 7;
    const khy::CompiledGraph c = khy::compileGraph(g, lib, opt);
    ASSERT_TRUE(c.ok()) << c.lua;
    ASSERT_TRUE(vm.reloadString(c.lua, opt.source)) << vm.errors().back().message;
    khy::Order sit;
    sit.kind = khy::OrderKind::Sit;
    sit.units = { 7, 8 };
    board.issue(sit);
    script.fireEvents();
    EXPECT_EQ(board.currentKind(7), khy::OrderKind::None);
    EXPECT_EQ(board.currentKind(8), khy::OrderKind::Sit);
    EXPECT_TRUE(vm.errors().empty());
}

TEST(OrderScript, AGamesOwnOrdersByNameAndItsMenus) {
    khy::ScriptVM vm;
    khy::OrderBoard board;
    FakeHost host;
    khy::OrderMenus menus;
    ASSERT_TRUE(menus.load(nlohmann::json::parse(R"({
        "orders": { "fetch": { "word": "GET CRATES", "status": "get crates", "icon": "&#xEAFF;" }, "defend": { "word": "DEFEND" } },
        "menus": { "buddy": [ "fetch", { "order": "defend", "soon": true } ] }
    })")));
    khy::OrderScript script(vm, board, host, &menus);
    ASSERT_TRUE(vm.runString(R"(
        heard = {}
        hook.Add("Ordered", "t", function(e) heard[#heard + 1] = e.unit .. " " .. e.order end)
        assert(order.give(1, "defend", nil, Vec(3, 0, 4)))
        assert(order.current(1) == "defend")
        -- "fetch" is in orders.json: the game's own, no thing needed
        assert(order.give(2, "fetch"))
        assert(order.current(2) == "fetch")
        -- a built-in one keeps its needs; a name nobody listed is the game's own
        local ok, why = order.give(3, "attack")
        assert(not ok and type(why) == "string", tostring(why))
        assert(order.give(3, "attack", 9))
        assert(order.give(3, "dance"))
        assert(order.current(3) == "dance")
        local m = order.menu("buddy")
        assert(#m == 2 and m[1].order == "fetch" and m[1].word == "GET CRATES" and m[1].icon == "&#xEAFF;" and m[1].soon == false)
        assert(m[2].word == "DEFEND" and m[2].soon == true and m[2].icon == nil)
        assert(#order.menu("nope") == 0)
        assert(order.info("fetch").status == "get crates")
        assert(order.info("dance") == nil)
    )", "test")) << vm.errors().back().message;
    script.fireEvents();
    ASSERT_TRUE(vm.runString(R"(
        assert(heard[1] == "1 defend", heard[1])
        assert(heard[2] == "2 fetch", heard[2])
    )", "test")) << vm.errors().back().message;
    EXPECT_FALSE(vm.runString("order.give(1, 'get crates')", "bad1"));
    EXPECT_FALSE(vm.runString("order.give(1, 'stay', nil, Vec(0/0, 0, 0))", "bad2"));
}
#endif
