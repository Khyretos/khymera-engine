// khy_server's pieces (docs/SERVER_HOSTING.md): settings, the access list,
// leaderboards, the directory, and the dedicated server over a loopback
// network.

#include "TestEnv.h"
#include "khy/server/CrashInbox.h"
#include "khy/Steps.h"
#include "khy/server/CrashUploader.h"
#include "khy/server/Directory.h"
#include "khy/server/Leaderboard.h"
#include "khy/server/ServerAccess.h"
#include "khy/server/ServerConfig.h"
#include "khy/server/ServerFiles.h"
#include "khy/server/RunVerifier.h"
#if KHY_ENABLE_NET
#include "khy/server/RunSender.h"
#endif
#include "backends/sdl/TestHarness.h"

#if KHY_ENABLE_NET
#include "khy/net/EnetTransport.h"
#include "khy/net/NetSession.h"
#include "khy/net/SecureTransport.h"
#include "khy/net/Transport.h"
#include "khy/server/DedicatedServer.h"
#include "khy/server/DirectoryNet.h"
#include "khy/storage/MemoryStore.h"
#include "khy/net/WebSocketTransport.h"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <thread>
#include "TestOptional.h"

using namespace khy::server;

namespace {

std::string tempDir(const char* name) {
    const auto dir = khy_test::tempRoot() / ("khy_server_test_" + std::string(name));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir.string();
}

} // namespace

// ---------------------------------------------------------------- config

TEST(ServerConfig, LayersFileThenEnvironmentThenFlags) {
    ServerConfig c;
    std::vector<std::string> errors;
    EXPECT_TRUE(c.loadJson(R"({"name":"File","port":3000,"maxPlayers":4,"roles":["players","leaderboard"],"password":"a"})", errors));
    std::map<std::string, std::string> env{ { "KHY_SERVER_NAME", "Env" }, { "KHY_SERVER_PORT", "3001" }, { "KHY_SERVER_PASSWORD", "" } };
    EXPECT_TRUE(c.applyEnv([&](const char* k) -> const char* { auto it = env.find(k); return it == env.end() ? nullptr : it->second.c_str(); }, errors));
    EXPECT_TRUE(c.applyArgs({ "--port", "3002", "--public", "--directory", "dir.example.org:27950" }, errors));
    EXPECT_TRUE(errors.empty()) << errors.front();
    EXPECT_EQ(c.name, "Env");        // env over file
    EXPECT_EQ(c.port, 3002);         // flag over env
    EXPECT_EQ(c.maxPlayers, 4);      // file over default
    EXPECT_EQ(c.password, "");       // an empty variable still means "no password"
    EXPECT_TRUE(c.hasRole("leaderboard"));
    EXPECT_TRUE(c.validate(errors)) << errors.front();
}

TEST(ServerConfig, ReportsEveryProblemInsteadOfGuessing) {
    ServerConfig c;
    std::vector<std::string> errors;
    EXPECT_FALSE(c.loadJson(R"({"nmae":"x","port":70000,"maxPlayers":"8","roles":"players","public":1})", errors));
    EXPECT_EQ(errors.size(), 5u); // typo, port range, 2 wrong types, public not a bool
    errors.clear();
    EXPECT_FALSE(c.loadJson("{ not json", errors));
    errors.clear();
    EXPECT_FALSE(c.applyArgs({ "--port", "0", "--bogus", "--name" }, errors));
    EXPECT_EQ(errors.size(), 3u);

    ServerConfig v;
    v.roles = { "players", "teleporter", "physics" }; // unknown role; physics without a scene
    v.isPublic = true;                                // with nowhere to register
    v.password = std::string(65, 'x');
    errors.clear();
    EXPECT_FALSE(v.validate(errors));
    EXPECT_EQ(errors.size(), 4u);

    ServerConfig fog; // fog of war needs the level's walls
    fog.fogOfWar = true;
    errors.clear();
    EXPECT_FALSE(fog.validate(errors));
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_NE(errors[0].find("physics"), std::string::npos);
    EXPECT_TRUE(fog.loadJson(R"({"fogOfWar":false})", errors));
    EXPECT_FALSE(fog.fogOfWar);
    EXPECT_TRUE(fog.applyArgs({ "--fog-of-war" }, errors));
    EXPECT_TRUE(fog.fogOfWar);
}

TEST(ServerConfig, NeverShowsThePassword) {
    ServerConfig c;
    c.password = "hunter2";
    c.storage = "postgres://khy:hunter2@db.example.org/khy";
    EXPECT_EQ(c.describe().find("hunter2"), std::string::npos);
    EXPECT_NE(c.describe().find("***"), std::string::npos);
}

// ---------------------------------------------------------------- access

TEST(ServerAccess, BansByNameOrAddressAndAllowList) {
    ServerAccess a;
    EXPECT_EQ(a.admit("Kees", "10.0.0.1"), "");
    EXPECT_TRUE(a.ban("Griefer", "", "tnt"));
    EXPECT_TRUE(a.ban("", "203.0.113.7", ""));
    EXPECT_FALSE(a.ban("", "", ""));
    EXPECT_NE(a.admit("griefer", "10.0.0.2").find("tnt"), std::string::npos); // names ignore case
    EXPECT_NE(a.admit("Alt", "203.0.113.7"), "");
    EXPECT_EQ(a.unban("GRIEFER"), 1u);
    EXPECT_EQ(a.admit("Griefer", "10.0.0.2"), "");

    a.addAdmin("Kees");
    a.allow("Friend");
    EXPECT_EQ(a.admit("Friend", "10.0.0.3"), "");
    EXPECT_EQ(a.admit("kees", "10.0.0.1"), ""); // admins are always allowed
    EXPECT_NE(a.admit("Stranger", "10.0.0.4"), "");
}

TEST(ServerAccess, SavesAtomicallyAndLoadsWhatItCan) {
    const std::string dir = tempDir("access");
    const std::string path = dir + "/sub/access.json";
    ServerAccess a;
    a.addAdmin("Kees");
    a.ban("Griefer", "203.0.113.7", "tnt");
    std::string error;
    ASSERT_TRUE(a.save(path, &error)) << error;
    EXPECT_FALSE(std::filesystem::exists(path + ".tmp"));

    ServerAccess b;
    std::vector<std::string> errors;
    ASSERT_TRUE(b.load(path, errors));
    EXPECT_TRUE(b.isAdmin("kees"));
    EXPECT_NE(b.admit("x", "203.0.113.7"), "");

    // A damaged entry is skipped and reported; the rest still counts.
    ServerAccess c;
    EXPECT_FALSE(c.fromJson(R"({"admins":["A", 3],"bans":[{"reason":"no target"},{"name":"B"}]})", errors));
    EXPECT_TRUE(c.isAdmin("A"));
    EXPECT_EQ(c.bans().size(), 1u);
    // No file: an empty list, not an error.
    ServerAccess d;
    errors.clear();
    EXPECT_TRUE(d.load(dir + "/missing.json", errors));
    EXPECT_TRUE(errors.empty());
}

// ---------------------------------------------------------------- leaderboard

TEST(Leaderboard, KeepsEachPlayersBestInOrder) {
    Leaderboard lb;
    EXPECT_TRUE(lb.submit("race", "Ann", 10, 1));
    EXPECT_TRUE(lb.submit("race", "Bob", 30, 2));
    EXPECT_TRUE(lb.submit("race", "Cy", 20, 3));
    EXPECT_FALSE(lb.submit("race", "bob", 5, 4)); // worse than Bob's best (names ignore case)
    EXPECT_TRUE(lb.submit("race", "Ann", 40, 5));
    const auto top = lb.top("race", 10);
    ASSERT_EQ(top.size(), 3u);
    EXPECT_EQ(top[0].name, "Ann");
    EXPECT_EQ(top[1].name, "Bob");
    EXPECT_EQ(khy::test::must(lb.rank("race", "cy")), 3u);

    lb.setLowerIsBetter("race", true); // a time: lowest first
    EXPECT_EQ(lb.top("race", 1)[0].name, "Cy");

    EXPECT_FALSE(lb.submit("Bad Name!", "Ann", 1, 0));
    EXPECT_FALSE(lb.submit("race", std::string(25, 'x'), 1, 0));
}

