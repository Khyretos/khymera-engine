// khy_server's scripts role (issue #43, docs/SERVER_HOSTING.md "Scripts"):
// sv_ scripts run headless, what they spawn reaches every client, and
// net.send works both ways, over a loopback network.

#include "TestEnv.h"
#include "khy/RigidWorld.h"
#include "khy/Steps.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptCalls.h"
#include "khy/ScriptStore.h"
#include "khy/ScriptTables.h"
#include "khy/ScriptVM.h"
#include "khy/net/NetSession.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/net/SecureTransport.h"
#include "khy/net/Transport.h"
#include "khy/server/DedicatedServer.h"
#include "khy/server/ServerScripts.h"
#include "khy/storage/Store.h"

#include <gtest/gtest.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include "TestOptional.h"

using namespace khy::server;
using namespace khy::net;

namespace {

std::string tempDir(const char* name) {
    const auto dir = khy_test::tempRoot() / ("khy_scripts_test_" + std::string(name));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir.string();
}

void write(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

struct Game {
    LoopbackNetwork net;
    LoopbackTransport serverT{ net };
    std::unique_ptr<DedicatedServer> server;
    LoopbackTransport clientT{ net };
    SecureTransport clientSecure{ clientT }; // a server's connections are always encrypted
    std::unique_ptr<NetClient> client;
    std::map<uint16_t, SpawnMsg> spawns;
    std::vector<uint16_t> despawns;
    std::vector<GameEventMsg> events;
    std::vector<BreakMsg> breaks;
    std::vector<glm::vec3> corrections;
    std::vector<std::string> logs, warnings;
    double now = 0;

    explicit Game(ServerConfig c) {
        server = std::make_unique<DedicatedServer>(std::move(c), serverT);
        server->log = [this](const std::string& s) { logs.push_back(s); };
        server->warn = [this](const std::string& s) { warnings.push_back(s); };
        std::vector<std::string> errors;
        EXPECT_TRUE(server->start(errors)) << (errors.empty() ? "" : errors.front());
    }
    ~Game() {
        // Before the logs it writes to go.
        client.reset();
        server.reset();
    }
    void join(const std::string& name) {
        client = std::make_unique<NetClient>(clientSecure);
        client->onSpawn = [this](const SpawnMsg& m) { spawns[m.id] = m; };
        client->onDespawn = [this](uint16_t id) { despawns.push_back(id); };
        client->onEvent = [this](const GameEventMsg& e) { events.push_back(e); };
        client->onBreak = [this](const BreakMsg& m) { breaks.push_back(m); };
        client->onCorrection = [this](const glm::vec3& p) { corrections.push_back(p); };
        EXPECT_TRUE(client->connect("localhost", server->config().port, name, ""));
    }
    void run(double seconds) {
        for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, seconds, 1.0 / 60.0)) {
            now += 1.0 / 60.0;
            net.advance(1.0 / 60.0);
            server->update(now);
            if (client) client->update(now);
        }
    }
    bool logged(const std::string& text) const {
        for (const std::string& l : logs)
            if (l.find(text) != std::string::npos) return true;
        return false;
    }
};

ServerConfig scriptsConfig(const std::string& dir) {
    ServerConfig c;
    c.port = 6100;
    c.maxPlayers = 4;
    c.saveDir = dir + "/save";
    c.scripts = dir + "/scripts";
    c.roles = { "players", "scripts", "leaderboard" };
    std::filesystem::create_directories(c.scripts);
    return c;
}

std::vector<uint8_t> scriptMessage(const std::string& name, const std::string& valueBytes) {
    std::vector<uint8_t> p(name.begin(), name.end());
    p.push_back(0);
    p.insert(p.end(), valueBytes.begin(), valueBytes.end());
    return p;
}

} // namespace

TEST(ServerScripts, OnlyServerRealmScriptsRun) {
    const std::string dir = tempDir("realms");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_rules.lua", "print('sv here')");
    write(c.scripts + "/sh_shared.lua", "print('sh here')");
    write(c.scripts + "/cl_hud.lua", "print('cl here')");
    write(c.scripts + "/menu.lua", "ui.open('<p/>')"); // a player's script: no ui on a server
    Game g(c);
    g.run(0.1);
    EXPECT_TRUE(g.logged("sv here"));
    EXPECT_TRUE(g.logged("sh here"));
    EXPECT_FALSE(g.logged("cl here"));
    ASSERT_NE(g.server->scripts(), nullptr);
    EXPECT_EQ(g.server->scripts()->scripts(), (std::vector<std::string>{ "sh_shared.lua", "sv_rules.lua" }));
    EXPECT_TRUE(g.warnings.empty()) << g.warnings.front();
}

TEST(ServerScripts, MissingFolderRefusesToStart) {
    ServerConfig c = scriptsConfig(tempDir("nofolder"));
    c.scripts += "/nope";
    LoopbackNetwork net;
    LoopbackTransport t(net);
    DedicatedServer s(c, t);
    std::vector<std::string> errors;
    EXPECT_FALSE(s.start(errors));
    ASSERT_FALSE(errors.empty());
    EXPECT_NE(errors.front().find("no folder"), std::string::npos);
}

#if KHY_ENABLE_JOLT
TEST(ServerScripts, SpawnsReachPlayersAndMoveInSnapshots) {
    const std::string dir = tempDir("spawns");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_crates.lua", R"lua(
        floor = physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        crates = {}
        hook.Add("PlayerJoin", "crates", function(id, name)
            print("hello " .. name .. " (" .. id .. ")")
            crates[id] = physics.box{ pos = Vec(0, 3, 0), size = Vec(1, 1, 1), color = Vec(1, 0, 0) }
        end)
        hook.Add("PlayerLeave", "crates", function(id, name)
            physics.remove(crates[id])
            print("bye " .. name)
        end)
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(1.0);
    EXPECT_TRUE(g.logged("hello Kees (1)"));
    ASSERT_EQ(g.spawns.size(), 2u); // the floor and the crate
    uint16_t crate = 0;
    for (const auto& [id, m] : g.spawns) {
        EXPECT_EQ(m.kind, khy::script_net::kSpawnBody);
        const auto b = khy::script_net::decodeBody(m.desc);
        KHY_ASSERT_HAS_VALUE(b);
        if (!b->isStatic) crate = id;
    }
    ASSERT_NE(crate, 0);
    // The crate falls on the server and lands on the floor; the client
    // sees it in snapshots (the static floor needs none).
    g.run(2.0);
    NetBodyState s;
    ASSERT_TRUE(g.client->body(crate, g.now, s));
    EXPECT_NEAR(s.position.y, 0.5f, 0.1f);
    EXPECT_EQ(g.client->bodyIds().size(), 1u);
    EXPECT_EQ(g.server->scripts()->bodyCount(), 2u);

    g.client->disconnect();
    g.run(0.5);
    EXPECT_TRUE(g.logged("bye Kees"));
    EXPECT_EQ(g.server->scripts()->bodyCount(), 1u);
}

// physics.box{yaw = ...}: a turned wall (blockout.boxes gives one per turned brush) collides turned, and players get
// the turn in its description.
TEST(ServerScripts, ATurnedBoxCollidesTurned) {
    const std::string dir = tempDir("turned");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_wall.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        physics.box{ pos = Vec(0, 1, 0), size = Vec(6, 2, 0.5), yaw = 45, static = true }
        crate = physics.box{ pos = Vec(1.5, 4, -1.5), size = Vec(0.5, 0.5, 0.5) }
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(3.0);
    uint16_t crate = 0;
    int turned = 0;
    for (const auto& [id, m] : g.spawns) {
        const auto b = khy::script_net::decodeBody(m.desc);
        KHY_ASSERT_HAS_VALUE(b);
        if (!b->isStatic) crate = id;
        const glm::quat want = glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0));
        turned += std::abs(glm::dot(b->rotation, want)) > 0.9999f;
    }
    EXPECT_EQ(turned, 1);
    ASSERT_NE(crate, 0);
    NetBodyState s;
    ASSERT_TRUE(g.client->body(crate, g.now, s));
    EXPECT_NEAR(s.position.y, 2.25f, 0.1f) << "it lands on the wall running along (1, 0, -1), not on the floor beside an unturned one";
}

