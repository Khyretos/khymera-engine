// A mission in a space (kke/MissionSpace.h, task 213b): rooms on a grid, keys behind their tests, loops that
// never skip a lock, a boss room that is closed.
#include "kke/MissionSpace.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <set>

using namespace kke::dep;
using namespace kke::dep::mission;

namespace {

Mission make(const char* tier, int players, uint64_t seed) {
    Options o;
    o.tier = tier;
    o.players = players;
    o.seed = seed;
    return generate(defaultGrammar(), o);
}

int degree(const Space& s, int room) {
    int n = 0;
    for (const Door& d : s.doors) n += (d.a == room || d.b == room) ? 1 : 0;
    return n;
}

} // namespace

TEST(MissionSpace, EveryMissionGetsASpaceThatPassesItsChecks) {
    for (const char* tier : {"easy", "medium", "hard", "epic"}) {
        for (int players : {1, 3}) {
            for (uint64_t seed = 1; seed <= 8; ++seed) {
                const Mission m = make(tier, players, seed);
                ASSERT_TRUE(m.ok);
                const Space s = mapMission(m);
                ASSERT_TRUE(s.ok) << tier << " players " << players << " seed " << seed << ": " << s.error << "\n" << s.ascii();
                // Rooms on distinct cells, doors between rooms side by side.
                std::set<std::pair<int, int>> cells;
                for (const Room& r : s.rooms) EXPECT_TRUE(cells.insert({r.x, r.y}).second);
                for (const Door& d : s.doors)
                    EXPECT_EQ(std::abs(s.rooms[static_cast<size_t>(d.a)].x - s.rooms[static_cast<size_t>(d.b)].x) +
                                  std::abs(s.rooms[static_cast<size_t>(d.a)].y - s.rooms[static_cast<size_t>(d.b)].y), 1);
                // Every step stands in a room except the locks, which are doors.
                for (const Node& n : m.graph.nodes())
                    EXPECT_EQ(s.roomOf(n.id) < 0, n.kind == NodeKind::Lock) << n.id;
                size_t locked = 0, locks = 0;
                for (const Door& d : s.doors) locked += d.lock.empty() ? 0 : 1;
                for (const Node& n : m.graph.nodes()) locks += n.kind == NodeKind::Lock ? 1 : 0;
                EXPECT_EQ(locked, locks);
                EXPECT_EQ(degree(s, s.boss), 1);
            }
        }
    }
}

TEST(MissionSpace, TheBossRoomIsClosedAndNoLoopTouchesIt) {
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        SpaceOptions o;
        o.loops = 1.0f; // as many loops as there can be
        const Space s = mapMission(make("hard", 1, seed), o);
        ASSERT_TRUE(s.ok) << s.error;
        for (const Door& d : s.doors) {
            if (d.a == s.boss || d.b == s.boss) { EXPECT_FALSE(d.loop); }
        }
    }
}

TEST(MissionSpace, LoopsJoinOnlyRoomsOnTheSameSideOfEveryLock) {
    int loops = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        SpaceOptions o;
        o.loops = 1.0f;
        const Space s = mapMission(make("epic", 1, seed), o);
        ASSERT_TRUE(s.ok) << s.error;
        for (const Door& d : s.doors) {
            if (!d.loop) continue;
            ++loops;
            auto a = s.rooms[static_cast<size_t>(d.a)].locks, b = s.rooms[static_cast<size_t>(d.b)].locks;
            std::sort(a.begin(), a.end());
            std::sort(b.begin(), b.end());
            EXPECT_EQ(a, b);
            EXPECT_TRUE(d.lock.empty());
        }
    }
    EXPECT_GT(loops, 0);
    SpaceOptions none;
    none.loops = 0.0f;
    for (const Door& d : mapMission(make("epic", 1, 1), none).doors) EXPECT_FALSE(d.loop);
}

TEST(MissionSpace, AKeyBehindItsTestIsInADeadEnd) {
    bool saw = false;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        const Mission m = make("hard", 1, seed);
        const Space s = mapMission(m);
        ASSERT_TRUE(s.ok) << s.error;
        for (const auto& [from, to] : m.tight) {
            saw = true;
            EXPECT_EQ(s.roomOf(from), s.roomOf(to));
            EXPECT_EQ(degree(s, s.roomOf(from)), 1);
        }
    }
    EXPECT_TRUE(saw);
}

TEST(MissionSpace, TheSameSeedMakesTheSameSpaceAndThePictureShowsDoors) {
    const Mission m = make("hard", 2, 4);
    SpaceOptions o;
    o.seed = 9;
    const Space a = mapMission(m, o), b = mapMission(m, o);
    EXPECT_EQ(a.toJson(), b.toJson());
    const std::string pic = a.ascii();
    EXPECT_NE(pic.find('E'), std::string::npos);
    EXPECT_NE(pic.find('B'), std::string::npos);
    EXPECT_TRUE(pic.find('=') != std::string::npos || pic.find('!') != std::string::npos) << pic;
    EXPECT_EQ(a.toJson()["findings"].size(), 5u);
}

TEST(MissionSpace, AMissionThatFailedTheCheckIsRefused) {
    Mission bad;
    EXPECT_FALSE(mapMission(bad).ok);
}
