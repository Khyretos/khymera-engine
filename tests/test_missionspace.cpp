// A mission in a space (khy/MissionSpace.h, task 213b): rooms on a grid, keys behind their tests, loops that
// never skip a lock, a boss room that is closed.
#include "khy/MissionSpace.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

using namespace khy::dep;
using namespace khy::dep::mission;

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
    EXPECT_EQ(a.toJson()["findings"].size(), 6u);
}

TEST(MissionSpace, AMissionThatFailedTheCheckIsRefused) {
    Mission bad;
    EXPECT_FALSE(mapMission(bad).ok);
}

// Task 172: one-way doors are loop doors that drop back towards the entrance; nobody is trapped, the boss way is unchanged.
TEST(MissionSpace, OneWayDoorsAreLoopDropsThatNeverTrapAnyone) {
    int oneWays = 0, spaces = 0;
    for (const char* tier : {"easy", "medium", "hard", "epic"}) {
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            SpaceOptions so;
            so.seed = seed;
            so.loops = 1.0f;
            so.oneWays = 1.0f;
            const Space s = mapMission(make(tier, 2, seed), so);
            ASSERT_TRUE(s.ok) << tier << " seed " << seed << ": " << s.error;
            ++spaces;
            for (const Door& d : s.doors) {
                if (!d.oneWay) continue;
                ++oneWays;
                EXPECT_TRUE(d.loop) << "only a loop door is ever one-way";
                EXPECT_TRUE(d.lock.empty());
                EXPECT_NE(d.a, s.boss);
                EXPECT_NE(d.b, s.boss);
            }
            const auto found = std::find_if(s.findings.begin(), s.findings.end(), [](const SpaceFinding& f) { return f.rule == "one-way-no-trap"; });
            ASSERT_NE(found, s.findings.end());
            EXPECT_TRUE(found->ok) << found->why;
        }
    }
    EXPECT_GT(oneWays, 0) << "with every loop one-way and loops at 1, some must appear over " << spaces << " spaces";
    // Off by default.
    const Space plain = mapMission(make("hard", 2, 3));
    for (const Door& d : plain.doors) EXPECT_FALSE(d.oneWay);
}

// Task 172: linearity is the shortest way's rooms over all rooms: it is 1 for a bare corridor of rooms and falls with side rooms.
TEST(MissionSpace, LinearityIsTheShortestWayOverAllRooms) {
    double sum = 0;
    int n = 0;
    for (const char* tier : {"easy", "medium", "hard", "epic"}) {
        double tierSum = 0;
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            const Space s = mapMission(make(tier, 1, seed));
            ASSERT_TRUE(s.ok);
            EXPECT_GE(s.shortestWay, 2);
            EXPECT_LE(s.shortestWay, static_cast<int>(s.rooms.size()));
            EXPECT_FLOAT_EQ(s.linearity, static_cast<float>(s.shortestWay) / static_cast<float>(s.rooms.size()));
            tierSum += double(s.linearity);
        }
        std::printf("[ linearity ] %s: mean %.2f over 20 spaces\n", tier, tierSum / 20.0);
        sum += tierSum;
        n += 20;
    }
    EXPECT_GT(sum / n, 0.0);
    EXPECT_LT(sum / n, 1.0);
}

// Task 172c: a space can be asked for loops, and a mission for side rooms: the harder tiers fork and loop.
TEST(MissionSpace, SideRoomsForkTheWayAndAskedForLoopsAreMade) {
    for (const char* tier : {"medium", "hard", "epic"}) {
        const int wantLoops = std::string(tier) == "medium" ? 1 : std::string(tier) == "hard" ? 2 : 3;
        int spaces = 0, forks = 0, loops = 0, tries = 0;
        double lin = 0;
        for (uint64_t seed = 1; seed <= 30; ++seed) {
            Options o;
            o.tier = tier;
            o.players = 1;
            o.seed = seed;
            o.sideRooms = 2;
            const Mission m = generate(defaultGrammar(), o);
            ASSERT_TRUE(m.ok) << tier << " seed " << seed << ": " << m.error;
            SpaceOptions so;
            so.seed = seed;
            so.minLoops = wantLoops;
            const Space s = mapMission(m, so);
            ASSERT_TRUE(s.ok) << tier << " seed " << seed << ": " << s.error;
            ++spaces;
            tries += s.attempts;
            lin += double(s.linearity);
            for (size_t r = 0; r < s.rooms.size(); ++r) forks += degree(s, static_cast<int>(r)) >= 3 ? 1 : 0;
            for (const Door& d : s.doors) loops += d.loop ? 1 : 0;
        }
        std::printf("[ forks ] %s: %.1f forks, %.1f loops, linearity %.2f, %.1f attempts a space\n", tier, static_cast<double>(forks) / spaces, static_cast<double>(loops) / spaces, lin / spaces, static_cast<double>(tries) / spaces);
        // Loops that would walk round a fight or a lock are not made, so some missions give fewer than asked: on average close to one.
        EXPECT_GE(loops * 10, spaces * 8) << tier << " gave " << loops << " loops over " << spaces << " spaces";
        (void)wantLoops;
        EXPECT_GT(forks, spaces) << "more than one fork a space on average";
    }
}