// physics.setPosition: a body goes straight to the place, standing still and awake (it falls from there), turned when a turn is
// given; a place that is not three numbers and a body that is not the script's are refused. The players see it there.
TEST(ServerScripts, SetPositionPutsABodyThereStandingStill) {
    const std::string dir = tempDir("teleport");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_teleport.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        local crate = physics.box{ pos = Vec(0, 6, 0), size = Vec(1, 1, 1), velocity = Vec(3, 0, 0) }
        local n = 0
        hook.Add("Tick", "move", function()
            n = n + 1
            if n ~= 30 then return end
            physics.setPosition(crate, Vec(10, 4, -3), Vec(0, 90, 0))
            local p, v, r = physics.position(crate), physics.velocity(crate), physics.rotation(crate)
            print(string.format("AT %.2f %.2f %.2f SPEED %.2f YAW %.0f", p.x, p.y, p.z, v:length(), r.y))
            print("REFUSED", pcall(physics.setPosition, crate, Vec(0 / 0, 0, 0)), pcall(physics.setPosition, crate, { x = 1 }),
                  pcall(physics.setPosition, 987654, Vec(0, 0, 0)))
            physics.setPosition(crate, Vec(10, 4, -3)) -- no turn given: it keeps the one it has
            print(string.format("KEPT %.0f", physics.rotation(crate).y))
        end)
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(4.0);
    EXPECT_TRUE(g.logged("AT 10.00 4.00 -3.00 SPEED 0.00 YAW 90"));
    EXPECT_TRUE(g.logged("KEPT 90"));
    std::string refused;
    for (const std::string& l : g.logs)
        if (l.find("REFUSED") != std::string::npos) refused = l;
    EXPECT_EQ(refused.find("true"), std::string::npos) << refused;
    EXPECT_NE(refused.find("false"), std::string::npos) << refused;
    uint16_t crate = 0;
    for (const auto& [id, m] : g.spawns) {
        const auto b = khy::script_net::decodeBody(m.desc);
        KHY_ASSERT_HAS_VALUE(b);
        if (!b->isStatic) crate = id;
    }
    ASSERT_NE(crate, 0);
    NetBodyState s;
    ASSERT_TRUE(g.client->body(crate, g.now, s));
    EXPECT_NEAR(s.position.x, 10.0f, 0.2f) << "it stays where it was put, not carried on by the speed it had";
    EXPECT_NEAR(s.position.y, 0.5f, 0.1f) << "awake: it fell from there to the floor";
    EXPECT_NEAR(s.position.z, -3.0f, 0.2f);
}

// G42: physics.capsule, wedge and hull, and a turn from rot (pitch, yaw, roll) or quat. Each reaches the players as the
// shape it is, and collides as that shape: a box slides down the wedge's slope, a capsule laid on its side rests on
// its round side, a tetrahedron rests on its flat face.
TEST(ServerScripts, CapsulesWedgesAndHullsCollideAsTheirShapes) {
    const std::string dir = tempDir("shapes");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_shapes.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true, friction = 0 }
        -- the slope rises toward +z: from y 0 at z -2 to y 2 at z 2
        physics.wedge{ pos = Vec(0, 1, 0), size = Vec(4, 2, 4), static = true, friction = 0 }
        physics.box{ pos = Vec(0, 1.5, 0), size = Vec(0.4, 0.4, 0.4), friction = 0 }
        physics.capsule{ pos = Vec(6, 1, 0), radius = 0.3, height = 2, rot = Vec(0, 0, 90) }
        physics.hull{ pos = Vec(-6, 1, 0), points = { Vec(0, 0, 0), Vec(1, 0, 0), Vec(0, 0, 1), Vec(0, 1, 0) } }
        physics.box{ pos = Vec(10, 0.5, 6), size = Vec(1, 1, 1), static = true, quat = { x = 0, y = 0.38268343, z = 0, w = 0.92387953 } }
        physics.box{ pos = Vec(12, 0.5, 6), size = Vec(1, 1, 1), static = true, rot = Vec(0, 45, 0) }
        local ok, err = pcall(physics.hull, { points = { Vec(0, 0, 0), Vec(1, 0, 0), Vec(0, 1, 0) } })
        assert(not ok and tostring(err):find("4 to 64 points"), tostring(err))
        local ok2, err2 = pcall(physics.hull, { points = { Vec(0, 0, 0), Vec(1, 0, 0), Vec(0, 0, 1), Vec(1, 0, 1) } })
        assert(not ok2 and tostring(err2):find("flat"), tostring(err2))
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(4.0);
    EXPECT_TRUE(g.warnings.empty()) << g.warnings.front();
    uint16_t slider = 0, capsule = 0, hull = 0;
    int wedges = 0, turned = 0;
    const glm::quat yaw45 = glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0));
    for (const auto& [id, m] : g.spawns) {
        const auto b = khy::script_net::decodeBody(m.desc);
        KHY_ASSERT_HAS_VALUE(b);
        using Shape = khy::script_net::BodySpawn::Shape;
        if (b->shape == Shape::Hull && b->isStatic) wedges += b->points.size() == 6;
        if (b->shape == Shape::Box && !b->isStatic) slider = id;
        if (b->shape == Shape::Capsule) {
            capsule = id;
            EXPECT_NEAR(b->radius, 0.3f, 1e-6f);
            EXPECT_NEAR(b->halfHeight, 0.7f, 1e-6f) << "height 2 end to end: 0.3 cap, 1.4 straight, 0.3 cap";
        }
        if (b->shape == Shape::Hull && !b->isStatic) {
            hull = id;
            EXPECT_EQ(b->points.size(), 4u);
        }
        if (b->shape == Shape::Box && b->isStatic && b->position.x > 9.0f) turned += std::abs(glm::dot(b->rotation, yaw45)) > 0.9999f;
    }
    EXPECT_EQ(wedges, 1);
    EXPECT_EQ(turned, 2) << "quat and rot = Vec(0, 45, 0) give the same turn as yaw = 45";
    ASSERT_NE(slider, 0);
    ASSERT_NE(capsule, 0);
    ASSERT_NE(hull, 0);
    NetBodyState s;
    ASSERT_TRUE(g.client->body(slider, g.now, s));
    EXPECT_LT(s.position.z, -1.0f) << "it slid down the slope toward -z";
    ASSERT_TRUE(g.client->body(capsule, g.now, s));
    EXPECT_NEAR(s.position.y, 0.3f, 0.05f) << "laid on its side, it rests on its radius";
    ASSERT_TRUE(g.client->body(hull, g.now, s));
    EXPECT_NEAR(s.position.y, 0.0f, 0.05f) << "the tetrahedron rests on its flat face (the points are around pos)";
}