TEST(Leaderboard, CapsBoardsAndEntries) {
    Leaderboard lb;
    for (size_t i = 0; i < Leaderboard::kMaxEntries + 10; ++i) lb.submit("big", "p" + std::to_string(i), static_cast<int32_t>(i), i);
    EXPECT_EQ(lb.top("big", 100000).size(), Leaderboard::kMaxEntries);
    EXPECT_EQ(lb.top("big", 1)[0].score, static_cast<int32_t>(Leaderboard::kMaxEntries + 9));
    EXPECT_FALSE(lb.submit("big", "low", -1, 0)); // below the last place of a full board
    for (size_t i = 0; i < Leaderboard::kMaxBoards; ++i) lb.submit("b" + std::to_string(i), "p", 1, 0);
    EXPECT_EQ(lb.boards().size(), Leaderboard::kMaxBoards);
}

TEST(Leaderboard, SurvivesASaveAndLoad) {
    const std::string path = tempDir("leaderboard") + "/leaderboards.json";
    Leaderboard lb;
    lb.submit("race", "Ann", -5, 100);
    lb.setLowerIsBetter("race", true);
    lb.submit("race", "Bob", -9, 200);
    ASSERT_TRUE(lb.save(path));
    EXPECT_FALSE(lb.dirty());
    Leaderboard back;
    std::vector<std::string> errors;
    ASSERT_TRUE(back.load(path, errors));
    const auto top = back.top("race", 5);
    ASSERT_EQ(top.size(), 2u);
    EXPECT_EQ(top[0].name, "Bob");
    EXPECT_EQ(top[0].time, 200u);
}

TEST(Leaderboard, MessagesRoundTripAndFitInOneEvent) {
    LeaderboardReply r;
    r.board = std::string(Leaderboard::kMaxBoardName, 'b');
    r.error = std::string(kMaxLeaderboardError, 'e');
    for (size_t i = 0; i < kMaxLeaderboardReply; ++i) r.entries.push_back({ std::string(Leaderboard::kMaxPlayerName, 'n'), -123456, ~0ull });
    const auto bytes = encode(r);
    EXPECT_LE(bytes.size(), 512u); // kMaxEventBytes: never cut off
    const auto back = decodeLeaderboardReply(bytes);
    KHY_ASSERT_HAS_VALUE(back);
    ASSERT_EQ(back->entries.size(), kMaxLeaderboardReply);
    EXPECT_EQ(back->entries[3].score, -123456);
    EXPECT_EQ(back->entries[3].time, ~0ull);

    const auto s = decodeLeaderboardSubmit(encode(LeaderboardSubmit{ "race", -7 }));
    KHY_ASSERT_HAS_VALUE(s);
    EXPECT_EQ(s->score, -7);
    EXPECT_FALSE(decodeLeaderboardQuery({ 0xFF }));
}

// ---------------------------------------------------------------- verified runs

namespace {

std::vector<VerdictClaim> confirmed(const std::vector<std::pair<std::string, std::string>>& kv) {
    std::vector<VerdictClaim> out;
    out.reserve(kv.size());
    uint64_t frame = 10;
    for (auto& [k, v] : kv) out.push_back({ frame += 10, k, v, true });
    return out;
}

} // namespace

TEST(VerifiedRuns, TheScoreComesFromAClaimMadeInTheBoardsSetup) {
    VerifiedBoard b;
    b.board = "kompas-oval";
    b.score = "finish.s0";
    b.require = { { "race", "oval/kompas/3" } };
    std::string why;
    // Two races in one run: only the one on this board's track and laps counts.
    auto s = scoreOnBoard(b, confirmed({ { "race", "oval/kompas/1" }, { "finish.s0", "20.000" }, { "race", "oval/kompas/3" }, { "finish.s0", "61.402" } }), why);
    KHY_ASSERT_HAS_VALUE(s) << why;
    EXPECT_EQ(*s, 61402);
    // The best of two that fit.
    s = scoreOnBoard(b, confirmed({ { "race", "oval/kompas/3" }, { "finish.s0", "61.4" }, { "finish.s0", "60.9" } }), why);
    EXPECT_EQ(s.value_or(0), 60900);
    EXPECT_FALSE(scoreOnBoard(b, confirmed({ { "race", "oval/kompas/1" }, { "finish.s0", "20.0" } }), why).has_value());
    EXPECT_NE(why.find("oval/kompas/3"), std::string::npos) << why;
    EXPECT_FALSE(scoreOnBoard(b, confirmed({ { "race", "oval/kompas/3" } }), why).has_value());
    EXPECT_NE(why.find("never claimed finish.s0"), std::string::npos) << why;
    EXPECT_FALSE(scoreOnBoard(b, confirmed({ { "race", "oval/kompas/3" }, { "finish.s0", "fast" } }), why).has_value());
    // A claim the replay didn't earn again never counts.
    auto unearned = confirmed({ { "race", "oval/kompas/3" }, { "finish.s0", "1.0" } });
    unearned[1].confirmed = false;
    EXPECT_FALSE(scoreOnBoard(b, unearned, why).has_value());
}

TEST(VerifiedRuns, VerdictFilesAndSettingsAreReadStrictly) {
    const auto v = parseVerdict(R"({"verified": true, "claims": [{"frame": 5, "key": "score", "value": "12", "confirmed": true}], "problems": []})");
    KHY_ASSERT_HAS_VALUE(v);
    EXPECT_TRUE(v->verified);
    ASSERT_EQ(v->claims.size(), 1u);
    EXPECT_EQ(v->claims[0].value, "12");
    EXPECT_FALSE(parseVerdict("{}").has_value());
    EXPECT_FALSE(parseVerdict("not json").has_value());

    ServerConfig c;
    std::vector<std::string> errors;
    EXPECT_TRUE(c.loadJson(R"({"roles": ["players", "leaderboard"], "verify": {"command": ["./racing"], "env": {"KHY_MAIN_MENU": "0"}, "jobs": 2,
        "boards": [{"board": "kompas-oval", "score": "finish.s0", "require": {"race": "oval/kompas/3"}}]}})", errors))
        << (errors.empty() ? "" : errors.front());
    ASSERT_EQ(c.verify.boards.size(), 1u);
    EXPECT_EQ(c.verify.boards[0].require.at("race"), "oval/kompas/3");
    EXPECT_EQ(c.verify.jobs, 2);
    EXPECT_TRUE(c.validate(errors)) << (errors.empty() ? "" : errors.front());
    ServerConfig bad;
    errors.clear();
    EXPECT_FALSE(bad.loadJson(R"({"verify": {"comand": "x", "boards": [{"board": "Bad Name", "score": "x"}]}})", errors)); // the typo
    errors.clear();
    EXPECT_FALSE(bad.validate(errors)); // no leaderboard role, no command, a bad board name
    EXPECT_GE(errors.size(), 3u);
}

#if KHY_ENABLE_NET
TEST(VerifiedRuns, BoardNamesComeFromTheGamesOwnWords) {
    EXPECT_EQ(boardSlug({ "Kompas Speedway", "Oval race", "3" }), "kompas-speedway-oval-race-3");
    EXPECT_EQ(boardSlug({ "  Rally: Côte d'Azur!  ", "1" }), "rally-c-te-d-azur-1");
    const std::string longName = boardSlug({ "A very long track name that goes on and on", "drift", "12" });
    EXPECT_LE(longName.size(), Leaderboard::kMaxBoardName);
    EXPECT_TRUE(Leaderboard::validBoardName(longName));
    EXPECT_NE(longName.back(), '-');
}
#endif

TEST(VerifiedRuns, AReplayIsSentInPartsThatFitAnEvent) {
    std::string text(1234, 'x');
    const auto parts = splitRun("kompas-oval", 7, text);
    ASSERT_EQ(parts.size(), 4u);
    std::string back;
    for (const RunUpload& p : parts) {
        const std::vector<uint8_t> bytes = encode(p);
        EXPECT_LE(bytes.size(), 512u); // kMaxEventBytes
        const auto d = decodeRunUpload(bytes);
        KHY_ASSERT_HAS_VALUE(d);
        EXPECT_EQ(d->parts, 4);
        back.append(d->bytes.begin(), d->bytes.end());
    }
    EXPECT_EQ(back, text);
    RunResult r{ "kompas-oval", 7, RunResult::Status::Verified, 61402, 3, "" };
    const auto rr = decodeRunResult(encode(r));
    KHY_ASSERT_HAS_VALUE(rr);
    EXPECT_EQ(rr->status, RunResult::Status::Verified);
    EXPECT_EQ(rr->score, 61402);
    EXPECT_EQ(rr->rank, 3);
}

// ---------------------------------------------------------------- directory

namespace {
DirectoryEntry entry(const std::string& name, uint16_t port, const std::string& game = "khy") {
    DirectoryEntry e;
    e.name = name;
    e.game = game;
    e.port = port;
    e.players = 1;
    e.maxPlayers = 8;
    e.roles = { "players" };
    e.protocol = 3;
    return e;
}
} // namespace

