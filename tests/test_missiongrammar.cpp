// The mission grammar (kke/MissionGrammar.h, task 213): rules as data, missions that always pass the
// dependency check, the teaching chain in order, rising difficulty, player scaling, optional co-op.
#include "kke/MissionGrammar.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <set>
#include <string>

using namespace kke::dep;
using namespace kke::dep::mission;

namespace {

bool before(const Graph& g, const std::string& a, const std::string& b) { // a is an ancestor of b
    const int from = g.find(a), to = g.find(b);
    std::set<int> seen;
    std::vector<int> todo = {to};
    while (!todo.empty()) {
        const int n = todo.back();
        todo.pop_back();
        if (n == from) return true;
        if (!seen.insert(n).second) continue;
        for (int e : g.in(n)) todo.push_back(g.edges()[static_cast<size_t>(e)].from);
    }
    return false;
}

int find(const Graph& g, const std::string& label) {
    for (size_t i = 0; i < g.size(); ++i) if (g.node(static_cast<int>(i)).label == label) return static_cast<int>(i);
    return -1;
}

} // namespace

TEST(MissionGrammar, TheDefaultGrammarIsValid) {
    const auto bad = validate(defaultGrammar());
    EXPECT_TRUE(bad.empty()) << (bad.empty() ? "" : bad.front());
}

TEST(MissionGrammar, EveryTierAndPlayerCountMakesAMissionThatPassesTheCheck) {
    for (const char* tier : {"easy", "medium", "hard", "epic"}) {
        for (int players = 1; players <= 4; ++players) {
            for (uint64_t seed = 1; seed <= 12; ++seed) {
                Options o;
                o.tier = tier;
                o.players = players;
                o.seed = seed;
                const Mission m = generate(defaultGrammar(), o);
                EXPECT_EQ(m.attempts, 1) << tier << " players " << players << " seed " << seed << " needed more than one try";
                ASSERT_TRUE(m.ok) << tier << " players " << players << " seed " << seed << ": " << m.error;
                EXPECT_TRUE(check(m.graph).ok);
                EXPECT_GE(m.graph.goal(), 0);
                EXPECT_TRUE(m.report.reached[static_cast<size_t>(m.graph.goal())]);
            }
        }
    }
}

TEST(MissionGrammar, TheSameSeedMakesTheSameMissionAndOtherSeedsDiffer) {
    Options o;
    o.tier = "hard";
    o.seed = 5;
    const auto a = toJson(generate(defaultGrammar(), o).graph);
    const auto b = toJson(generate(defaultGrammar(), o).graph);
    EXPECT_EQ(a, b);
    bool differs = false;
    for (uint64_t s = 6; s < 20; ++s) { o.seed = s; differs = differs || toJson(generate(defaultGrammar(), o).graph) != a; }
    EXPECT_TRUE(differs);
}

TEST(MissionGrammar, BiggerTiersAndMorePlayersMakeBiggerMissions) {
    auto size = [](const char* tier, int players) {
        size_t sum = 0;
        for (uint64_t s = 1; s <= 10; ++s) {
            Options o;
            o.tier = tier;
            o.players = players;
            o.seed = s;
            sum += generate(defaultGrammar(), o).graph.size();
        }
        return sum;
    };
    EXPECT_LT(size("easy", 1), size("medium", 1));
    EXPECT_LT(size("medium", 1), size("hard", 1));
    EXPECT_LT(size("hard", 1), size("epic", 1));
    EXPECT_LT(size("hard", 1), size("hard", 4));
}

TEST(MissionGrammar, FoesGrowWithTheActAndWithThePlayers) {
    auto foes = [](int players, int level) {
        int sum = 0, n = 0;
        for (uint64_t s = 1; s <= 12; ++s) {
            Options o;
            o.tier = "hard";
            o.players = players;
            o.seed = s;
            const Mission m = generate(defaultGrammar(), o);
            for (const Node& node : m.graph.nodes())
                if (node.kind == NodeKind::Slay && node.label.rfind("Fight", 0) == 0 &&
                    std::find(node.tags.begin(), node.tags.end(), "level:" + std::to_string(level)) != node.tags.end()) { sum += node.amount; ++n; }
        }
        return n ? static_cast<double>(sum) / n : 0.0;
    };
    EXPECT_GT(foes(1, 2), foes(1, 0));
    EXPECT_GT(foes(4, 1), foes(1, 1));
}