// b40: collision layers reach the players. A body on layer 2 that touches only layer 2 falls through the floor (layer 1)
// on the server and in each player's copy; one that touches every layer stays on it.
TEST(ServerScripts, CollisionLayersAreSentToPlayers) {
    const std::string dir = tempDir("layers");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_layers.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        physics.box{ pos = Vec(-2, 1, 0), size = Vec(0.5, 0.5, 0.5), layers = 2, collidesWith = 2 }
        physics.box{ pos = Vec(2, 1, 0), size = Vec(0.5, 0.5, 0.5), layers = 2 }
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(1.0);
    EXPECT_TRUE(g.warnings.empty()) << g.warnings.front();
    uint16_t ghost = 0, solid = 0;
    for (const auto& [id, m] : g.spawns) {
        const auto b = khy::script_net::decodeBody(m.desc);
        KHY_ASSERT_HAS_VALUE(b);
        if (b->isStatic) {
            EXPECT_EQ(b->layers, 1u);
            EXPECT_EQ(b->collidesWith, ~0u);
            continue;
        }
        EXPECT_EQ(b->layers, 2u);
        (b->collidesWith == 2u ? ghost : solid) = id;
    }
    ASSERT_NE(ghost, 0);
    ASSERT_NE(solid, 0);
    NetBodyState s;
    ASSERT_TRUE(g.client->body(ghost, g.now, s));
    EXPECT_LT(s.position.y, -2.0f) << "touches only layer 2: it falls through the floor";
    ASSERT_TRUE(g.client->body(solid, g.now, s));
    EXPECT_NEAR(s.position.y, 0.25f, 0.05f) << "touches every layer: it rests on the floor";
}

// G13: breakable.box on the server; a player's copy breaks along its bonds.
TEST(ServerScripts, BreakablesBreakOnTheServerAndPlayersFollow) {
    const std::string dir = tempDir("breakables");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_glass.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        pane = breakable.box{ pos = Vec(0, 1, 0), size = Vec(1.4, 2, 0.1), material = "glass", arm = 0.2, seed = 5 }
        shared.pane = pane
        hook.Add("Break", "glass", function(id) print("broke " .. id .. " into " .. breakable.pieces(id)) end)
        hook.Add("PlayerJoin", "shoot", function()
            physics.sphere{ pos = Vec(0, 1.1, -3), radius = 0.2, velocity = Vec(0, 0, 18), density = 7800 }
        end)
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(2.0);
    EXPECT_TRUE(g.logged("broke 1 into"));
    uint16_t paneNet = 0;
    for (const auto& [id, m] : g.spawns)
        if (m.kind == khy::script_net::kSpawnRigidBox) paneNet = id;
    ASSERT_NE(paneNet, 0);
    ASSERT_FALSE(g.breaks.empty());
    // The player's game builds the same pane and follows the server's bonds.
    khy::RigidWorld w;
    khy::ScriptBreakables mine(w);
    const auto desc = khy::script_net::decodeRigidBox(g.spawns.at(paneNet).desc);
    KHY_ASSERT_HAS_VALUE(desc);
    const uint32_t copy = mine.make(*desc, "(host)");
    ASSERT_NE(copy, 0u);
    mine.rigid().setBreakableFollower(copy, true);
    khy::RigidBreakables& server = g.server->scripts()->breakables()->rigid();
    for (const BreakMsg& m : g.breaks) {
        EXPECT_EQ(m.id, paneNet);
        ASSERT_EQ(m.seed, mine.rigid().breakableSeed(copy));
        mine.rigid().applyBrokenBorders(copy, std::vector<std::pair<uint32_t, uint32_t>>(m.borders.begin(), m.borders.end()));
    }
    EXPECT_GT(server.bodyCount(1), 1u);
    EXPECT_EQ(mine.rigid().bodyCount(copy), server.bodyCount(1));
    // Removing it removes it for the players.
    g.server->command("lua breakable.remove(shared.pane)");
    g.run(0.3);
    EXPECT_NE(std::find(g.despawns.begin(), g.despawns.end(), paneNet), g.despawns.end());
}

// G13 (#45): what scripts spawned survives a restart: where it lies, what
// broke, and what was made during play.
TEST(ServerScripts, TheWorldIsSavedAndComesBackAfterARestart) {
    const std::string dir = tempDir("worldsave");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_level.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        crate = physics.box{ pos = Vec(0, 4, 0), size = Vec(1, 1, 1) }
        pane = breakable.box{ pos = Vec(4, 1, 0), size = Vec(1.4, 2, 0.1), material = "glass", arm = 0.2, seed = 5 }
        shared.crate, shared.pane = crate, pane
        hook.Add("Break", "lvl", function(id) print("broke " .. id) end)
        hook.Add("Restore", "lvl", function(id, kind, key) print("restored " .. kind .. " " .. key) end)
        hook.Add("PlayerJoin", "lvl", function()
            physics.sphere{ pos = Vec(4, 1.1, -3), radius = 0.2, velocity = Vec(0, 0, 18), density = 7800 }
            physics.box{ pos = Vec(-5, 0.5, 2), size = Vec(1, 1, 1), color = Vec(0, 1, 0) } -- built during play
        end)
    )lua");
    size_t piecesBefore = 0;
    {
        Game g(c);
        g.join("Kees");
        g.run(3.0);
        ASSERT_TRUE(g.logged("broke 1"));
        piecesBefore = g.server->scripts()->breakables()->rigid().bodyCount(1);
        EXPECT_GT(piecesBefore, 1u);
        g.server->stop("restart");
    }
    // A fresh server on the same store: the crate lies where it fell (not
    // back up at 4 m), the pane is still broken (no new Break), and the
    // box built during play is rebuilt for its script.
    Game g(c);
    g.run(0.05);
    EXPECT_FALSE(g.logged("broke 1"));
    EXPECT_TRUE(g.logged("restored body sv_level.lua#4")) << "the play-time box: floor #0, crate #1, pane #2, ball #3, box #4";
    EXPECT_TRUE(g.logged("restored body sv_level.lua#3")); // the ball, where it rolled
    EXPECT_EQ(g.server->scripts()->restoredCount(), 5u);
    g.server->command("lua khy.log('crate y', physics.position(shared.crate).y)");
    float y = 99.0f;
    for (const std::string& l : g.logs)
        if (l.find("crate y") != std::string::npos) y = std::stof(l.substr(l.find("crate y") + 8));
    EXPECT_NEAR(y, 0.5f, 0.1f);
    EXPECT_EQ(g.server->scripts()->breakables()->rigid().bodyCount(1), piecesBefore);
    EXPECT_NE(g.server->command("world").find("5 object(s) restored"), std::string::npos) << g.server->command("world");
    // world reset: the next start is fresh.
    g.server->command("world reset");
    g.server->stop("restart");
    Game fresh(c);
    fresh.run(0.05);
    EXPECT_EQ(fresh.server->scripts()->restoredCount(), 0u);
}