TEST(Directory, ListsServersAtTheirRealAddressAndForgetsSilentOnes) {
    DirectoryRegistry reg;
    DirectoryEntry e = entry("A", 27960);
    e.address = "1.2.3.4"; // what the packet claims is ignored
    EXPECT_EQ(reg.heartbeat(e, "198.51.100.1", 0.0), "");
    EXPECT_EQ(reg.heartbeat(entry("B", 27960, "other"), "198.51.100.2", 5.0), "");
    ASSERT_EQ(reg.list("khy").size(), 1u);
    EXPECT_EQ(reg.list("khy")[0].address, "198.51.100.1");
    EXPECT_EQ(reg.list("").size(), 2u);
    reg.expire(kDirectoryTimeoutSeconds + 1.0);
    EXPECT_EQ(reg.size(), 1u); // A went quiet; B's heartbeat is newer
    EXPECT_FALSE(reg.bye("198.51.100.9", 27960)); // only from its own address
    EXPECT_TRUE(reg.bye("198.51.100.2", 27960));
}

TEST(Directory, CapsEntriesPerAddressAndRefusesJunk) {
    DirectoryRegistry reg;
    for (uint16_t i = 0; i < DirectoryRegistry::kMaxPerAddress; ++i) EXPECT_EQ(reg.heartbeat(entry("S", static_cast<uint16_t>(1000 + i)), "203.0.113.1", 0), "");
    EXPECT_NE(reg.heartbeat(entry("S", 2000), "203.0.113.1", 0), "");
    EXPECT_EQ(reg.heartbeat(entry("S", 1000), "203.0.113.1", 1), ""); // a refresh is fine
    DirectoryEntry bad = entry("S", 1);
    bad.players = 9; // more than max
    EXPECT_NE(reg.heartbeat(bad, "203.0.113.2", 0), "");
    bad = entry(std::string("tab\there"), 1);
    EXPECT_NE(reg.heartbeat(bad, "203.0.113.2", 0), "");
}

TEST(Directory, QueriesAreRateLimitedPerAddress) {
    RateLimiter rl(3, 1);
    EXPECT_TRUE(rl.allow("a", 0));
    EXPECT_TRUE(rl.allow("a", 0));
    EXPECT_TRUE(rl.allow("a", 0));
    EXPECT_FALSE(rl.allow("a", 0));
    EXPECT_TRUE(rl.allow("b", 0));
    EXPECT_TRUE(rl.allow("a", 1.0)); // one back per second
}

TEST(Directory, DatagramsCantAmplifyAndPage) {
    const auto q = encode(DirectoryQuery{ "khy", 0 });
    EXPECT_GE(q.size(), kMinQueryBytes);
    auto d = decodeDirectory(q.data(), q.size());
    EXPECT_EQ(d.type, DirectoryMessage::Query);
    EXPECT_EQ(d.query.game, "khy");
    // An unpadded query gets no answer.
    const std::string small = std::string(kDirectoryMagic) + R"({"t":"q","game":"khy","from":0})";
    EXPECT_EQ(decodeDirectory(reinterpret_cast<const uint8_t*>(small.data()), small.size()).type, DirectoryMessage::None);

    std::vector<DirectoryEntry> all;
    for (int i = 0; i < 40; ++i) {
        all.push_back(entry(std::string(24, static_cast<char>('a' + i % 26)), static_cast<uint16_t>(1000 + i)));
        all.back().address = "203.0.113." + std::to_string(i);
    }
    std::vector<DirectoryEntry> got;
    uint32_t from = 0;
    int pages = 0;
    do {
        const auto page = encodeList(all, from);
        EXPECT_LE(page.size(), kMaxDatagram);
        const auto l = decodeDirectory(page.data(), page.size());
        ASSERT_EQ(l.type, DirectoryMessage::List);
        EXPECT_EQ(l.list.total, 40u);
        got.insert(got.end(), l.list.servers.begin(), l.list.servers.end());
        from = l.list.next;
        ASSERT_LT(++pages, 40);
    } while (from);
    EXPECT_GT(pages, 1);
    ASSERT_EQ(got.size(), all.size());
    EXPECT_EQ(got[39].address, "203.0.113.39");

    const auto hb = encode(DirectoryHeartbeat{ entry("Kees", 27960), false });
    d = decodeDirectory(hb.data(), hb.size());
    ASSERT_EQ(d.type, DirectoryMessage::Heartbeat);
    EXPECT_EQ(d.heartbeat.entry.name, "Kees");
    // Invalid UTF-8 in a name is replaced, never a crash.
    DirectoryEntry odd = entry("x\xff", 1);
    EXPECT_FALSE(encode(DirectoryHeartbeat{ odd, false }).empty());
    for (size_t cut = 0; cut < hb.size(); ++cut) decodeDirectory(hb.data(), cut); // truncations: no crash
}