TEST(MissionGrammar, EverySkillIsLearnedRepeatedCombinedAndTestedInThatOrder) {
    for (uint64_t s = 1; s <= 12; ++s) {
        Options o;
        o.tier = "hard";
        o.seed = s;
        const Mission m = generate(defaultGrammar(), o);
        ASSERT_TRUE(m.ok);
        int lessons = 0;
        for (const Node& n : m.graph.nodes()) {
            if (n.label.rfind("Learn the ", 0) != 0) continue;
            ++lessons;
            const std::string skill = n.label.substr(10, n.label.find(" in a safe") - 10);
            const int prove = find(m.graph, "Prove the " + skill + " against a foe");
            ASSERT_GE(prove, 0) << skill;
            EXPECT_TRUE(before(m.graph, n.id, m.graph.node(prove).id));
        }
        EXPECT_EQ(lessons, 2); // the three-act start rule teaches two skills; the second combines with the first
        EXPECT_GE(find(m.graph, "Use the bow together with the sword"), 0);
    }
}

TEST(MissionGrammar, CoopChestsAreOptionalAndOnlyWithFriends) {
    Options o;
    o.tier = "medium";
    o.seed = 3;
    int solo = 0;
    const Mission one = generate(defaultGrammar(), o);
    for (const Node& n : one.graph.nodes()) solo += n.minPlayers > 1;
    EXPECT_EQ(solo, 0);
    o.players = 3;
    const Mission m = generate(defaultGrammar(), o);
    ASSERT_TRUE(m.ok);
    int chests = 0;
    for (const Node& n : m.graph.nodes())
        if (n.minPlayers > 1) { ++chests; EXPECT_TRUE(n.optional); }
    EXPECT_EQ(chests, m.levels);
    EXPECT_TRUE(check(m.graph).ok);
}

TEST(MissionGrammar, KeysSitBehindTheTestThatGuardsThem) {
    bool sawKey = false;
    for (uint64_t s = 1; s <= 20; ++s) {
        Options o;
        o.tier = "hard";
        o.seed = s;
        const Mission m = generate(defaultGrammar(), o);
        for (const auto& [from, to] : m.tight) {
            sawKey = true;
            EXPECT_EQ(m.graph.node(m.graph.find(to)).kind, NodeKind::Key);
            EXPECT_TRUE(before(m.graph, from, to));
        }
    }
    EXPECT_TRUE(sawKey);
}

TEST(MissionGrammar, ABadGrammarIsNamedAndRefused) {
    Grammar g;
    std::string why;
    ASSERT_TRUE(fromJson(nlohmann::json::parse(R"({"start":"A","terminals":{"T":{"kind":"goal"}},
        "rules":[{"name":"a","lhs":"A","grow":true,"nodes":["A","T"],"edges":[[0,1]]}]})"), g, &why)) << why;
    const auto bad = validate(g);
    ASSERT_FALSE(bad.empty());
    EXPECT_NE(bad.front().find("never end"), std::string::npos) << bad.front();
    EXPECT_FALSE(generate(g).ok);
    EXPECT_FALSE(fromJson(nlohmann::json::parse(R"({"rules":[{"lhs":"A","nodes":["T"],"edges":[{"from":0,"to":0,"kind":"bogus"}]}]})"), g, &why));
}

TEST(MissionGrammar, AGrammarSurvivesAJsonRoundTripAndMakesTheSameMission) {
    Grammar copy;
    std::string why;
    ASSERT_TRUE(fromJson(toJson(defaultGrammar()), copy, &why)) << why;
    Options o;
    o.tier = "hard";
    o.seed = 9;
    EXPECT_EQ(toJson(generate(defaultGrammar(), o).graph), toJson(generate(copy, o).graph));
}