TEST(ServerScripts, ReturningPlayersStartWhereTheyLeft) {
    const std::string dir = tempDir("return");
    ServerConfig c = scriptsConfig(dir);
    {
        Game g(c);
        g.join("Kees");
        for (int i = 0; i < 120; ++i) { // walk to (6, 0, 3)
            NetPlayerState st;
            st.position = { 6.0f * float(i) / 119.0f, 0.0f, 3.0f * float(i) / 119.0f };
            g.client->setLocalState(st);
            g.run(1.0 / 60.0);
        }
        g.run(1.5); // the server tracks positions once a second
        g.client->disconnect();
        g.run(0.5);
        g.server->stop("bye");
    }
    Game g(c);
    g.join("kees"); // names are case folded
    g.run(0.5);
    ASSERT_FALSE(g.corrections.empty());
    EXPECT_NEAR(g.corrections.front().x, 6.0f, 0.2f);
    EXPECT_NEAR(g.corrections.front().z, 3.0f, 0.2f);
    EXPECT_TRUE(g.logged("kees is back"));
    // States from the spawn are refused until the game moves the player there.
    NetPlayerState spawn;
    g.client->setLocalState(spawn);
    g.run(0.3);
    NetPlayerState there;
    there.position = g.corrections.front();
    g.client->setLocalState(there);
    g.run(0.3);
    const auto players = g.server->game()->players(g.now);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_NEAR(players.front().state.position.x, 6.0f, 0.3f);
}

TEST(ServerScripts, PlayersPushWhatScriptsSpawn) {
    const std::string dir = tempDir("push");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_ball.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        ball = physics.sphere{ pos = Vec(0, 0.3, 0), radius = 0.3 }
        hook.Add("Think", "watch", function() shared.x = physics.position(ball).x end)
    )lua");
    Game g(c);
    g.join("Pusher");
    g.run(0.5);
    // Walk through where the ball is, from the left.
    for (int i = 0; i < 90; ++i) {
        NetPlayerState st;
        st.position = { -2.0f + static_cast<float>(i) * (4.0f / 90.0f), 0.0f, 0.0f };
        st.velocity = { 3.0f, 0.0f, 0.0f };
        g.client->setLocalState(st);
        g.run(1.0 / 60.0);
    }
    g.run(0.5);
    g.server->command("lua khy.log('ball x', shared.x)");
    bool pushed = false;
    for (const std::string& l : g.logs)
        if (l.find("ball x") != std::string::npos) pushed = std::stof(l.substr(l.find("ball x") + 7)) > 0.3f;
    EXPECT_TRUE(pushed) << "the player's capsule should have pushed the ball along +x";
}
#endif

TEST(ServerScripts, NetMessagesBothWaysAndServerScores) {
    const std::string dir = tempDir("messages");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_score.lua", R"lua(
        hook.Add("NetMessage", "score", function(name, data, from)
            if name ~= "finished" then return end
            server.score("race", from, data.time)
            net.send("rank", { best = server.top("race", 1)[1].score }, from)
            server.say("someone finished")
        end)
    )lua");
    Game g(c);
    g.join("Runner");
    g.run(0.5);
    // The bytes a game's net.send makes of { time = 42 }: the server's own
    // net.send makes the same (ScriptVM::encodeValue), so capture those.
    ASSERT_TRUE(g.server->scripts()->vm().runString("net.send('selftest', { time = 42 })", "probe"));
    g.run(0.3);
    std::vector<uint8_t> encoded;
    for (const GameEventMsg& e : g.events)
        if (e.kind == khy::script_net::kScriptEvent && e.payload.size() > 9 && std::string(e.payload.begin(), e.payload.begin() + 8) == "selftest")
            encoded.assign(e.payload.begin() + 9, e.payload.end());
    ASSERT_FALSE(encoded.empty()) << "the server's net.send should reach the player";
    g.events.clear();

    g.client->sendEvent(khy::script_net::kScriptEvent, scriptMessage("finished", std::string(encoded.begin(), encoded.end())));
    g.run(0.5);
    bool rank = false, said = false;
    for (const GameEventMsg& e : g.events) {
        if (e.kind == khy::script_net::kScriptEvent && std::string(e.payload.begin(), e.payload.begin() + 4) == "rank") rank = true;
        if (e.kind == kEventServerMessage && std::string(e.payload.begin(), e.payload.end()) == "someone finished") said = true;
    }
    EXPECT_TRUE(rank);
    EXPECT_TRUE(said);
    const auto top = g.server->leaderboards().top("race", 1);
    ASSERT_EQ(top.size(), 1u);
    EXPECT_EQ(top[0].name, "Runner");
    EXPECT_EQ(top[0].score, 42);
    EXPECT_TRUE(g.warnings.empty()) << g.warnings.front();
}

TEST(ServerScripts, BrokenAndRunawayScriptsDontStopTheServer) {
    const std::string dir = tempDir("broken");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_a_syntax.lua", "this is not lua");
    write(c.scripts + "/sv_b_loop.lua", "hook.Add('Think', 'spin', function() while true do end end)");
    write(c.scripts + "/sv_c_fine.lua", "hook.Add('Think', 'ok', function() shared.alive = (shared.alive or 0) + 1 end)");
    Game g(c);
    g.run(0.5);
    EXPECT_GE(g.warnings.size(), 2u); // the syntax error and the stopped loop
    g.server->command("lua khy.log('alive', shared.alive > 10)");
    EXPECT_TRUE(g.logged("alive true"));
    const std::string list = g.server->command("scripts");
    EXPECT_NE(list.find("sv_b_loop.lua  STOPPED"), std::string::npos) << list;

    // Fixed and reloaded from the console.
    write(c.scripts + "/sv_b_loop.lua", "print('fixed')");
    EXPECT_EQ(g.server->command("reload sv_b_loop.lua").rfind("reloaded 1", 0), 0u);
    EXPECT_TRUE(g.logged("fixed"));
}

TEST(ServerScripts, SaveInTheServersStoreAcrossRestarts) {
    const std::string dir = tempDir("store");
    ServerConfig c = scriptsConfig(dir);
    c.game = "racer";
    write(c.scripts + "/sv_days.lua", "day = store.add('world.day') print('day ' .. day)");
    {
        Game g(c);
        g.run(0.1);
        EXPECT_TRUE(g.logged("day 1"));
    }
    Game again(c); // a restart
    again.run(0.1);
    EXPECT_TRUE(again.logged("day 2"));
    EXPECT_TRUE(again.server->store()->get("lua.racer", "world.day").has_value()); // the game's own collection
}