// A directory on this machine whose every page comes twice: each server is listed once, and each page asked for once.
TEST(Directory, APageThatComesTwiceCountsOnce) {
    UdpSocket directory;
    std::string error;
    ASSERT_TRUE(directory.open(0, &error)) << error;
    std::vector<DirectoryEntry> all;
    for (int i = 0; i < 40; ++i) {
        all.push_back(entry(std::string(24, static_cast<char>('a' + i % 26)), static_cast<uint16_t>(1000 + i)));
        all.back().address = "203.0.113." + std::to_string(i);
    }
    DirectoryBrowser browser;
    ASSERT_TRUE(browser.query("127.0.0.1", directory.port(), "", &error)) << error;
    std::vector<uint32_t> asked;
    for (int i = 0; i < 2000 && !browser.done(); ++i) {
        directory.receive([&](const std::string& address, uint16_t port, const uint8_t* data, size_t size) {
            const auto q = decodeDirectory(data, size);
            asked.push_back(q.query.from);
            for (int twice = 0; twice < 2; ++twice) directory.send(address, port, encodeList(all, q.query.from));
        });
        browser.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(browser.done());
    ASSERT_EQ(browser.servers().size(), all.size());
    for (size_t i = 0; i < all.size(); ++i) EXPECT_EQ(browser.servers()[i].port, all[i].port);
    EXPECT_GT(asked.size(), 1u);
    EXPECT_TRUE(std::adjacent_find(asked.begin(), asked.end(), std::greater_equal<>()) == asked.end()) << "a page was asked for again";
}

// One that says the same `next` whatever it is asked (broken, or meaning harm) is not asked without end.
TEST(Directory, ADirectoryThatNeverEndsIsNotAskedWithoutEnd) {
    UdpSocket directory;
    std::string error;
    ASSERT_TRUE(directory.open(0, &error)) << error;
    const std::vector<DirectoryEntry> all(40, entry(std::string(24, 'a'), 1000));
    DirectoryBrowser browser;
    ASSERT_TRUE(browser.query("127.0.0.1", directory.port(), "another game", &error)) << error; // (none of its servers count)
    int asked = 0;
    for (int i = 0; i < 200; ++i) {
        directory.receive([&](const std::string& address, uint16_t port, const uint8_t*, size_t) {
            ++asked;
            directory.send(address, port, encodeList(all, 0));
        });
        browser.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(asked, 2) << "the first page, and the next one once";
    EXPECT_TRUE(browser.servers().empty());
}

TEST(ServerFiles, AtomicWriteReplacesWhole) {
    const std::string path = tempDir("files") + "/a.txt";
    ASSERT_TRUE(writeFileAtomic(path, "one"));
    ASSERT_TRUE(writeFileAtomic(path, "two"));
    std::string text;
    ASSERT_TRUE(readFile(path, text));
    EXPECT_EQ(text, "two");
    bool exists = true;
    EXPECT_FALSE(readFile(path + ".nope", text, &exists));
    EXPECT_FALSE(exists);
}


// ---------------------------------------------------------------- crash reports (the crashes role)

TEST(CrashInbox, TakesOnlyReportNamesAndKeepsThemByDayAndPlayer) {
    EXPECT_TRUE(CrashInbox::validFileName("crash-1793498810-328.txt"));
    EXPECT_TRUE(CrashInbox::validFileName("crash-1793498810-328.dmp"));
    for (const char* bad : { "crash-.txt", "crash-1-2.exe", "../crash-1-2.txt", "crash-1-2.txt/../../x", "crash-1-x.txt", "notes.txt", "crash-1-2.TXT" })
        EXPECT_FALSE(CrashInbox::validFileName(bad)) << bad;

    const std::string dir = tempDir("crash_inbox");
    CrashInbox::Limits limits;
    limits.maxFileKB = 2;
    limits.maxTotalMB = 1;
    CrashInbox inbox(dir, limits);
    std::string why;
    // 2026-11-01 01:00 UTC; a player name that tries to climb out stays in its folder.
    const std::string path = inbox.store("../../Ann Lee", "crash-5-6.txt", "khy crash report\n", 1793494800, &why);
    ASSERT_FALSE(path.empty()) << why;
    EXPECT_EQ(std::filesystem::path(path).lexically_relative(dir).generic_string(), "2026-11-01/ann_lee/crash-5-6.txt");
    EXPECT_EQ(inbox.bytesStored(), 17u);
    EXPECT_TRUE(inbox.store("Ann", "crash-5-6.txt", std::string(3000, 'x'), 1793494800, &why).empty());
    EXPECT_NE(why.find("bigger"), std::string::npos) << why;
    EXPECT_TRUE(inbox.store("Ann", "evil.sh", "x", 1793494800, &why).empty());
    EXPECT_NE(why.find("name"), std::string::npos) << why;
    // A fresh inbox on the same folder counts what is there.
    EXPECT_EQ(CrashInbox(dir, limits).bytesStored(), 17u);
    // Full: past maxTotalMB nothing new is taken.
    CrashInbox::Limits tiny;
    tiny.maxTotalMB = 1;
    tiny.maxFileKB = 2048;
    CrashInbox full(dir, tiny);
    EXPECT_TRUE(full.store("Ann", "crash-7-8.dmp", std::string(size_t{1024} * 1024, 'x'), 1793494800, &why).empty());
    EXPECT_NE(why.find("full"), std::string::npos) << why;
}

TEST(CrashInbox, AFileIsSentInPartsThatFitAnEvent) {
    const std::string dump(kCrashPartBytes * 3 + 17, '\x7f');
    const auto parts = splitCrash("crash-1-2.dmp", 9, dump);
    ASSERT_EQ(parts.size(), 4u);
    std::string joined;
    for (const CrashUpload& p : parts) {
        const auto wire = encode(p);
        EXPECT_LE(wire.size(), 480u);
        const auto back = decodeCrashUpload(wire);
        KHY_ASSERT_HAS_VALUE(back);
        EXPECT_EQ(back->file, "crash-1-2.dmp");
        EXPECT_EQ(back->upload, 9u);
        EXPECT_EQ(back->parts, 4);
        joined.append(back->bytes.begin(), back->bytes.end());
    }
    EXPECT_EQ(joined, dump);
    const auto r = decodeCrashResult(encode(CrashResult{ 9, CrashResult::Status::Refused, "full" }));
    KHY_ASSERT_HAS_VALUE(r);
    EXPECT_EQ(r->reason, "full");
    std::vector<std::string> errors;
    ServerConfig c;
    EXPECT_TRUE(c.loadJson(R"({"roles": ["crashes"], "crashes": {"maxFileKB": 900, "maxTotalMB": 50}})", errors)) << (errors.empty() ? "" : errors[0]);
    EXPECT_EQ(c.crashes.maxFileKB, 900u);
    EXPECT_EQ(c.crashes.maxTotalMB, 50u);
    EXPECT_TRUE(c.hasGameSocket());
    errors.clear();
    EXPECT_FALSE(c.loadJson(R"({"crashes": {"maxFileKb": 1}})", errors));
}

#if KHY_ENABLE_NET

// ---------------------------------------------------------------- dedicated server

namespace {

using namespace khy::net;

struct World {
    LoopbackNetwork net;
    LoopbackTransport serverT{ net };
    std::unique_ptr<DedicatedServer> server;
    std::vector<std::unique_ptr<LoopbackTransport>> clientT;
    std::vector<std::unique_ptr<SecureTransport>> clientSecure; // a server's connections are always encrypted
    std::vector<std::unique_ptr<NetClient>> clients;
    std::vector<std::vector<GameEventMsg>> events;
    double now = 0;

    explicit World(ServerConfig c) {
        server = std::make_unique<DedicatedServer>(std::move(c), serverT);
        std::vector<std::string> errors;
        EXPECT_TRUE(server->start(errors)) << (errors.empty() ? "" : errors.front());
    }
    NetClient& join(const std::string& name, const std::string& password = {}) {
        NetConfig nc;
        nc.password = password;
        clientT.push_back(std::make_unique<LoopbackTransport>(net));
        clientSecure.push_back(std::make_unique<SecureTransport>(*clientT.back()));
        clients.push_back(std::make_unique<NetClient>(*clientSecure.back(), nc));
        events.emplace_back();
        const size_t i = events.size() - 1;
        clients.back()->onEvent = [this, i](const GameEventMsg& e) { events[i].push_back(e); };
        EXPECT_TRUE(clients.back()->connect("localhost", server->config().port, name, ""));
        return *clients.back();
    }
    void run(double seconds) {
        for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, seconds, 1.0 / 60.0)) {
            now += 1.0 / 60.0;
            net.advance(1.0 / 60.0);
            server->update(now);
            for (auto& c : clients) c->update(now);
        }
    }
};

ServerConfig testConfig(const char* dir) {
    ServerConfig c;
    c.port = 6000;
    c.maxPlayers = 2;
    c.saveDir = tempDir(dir);
    return c;
}

} // namespace

TEST(DedicatedServer, AllSlotsAreForPlayersAndThePasswordIsChecked) {
    ServerConfig c = testConfig("dedicated_password");
    c.password = "secret";
    c.motd = "Welcome!";
    World w(c);
    NetClient& none = w.join("NoPass");
    NetClient& wrong = w.join("Wrong", "nope");
    NetClient& a = w.join("A", "secret");
    NetClient& b = w.join("B", "secret");
    NetClient& full = w.join("C", "secret");
    w.run(1.0);
    EXPECT_EQ(none.status(), NetClient::Status::Rejected);
    EXPECT_EQ(none.statusText().find("needs a password") != std::string::npos, true) << none.statusText();
    EXPECT_EQ(wrong.status(), NetClient::Status::Rejected);
    EXPECT_NE(wrong.statusText().find("wrong password"), std::string::npos);
    EXPECT_EQ(a.status(), NetClient::Status::Connected);
    EXPECT_EQ(b.status(), NetClient::Status::Connected); // 2 of maxPlayers 2: no slot kept for a host
    EXPECT_EQ(full.status(), NetClient::Status::Rejected);
    // No host player: A sees only B.
    ASSERT_EQ(a.players(w.now).size(), 1u);
    EXPECT_EQ(a.players(w.now)[0].name, "B");
    // The MOTD, to each joiner.
    ASSERT_FALSE(w.events[2].empty());
    EXPECT_EQ(w.events[2][0].kind, kEventServerMessage);
    EXPECT_EQ(std::string(w.events[2][0].payload.begin(), w.events[2][0].payload.end()), "Welcome!");
}

// Owners edit access.json by hand. One missing comma used to start the server with no bans at all, and stopping it wrote the
// empty lists over the file (code review 22 Dec 2026, R4).
TEST(DedicatedServer, AMistakeInTheAccessFileStopsTheStartAndTheFileStays) {
    const char* const broken[] = {
        "{\n  \"admins\": [\"Kees\"]\n  \"bans\": [ { \"name\": \"Griefer\" } ]\n}\n",          // a missing comma
        "{ \"admins\": [\"Kees\"], \"bans\": [ { \"nmae\": \"Griefer\" }, { \"name\": \"B\" } ] }", // one ban with a typing mistake
        "{ \"bans\": [ { \"name\": \"Griefer\", \"address\": 5 } ] }",                              // half a ban
        "{ \"allow\": \"Friend\" }",                                                                  // not a list: it would let everyone in
        "",
    };
    for (const char* text : broken) {
        SCOPED_TRACE(text);
        const ServerConfig c = testConfig("dedicated_broken_access");
        const std::string path = c.saveDir + "/access.json";
        std::ofstream(path, std::ios::binary) << text;
        std::vector<std::string> errors;
        {
            LoopbackNetwork net;
            LoopbackTransport transport{ net };
            DedicatedServer server(c, transport);
            EXPECT_FALSE(server.start(errors));
            server.stop();
        }
        std::string all;
        for (const std::string& e : errors) all += e + "\n";
        EXPECT_NE(all.find("access.json"), std::string::npos) << all;
        std::ifstream in(path, std::ios::binary);
        EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()), text);
    }
}