// net.call / net.handle (khy/ScriptCalls.h): a player's script asks, the
// server's answers, refuses or fails, and a failed handler leaves nothing
// behind (docs/SCRIPTING.md "Calls").
namespace {

// A player's side of it: a ScriptVM with net.call over the game's client.
struct Caller {
    khy::ScriptVM vm;
    std::unique_ptr<khy::ScriptCalls> calls;
    std::unique_ptr<khy::ScriptTables> tables;
    std::vector<std::string> printed;
    Game& g;
    explicit Caller(Game& game) : g(game) {
        vm.printSink = [this](const std::string&, const std::string& text) { printed.push_back(text); };
        calls = std::make_unique<khy::ScriptCalls>(vm, khy::ScriptCalls::Link{
            [] { return false; },
            [this](const std::vector<uint8_t>& bytes) {
                if (!g.client || g.client->status() != NetClient::Status::Connected) return false;
                g.client->sendEvent(khy::script_net::kScriptCall, bytes);
                return true;
            },
            {},
            [] { return 1; },
            {},
        });
        calls->bind();
        tables = std::make_unique<khy::ScriptTables>(vm, khy::ScriptTables::Link{
            [] { return false; },
            [this] { return g.client && g.client->status() == NetClient::Status::Connected; },
            [this](uint16_t kind, const std::vector<uint8_t>& bytes) { g.client->sendEvent(kind, bytes); },
            {},
        });
        tables->bind();
    }
    ~Caller() { // before the vm their callbacks live in
        calls.reset();
        tables.reset();
    }
    void run(double seconds) {
        for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, seconds, 1.0 / 60.0)) {
            g.run(1.0 / 60.0);
            for (const GameEventMsg& e : g.events) {
                if (e.kind == khy::script_net::kScriptReply) calls->replyReceived(e.payload);
                if (e.kind == khy::net::kTableRows) tables->received(e.kind, 0, e.payload);
            }
            std::erase_if(g.events, [](const GameEventMsg& e) { return e.kind == khy::script_net::kScriptReply || e.kind == khy::net::kTableRows; });
            calls->update(g.now);
            tables->update();
        }
    }
    bool said(const std::string& text) const { return std::find(printed.begin(), printed.end(), text) != printed.end(); }
};

} // namespace

TEST(ServerScripts, CallsGetAnAnswerOrARefusal) {
    const std::string dir = tempDir("calls");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_courts.lua", R"lua(
        local seats = 0
        net.handle("join_court", function(data, from)
            if data.court ~= 3 then return nil, "there is no court " .. data.court end
            seats = seats + 1
            return { seat = seats, player = from }
        end)
        net.handle("broken", function() error("oops") end)
    )lua");
    Game g(c);
    g.join("Kees");
    Caller p(g);
    p.run(0.5);
    ASSERT_TRUE(p.vm.runString(R"lua(
        net.call("join_court", { court = 3 }, function(ok, a) print("join", ok, a.seat, a.player) end)
        net.call("join_court", { court = 9 }, function(ok, why) print("court 9", ok, why) end)
        net.call("broken", {}, function(ok, why) print("broken", ok, why) end)
        net.call("nobody", {}, function(ok, why) print("nobody", ok, why) end)
    )lua", "player"));
    EXPECT_EQ(p.calls->waiting(), 4u);
    p.run(0.5);
    EXPECT_TRUE(p.said("join\ttrue\t1\t1")) << (p.printed.empty() ? "" : p.printed.front());
    EXPECT_TRUE(p.said("court 9\tfalse\tthere is no court 9"));
    EXPECT_TRUE(p.said("broken\tfalse\tthe server's handler for 'broken' failed"));
    EXPECT_TRUE(p.said("nobody\tfalse\tno handler for 'nobody' on the server"));
    EXPECT_EQ(p.calls->waiting(), 0u);
    // The handler's error is in the server's log, not sent to the player.
    bool logged = false;
    for (const std::string& w : g.warnings) logged |= w.find("oops") != std::string::npos;
    EXPECT_TRUE(logged);
}

TEST(ServerScripts, ARefusedCallUndoesWhatItDid) {
    const std::string dir = tempDir("calls_undo");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_undo.lua", R"lua(
        net.handle("try", function(data, from)
            physics.box{ pos = Vec(0, 5, 0) }
            net.send("made_a_box", {})
            server.score("wins", from, 7)
            store.save("court", data.court)
            if data.keep then return true end
            return nil, "changed my mind"
        end)
    )lua");
    Game g(c);
    g.join("Kees");
    Caller p(g);
    p.run(0.5);
    const size_t spawnsBefore = g.spawns.size();
    const std::string collection = khy::ScriptStore::collectionFor(g.server->config().game);
    ASSERT_TRUE(p.vm.runString(R"lua(net.call("try", { court = 3 }, function(ok, why) print("try", ok, why) end))lua", "player"));
    p.run(0.5);
    EXPECT_TRUE(p.said("try\tfalse\tchanged my mind"));
    EXPECT_EQ(g.spawns.size(), spawnsBefore);
    EXPECT_EQ(g.server->scripts()->bodyCount(), 0u);
    EXPECT_TRUE(g.server->leaderboards().top("wins", 1).empty());
    EXPECT_FALSE(g.server->store()->get(collection, "court").has_value());
    for (const GameEventMsg& e : g.events)
        EXPECT_FALSE(e.kind == khy::script_net::kScriptEvent && std::string(e.payload.begin(), e.payload.begin() + 10) == "made_a_box");

    // The same call kept: all of it happens.
    ASSERT_TRUE(p.vm.runString(R"lua(net.call("try", { court = 4, keep = true }, function(ok) print("kept", ok) end))lua", "player"));
    p.run(0.5);
    EXPECT_TRUE(p.said("kept\ttrue"));
    EXPECT_EQ(g.spawns.size(), spawnsBefore + 1);
    EXPECT_EQ(g.server->scripts()->bodyCount(), 1u);
    ASSERT_EQ(g.server->leaderboards().top("wins", 1).size(), 1u);
    EXPECT_TRUE(g.server->store()->get(collection, "court").has_value());
    bool sent = false;
    for (const GameEventMsg& e : g.events)
        sent |= e.kind == khy::script_net::kScriptEvent && e.payload.size() >= 10 && std::string(e.payload.begin(), e.payload.begin() + 10) == "made_a_box";
    EXPECT_TRUE(sent);
}

TEST(ServerScripts, CallsWithoutAnAnswerStillEnd) {
    // A server with no scripts says so at once; a lost connection answers too.
    const std::string dir = tempDir("calls_none");
    ServerConfig c = scriptsConfig(dir);
    c.roles = { "players" };
    Game g(c);
    g.join("Kees");
    Caller p(g);
    p.run(0.5);
    ASSERT_TRUE(p.vm.runString(R"lua(net.call("anything", 1, function(ok, why) print(ok, why) end))lua", "player"));
    p.run(0.5);
    EXPECT_TRUE(p.said("false\tthis server runs no scripts, so nothing answers 'anything'"));

    ASSERT_TRUE(p.vm.runString(R"lua(net.call("anything", 1, function(ok, why) print("gone", ok, why) end))lua", "player"));
    p.calls->disconnected("the connection to the server was lost");
    EXPECT_TRUE(p.said("gone\tfalse\tthe connection to the server was lost"));

    // Not connected: nothing is sent and false comes back at once.
    g.client->disconnect();
    p.run(0.2);
    ASSERT_TRUE(p.vm.runString(R"lua(print("sent", net.call("anything", 1, function() end)))lua", "player"));
    EXPECT_TRUE(p.said("sent\tfalse"));
}

TEST(ScriptCalls, DamagedBytesAreRefused) {
    using khy::ScriptCalls;
    const auto call = ScriptCalls::encodeCall({ 7, "join", "x" });
    const auto back = ScriptCalls::decodeCall(call);
    KHY_ASSERT_HAS_VALUE(back);
    EXPECT_EQ(back->id, 7u);
    EXPECT_EQ(back->name, "join");
    EXPECT_EQ(back->value, "x");
    const auto reply = ScriptCalls::decodeReply(ScriptCalls::encodeReply({ 9, ScriptCalls::Status::Refused, "y" }));
    KHY_ASSERT_HAS_VALUE(reply);
    EXPECT_EQ(reply->status, ScriptCalls::Status::Refused);
    EXPECT_FALSE(ScriptCalls::decodeCall({ 1, 0, 0, 0 }).has_value());          // no name
    EXPECT_FALSE(ScriptCalls::decodeCall({ 1, 0, 0, 0, 0, 1 }).has_value());    // an empty name
    EXPECT_FALSE(ScriptCalls::decodeCall({ 1, 0, 0, 0, 'a', 'b' }).has_value()); // no end to the name
    EXPECT_FALSE(ScriptCalls::decodeReply({ 1, 0, 0, 0, 9 }).has_value());      // no such status
    EXPECT_FALSE(ScriptCalls::decodeReply({ 1, 0 }).has_value());
    // id (4 bytes), a 65-byte name, its end. Sized once: growing it with
    // insert() made GCC 16 -O3 see a memset past the first allocation.
    std::vector<uint8_t> longName(4 + 65 + 1, 'a');
    for (size_t i = 0; i < 4; ++i) longName[i] = 0;
    longName.back() = 0;
    EXPECT_FALSE(ScriptCalls::decodeCall(longName).has_value());
}

// net.table / net.watch (khy/ScriptTables.h): the server's rows reach a
// player's script, filtered, then only as they change; a refused call's
// changes never show.
TEST(ServerScripts, ScriptsPutPlayersOnCourtsAndMakeSpectatorsGhosts) {
    const std::string dir = tempDir("groups");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_courts.lua", R"lua(
        net.handle("spectate", function(data, from)
            net.setGroup(from, 9)
            net.showGroups(from, { data.court })
            net.solid(from, false)
            return { group = net.group(from) }
        end)
        net.handle("bad", function(data, from) net.setGroup(from, 70000) end)
    )lua");
    Game g(c);
    g.join("Kees");
    Caller p(g);
    p.run(0.5);
    ASSERT_TRUE(p.vm.runString(R"lua(
        net.call("spectate", { court = 1 }, function(ok, a) print("spectate", ok, a.group) end)
        net.call("bad", {}, function(ok, why) print("bad", ok) end)
    )lua", "player"));
    p.run(0.5);
    EXPECT_TRUE(p.said("spectate\ttrue\t9"));
    EXPECT_TRUE(p.said("bad\tfalse")) << "a group past 65535 is an error";
    // Players can't move themselves between groups.
    EXPECT_FALSE(p.vm.runString("net.setGroup(1, 2)", "player"));
}

TEST(ServerScripts, PlayersWatchTheServersTables) {
    const std::string dir = tempDir("tables");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_courts.lua", R"lua(
        courts = net.table("courts")
        courts:set(1, { court = 1, score = "0-0" })
        courts:set(3, { court = 3, score = "0-0" })
        net.handle("point", function(data, from)
            local row = courts:get(data.court)
            row.score = data.score
            courts:set(data.court, row)
            if data.cheat then return nil, "no" end
            return true
        end)
    )lua");
    Game g(c);
    g.join("Kees");
    Caller p(g);
    ASSERT_TRUE(p.vm.runString(R"lua(
        three = net.watch("courts", { court = 3 }, function(event, key, row, old)
            print(event, key, row and row.score, old and old.score)
        end)
    )lua", "player"));
    p.run(0.5);
    EXPECT_TRUE(p.said("insert\t3\t0-0\tnil")) << (p.printed.empty() ? "nothing" : p.printed.front());
    EXPECT_TRUE(p.said("ready\tnil\tnil\tnil") || p.said("ready"));
    EXPECT_FALSE(p.said("insert\t1\t0-0\tnil")); // court 1 isn't watched
    p.printed.clear();

    ASSERT_TRUE(p.vm.runString(R"lua(
        net.call("point", { court = 3, score = "15-0" })
        net.call("point", { court = 3, score = "99-0", cheat = true })
        net.call("point", { court = 1, score = "15-0" })
    )lua", "player"));
    p.run(0.5);
    ASSERT_EQ(p.printed.size(), 1u) << p.printed.front();
    EXPECT_EQ(p.printed[0], "update\t3\t15-0\t0-0");
    ASSERT_TRUE(p.vm.runString("print('count', three:count(), three:get(3).score, three:ready())", "player"));
    EXPECT_TRUE(p.said("count\t1\t15-0\ttrue"));
    // Players only watch: changing a table is the server's.
    EXPECT_FALSE(p.vm.runString("net.table('courts')", "player"));
}

// G13 (#46): game servers share one leaderboard server.
TEST(SharedLeaderboard, GameServersPostToOneBoardAndPlayersSeeIt) {
    LoopbackNetwork net;
    const std::string dir = tempDir("shared_board");
    auto config = [&](const char* name, uint16_t port) {
        ServerConfig c;
        c.name = name;
        c.port = port;
        c.maxPlayers = 8;
        c.saveDir = dir + "/" + name;
        c.roles = { "players" };
        return c;
    };
    // The leaderboard server: game servers with the key may post.
    ServerConfig bc = config("boards", 6300);
    bc.roles = { "players", "leaderboard" };
    bc.serviceKey = "a-long-shared-secret";
    LoopbackTransport bt{ net };
    DedicatedServer boards(bc, bt);
    std::vector<std::string> logs;
    boards.log = boards.warn = [&](const std::string& s) { logs.push_back("boards: " + s); };
    std::vector<std::string> errors;
    ASSERT_TRUE(boards.start(errors)) << (errors.empty() ? "" : errors.front());
    // Two game servers whose scripts decide scores, and one with a wrong key.
    std::vector<std::unique_ptr<LoopbackTransport>> sockets;
    auto game = [&](const char* name, uint16_t port, const std::string& key, const char* script) {
        ServerConfig c = config(name, port);
        c.roles = { "players", "scripts" };
        c.scripts = dir + "/" + name + "_scripts";
        std::filesystem::create_directories(c.scripts);
        write(c.scripts + "/sv_score.lua", script);
        c.leaderboardServer = "localhost:6300";
        c.serviceKey = key;
        sockets.push_back(std::make_unique<LoopbackTransport>(net));
        auto s = std::make_unique<DedicatedServer>(c, *sockets.back());
        s->serviceTransport = [&net] { return std::make_unique<LoopbackTransport>(net); };
        s->log = s->warn = [&logs, n = std::string(name)](const std::string& l) { logs.push_back(n + ": " + l); };
        std::vector<std::string> e;
        EXPECT_TRUE(s->start(e)) << (e.empty() ? "" : e.front());
        return s;
    };
    auto a = game("arena-a", 6301, "a-long-shared-secret", "server.score('laps', 'Kees', 50)");
    auto b = game("arena-b", 6302, "a-long-shared-secret", "hook.Add('Think', 's', function() if not done then done = true; server.score('laps', 'Mayi', 70) end end)");
    auto bad = game("arena-x", 6303, "not-the-key", "server.score('laps', 'Cheater', 9999)");
    double now = 0;
    auto run = [&](double seconds) {
        for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, seconds, 1.0 / 60.0)) {
            now += 1.0 / 60.0;
            net.advance(1.0 / 60.0);
            boards.update(now);
            a->update(now);
            b->update(now);
            bad->update(now);
        }
    };
    run(2.0);
    EXPECT_TRUE(a->leaderboardLinked());
    EXPECT_TRUE(b->leaderboardLinked());
    EXPECT_FALSE(bad->leaderboardLinked());
    EXPECT_EQ(boards.serviceCount(), 2u);
    // Both arenas' scores are on the one board, best first; the wrong key's isn't.
    const auto top = boards.leaderboards().top("laps", 10);
    ASSERT_EQ(top.size(), 2u);
    EXPECT_EQ(top[0].name, "Mayi");
    EXPECT_EQ(top[1].name, "Kees");
    // Each arena's copy follows: arena A knows Mayi's score from arena B.
    run(0.5);
    const auto copy = a->leaderboards().top("laps", 10);
    ASSERT_EQ(copy.size(), 2u);
    EXPECT_EQ(copy[0].name, "Mayi");
    // A player on arena A asks: the answer comes from the shared board.
    LoopbackTransport ct{ net };
    SecureTransport cs{ ct };
    NetClient player(cs);
    std::vector<LeaderboardReply> replies;
    player.onEvent = [&](const GameEventMsg& e) {
        if (e.kind == kEventLeaderboardReply)
            if (auto r = decodeLeaderboardReply(e.payload)) replies.push_back(*r);
    };
    ASSERT_TRUE(player.connect("localhost", 6301, "Asker", ""));
    for (int i = 0; i < 60; ++i) {
        run(1.0 / 60.0);
        player.update(now);
    }
    player.sendEvent(kEventLeaderboardQuery, encode(LeaderboardQuery{ "laps", 5 }));
    for (int i = 0; i < 60; ++i) {
        run(1.0 / 60.0);
        player.update(now);
    }
    ASSERT_EQ(replies.size(), 1u);
    ASSERT_EQ(replies[0].entries.size(), 2u);
    EXPECT_EQ(replies[0].entries[0].name, "Mayi");
    // The key never shows in a log line.
    for (const std::string& l : logs) EXPECT_EQ(l.find("a-long-shared-secret"), std::string::npos) << l;
    EXPECT_EQ(bc.describe().find("a-long-shared-secret"), std::string::npos);
    player.disconnect();
    bad->stop();
    b->stop();
    a->stop();
    boards.stop();
}

// G1046: "service:" names are for game servers linking to a leaderboard server. A player who takes one used to play
// without the scripts' PlayerJoin (no team, no rules, no kick).
TEST(ServerScripts, APlayerNamedLikeAGameServerNeverPlaysUnseen) {
    const std::string hello = "hook.Add('PlayerJoin', 't', function(id, name) print('seen ' .. name) end)";
    { // a server that takes no game servers: the name is refused, with the reason
        const std::string dir = tempDir("service_name_refused");
        ServerConfig c = scriptsConfig(dir);
        write(c.scripts + "/sv_join.lua", hello);
        Game g(c);
        g.join("service:sneaky");
        g.run(0.5);
        EXPECT_EQ(g.client->status(), NetClient::Status::Rejected);
        EXPECT_NE(g.client->statusText().find("service:"), std::string::npos) << g.client->statusText();
        g.join("Kees");
        g.run(0.5);
        EXPECT_TRUE(g.logged("seen Kees"));
    }
    { // one that does: without the key the scripts never see it and it goes after 5 s
        const std::string dir = tempDir("service_name_no_key");
        ServerConfig c = scriptsConfig(dir);
        c.serviceKey = "a-long-shared-secret";
        write(c.scripts + "/sv_join.lua", hello);
        Game g(c);
        g.join("service:sneaky");
        g.run(1.0);
        ASSERT_EQ(g.client->status(), NetClient::Status::Connected) << g.client->statusText();
        g.run(5.0);
        EXPECT_NE(g.client->status(), NetClient::Status::Connected);
        EXPECT_NE(g.client->statusText().find("key"), std::string::npos) << g.client->statusText();
        EXPECT_FALSE(g.logged("seen service:"));
        g.join("Kees");
        g.run(0.5);
        EXPECT_TRUE(g.logged("seen Kees"));
    }
}

// docs/cookbook/recipes/arena_server/sv_arena.lua, the cookbook's server
// recipe, run as the page says: a greeting by the server's name, hits
// counted by the server, the round's score on the board and the best
// three said to everyone, and a kick for more than ten hits a second.
TEST(ServerScripts, CookbookArenaRecipe) {
    const std::string dir = tempDir("arena_recipe");
    ServerConfig c = scriptsConfig(dir);
    c.name = "The Pit";
    std::filesystem::copy_file(std::string(KHY_SOURCE_DIR) + "/docs/cookbook/recipes/arena_server/sv_arena.lua", c.scripts + "/sv_arena.lua");
    Game g(c);
    g.join("Runner");
    g.run(0.5);
    ASSERT_EQ(g.client->status(), NetClient::Status::Connected);
    auto said = [&](const std::string& text) {
        for (const GameEventMsg& e : g.events)
            if (e.kind == kEventServerMessage && std::string(e.payload.begin(), e.payload.end()).find(text) != std::string::npos) return true;
        return false;
    };
    EXPECT_TRUE(said("Welcome to The Pit, Runner!"));

    // What the player's game would send, as the NetMessage hook gets it.
    const int id = g.client->playerId();
    auto message = [&](const char* name) {
        ASSERT_TRUE(g.server->scripts()->vm().runString("hook.Run('NetMessage', '" + std::string(name) + "', {}, " + std::to_string(id) + ")", "probe"));
    };
    for (int i = 0; i < 3; ++i) {
        message("hit");
        g.run(0.2);
    }
    message("round_over");
    g.run(0.3);
    EXPECT_TRUE(said("Best: 1. Runner 3")) << "the server's own count goes on the board";

    // Eleven hits inside a second: kicked, and told why.
    for (int i = 0; i < 11; ++i) message("hit");
    g.run(0.5);
    EXPECT_NE(g.client->status(), NetClient::Status::Connected);
    EXPECT_NE(g.client->statusText().find("too many hits a second"), std::string::npos) << g.client->statusText();
}

#if KHY_ENABLE_JOLT
// character.* on a server (task 234): a script spawns a walker, steers it with character.move and reads where it is. A wall stops it,
// a gate (a body the script removes) stops it until it is gone.
TEST(ServerScripts, AScriptWalksACharacterAroundAWallAndThroughAGate) {
    const std::string dir = tempDir("walker");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_walker.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(60, 1, 60), static = true }
        physics.box{ pos = Vec(4, 1.5, 0), size = Vec(0.5, 3, 20), static = true }
        local gate = physics.box{ pos = Vec(4, 1.5, 12), size = Vec(0.5, 3, 4), static = true }
        physics.box{ pos = Vec(4, 1.5, 20), size = Vec(0.5, 3, 8), static = true }
        local who = character.spawn{ pos = Vec(0, 0.1, 0) }
        print("VALID", character.valid(who), character.valid(999999), character.count())
        local n, phase = 0, "wall"
        hook.Add("Tick", "walk", function()
            n = n + 1
            local p = character.position(who)
            if phase == "wall" then
                character.move(who, Vec(2, 0, 0))
                if n == 300 then
                    print(string.format("AT WALL %.2f grounded %s", p.x, tostring(character.grounded(who))))
                    phase = "gap"
                end
            elseif phase == "gap" then
                character.move(who, Vec(0, 0, 2))
                if n == 480 then
                    print(string.format("AT GATE %.2f", p.x))
                    physics.remove(gate)
                    phase = "through"
                end
            else
                character.move(who, p.z < 12 and Vec(0, 0, 2) or Vec(2, 0, 0))
                if p.x > 6 then print("THROUGH") ; character.move(who, Vec(0, 0, 0)) ; phase = "done" end
            end
        end)
    )lua");
    Game g(c);
    g.run(14.0);
    EXPECT_TRUE(g.logged("VALID\ttrue\tfalse\t1"));
    bool wall = false, grounded = false;
    for (const std::string& l : g.logs)
        if (l.find("AT WALL") != std::string::npos) {
            const float x = std::stof(l.substr(l.find("AT WALL") + 8));
            wall = x > 3.0f && x < 3.6f; // its face is at 3.75, the capsule's radius 0.3 short of it
            grounded = l.find("grounded true") != std::string::npos;
        }
    EXPECT_TRUE(wall);
    EXPECT_TRUE(grounded);
    EXPECT_TRUE(g.logged("AT GATE 3."));
    EXPECT_TRUE(g.logged("THROUGH")) << "the gate is gone: it walks through the gap";
}