TEST(DedicatedServer, ConsoleKicksBansAndBansHold) {
    World w(testConfig("dedicated_console"));
    NetClient& g = w.join("Griefer");
    NetClient& k = w.join("Kees");
    w.run(0.5);
    ASSERT_EQ(g.status(), NetClient::Status::Connected);
    EXPECT_NE(w.server->command("players").find("Griefer"), std::string::npos);
    EXPECT_NE(w.server->command("ban griefer broke everything").find("banned Griefer"), std::string::npos);
    w.run(0.5);
    EXPECT_NE(g.status(), NetClient::Status::Connected);
    EXPECT_EQ(k.status(), NetClient::Status::Connected);
    // Saved, so it holds after a restart; and it stops them coming back.
    ServerAccess saved;
    std::vector<std::string> errors;
    ASSERT_TRUE(saved.load(w.server->config().saveDir + "/access.json", errors));
    EXPECT_NE(saved.admit("Griefer", "x"), "");
    NetClient& again = w.join("GRIEFER");
    w.run(0.5);
    EXPECT_EQ(again.status(), NetClient::Status::Rejected);
    EXPECT_NE(again.statusText().find("broke everything"), std::string::npos);

    EXPECT_NE(w.server->command("say hello all").find("said"), std::string::npos);
    w.run(0.2);
    ASSERT_FALSE(w.events[1].empty());
    EXPECT_EQ(w.events[1].back().kind, kEventServerMessage);
    EXPECT_NE(w.server->command("mute kees").find("isn't passed on"), std::string::npos);
    EXPECT_EQ(w.server->game()->voice.muted.count(k.playerId()), 1u);
    EXPECT_NE(w.server->command("unmute Kees").find("heard again"), std::string::npos);
    EXPECT_NE(w.server->command("kick Kees").find("kicked"), std::string::npos);
    EXPECT_NE(w.server->command("frobnicate").find("unknown"), std::string::npos);
    EXPECT_EQ(w.server->command("unban griefer"), "unbanned griefer");
    EXPECT_FALSE(w.server->stopRequested());
    w.server->command("stop");
    EXPECT_TRUE(w.server->stopRequested());
}

TEST(DedicatedServer, LeaderboardAnswersQueriesAndGuardsScores) {
    ServerConfig c = testConfig("dedicated_board");
    c.roles = { "players", "leaderboard" };
    World w(c);
    w.server->leaderboards().submit("race", "Server", 50, 1);
    NetClient& a = w.join("Ann");
    w.run(0.5);
    a.sendEvent(kEventLeaderboardSubmit, encode(LeaderboardSubmit{ "race", 99 }));
    a.sendEvent(kEventLeaderboardQuery, encode(LeaderboardQuery{ "race", 5 }));
    w.run(0.5);
    std::vector<LeaderboardReply> replies;
    for (const GameEventMsg& e : w.events[0])
        if (e.kind == kEventLeaderboardReply)
            if (auto r = decodeLeaderboardReply(e.payload)) replies.push_back(*r);
    ASSERT_EQ(replies.size(), 2u);
    EXPECT_NE(replies[0].error, ""); // client scores are off by default
    ASSERT_EQ(replies[1].entries.size(), 1u);
    EXPECT_EQ(replies[1].entries[0].name, "Server");

    // With client scores on, the name is the player's own, never one they claim.
    ServerConfig open = testConfig("dedicated_board_open");
    open.roles = { "players", "leaderboard" };
    open.clientScores = true;
    World w2(open);
    NetClient& b = w2.join("Bob");
    w2.run(0.5);
    b.sendEvent(kEventLeaderboardSubmit, encode(LeaderboardSubmit{ "race", 7 }));
    w2.run(0.5);
    ASSERT_EQ(w2.server->leaderboards().top("race", 5).size(), 1u);
    EXPECT_EQ(w2.server->leaderboards().top("race", 5)[0].name, "Bob");
    w2.server->stop();
    // Kept in the server's store (sqlite:<saveDir>/server.db by default).
    auto store = khy::storage::openStore("sqlite:" + open.saveDir + "/server.db");
    ASSERT_TRUE(store);
    Leaderboard saved;
    std::vector<std::string> errors;
    ASSERT_TRUE(saved.load(*store, errors));
    EXPECT_EQ(saved.top("race", 1).size(), 1u);
}

#if !defined(_WIN32)
namespace {

// Stands in for the game in verify mode: every claim confirmed, unless the
// run holds a "cheat" claim (as if a state check differed).
std::string fakeVerifier(const std::string& dir) {
    const std::string path = dir + "/fake_verify.sh";
    std::ofstream f(path);
    f << "#!/bin/sh\n"
         "if grep -q '^claim [0-9]* cheat ' \"$KHY_REPLAY\"; then\n"
         "  echo '{\"verified\": false, \"claims\": [], \"problems\": [\"differs from tick 120 in RigidBodies\"]}' > \"$KHY_REPLAY_VERIFY\"; exit 0\n"
         "fi\n"
         "awk 'BEGIN { printf \"{\\\"verified\\\": true, \\\"claims\\\": [\" }\n"
         "     /^claim / { if (n++) printf \",\"; printf \"{\\\"frame\\\": %s, \\\"key\\\": \\\"%s\\\", \\\"value\\\": \\\"%s\\\", \\\"confirmed\\\": true}\", $2, $3, $4 }\n"
         "     END { print \"], \\\"problems\\\": []}\" }' \"$KHY_REPLAY\" > \"$KHY_REPLAY_VERIFY\"\n";
    f.close();
    std::filesystem::permissions(path, std::filesystem::perms::owner_all);
    return path;
}

std::string runText(std::vector<khy::Replay::Claim> claims) {
    khy::Replay r;
    r.dts.assign(120, 1.0f / 60.0f);
    r.checks = { { 60, "RigidBodies", 11 }, { 120, "RigidBodies", 21 } };
    r.claims = std::move(claims);
    return r.serialize();
}

} // namespace