// physics.setColor, setSize and setRadius on a server (task 234, G102b): the players are told again, and a player who joins later is
// sent the new look, not the one the body was made with.
TEST(ServerScripts, ABodyChangesColourAndSizeForEveryPlayer) {
    const std::string dir = tempDir("relook");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_look.lua", R"lua(
        physics.box{ pos = Vec(0, -0.5, 0), size = Vec(40, 1, 40), static = true }
        local box = physics.box{ pos = Vec(0, 3, 0), size = Vec(1, 1, 1), color = Vec(1, 0, 0) }
        local ball = physics.sphere{ pos = Vec(3, 3, 0), radius = 0.5, color = Vec(0, 0, 1) }
        local n = 0
        hook.Add("Tick", "look", function()
            n = n + 1
            if n == 120 then
                physics.setColor(box, Vec(0, 1, 0))
                print("BOX", physics.setSize(box, Vec(2, 3, 2)), physics.setRadius(box, 2))
                print("BALL", physics.setSize(ball, Vec(2, 2, 2)), physics.setRadius(ball, 1.25))
            end
        end)
    )lua");
    Game g(c);
    g.join("Kees");
    g.run(1.0);
    g.run(2.5);
    EXPECT_TRUE(g.logged("BOX\ttrue\tfalse"));
    EXPECT_TRUE(g.logged("BALL\tfalse\ttrue"));
    bool sawBox = false, sawBall = false;
    for (const auto& [id, m] : g.spawns) {
        const auto b = khy::script_net::decodeBody(m.desc);
        KHY_ASSERT_HAS_VALUE(b);
        if (b->isStatic) continue;
        if (b->shape == khy::script_net::BodySpawn::Shape::Box) {
            sawBox = true;
            EXPECT_NEAR(b->color.g, 1.0f, 0.01f);
            EXPECT_NEAR(b->color.r, 0.0f, 0.01f);
            EXPECT_NEAR(b->halfExtents.y, 1.5f, 0.01f);
        } else if (b->shape == khy::script_net::BodySpawn::Shape::Sphere) {
            sawBall = true;
            EXPECT_NEAR(b->radius, 1.25f, 0.01f);
            EXPECT_NEAR(b->color.b, 1.0f, 0.01f);
        }
    }
    EXPECT_TRUE(sawBox);
    EXPECT_TRUE(sawBall);
    // A second player joining now is sent the changed look.
    g.spawns.clear();
    g.join("Late");
    g.run(1.0);
    bool lateBox = false;
    for (const auto& [id, m] : g.spawns) {
        const auto b = khy::script_net::decodeBody(m.desc);
        if (b && !b->isStatic && b->shape == khy::script_net::BodySpawn::Shape::Box) lateBox = std::abs(b->halfExtents.y - 1.5f) < 0.01f && b->color.g > 0.99f;
    }
    EXPECT_TRUE(lateBox);
}
#endif