TEST(DedicatedServer, VerifiedBoardsOnlyTakeRunsTheGameEarnsAgain) {
    ServerConfig c = testConfig("dedicated_verified");
    c.roles = { "players", "leaderboard" };
    c.clientScores = true; // even then: a verified board takes no plain scores
    c.verify.command = { fakeVerifier(c.saveDir) };
    c.verify.boards = { VerifiedBoard{ "kompas-oval", "finish.s0", 1000.0, true, { { "race", "oval/kompas/3" } } } };
    World w(c);
    ASSERT_NE(w.server->verifier(), nullptr);
    NetClient& ann = w.join("Ann");
    NetClient& bob = w.join("Bob");
    w.run(0.5);
    auto results = [&](size_t client) {
        std::vector<RunResult> out;
        for (const GameEventMsg& e : w.events[client])
            if (e.kind == kEventRunResult)
                if (auto r = decodeRunResult(e.payload)) out.push_back(*r);
        return out;
    };
    auto send = [&](NetClient& who, uint32_t upload, const std::string& text, const std::string& board = "kompas-oval") {
        for (const RunUpload& p : splitRun(board, upload, text)) who.sendEvent(kEventRunUpload, encode(p));
    };
    auto waitFor = [&](size_t client, size_t count) {
        for (int i = 0; i < 400 && results(client).size() < count; ++i) {
            w.run(0.05);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    };

    ann.sendEvent(kEventLeaderboardSubmit, encode(LeaderboardSubmit{ "kompas-oval", 1 }));
    // An honest run, long enough to need many parts.
    std::vector<khy::Replay::Claim> honest{ { 5, "race", "oval/kompas/3" } };
    for (uint64_t f = 6; f < 100; ++f) honest.push_back({ f, "lap.s0", std::to_string(f) + ".5" });
    honest.push_back({ 110, "finish.s0", "61.402" });
    const std::string annRun = runText(honest);
    ASSERT_GT(annRun.size(), 3 * kRunPartBytes);
    send(ann, 1, annRun);
    // A doctored one, and one from a 1-lap race.
    send(bob, 1, runText({ { 5, "race", "oval/kompas/3" }, { 50, "cheat", "1" }, { 110, "finish.s0", "12.000" } }));
    waitFor(1, 2);
    send(bob, 2, runText({ { 5, "race", "oval/kompas/1" }, { 110, "finish.s0", "20.000" } }));
    waitFor(0, 2);
    waitFor(1, 4);

    const auto a = results(0), b = results(1);
    ASSERT_EQ(a.size(), 2u);
    EXPECT_EQ(a[0].status, RunResult::Status::Queued);
    EXPECT_EQ(a[1].status, RunResult::Status::Verified) << a[1].reason;
    EXPECT_EQ(a[1].score, 61402);
    EXPECT_EQ(a[1].rank, 1);
    ASSERT_EQ(b.size(), 4u);
    EXPECT_EQ(b[1].status, RunResult::Status::Rejected);
    EXPECT_NE(b[1].reason.find("differs"), std::string::npos) << b[1].reason;
    EXPECT_EQ(b[3].status, RunResult::Status::Rejected);
    EXPECT_NE(b[3].reason.find("oval/kompas/3"), std::string::npos) << b[3].reason;
    // The board: Ann's verified time only, and nothing from the plain submit.
    const auto top = w.server->leaderboards().top("kompas-oval", 10);
    ASSERT_EQ(top.size(), 1u);
    EXPECT_EQ(top[0].name, "Ann");
    EXPECT_EQ(top[0].score, 61402);
    // A board that isn't verified here, and junk, are refused at once.
    send(ann, 9, "not a replay");
    send(ann, 10, annRun, "other");
    waitFor(0, 4);
    const auto refused = results(0);
    ASSERT_EQ(refused.size(), 4u);
    EXPECT_EQ(refused[2].status, RunResult::Status::Refused);
    EXPECT_EQ(refused[3].status, RunResult::Status::Refused);
    // Rejected runs are kept for review.
    size_t kept = 0;
    for (const auto& f : std::filesystem::directory_iterator(c.saveDir + "/runs")) kept += f.path().extension() == ".khyreplay";
    EXPECT_EQ(kept, 3u);
}

TEST(RunSender, SendsARunOverUdpAndSaysHowItWent) {
    // What a game does to send a time trial: its own connection, parts paced out, the verdict back.
    ServerConfig c = testConfig("dedicated_run_sender");
    c.roles = { "players", "leaderboard" };
    c.game = "racegame";
    c.maxPlayers = 4;
    c.verify.command = { fakeVerifier(c.saveDir) };
    c.verify.boards = { VerifiedBoard{ "kompas-oval", "finish.s0", 1000.0, true, { { "race", "oval/kompas/3" } } } };
    EnetTransport udp;
    std::unique_ptr<DedicatedServer> server;
    for (uint16_t port = 47330; port < 47350 && !server; ++port) {
        c.port = port;
        auto s = std::make_unique<DedicatedServer>(c, udp);
        std::vector<std::string> errors;
        if (s->start(errors)) server = std::move(s);
    }
    ASSERT_TRUE(server) << "no free UDP port";
    std::atomic<bool> stop{ false };
    std::thread run([&] {
        const auto t0 = std::chrono::steady_clock::now();
        while (!stop) {
            server->update(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    const std::string address = "127.0.0.1:" + std::to_string(c.port);
    auto drive = [](RunSender& s, double seconds) {
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<RunSender::State> seen;
        double now = 0.0;
        while (s.busy() && now < seconds) {
            s.update(now);
            if (seen.empty() || seen.back() != s.state()) seen.push_back(s.state());
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            now = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        }
        return seen;
    };
    // Bad addresses and board names say so at once.
    RunSender bad;
    std::string why;
    EXPECT_FALSE(bad.start("host:notaport", "racegame", "Ann", "kompas-oval", "x", &why));
    EXPECT_NE(why.find("host:port"), std::string::npos) << why;
    EXPECT_FALSE(bad.start(address, "racegame", "Ann", "Not A Board!", "x", &why));
    EXPECT_NE(why.find("board name"), std::string::npos) << why;
    EXPECT_EQ(bad.state(), RunSender::State::Idle);
    EXPECT_EQ(bad.statusText(), "");
    // An honest run, many parts long: connecting, sending, checking, verified with its place.
    std::vector<khy::Replay::Claim> honest{ { 5, "race", "oval/kompas/3" } };
    for (uint64_t f = 6; f < 100; ++f) honest.push_back({ f, "lap.s0", std::to_string(f) + ".5" });
    honest.push_back({ 110, "finish.s0", "61.402" });
    RunSender ann;
    ASSERT_TRUE(ann.start(address, "racegame", "Ann", "kompas-oval", runText(honest), &why)) << why;
    EXPECT_EQ(ann.state(), RunSender::State::Connecting);
    EXPECT_NE(ann.statusText().find("Connecting"), std::string::npos);
    const auto seen = drive(ann, 30.0);
    ASSERT_EQ(ann.state(), RunSender::State::Verified) << ann.statusText();
    EXPECT_NE(std::find(seen.begin(), seen.end(), RunSender::State::Sending), seen.end());
    EXPECT_NE(std::find(seen.begin(), seen.end(), RunSender::State::Verifying), seen.end());
    EXPECT_EQ(ann.result().score, 61402);
    EXPECT_EQ(ann.statusText(), "Verified: place 1 on kompas-oval");
    EXPECT_EQ(ann.board(), "kompas-oval");
    // A doctored run is rejected, with the server's reason.
    RunSender bob;
    ASSERT_TRUE(bob.start(address, "racegame", "Bob", "kompas-oval", runText({ { 5, "race", "oval/kompas/3" }, { 50, "cheat", "1" }, { 110, "finish.s0", "12.000" } }), &why)) << why;
    drive(bob, 30.0);
    ASSERT_EQ(bob.state(), RunSender::State::Rejected) << bob.statusText();
    EXPECT_NE(bob.statusText().find("Not verified: "), std::string::npos);
    // A board this server doesn't verify is refused.
    RunSender cat;
    ASSERT_TRUE(cat.start(address, "racegame", "Cat", "other-board", runText(honest), &why)) << why;
    drive(cat, 30.0);
    EXPECT_EQ(cat.state(), RunSender::State::Refused) << cat.statusText();
    EXPECT_NE(cat.statusText().find("Not sent: "), std::string::npos);
    // Another game's server, or a wrong password, turns it away; cancel stops a send.
    RunSender dee;
    ASSERT_TRUE(dee.start(address, "othergame", "Dee", "kompas-oval", runText(honest), &why)) << why;
    drive(dee, 30.0);
    EXPECT_EQ(dee.state(), RunSender::State::Failed) << dee.statusText();
    EXPECT_NE(dee.statusText().find("Not sent: "), std::string::npos);
    RunSender eve;
    ASSERT_TRUE(eve.start(address, "racegame", "Eve", "kompas-oval", runText(honest), &why)) << why;
    eve.cancel();
    EXPECT_EQ(eve.state(), RunSender::State::Idle);
    stop = true;
    run.join();
    server->stop();
    // Nobody answering: it gives up after connectTimeout.
    RunSender far;
    far.connectTimeout = 0.3;
    ASSERT_TRUE(far.start(address, "racegame", "Far", "kompas-oval", runText(honest), &why)) << why;
    drive(far, 5.0);
    EXPECT_EQ(far.state(), RunSender::State::Failed);
    EXPECT_NE(far.statusText().find("no answer"), std::string::npos) << far.statusText();
}
#endif


TEST(DedicatedServer, TheCrashesRoleStoresReportsPlayersSend) {
    ServerConfig c = testConfig("dedicated_crashes");
    c.roles = { "crashes" };
    c.crashes.maxFileKB = 64;
    World w(c);
    NetClient& ann = w.join("Ann");
    w.run(0.5);
    CrashSender sender(ann);
    sender.hook();
    const std::string report = "khy crash report\napp: Test\nreason: EXCEPTION_ACCESS_VIOLATION\n";
    std::string dump = "MDMP";
    for (int i = 0; dump.size() < 9000; ++i) dump += static_cast<char>(i * 7);
    sender.queue("crash-1793494800-42.txt", report);
    sender.queue("crash-1793494800-42.dmp", dump);
    sender.queue("crash-1793494800-43.dmp", std::string(65 * 1024 + 1, 'x')); // past maxFileKB
    sender.queue("../../etc/passwd", "no");
    for (int i = 0; i < 2000 && !sender.idle(); ++i) {
        w.run(1.0 / 60.0);
        sender.update(w.now);
    }
    EXPECT_TRUE(sender.idle());
    EXPECT_EQ(sender.stored(), 2);
    EXPECT_EQ(sender.refused(), 2);
    size_t files = 0;
    std::string gotDump;
    for (const auto& f : std::filesystem::recursive_directory_iterator(c.saveDir + "/crashes"))
        if (f.is_regular_file()) {
            ++files;
            EXPECT_EQ(f.path().parent_path().filename().string(), "ann");
            if (f.path().extension() == ".dmp") {
                std::ifstream in(f.path(), std::ios::binary);
                gotDump.assign(std::istreambuf_iterator<char>(in), {});
            }
        }
    EXPECT_EQ(files, 2u);
    EXPECT_EQ(gotDump, dump);
    // Never passed on to other players: a report can hold a player's file paths.
    NetClient& bob = w.join("Bob");
    w.run(0.5);
    for (const CrashUpload& p : splitCrash("crash-1-1.txt", 77, "hi")) ann.sendEvent(kEventCrashUpload, encode(p));
    w.run(0.5);
    for (const GameEventMsg& e : w.events[1]) EXPECT_NE(e.kind, kEventCrashUpload);
    (void)bob;
}


TEST(DedicatedServer, CrashReportsReachARealServerOverUdp) {
    // Real sockets on this machine: the uploader a game sets with crash::setUploader, a server with the crashes role.
    ServerConfig c = testConfig("dedicated_crashes_udp");
    c.roles = { "crashes" };
    c.game = "crashgame";
    EnetTransport udp;
    std::unique_ptr<DedicatedServer> server;
    for (uint16_t port = 47310; port < 47330 && !server; ++port) {
        c.port = port;
        auto s = std::make_unique<DedicatedServer>(c, udp);
        std::vector<std::string> errors;
        if (s->start(errors)) server = std::move(s);
    }
    ASSERT_TRUE(server) << "no free UDP port";
    std::atomic<bool> stop{ false };
    std::thread run([&] {
        const auto t0 = std::chrono::steady_clock::now();
        while (!stop) {
            server->update(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    const std::string address = "127.0.0.1:" + std::to_string(c.port);
    std::string dump(6000, '\0');
    for (size_t i = 0; i < dump.size(); ++i) dump[i] = static_cast<char>(i * 31);
    const auto upload = crashServerUploader(address, "crashgame", "", 30.0);
    EXPECT_TRUE(upload("/somewhere/crash-1793494800-7.txt", "khy crash report\n"));
    EXPECT_TRUE(upload("C:\\Users\\me\\crash-1793494800-7.dmp", dump));
    EXPECT_FALSE(upload("/somewhere/secrets.txt", "no")); // refused by name
    EXPECT_FALSE(crashServerUploader(address, "othergame", "", 10.0)("/x/crash-1-1.txt", "x")); // another game's server turns it away
    stop = true;
    run.join();
    server->stop();
    size_t files = 0;
    for (const auto& f : std::filesystem::recursive_directory_iterator(c.saveDir + "/crashes")) files += f.is_regular_file();
    EXPECT_EQ(files, 2u);
}

TEST(DedicatedServer, ImportsAnOldLeaderboardFileOnce) {
    ServerConfig c = testConfig("dedicated_board_import");
    c.roles = { "players", "leaderboard" };
    Leaderboard old;
    old.submit("race", "Ann", 42, 1);
    ASSERT_TRUE(old.save(c.saveDir + "/leaderboards.json"));
    {
        World w(c);
        ASSERT_EQ(w.server->leaderboards().top("race", 1).size(), 1u);
        EXPECT_EQ(w.server->leaderboards().top("race", 1)[0].score, 42);
    }
    EXPECT_FALSE(std::filesystem::exists(c.saveDir + "/leaderboards.json"));
    EXPECT_TRUE(std::filesystem::exists(c.saveDir + "/leaderboards.json.imported"));
    World again(c); // from the store now
    EXPECT_EQ(again.server->leaderboards().top("race", 1).size(), 1u);
}

TEST(DedicatedServer, RemembersPlayersVisitsTimeAndPlace) {
    ServerConfig c = testConfig("dedicated_players");
    c.backups = 0;
    World w(c);
    NetClient& ann = w.join("Ann");
    w.run(0.5);
    NetPlayerState st;
    st.position = glm::vec3(3.0f, 0.0f, -2.0f);
    ann.setLocalState(st);
    w.run(2.0);
    auto here = w.server->playerRecord("ANN");
    KHY_ASSERT_HAS_VALUE(here);
    EXPECT_EQ(here->name, "Ann");
    EXPECT_EQ(here->visits, 1u);
    EXPECT_NE(w.server->command("seen ann").find("here now"), std::string::npos);
    ann.disconnect();
    w.run(1.0);
    auto left = w.server->playerRecord("ann");
    KHY_ASSERT_HAS_VALUE(left);
    EXPECT_GE(left->playSeconds, 2.0);
    ASSERT_TRUE(left->hasPosition);
    EXPECT_NEAR(left->position.x, 3.0f, 0.3f);
    EXPECT_NE(w.server->command("seen Ann").find("1 visit,"), std::string::npos);
    EXPECT_NE(w.server->command("seen Nobody").find("hasn't been here"), std::string::npos);
    NetClient& back = w.join("ann");
    w.run(0.5);
    ASSERT_EQ(back.status(), NetClient::Status::Connected);
    EXPECT_EQ(khy::test::must(w.server->playerRecord("Ann")).visits, 2u);
    EXPECT_EQ(khy::test::must(w.server->playerRecord("Ann")).name, "ann"); // as last spelled
}

TEST(DedicatedServer, BacksUpTheStoreAndKeepsTheNewest) {
    ServerConfig c = testConfig("dedicated_backup");
    c.backups = 2;
    const std::string dir = c.saveDir + "/backups";
    std::filesystem::create_directories(dir);
    for (const char* old : { "server-20000101-000000.db", "server-20000102-000000.db", "server-20000103-000000.db" }) std::ofstream(dir + "/" + old) << "old";
    World w(c);
    ASSERT_TRUE(w.server->store()->put("world", "day", "7"));
    std::string error;
    const std::string path = w.server->backup(&error);
    ASSERT_FALSE(path.empty()) << error;
    EXPECT_NE(w.server->command("backup").find("backed up to"), std::string::npos);
    std::vector<std::string> left;
    for (const auto& e : std::filesystem::directory_iterator(dir)) left.push_back(e.path().filename().string());
    std::sort(left.begin(), left.end());
    // The newest two. backup() and the command land in the same second (the
    // command's file replaces ours, so the 2000-01-03 one is kept) or in two
    // seconds (both of ours are kept): either way ours is there.
    const std::string ours = std::filesystem::path(path).filename().string();
    ASSERT_EQ(left.size(), 2u);
    EXPECT_NE(std::find(left.begin(), left.end(), ours), left.end()) << ours;
    EXPECT_TRUE(left[0] == "server-20000103-000000.db" || left[0] == ours) << left[0];
    auto copy = khy::storage::openStore("sqlite:" + path);
    ASSERT_TRUE(copy);
    EXPECT_EQ(copy->get("world", "day").value_or(""), "7");
    // A memory: store backs up as a SQLite file too.
    ServerConfig mem = testConfig("dedicated_backup_mem");
    mem.storage = "memory:";
    World m(mem);
    EXPECT_NE(m.server->command("backup").find("backed up to"), std::string::npos);
}

TEST(DedicatedServer, PassesPlayersEventsOnToTheOthers) {
    World w(testConfig("dedicated_relay"));
    NetClient& a = w.join("A");
    w.join("B");
    w.run(0.5);
    a.sendEvent(42, { 1, 2, 3 });
    w.run(0.3);
    ASSERT_FALSE(w.events[1].empty());
    EXPECT_EQ(w.events[1].back().kind, 42);
    for (const GameEventMsg& e : w.events[0]) EXPECT_NE(e.kind, 42); // not echoed back
}

TEST(DedicatedServer, KeepsDataInItsStore) {
    ServerConfig c = testConfig("dedicated_store");
    {
        World w(c);
        ASSERT_NE(w.server->store(), nullptr);
        EXPECT_STREQ(w.server->store()->backendName(), "sqlite");
        EXPECT_TRUE(w.server->store()->put("world", "day", "12"));
    }
    World again(c); // a restart
    EXPECT_EQ(khy::test::must(again.server->store()->get("world", "day")), "12");
    ServerConfig bad = testConfig("dedicated_store_bad");
    bad.storage = "ftp://nowhere";
    LoopbackNetwork net;
    LoopbackTransport t(net);
    DedicatedServer s(bad, t);
    std::vector<std::string> errors;
    EXPECT_FALSE(s.start(errors));
}

TEST(DedicatedServer, RefusesToStartOnBadSettings) {
    ServerConfig c = testConfig("dedicated_bad");
    c.roles = { "physics" }; // no scene
    LoopbackNetwork net;
    LoopbackTransport t(net);
    DedicatedServer s(c, t);
    std::vector<std::string> errors;
    EXPECT_FALSE(s.start(errors));
    EXPECT_FALSE(errors.empty());
}

#if KHY_ENABLE_JOLT
// fogOfWar (docs/ANTI_CHEAT.md "Fog of war"): a player far away is never
// sent; one close by is.
TEST(DedicatedServer, FogOfWarSendsOnlyWhoYouCouldSee) {
    ServerConfig c = testConfig("dedicated_fog");
    c.maxPlayers = 3;
    c.roles = { "physics" };
    c.scene = c.saveDir + "/empty.scene.json";
    ASSERT_TRUE(writeFileAtomic(c.scene, R"({"format":"khy.scene","version":1,"name":"empty","objects":[]})"));
    c.fogOfWar = true;
    World w(c);
    NetClient& a = w.join("A");
    NetClient& far = w.join("Far");
    NetClient& near = w.join("Near");
    auto at = [](float x) {
        NetPlayerState s;
        s.position = glm::vec3(x, 0.0f, 0.0f);
        return s;
    };
    for (int i = 0; i < 120; ++i) {
        a.setLocalState(at(0.0f));
        far.setLocalState(at(300.0f)); // beyond maxDistance
        near.setLocalState(at(5.0f));  // within hearing
        w.run(1.0 / 60.0);
    }
    bool sawNear = false;
    for (const RemotePlayer& p : a.players(w.now)) {
        if (p.name == "Far") {
            EXPECT_FALSE(p.hasState) << "a player 300 m away was sent";
        }
        if (p.name == "Near") sawNear = p.hasState;
    }
    EXPECT_TRUE(sawNear);
}
#endif

// A real directory on this machine's UDP: a public server registers, a
// browser lists it, the bye removes it.
TEST(DirectoryNet, PublicServerIsListedAndGoneAfterBye) {
    DirectoryService dir;
    std::string error;
    uint16_t port = 0;
    for (uint16_t p = 38950; p < 38990 && !dir.running(); ++p)
        if (dir.start(p, &error)) port = p;
    ASSERT_TRUE(dir.running()) << error;

    DirectoryPublisher pub;
    pub.setEntry(entry("Kees world", 27960));
    ASSERT_TRUE(pub.start({ "127.0.0.1:" + std::to_string(port) }, &error)) << error;

    DirectoryBrowser browser;
    double now = 0;
    bool asked = false;
    for (int i = 0; i < 200 && !browser.done(); ++i) {
        pub.update(now);
        dir.update(now);
        if (!asked && dir.registry().size() == 1) asked = browser.query("127.0.0.1", port, "khy", &error);
        if (asked) browser.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        now += 0.005;
    }
    ASSERT_TRUE(browser.done()) << error;
    ASSERT_EQ(browser.servers().size(), 1u);
    EXPECT_EQ(browser.servers()[0].name, "Kees world");
    EXPECT_EQ(browser.servers()[0].address, "127.0.0.1");

    pub.stop();
    for (int i = 0; i < 100 && dir.registry().size(); ++i) {
        dir.update(now);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(dir.registry().size(), 0u);
}

// A browser has no UDP: it asks the same directory over WebSocket on TCP (F59).
TEST(DirectoryNet, BrowsersGetTheListOverWebSocket) {
    DirectoryService dir;
    std::string error;
    uint16_t port = 0;
    for (uint16_t p = 38990; p < 39030 && !dir.takesBrowsers(); ++p) {
        dir.stop();
        if (dir.start(p, &error)) port = p;
    }
    ASSERT_TRUE(dir.takesBrowsers()) << error << " " << dir.webError();

    // Two public servers: one takes browser players, one only UDP.
    DirectoryPublisher web, udpOnly;
    DirectoryEntry a = entry("Web arena", 27960);
    a.browsers = true;
    web.setEntry(a);
    udpOnly.setEntry(entry("PC only", 27961));
    ASSERT_TRUE(web.start({ "127.0.0.1:" + std::to_string(port) }, &error)) << error;
    ASSERT_TRUE(udpOnly.start({ "127.0.0.1:" + std::to_string(port) }, &error)) << error;

    DirectoryWebBrowser browser;
    double now = 0;
    bool asked = false;
    for (int i = 0; i < 400 && (!asked || !browser.done()); ++i) {
        web.update(now);
        udpOnly.update(now);
        dir.update(now);
        if (!asked && dir.registry().size() == 2) asked = browser.query("127.0.0.1", port, "khy", &error);
        if (asked) browser.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        now += 0.005;
    }
    ASSERT_TRUE(asked) << error;
    ASSERT_TRUE(browser.done());
    EXPECT_EQ(browser.error(), "");
    ASSERT_EQ(browser.servers().size(), 2u);
    int withBrowsers = 0;
    for (const DirectoryEntry& e : browser.servers()) {
        EXPECT_EQ(e.address, "127.0.0.1");
        if (e.browsers) {
            ++withBrowsers;
            EXPECT_EQ(e.name, "Web arena");
        }
    }
    EXPECT_EQ(withBrowsers, 1); // the game greys out the other one

    // A heartbeat over WebSocket is refused: listings come from UDP heartbeats only.
    khy::net::WebSocketTransport sneaky;
    const khy::net::PeerId peer = sneaky.connect("127.0.0.1", port, &error);
    ASSERT_NE(peer, khy::net::kNoPeer) << error;
    DirectoryEntry fake = entry("Fake", 1234);
    bool sent = false, hungUp = false;
    for (int i = 0; i < 200 && !hungUp; ++i) {
        std::vector<khy::net::NetEvent> events;
        sneaky.poll(events);
        for (const auto& ev : events) {
            if (ev.type == khy::net::NetEvent::Type::Connected && !sent) {
                sneaky.send(peer, khy::net::Channel::Reliable, encode(DirectoryHeartbeat{ fake, false }));
                sent = true;
            }
            if (ev.type == khy::net::NetEvent::Type::Disconnected) hungUp = true;
        }
        dir.update(now);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        now += 0.005;
    }
    EXPECT_TRUE(hungUp);
    EXPECT_EQ(dir.registry().size(), 2u);
    EXPECT_GE(dir.refused(), 1u);

    // Nobody listening: the browser says so instead of waiting forever.
    DirectoryWebBrowser lost;
    if (lost.query("127.0.0.1", 1, "khy", &error))
        for (int i = 0; i < 400 && !lost.done(); ++i) {
            lost.update();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    EXPECT_TRUE(lost.done());
    EXPECT_NE(lost.error(), "");
    web.stop();
    udpOnly.stop();
}

TEST(Directory, TheBrowsersFlagTravelsAndOldServersSayNo) {
    DirectoryEntry e = entry("S", 27960);
    e.browsers = true;
    auto hb = decodeDirectory(encode(DirectoryHeartbeat{ e, false }).data(), encode(DirectoryHeartbeat{ e, false }).size());
    ASSERT_EQ(hb.type, DirectoryMessage::Heartbeat);
    EXPECT_TRUE(hb.heartbeat.entry.browsers);
    e.browsers = false;
    const auto bytes = encode(DirectoryHeartbeat{ e, false });
    EXPECT_EQ(std::string(bytes.begin(), bytes.end()).find("browsers"), std::string::npos); // older directories see what they always saw
    hb = decodeDirectory(bytes.data(), bytes.size());
    EXPECT_FALSE(hb.heartbeat.entry.browsers);
}

#endif

// A store that could not be read at the start (busy, locked) must not get empty boards over the ones it holds (code review R5).
TEST(Leaderboard, BoardsThatCouldNotBeReadAreNotSavedOver) {
    struct Busy final : khy::storage::MemoryStore {
        bool busy = true, asideFails = false;
        std::optional<std::string> get(const std::string& collection, const std::string& key) override {
            if (!busy) return MemoryStore::get(collection, key);
            setError("the database is locked");
            return std::nullopt;
        }
        bool put(const std::string& collection, const std::string& key, const std::string& value) override {
            if (!asideFails || collection != "server.bad") return MemoryStore::put(collection, key, value);
            setError("the disk is full");
            return false;
        }
    };
    Busy store;
    Leaderboard old;
    old.submit("race", "Ann", 42, 1);
    std::string error;
    ASSERT_TRUE(old.save(store, &error)) << error;
    Leaderboard board;
    std::vector<std::string> errors;
    EXPECT_FALSE(board.load(store, errors));
    ASSERT_FALSE(errors.empty());
    board.submit("race", "Bob", 7, 2);
    EXPECT_FALSE(board.save(store, &error)) << "the boards that could not be read were written over";
    EXPECT_NE(error.find("locked"), std::string::npos) << error;
    store.busy = false;
    errors.clear();
    Leaderboard again; // the next start
    ASSERT_TRUE(again.load(store, errors));
    ASSERT_EQ(again.top("race", 1).size(), 1u);
    EXPECT_EQ(again.top("race", 1)[0].name, "Ann");
    EXPECT_TRUE(again.save(store, &error)) << error;
    // Damaged ones that can't be put aside stay where they are too.
    ASSERT_TRUE(store.put("server", "leaderboards", "{ damaged"));
    store.asideFails = true;
    EXPECT_FALSE(again.load(store, errors));
    EXPECT_FALSE(again.save(store, &error));
    EXPECT_EQ(store.get("server", "leaderboards").value_or(""), "{ damaged");
}