// A saved world, leaderboards or player that couldn't be used was only warned about, and the next save wrote an empty one over it
// (code review R5). The damaged one is kept beside it now.
TEST(ServerScripts, ADamagedSaveIsKeptAndNotWrittenOver) {
    const std::string dir = tempDir("damaged_save");
    ServerConfig c = scriptsConfig(dir);
    write(c.scripts + "/sv_rules.lua", "server.score('laps', 'Kees', 50)");
    std::filesystem::create_directories(c.saveDir);
    const std::string url = "sqlite:" + c.saveDir + "/server.db";
    const std::string world = "{ \"version\": 2, \"objects\": \"from a newer server\" }";
    const std::string boards = "{ \"race\": { \"entries\": [ { \"name\": \"Ann\", \"score\": 42 ";
    const std::string player = "{ \"name\": \"Ann\", \"visits\": 12, ";
    {
        std::string error;
        const auto store = khy::storage::openStore(url, &error);
        ASSERT_TRUE(store) << error;
        ASSERT_TRUE(store->put("world", "scripts", world));
        ASSERT_TRUE(store->put("server", "leaderboards", boards));
        ASSERT_TRUE(store->put("players", "ann", player));
    }
    const auto warned = [](const Game& g, const std::string& text) {
        return std::any_of(g.warnings.begin(), g.warnings.end(), [&](const std::string& w) { return w.find(text) != std::string::npos; });
    };
    {
        Game g(c);
        g.join("Ann");
        g.run(1.0);
        std::string error;
        EXPECT_TRUE(g.server->save(&error)) << error;
        EXPECT_TRUE(warned(g, "world.bad"));
        EXPECT_TRUE(warned(g, "server.bad"));
        EXPECT_TRUE(warned(g, "players.bad"));
        g.server->stop();
    }
    std::string error;
    const auto store = khy::storage::openStore(url, &error);
    ASSERT_TRUE(store) << error;
    EXPECT_EQ(store->get("world.bad", "scripts").value_or(""), world);
    EXPECT_EQ(store->get("server.bad", "leaderboards").value_or(""), boards);
    EXPECT_EQ(store->get("players.bad", "ann").value_or(""), player);
    EXPECT_NE(store->get("server", "leaderboards").value_or("").find("laps"), std::string::npos) << "the new scores are saved as before";
}
